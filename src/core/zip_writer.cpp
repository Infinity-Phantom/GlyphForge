// GlyphForge - deterministic ZIP writer (STORE method, no external deps).
//
// The writer only needs to produce archives that the GlyphForge reader (and any
// standard ZIP tool) can consume, so every entry is written uncompressed (method
// 0, STORE). That keeps the build free of a DEFLATE compressor and makes the
// output byte-for-byte deterministic: entries are sorted by name, timestamps are
// a fixed DOS date, and no extra fields or data descriptors are emitted.

#include "core/zip_writer.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <format>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>
#include <vector>

namespace gf::zip {
namespace {

constexpr std::uint32_t kLocalHeaderSignature = 0x04034B50u;
constexpr std::uint32_t kCentralHeaderSignature = 0x02014B50u;
constexpr std::uint32_t kEndRecordSignature = 0x06054B50u;

constexpr std::uint16_t kVersionNeeded = 20;   // ZIP 2.0
constexpr std::uint16_t kVersionMadeBy = 0x0014; // MS-DOS, ZIP 2.0
constexpr std::uint16_t kDosTime = 0;          // 00:00:00
constexpr std::uint16_t kDosDate = 0x5821;     // 2024-01-01
constexpr std::uint16_t kFlagUtf8 = 0x0800;    // name is UTF-8

constexpr std::size_t kLocalHeaderSize = 30;
constexpr std::size_t kCentralHeaderSize = 46;
constexpr std::size_t kEndRecordSize = 22;
constexpr std::uint64_t kMaxRecordValue = 0xFFFFFFFFull; // no ZIP64
constexpr std::size_t kMaxNameLength = 0xFFFF;

const std::array<std::uint32_t, 256>& crc_table() {
    static const std::array<std::uint32_t, 256> table = [] {
        std::array<std::uint32_t, 256> result{};
        for (std::uint32_t index = 0; index < 256; ++index) {
            std::uint32_t value = index;
            for (int bit = 0; bit < 8; ++bit) {
                value = (value & 1u) != 0 ? (0xEDB88320u ^ (value >> 1))
                                          : (value >> 1);
            }
            result[index] = value;
        }
        return result;
    }();
    return table;
}

std::uint32_t crc32_of(std::span<const std::byte> bytes) {
    const auto& table = crc_table();
    std::uint32_t crc = 0xFFFFFFFFu;
    for (const std::byte byte : bytes) {
        crc = table[(crc ^ std::to_integer<std::uint8_t>(byte)) & 0xFFu] ^
              (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

void put_u16(std::vector<std::byte>& out, std::uint16_t value) {
    out.push_back(static_cast<std::byte>(value & 0xFFu));
    out.push_back(static_cast<std::byte>((value >> 8) & 0xFFu));
}

void put_u32(std::vector<std::byte>& out, std::uint32_t value) {
    out.push_back(static_cast<std::byte>(value & 0xFFu));
    out.push_back(static_cast<std::byte>((value >> 8) & 0xFFu));
    out.push_back(static_cast<std::byte>((value >> 16) & 0xFFu));
    out.push_back(static_cast<std::byte>((value >> 24) & 0xFFu));
}

void put_bytes(std::vector<std::byte>& out, std::string_view bytes) {
    for (const char character : bytes) {
        out.push_back(static_cast<std::byte>(
            static_cast<unsigned char>(character)));
    }
}

bool has_utf8_bytes(std::string_view name) {
    for (const char character : name) {
        if ((static_cast<unsigned char>(character) & 0x80u) != 0) {
            return true;
        }
    }
    return false;
}

// Validates and normalizes a package path exactly like the reader does, but is
// stricter about writer input: backslashes become slashes, a leading "./" is
// dropped, and absolute paths, drive letters, NUL/control bytes, empty
// segments, "." segments, ".." segments and over-long names are rejected.
std::expected<std::string, std::string> normalize_name(std::string_view raw) {
    std::string name;
    name.reserve(raw.size());
    for (const char character : raw) {
        if (character == '\0') {
            return std::unexpected(
                std::string{"zip_writer: entry name contains a NUL byte"});
        }
        name.push_back(character == '\\' ? '/' : character);
    }

    while (name.size() >= 2 && name[0] == '.' && name[1] == '/') {
        name.erase(0, 2);
    }
    if (name.empty()) {
        return std::unexpected(std::string{"zip_writer: entry name is empty"});
    }
    if (name.front() == '/') {
        return std::unexpected(
            std::format("zip_writer: absolute entry name '{}' is not allowed",
                        name));
    }
    if (name.size() >= 2 &&
        std::isalpha(static_cast<unsigned char>(name[0])) != 0 &&
        name[1] == ':') {
        return std::unexpected(std::format(
            "zip_writer: drive-letter entry name '{}' is not allowed", name));
    }

    std::size_t start = 0;
    while (true) {
        const std::size_t end = name.find('/', start);
        const std::size_t stop = end == std::string::npos ? name.size() : end;
        const std::string_view segment(name.data() + start, stop - start);
        if (segment.empty()) {
            return std::unexpected(std::format(
                "zip_writer: entry name '{}' contains an empty path segment",
                name));
        }
        if (segment == ".") {
            return std::unexpected(std::format(
                "zip_writer: entry name '{}' contains a '.' path segment", name));
        }
        if (segment == "..") {
            return std::unexpected(std::format(
                "zip_writer: path traversal in entry name '{}'", name));
        }
        for (const char character : segment) {
            const auto value = static_cast<unsigned char>(character);
            if (value < 0x20 || value == 0x7F) {
                return std::unexpected(std::format(
                    "zip_writer: entry name '{}' contains a control character",
                    name));
            }
        }
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }

    if (name.size() > kMaxNameLength) {
        return std::unexpected(std::format(
            "zip_writer: entry name is too long ({} bytes, maximum {})",
            name.size(), kMaxNameLength));
    }
    return name;
}

std::expected<void, std::string> write_file_atomic(
    const std::filesystem::path& output, std::span<const std::byte> bytes) {
    if (output.empty()) {
        return std::unexpected(
            std::string{"zip_writer: output path is empty"});
    }

    std::error_code error;
    const std::filesystem::path parent = output.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, error);
        if (error) {
            return std::unexpected(std::format(
                "zip_writer: cannot create output directory '{}': {}",
                parent.string(), error.message()));
        }
    }

    std::filesystem::path temporary = output;
    temporary += ".tmp";
    {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        if (!stream) {
            return std::unexpected(std::format(
                "zip_writer: cannot open temporary file '{}'",
                temporary.string()));
        }
        if (!bytes.empty()) {
            stream.write(reinterpret_cast<const char*>(bytes.data()),
                         static_cast<std::streamsize>(bytes.size()));
        }
        stream.flush();
        if (!stream) {
            std::error_code cleanup;
            std::filesystem::remove(temporary, cleanup);
            return std::unexpected(std::format(
                "zip_writer: failed to write temporary file '{}'",
                temporary.string()));
        }
    }

    std::filesystem::rename(temporary, output, error);
    if (error) {
        // Windows does not replace an existing destination with rename(); fall
        // back to remove + rename while still never writing the destination
        // directly (so a crash leaves only the temporary file behind).
        std::error_code cleanup;
        std::filesystem::remove(output, cleanup);
        error.clear();
        std::filesystem::rename(temporary, output, error);
        if (error) {
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            return std::unexpected(std::format(
                "zip_writer: cannot replace '{}': {}", output.string(),
                error.message()));
        }
    }
    return {};
}

std::string lower_ascii(std::string value) {
    for (char& character : value) {
        character = static_cast<char>(
            std::tolower(static_cast<unsigned char>(character)));
    }
    return value;
}

bool is_os_junk(const std::string& filename) {
    const std::string lowered = lower_ascii(filename);
    return lowered == "thumbs.db" || lowered == "ehthumbs.db" ||
           lowered == "desktop.ini" || lowered == "icon\r" ||
           lowered == ".ds_store";
}

std::string utf8_of(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return std::string(reinterpret_cast<const char*>(text.data()),
                       text.size());
}

std::expected<std::vector<std::byte>, std::string> read_file_bytes(
    const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream) {
        return std::unexpected(
            std::format("zip_writer: cannot open file '{}'", path.string()));
    }
    const std::streamoff size = stream.tellg();
    if (size < 0) {
        return std::unexpected(
            std::format("zip_writer: cannot determine size of '{}'",
                        path.string()));
    }
    stream.seekg(0, std::ios::beg);
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    if (!bytes.empty()) {
        stream.read(reinterpret_cast<char*>(bytes.data()),
                    static_cast<std::streamsize>(bytes.size()));
        if (!stream) {
            return std::unexpected(std::format(
                "zip_writer: failed to read file '{}'", path.string()));
        }
    }
    return bytes;
}

struct PreparedEntry {
    std::string name;
    std::vector<std::byte> data;
    std::uint32_t crc = 0;
    std::uint16_t flags = 0;
};

} // namespace

std::expected<std::vector<std::byte>, std::string> build_archive(
    std::vector<WriteEntry> entries) {
    if (entries.size() > 0xFFFF) {
        return std::unexpected(std::format(
            "zip_writer: too many entries ({}; maximum 65535)", entries.size()));
    }

    std::vector<PreparedEntry> prepared;
    prepared.reserve(entries.size());
    std::unordered_set<std::string> seen_names;
    seen_names.reserve(entries.size());
    for (WriteEntry& entry : entries) {
        auto normalized = normalize_name(entry.name);
        if (!normalized.has_value()) {
            return std::unexpected(std::move(normalized.error()));
        }
        std::string name = std::move(*normalized);
        if (!seen_names.insert(name).second) {
            return std::unexpected(std::format(
                "zip_writer: duplicate entry name '{}'", name));
        }
        if (entry.data.size() > kMaxRecordValue) {
            return std::unexpected(std::format(
                "zip_writer: entry '{}' is too large ({} bytes; ZIP64 is not "
                "supported)",
                name, entry.data.size()));
        }
        PreparedEntry item;
        item.flags = has_utf8_bytes(name) ? kFlagUtf8 : 0;
        item.crc = crc32_of(entry.data);
        item.name = std::move(name);
        item.data = std::move(entry.data);
        prepared.push_back(std::move(item));
    }

    // Deterministic output: entries are stored in ascending name order.
    std::sort(prepared.begin(), prepared.end(),
              [](const PreparedEntry& left, const PreparedEntry& right) {
                  return left.name < right.name;
              });

    std::uint64_t total_size = kEndRecordSize;
    for (const PreparedEntry& entry : prepared) {
        total_size += kLocalHeaderSize + entry.name.size() + entry.data.size();
        total_size += kCentralHeaderSize + entry.name.size();
    }
    if (total_size > kMaxRecordValue) {
        return std::unexpected(std::format(
            "zip_writer: archive would be {} bytes; ZIP64 is not supported",
            total_size));
    }

    std::vector<std::byte> output;
    output.reserve(static_cast<std::size_t>(total_size));

    std::vector<std::uint32_t> local_offsets;
    local_offsets.reserve(prepared.size());
    for (const PreparedEntry& entry : prepared) {
        local_offsets.push_back(static_cast<std::uint32_t>(output.size()));
        const auto size = static_cast<std::uint32_t>(entry.data.size());
        put_u32(output, kLocalHeaderSignature);
        put_u16(output, kVersionNeeded);
        put_u16(output, entry.flags);
        put_u16(output, 0); // method: STORE
        put_u16(output, kDosTime);
        put_u16(output, kDosDate);
        put_u32(output, entry.crc);
        put_u32(output, size); // compressed size
        put_u32(output, size); // uncompressed size
        put_u16(output, static_cast<std::uint16_t>(entry.name.size()));
        put_u16(output, 0); // extra field length
        put_bytes(output, entry.name);
        output.insert(output.end(), entry.data.begin(), entry.data.end());
    }

    const auto central_offset = static_cast<std::uint32_t>(output.size());
    for (std::size_t index = 0; index < prepared.size(); ++index) {
        const PreparedEntry& entry = prepared[index];
        const auto size = static_cast<std::uint32_t>(entry.data.size());
        put_u32(output, kCentralHeaderSignature);
        put_u16(output, kVersionMadeBy);
        put_u16(output, kVersionNeeded);
        put_u16(output, entry.flags);
        put_u16(output, 0); // method: STORE
        put_u16(output, kDosTime);
        put_u16(output, kDosDate);
        put_u32(output, entry.crc);
        put_u32(output, size); // compressed size
        put_u32(output, size); // uncompressed size
        put_u16(output, static_cast<std::uint16_t>(entry.name.size()));
        put_u16(output, 0); // extra field length
        put_u16(output, 0); // comment length
        put_u16(output, 0); // disk number start
        put_u16(output, 0); // internal attributes
        put_u32(output, 0); // external attributes
        put_u32(output, local_offsets[index]);
        put_bytes(output, entry.name);
    }

    const auto entry_count = static_cast<std::uint16_t>(prepared.size());
    const auto central_size =
        static_cast<std::uint32_t>(output.size()) - central_offset;
    put_u32(output, kEndRecordSignature);
    put_u16(output, 0); // this disk
    put_u16(output, 0); // central directory disk
    put_u16(output, entry_count);
    put_u16(output, entry_count);
    put_u32(output, central_size);
    put_u32(output, central_offset);
    put_u16(output, 0); // archive comment length

    return output;
}

std::expected<void, std::string> write_archive(
    const std::filesystem::path& output, std::vector<WriteEntry> entries) {
    auto archive = build_archive(std::move(entries));
    if (!archive.has_value()) {
        return std::unexpected(std::move(archive.error()));
    }
    return write_file_atomic(output, std::span<const std::byte>(*archive));
}

std::expected<std::vector<WriteEntry>, std::string> collect_directory(
    const std::filesystem::path& root) {
    std::error_code error;
    if (!std::filesystem::exists(root, error)) {
        return std::unexpected(std::format(
            "zip_writer: directory '{}' does not exist", root.string()));
    }
    if (!std::filesystem::is_directory(root, error)) {
        return std::unexpected(std::format(
            "zip_writer: '{}' is not a directory", root.string()));
    }

    std::vector<WriteEntry> entries;
    std::filesystem::recursive_directory_iterator iterator(
        root, std::filesystem::directory_options::skip_permission_denied,
        error);
    if (error) {
        return std::unexpected(std::format(
            "zip_writer: cannot enumerate directory '{}': {}", root.string(),
            error.message()));
    }
    const std::filesystem::recursive_directory_iterator end;
    for (; iterator != end; iterator.increment(error)) {
        if (error) {
            return std::unexpected(std::format(
                "zip_writer: cannot enumerate directory '{}': {}", root.string(),
                error.message()));
        }
        const std::filesystem::directory_entry& entry = *iterator;
        const std::string filename = utf8_of(entry.path().filename());
        const bool hidden = !filename.empty() && filename.front() == '.';
        if (hidden || is_os_junk(filename)) {
            if (entry.is_directory(error)) {
                iterator.disable_recursion_pending();
            }
            continue;
        }
        if (entry.is_symlink(error)) {
            continue; // never follow links out of the tree
        }
        if (entry.is_directory(error) || !entry.is_regular_file(error)) {
            continue;
        }
        const std::filesystem::path relative = entry.path().lexically_relative(root);
        if (relative.empty()) {
            return std::unexpected(std::format(
                "zip_writer: cannot make '{}' relative to '{}'",
                entry.path().string(), root.string()));
        }
        auto name = normalize_name(utf8_of(relative));
        if (!name.has_value()) {
            return std::unexpected(std::move(name.error()));
        }
        auto bytes = read_file_bytes(entry.path());
        if (!bytes.has_value()) {
            return std::unexpected(std::move(bytes.error()));
        }
        WriteEntry write_entry;
        write_entry.name = std::move(*name);
        write_entry.data = std::move(*bytes);
        entries.push_back(std::move(write_entry));
    }

    std::sort(entries.begin(), entries.end(),
              [](const WriteEntry& left, const WriteEntry& right) {
                  return left.name < right.name;
              });
    return entries;
}

} // namespace gf::zip
