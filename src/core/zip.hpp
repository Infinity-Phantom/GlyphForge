// GlyphForge - ZIP archive reader (stored + deflate, single volume).
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace gf::zip {

struct Entry {
    std::string name; // normalized to forward slashes
    std::uint16_t method = 0;
    std::uint32_t crc32 = 0;
    std::uint64_t compressed_size = 0;
    std::uint64_t uncompressed_size = 0;
    std::uint64_t local_header_offset = 0;
    bool directory = false;
};

// Reads a ZIP archive that is fully resident in memory. Supported: STORE (0)
// and DEFLATE (8) entries, single-disk archives without encryption or ZIP64.
// Entry CRC-32 is verified on read.
class Archive {
public:
    static std::expected<Archive, std::string> open(std::vector<std::byte> bytes);
    static std::expected<Archive, std::string> open_file(
        const std::filesystem::path& path);

    const std::vector<Entry>& entries() const;
    std::size_t size() const;
    bool contains(std::string_view name) const;

    // Returns the uncompressed bytes of a file entry. Error when the entry is
    // missing, a directory, truncated, corrupt, or exceeds internal limits.
    std::expected<std::vector<std::byte>, std::string> read(
        std::string_view name) const;

    // Same as read(), decoded as UTF-8 text (BOM stripped by callers if needed).
    std::expected<std::string, std::string> read_text(
        std::string_view name) const;

    // Sorted file names below `prefix` (e.g. "maps/"). Directories excluded.
    std::vector<std::string> list(std::string_view prefix) const;

private:
    Archive() = default;

    std::vector<std::byte> data_;
    std::vector<Entry> entries_;
};

} // namespace gf::zip
