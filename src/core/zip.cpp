// GlyphForge - ZIP archive reader (stored + deflate, single volume).
//
// Only what a scenario package needs is supported: one volume, no encryption,
// no ZIP64, and entries compressed with STORE (0) or DEFLATE (8). Everything is
// validated against the in-memory buffer before any decompression happens.

#include "core/zip.hpp"

#include "core/inflate.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <format>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace gf::zip {
namespace {

constexpr std::size_t kMaxEntries = 4096;
constexpr std::size_t kMaxFileSize = 256ull * 1024ull * 1024ull;
constexpr std::size_t kMaxTotalUncompressed = 512ull * 1024ull * 1024ull;
constexpr std::size_t kEocdSize = 22;
constexpr std::size_t kMaxCommentSize = 65535;
constexpr std::size_t kLocalHeaderSize = 30;
constexpr std::size_t kCentralHeaderSize = 46;

constexpr std::uint32_t kLocalSignature = 0x04034b50;
constexpr std::uint32_t kCentralSignature = 0x02014b50;
constexpr std::uint32_t kEocdSignature = 0x06054b50;

constexpr std::uint16_t kFlagEncrypted = 0x0001;
constexpr std::uint16_t kFlagStrongEncryption = 0x0040;

std::uint16_t read16(std::span<const std::byte> bytes, std::size_t offset) {
    return static_cast<std::uint16_t>(
        std::to_integer<std::uint8_t>(bytes[offset]) |
        (static_cast<std::uint16_t>(
             std::to_integer<std::uint8_t>(bytes[offset + 1]))
         << 8));
}

std::uint32_t read32(std::span<const std::byte> bytes, std::size_t offset) {
    return static_cast<std::uint32_t>(
        std::to_integer<std::uint8_t>(bytes[offset]) |
        (static_cast<std::uint32_t>(
             std::to_integer<std::uint8_t>(bytes[offset + 1]))
         << 8) |
        (static_cast<std::uint32_t>(
             std::to_integer<std::uint8_t>(bytes[offset + 2]))
         << 16) |
        (static_cast<std::uint32_t>(
             std::to_integer<std::uint8_t>(bytes[offset + 3]))
         << 24));
}

const std::array<std::uint32_t, 256>& crc_table() {
    static const std::array<std::uint32_t, 256> table = [] {
        std::array<std::uint32_t, 256> result{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t value = i;
            for (int bit = 0; bit < 8; ++bit) {
                value = (value & 1u) != 0 ? (0xEDB88320u ^ (value >> 1))
                                          : (value >> 1);
            }
            result[i] = value;
        }
        return result;
    }();
    return table;
}

std::uint32_t crc32_of(std::span<const std::byte> bytes) {
    std::uint32_t crc = 0xFFFFFFFFu;
    const auto& table = crc_table();
    for (const std::byte value : bytes) {
        crc = table[(crc ^ std::to_integer<std::uint8_t>(value)) & 0xFFu] ^
              (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

// Normalizes a central-directory entry name into a safe relative archive path.
std::expected<std::string, std::string> normalize_entry_name(
    std::string_view raw_name) {
    std::string name;
    name.reserve(raw_name.size());
    for (const char character : raw_name) {
        if (character == '\0') {
            return std::unexpected(
                std::string{"zip: entry name contains a NUL byte"});
        }
        name.push_back(character == '\\' ? '/' : character);
    }

    // Drop any number of leading "./" prefixes.
    while (name.size() >= 2 && name[0] == '.' && name[1] == '/') {
        name.erase(0, 2);
    }
    if (name.empty()) {
        return std::unexpected(std::string{"zip: empty entry name"});
    }
    if (name.front() == '/') {
        return std::unexpected(
            std::format("zip: absolute entry name '{}' is not allowed", name));
    }
    if (name.size() >= 2 &&
        std::isalpha(static_cast<unsigned char>(name[0])) != 0 &&
        name[1] == ':') {
        return std::unexpected(
            std::format("zip: drive-letter entry name '{}' is not allowed", name));
    }

    std::size_t start = 0;
    while (start <= name.size()) {
        const std::size_t end = name.find('/', start);
        const std::size_t stop = end == std::string::npos ? name.size() : end;
        const std::string_view segment(name.data() + start, stop - start);
        if (segment == "..") {
            return std::unexpected(
                std::format("zip: path traversal in entry name '{}'", name));
        }
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
    return name;
}

bool starts_with(std::string_view value, std::string_view prefix) {
    return value.size() >= prefix.size() &&
           value.compare(0, prefix.size(), prefix) == 0;
}

} // namespace

std::expected<Archive, std::string> Archive::open(std::vector<std::byte> bytes) {
    Archive archive;
    archive.data_ = std::move(bytes);
    const std::span<const std::byte> data(archive.data_);

    if (data.size() < kEocdSize) {
        return std::unexpected(std::format(
            "zip: archive is too small ({} bytes) to contain an end of central "
            "directory record",
            data.size()));
    }

    // Scan backwards through the last ~64 KiB for the EOCD record. Its comment
    // must end exactly at the end of the buffer, which also rejects trailing
    // garbage and prevents false positives inside the comment.
    const std::size_t scan_limit = kEocdSize + kMaxCommentSize;
    const std::size_t scan_begin =
        data.size() > scan_limit ? data.size() - scan_limit : 0;
    std::optional<std::size_t> eocd_offset;
    for (std::size_t position = data.size() - kEocdSize;; --position) {
        if (read32(data, position) == kEocdSignature) {
            const std::size_t comment_size = read16(data, position + 20);
            if (position + kEocdSize + comment_size == data.size()) {
                eocd_offset = position;
                break;
            }
        }
        if (position == scan_begin) {
            break;
        }
    }
    if (!eocd_offset.has_value()) {
        return std::unexpected(std::string{
            "zip: end of central directory record not found (not a ZIP archive "
            "or truncated)"});
    }
    const std::size_t eocd = *eocd_offset;

    const std::uint16_t this_disk = read16(data, eocd + 4);
    const std::uint16_t central_disk = read16(data, eocd + 6);
    const std::uint16_t entries_on_disk = read16(data, eocd + 8);
    const std::uint16_t entries_total = read16(data, eocd + 10);
    const std::uint32_t central_size = read32(data, eocd + 12);
    const std::uint32_t central_offset = read32(data, eocd + 16);

    if (entries_total == 0xFFFFu || central_size == 0xFFFFFFFFu ||
        central_offset == 0xFFFFFFFFu) {
        return std::unexpected(
            std::string{"zip: ZIP64 archives are not supported"});
    }
    if (this_disk != 0 || central_disk != 0 || entries_on_disk != entries_total) {
        return std::unexpected(std::string{
            "zip: multi-disk archives are not supported"});
    }
    if (entries_total > kMaxEntries) {
        return std::unexpected(std::format(
            "zip: archive has too many entries ({}; limit is {})", entries_total,
            kMaxEntries));
    }
    if (central_offset > eocd || central_size > eocd - central_offset) {
        return std::unexpected(std::string{
            "zip: central directory is out of bounds (corrupt or truncated "
            "archive)"});
    }
    const std::size_t central_end = central_offset + central_size;

    std::unordered_set<std::string> seen_names;
    seen_names.reserve(entries_total);
    std::size_t total_uncompressed = 0;
    std::size_t position = central_offset;
    archive.entries_.reserve(entries_total);

    for (std::uint16_t index = 0; index < entries_total; ++index) {
        if (position > central_end ||
            central_end - position < kCentralHeaderSize) {
            return std::unexpected(std::string{
                "zip: central directory is truncated"});
        }
        if (read32(data, position) != kCentralSignature) {
            return std::unexpected(std::format(
                "zip: bad central directory header signature at offset {}",
                position));
        }
        const std::uint16_t flags = read16(data, position + 8);
        const std::uint16_t method = read16(data, position + 10);
        const std::uint32_t crc = read32(data, position + 16);
        const std::uint32_t compressed_size = read32(data, position + 20);
        const std::uint32_t uncompressed_size = read32(data, position + 24);
        const std::size_t name_size = read16(data, position + 28);
        const std::size_t extra_size = read16(data, position + 30);
        const std::size_t comment_size = read16(data, position + 32);
        const std::uint16_t entry_disk = read16(data, position + 34);
        const std::uint32_t local_offset = read32(data, position + 42);

        if ((flags & kFlagEncrypted) != 0 ||
            (flags & kFlagStrongEncryption) != 0) {
            return std::unexpected(std::format(
                "zip: encrypted entries are not supported (central directory "
                "entry {})",
                index));
        }
        if (entry_disk != 0) {
            return std::unexpected(std::string{
                "zip: multi-disk archives are not supported"});
        }
        if (method != 0 && method != 8) {
            return std::unexpected(std::format(
                "zip: unsupported compression method {} (only STORE=0 and "
                "DEFLATE=8 are supported)",
                method));
        }
        if (compressed_size == 0xFFFFFFFFu || uncompressed_size == 0xFFFFFFFFu ||
            local_offset == 0xFFFFFFFFu) {
            return std::unexpected(
                std::string{"zip: ZIP64 archives are not supported"});
        }

        const std::size_t name_offset = position + kCentralHeaderSize;
        const std::size_t record_end =
            name_offset + name_size + extra_size + comment_size;
        if (record_end > central_end) {
            return std::unexpected(std::string{
                "zip: central directory record is truncated"});
        }
        const std::string raw_name(
            reinterpret_cast<const char*>(data.data() + name_offset), name_size);
        auto normalized = normalize_entry_name(raw_name);
        if (!normalized.has_value()) {
            return std::unexpected(normalized.error());
        }
        std::string name = std::move(*normalized);
        if (!seen_names.insert(name).second) {
            return std::unexpected(std::format(
                "zip: duplicate entry name '{}' after normalization", name));
        }
        if (uncompressed_size > kMaxFileSize) {
            return std::unexpected(std::format(
                "zip: entry '{}' exceeds the per-file size limit of {} bytes",
                name, kMaxFileSize));
        }
        if (total_uncompressed > kMaxTotalUncompressed - uncompressed_size) {
            return std::unexpected(std::format(
                "zip: total uncompressed size exceeds the limit of {} bytes",
                kMaxTotalUncompressed));
        }
        total_uncompressed += uncompressed_size;

        const bool is_directory = !name.empty() && name.back() == '/';
        if (!is_directory) {
            if (local_offset > data.size() ||
                data.size() - local_offset < kLocalHeaderSize) {
                return std::unexpected(std::format(
                    "zip: local header offset for '{}' is out of bounds", name));
            }
            if (compressed_size > data.size()) {
                return std::unexpected(
                    std::format("zip: compressed size for '{}' is out of bounds",
                                name));
            }
        }

        Entry entry;
        entry.name = std::move(name);
        entry.method = method;
        entry.crc32 = crc;
        entry.compressed_size = compressed_size;
        entry.uncompressed_size = uncompressed_size;
        entry.local_header_offset = local_offset;
        entry.directory = is_directory;
        archive.entries_.push_back(std::move(entry));

        position = record_end;
    }

    return archive;
}

std::expected<Archive, std::string> Archive::open_file(
    const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        return std::unexpected(
            std::format("zip: cannot open archive file '{}'", path.string()));
    }
    stream.seekg(0, std::ios::end);
    const std::streamoff end = stream.tellg();
    if (end < 0) {
        return std::unexpected(
            std::format("zip: cannot determine size of '{}'", path.string()));
    }
    if (static_cast<std::uint64_t>(end) > 0xFFFFFFFFull) {
        return std::unexpected(std::format(
            "zip: archive file '{}' is too large (ZIP64 is not supported)",
            path.string()));
    }
    std::vector<std::byte> bytes(static_cast<std::size_t>(end));
    stream.seekg(0, std::ios::beg);
    if (!bytes.empty()) {
        stream.read(reinterpret_cast<char*>(bytes.data()),
                    static_cast<std::streamsize>(bytes.size()));
        if (!stream) {
            return std::unexpected(
                std::format("zip: failed to read archive file '{}'", path.string()));
        }
    }
    return open(std::move(bytes));
}

const std::vector<Entry>& Archive::entries() const { return entries_; }

std::size_t Archive::size() const { return entries_.size(); }

bool Archive::contains(std::string_view name) const {
    return std::any_of(entries_.begin(), entries_.end(),
                       [name](const Entry& entry) { return entry.name == name; });
}

std::expected<std::vector<std::byte>, std::string> Archive::read(
    std::string_view name) const {
    const Entry* entry = nullptr;
    for (const Entry& candidate : entries_) {
        if (candidate.name == name) {
            entry = &candidate;
            break;
        }
    }
    if (entry == nullptr) {
        return std::unexpected(
            std::format("zip: entry not found: '{}'", name));
    }
    if (entry->directory) {
        return std::unexpected(
            std::format("zip: entry '{}' is a directory", name));
    }

    const std::span<const std::byte> data(data_);
    const std::size_t local_offset =
        static_cast<std::size_t>(entry->local_header_offset);
    if (local_offset > data.size() ||
        data.size() - local_offset < kLocalHeaderSize) {
        return std::unexpected(
            std::format("zip: local header for '{}' is out of bounds", name));
    }
    if (read32(data, local_offset) != kLocalSignature) {
        return std::unexpected(
            std::format("zip: bad local header signature for '{}'", name));
    }
    const std::uint16_t flags = read16(data, local_offset + 6);
    const std::uint16_t method = read16(data, local_offset + 8);
    if ((flags & kFlagEncrypted) != 0 ||
        (flags & kFlagStrongEncryption) != 0) {
        return std::unexpected(std::format(
            "zip: encrypted entries are not supported ('{}')", name));
    }
    if (method != entry->method) {
        return std::unexpected(std::format(
            "zip: local and central headers disagree on compression method for "
            "'{}'",
            name));
    }

    const std::size_t name_size = read16(data, local_offset + 26);
    const std::size_t extra_size = read16(data, local_offset + 28);
    const std::size_t data_offset =
        local_offset + kLocalHeaderSize + name_size + extra_size;
    if (data_offset > data.size() ||
        entry->compressed_size > data.size() - data_offset) {
        return std::unexpected(std::format(
            "zip: data for '{}' is out of bounds (corrupt or truncated archive)",
            name));
    }
    const std::span<const std::byte> payload =
        data.subspan(data_offset,
                     static_cast<std::size_t>(entry->compressed_size));

    std::vector<std::byte> output;
    if (method == 0) {
        if (entry->compressed_size != entry->uncompressed_size) {
            return std::unexpected(std::format(
                "zip: stored entry '{}' has mismatched compressed/uncompressed "
                "sizes",
                name));
        }
        output.assign(payload.begin(), payload.end());
    } else if (method == 8) {
        auto inflated =
            inflate_raw(payload, static_cast<std::size_t>(entry->uncompressed_size));
        if (!inflated.has_value()) {
            return std::unexpected(std::format(
                "zip: failed to decompress '{}': {}", name, inflated.error()));
        }
        output = std::move(*inflated);
        if (output.size() != entry->uncompressed_size) {
            return std::unexpected(std::format(
                "zip: decompressed size of '{}' does not match the central "
                "directory ({} != {})",
                name, output.size(), entry->uncompressed_size));
        }
    } else {
        return std::unexpected(std::format(
            "zip: unsupported compression method {} for '{}'", method, name));
    }

    const std::uint32_t actual_crc = crc32_of(output);
    if (actual_crc != entry->crc32) {
        return std::unexpected(std::format(
            "zip: CRC-32 mismatch for '{}' (expected {:08x}, got {:08x})", name,
            entry->crc32, actual_crc));
    }
    return output;
}

std::expected<std::string, std::string> Archive::read_text(
    std::string_view name) const {
    auto bytes = read(name);
    if (!bytes.has_value()) {
        return std::unexpected(bytes.error());
    }
    if (bytes->empty()) {
        return std::string{};
    }
    return std::string(reinterpret_cast<const char*>(bytes->data()),
                       bytes->size());
}

std::vector<std::string> Archive::list(std::string_view prefix) const {
    std::vector<std::string> names;
    for (const Entry& entry : entries_) {
        if (!entry.directory && starts_with(entry.name, prefix)) {
            names.push_back(entry.name);
        }
    }
    std::sort(names.begin(), names.end());
    return names;
}

} // namespace gf::zip
