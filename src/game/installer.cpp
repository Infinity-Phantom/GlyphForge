// GlyphForge - self-extracting installer builder and payload reader.
//
// The setup executable is the GUI stub with a STORE-method ZIP payload appended
// and a small footer placed at the very end of the file. The footer format is
// described in installer.hpp; it stores the payload offset/size plus the product
// name, version and entry executable as length-prefixed strings, so the stub can
// report/launch the right thing without hard-coding package details.

#include "game/installer.hpp"

#include <cstdint>
#include <cstring>
#include <format>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace gf::game {
namespace {

constexpr std::size_t kMagicSize = 16; // kInstallerPayloadMagic
constexpr std::size_t kFixedRecordSize =
    sizeof(std::uint64_t) * 2 + sizeof(std::uint32_t) * 2 +
    sizeof(std::uint16_t) * 3; // 30 bytes
constexpr std::size_t kFooterOverhead = kFixedRecordSize + kMagicSize;
constexpr std::uint64_t kMaxInstallerSize = 0xFFFFFFFFull; // 32-bit offsets

std::uint16_t load_u16(std::span<const std::byte> bytes, std::size_t offset) {
    return static_cast<std::uint16_t>(
        std::to_integer<std::uint8_t>(bytes[offset]) |
        (std::to_integer<std::uint8_t>(bytes[offset + 1]) << 8));
}

std::uint32_t load_u32(std::span<const std::byte> bytes, std::size_t offset) {
    return static_cast<std::uint32_t>(
        std::to_integer<std::uint8_t>(bytes[offset]) |
        (std::to_integer<std::uint8_t>(bytes[offset + 1]) << 8) |
        (std::to_integer<std::uint8_t>(bytes[offset + 2]) << 16) |
        (std::to_integer<std::uint8_t>(bytes[offset + 3]) << 24));
}

std::uint64_t load_u64(std::span<const std::byte> bytes, std::size_t offset) {
    std::uint64_t value = 0;
    for (int index = 7; index >= 0; --index) {
        value = (value << 8) |
                std::to_integer<std::uint8_t>(bytes[offset + index]);
    }
    return value;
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

void put_u64(std::vector<std::byte>& out, std::uint64_t value) {
    for (int index = 0; index < 8; ++index) {
        out.push_back(
            static_cast<std::byte>((value >> (index * 8)) & 0xFFu));
    }
}

void put_string(std::vector<std::byte>& out, std::string_view text) {
    for (const char character : text) {
        out.push_back(static_cast<std::byte>(
            static_cast<unsigned char>(character)));
    }
}

std::string read_string(std::span<const std::byte> bytes, std::size_t offset,
                        std::size_t length) {
    return std::string(
        reinterpret_cast<const char*>(bytes.data() + offset), length);
}

std::expected<std::vector<std::byte>, std::string> read_file_bytes(
    const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream) {
        return std::unexpected(
            std::format("installer: cannot open file '{}'", path.string()));
    }
    const std::streamoff size = stream.tellg();
    if (size < 0) {
        return std::unexpected(std::format(
            "installer: cannot determine size of '{}'", path.string()));
    }
    if (static_cast<std::uint64_t>(size) > kMaxInstallerSize) {
        return std::unexpected(std::format(
            "installer: file '{}' is too large ({} bytes; maximum {})",
            path.string(), size, kMaxInstallerSize));
    }
    stream.seekg(0, std::ios::beg);
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    if (!bytes.empty()) {
        stream.read(reinterpret_cast<char*>(bytes.data()),
                    static_cast<std::streamsize>(bytes.size()));
        if (!stream) {
            return std::unexpected(std::format(
                "installer: failed to read file '{}'", path.string()));
        }
    }
    return bytes;
}

std::expected<void, std::string> write_file_atomic(
    const std::filesystem::path& output, std::span<const std::byte> bytes) {
    if (output.empty()) {
        return std::unexpected(
            std::string{"installer: output path is empty"});
    }
    std::error_code error;
    const std::filesystem::path parent = output.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, error);
        if (error) {
            return std::unexpected(std::format(
                "installer: cannot create output directory '{}': {}",
                parent.string(), error.message()));
        }
    }
    std::filesystem::path temporary = output;
    temporary += ".tmp";
    {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        if (!stream) {
            return std::unexpected(std::format(
                "installer: cannot open temporary file '{}'",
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
                "installer: failed to write temporary file '{}'",
                temporary.string()));
        }
    }
    std::filesystem::rename(temporary, output, error);
    if (error) {
        std::error_code cleanup;
        std::filesystem::remove(output, cleanup);
        error.clear();
        std::filesystem::rename(temporary, output, error);
        if (error) {
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            return std::unexpected(std::format(
                "installer: cannot replace '{}': {}", output.string(),
                error.message()));
        }
    }
    return {};
}

} // namespace

std::expected<InstallerInfo, std::string> read_installer_info(
    std::span<const std::byte> executable_bytes) {
    if (executable_bytes.size() < kFooterOverhead) {
        return std::unexpected(std::format(
            "installer: file is too small ({} bytes) to contain the setup "
            "footer",
            executable_bytes.size()));
    }

    const std::size_t magic_offset = executable_bytes.size() - kMagicSize;
    if (std::memcmp(executable_bytes.data() + magic_offset,
                    kInstallerPayloadMagic.data(), kMagicSize) != 0) {
        return std::unexpected(std::format(
            "installer: setup footer magic '{}' not found at the end of the "
            "file (not a GlyphForge installer, or the payload is corrupt)",
            kInstallerPayloadMagic));
    }

    const std::size_t fixed_offset = magic_offset - kFixedRecordSize;
    InstallerInfo info;
    info.payload_offset = load_u64(executable_bytes, fixed_offset);
    info.payload_size = load_u64(executable_bytes, fixed_offset + 8);
    info.footer_version = load_u32(executable_bytes, fixed_offset + 16);
    const std::uint32_t footer_size =
        load_u32(executable_bytes, fixed_offset + 20);
    const std::size_t product_length = load_u16(executable_bytes, fixed_offset + 24);
    const std::size_t version_length = load_u16(executable_bytes, fixed_offset + 26);
    const std::size_t entry_length = load_u16(executable_bytes, fixed_offset + 28);

    if (info.footer_version != kInstallerPayloadVersion) {
        return std::unexpected(std::format(
            "installer: unsupported setup footer version {} (this build "
            "supports {})",
            info.footer_version, kInstallerPayloadVersion));
    }

    const std::size_t strings_total =
        product_length + version_length + entry_length;
    if (footer_size != strings_total + kFooterOverhead) {
        return std::unexpected(std::format(
            "installer: setup footer size mismatch (recorded {} bytes, "
            "expected {})",
            footer_size, strings_total + kFooterOverhead));
    }
    if (footer_size > executable_bytes.size()) {
        return std::unexpected(std::format(
            "installer: setup footer ({} bytes) is larger than the file",
            footer_size));
    }

    const std::size_t footer_start = executable_bytes.size() - footer_size;
    if (info.payload_offset > footer_start ||
        info.payload_size > footer_start - info.payload_offset ||
        info.payload_offset + info.payload_size != footer_start) {
        return std::unexpected(std::format(
            "installer: setup payload does not line up with the footer "
            "(payload {} + {} bytes, footer starts at {})",
            info.payload_offset, info.payload_size, footer_start));
    }
    if (info.payload_size == 0) {
        return std::unexpected(
            std::string{"installer: setup payload is empty"});
    }
    if (info.payload_offset == 0) {
        return std::unexpected(
            std::string{"installer: setup payload offset is zero (stub is "
                        "missing)"});
    }

    info.product_name = read_string(executable_bytes, footer_start, product_length);
    info.version = read_string(executable_bytes, footer_start + product_length,
                               version_length);
    info.entry_executable =
        read_string(executable_bytes,
                    footer_start + product_length + version_length,
                    entry_length);
    if (info.product_name.empty()) {
        return std::unexpected(
            std::string{"installer: setup footer has an empty product name"});
    }
    if (info.entry_executable.empty()) {
        return std::unexpected(std::string{
            "installer: setup footer has an empty entry executable name"});
    }
    return info;
}

std::expected<InstallerInfo, std::string> read_installer_info(
    const std::filesystem::path& exe_path) {
    auto bytes = read_file_bytes(exe_path);
    if (!bytes.has_value()) {
        return std::unexpected(std::move(bytes.error()));
    }
    return read_installer_info(std::span<const std::byte>(*bytes));
}

std::expected<InstallerPayload, std::string> read_installer(
    std::span<const std::byte> executable_bytes) {
    auto info = read_installer_info(executable_bytes);
    if (!info.has_value()) {
        return std::unexpected(std::move(info.error()));
    }
    InstallerPayload payload;
    payload.info = std::move(*info);
    const auto offset = static_cast<std::size_t>(payload.info.payload_offset);
    const auto size = static_cast<std::size_t>(payload.info.payload_size);
    payload.archive.assign(executable_bytes.begin() + static_cast<std::ptrdiff_t>(offset),
                           executable_bytes.begin() +
                               static_cast<std::ptrdiff_t>(offset + size));
    return payload;
}

std::expected<InstallerPayload, std::string> read_installer(
    const std::filesystem::path& exe_path) {
    auto bytes = read_file_bytes(exe_path);
    if (!bytes.has_value()) {
        return std::unexpected(std::move(bytes.error()));
    }
    return read_installer(std::span<const std::byte>(*bytes));
}

std::expected<std::vector<std::byte>, std::string> read_installer_payload(
    const std::filesystem::path& exe_path) {
    auto payload = read_installer(exe_path);
    if (!payload.has_value()) {
        return std::unexpected(std::move(payload.error()));
    }
    return std::move(payload->archive);
}

std::expected<std::vector<std::byte>, std::string> read_installer_payload(
    std::span<const std::byte> executable_bytes) {
    auto payload = read_installer(executable_bytes);
    if (!payload.has_value()) {
        return std::unexpected(std::move(payload.error()));
    }
    return std::move(payload->archive);
}

std::expected<void, std::string> build_installer(
    const InstallerOptions& options) {
    if (options.output_path.empty()) {
        return std::unexpected(
            std::string{"installer: output path is empty"});
    }
    if (options.product_name.size() > 0xFFFF) {
        return std::unexpected(
            std::string{"installer: product name is too long"});
    }
    if (options.version.size() > 0xFFFF) {
        return std::unexpected(
            std::string{"installer: version is too long"});
    }
    if (options.entry_executable.size() > 0xFFFF) {
        return std::unexpected(
            std::string{"installer: entry executable name is too long"});
    }

    auto stub = read_file_bytes(options.stub_path);
    if (!stub.has_value()) {
        return std::unexpected(std::move(stub.error()));
    }
    if (stub->empty()) {
        return std::unexpected(std::format(
            "installer: setup stub '{}' is empty", options.stub_path.string()));
    }

    auto entries = zip::collect_directory(options.dist_directory);
    if (!entries.has_value()) {
        return std::unexpected(std::move(entries.error()));
    }
    auto archive = zip::build_archive(std::move(*entries));
    if (!archive.has_value()) {
        return std::unexpected(std::move(archive.error()));
    }

    InstallerInfo info;
    info.payload_offset = stub->size();
    info.payload_size = archive->size();
    info.footer_version = kInstallerPayloadVersion;
    info.product_name = options.product_name;
    info.version = options.version;
    info.entry_executable = options.entry_executable;

    const std::size_t strings_total = info.product_name.size() +
                                      info.version.size() +
                                      info.entry_executable.size();
    const std::size_t footer_size = strings_total + kFooterOverhead;
    const std::uint64_t total_size =
        static_cast<std::uint64_t>(info.payload_offset) + info.payload_size +
        footer_size;
    if (total_size > kMaxInstallerSize) {
        return std::unexpected(std::format(
            "installer: setup executable would be {} bytes (maximum {})",
            total_size, kMaxInstallerSize));
    }

    std::vector<std::byte> output;
    output.reserve(static_cast<std::size_t>(total_size));
    output.insert(output.end(), stub->begin(), stub->end());
    output.insert(output.end(), archive->begin(), archive->end());

    put_string(output, info.product_name);
    put_string(output, info.version);
    put_string(output, info.entry_executable);
    put_u64(output, info.payload_offset);
    put_u64(output, info.payload_size);
    put_u32(output, info.footer_version);
    put_u32(output, static_cast<std::uint32_t>(footer_size));
    put_u16(output, static_cast<std::uint16_t>(info.product_name.size()));
    put_u16(output, static_cast<std::uint16_t>(info.version.size()));
    put_u16(output, static_cast<std::uint16_t>(info.entry_executable.size()));
    put_string(output, kInstallerPayloadMagic);

    return write_file_atomic(options.output_path,
                             std::span<const std::byte>(output));
}

} // namespace gf::game
