// GlyphForge - self-extracting installer builder and payload access.
//
// Layout of a produced setup executable (all integers little-endian):
//
//   [ GUI stub executable bytes          ]  <- stub_path
//   [ ZIP archive (STORE) of dist files  ]  <- payload, payload_offset/size
//   [ footer: variable-length strings    ]
//   [ footer: fixed 30-byte record       ]
//   [ magic "GLYPHFORGE1SETUP" (16 bytes) ]  <- last 16 bytes of the file
//
// The fixed record immediately before the magic (30 bytes) is:
//
//   u64 payload_offset
//   u64 payload_size
//   u32 footer_version              (kInstallerPayloadVersion)
//   u32 footer_size                 (strings + 30 + 16)
//   u16 product_name_length         (strings are stored in this order:
//   u16 version_length               product, version, entry executable)
//   u16 entry_executable_length
//
// All lengths are validated against the actual file size, so a truncated or
// corrupt footer is reported as an error instead of being trusted.
#pragma once

#include "core/zip_writer.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace gf::game {

inline constexpr std::string_view kInstallerPayloadMagic = "GLYPHFORGE1SETUP";
inline constexpr std::uint32_t kInstallerPayloadVersion = 1;

struct InstallerOptions {
    std::filesystem::path dist_directory; // files to install (relative paths)
    std::filesystem::path stub_path;      // GUI setup stub executable
    std::filesystem::path output_path;    // produced setup executable
    std::string product_name = "GlyphForge";
    std::string version = "1.1.0";
    std::string entry_executable = "glyphforge.exe";
};

// Metadata stored in the installer footer.
struct InstallerInfo {
    std::uint64_t payload_offset = 0;
    std::uint64_t payload_size = 0;
    std::uint32_t footer_version = 0;
    std::string product_name;
    std::string version;
    std::string entry_executable;
};

// Builds a single self-extracting setup executable: the stub bytes followed by
// a ZIP payload (all files from dist_directory) and a footer that records the
// payload offset/size and product metadata.
std::expected<void, std::string> build_installer(const InstallerOptions& options);

// Reads the footer metadata from an executable image or a file on disk.
std::expected<InstallerInfo, std::string> read_installer_info(
    std::span<const std::byte> executable_bytes);
std::expected<InstallerInfo, std::string> read_installer_info(
    const std::filesystem::path& exe_path);

// A decoded self-extracting installer: footer metadata plus the ZIP payload.
struct InstallerPayload {
    InstallerInfo info;
    std::vector<std::byte> archive;
};

// Reads footer metadata and extracts the embedded ZIP payload in one pass.
std::expected<InstallerPayload, std::string> read_installer(
    std::span<const std::byte> executable_bytes);
std::expected<InstallerPayload, std::string> read_installer(
    const std::filesystem::path& exe_path);

// Reads the embedded payload footer from `exe_path` (used by the setup stub and
// by tests). Returns the ZIP archive bytes.
std::expected<std::vector<std::byte>, std::string> read_installer_payload(
    const std::filesystem::path& exe_path);

// The stub can also call this with its own in-memory image (Windows setup uses
// the file path above, tests use this).
std::expected<std::vector<std::byte>, std::string> read_installer_payload(
    std::span<const std::byte> executable_bytes);

} // namespace gf::game
