// GlyphForge - deterministic ZIP writer (STORE method, no external deps).
#pragma once

#include <cstddef>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace gf::zip {

struct WriteEntry {
    std::string name; // forward-slash package path
    std::vector<std::byte> data;
};

// Builds a single-volume ZIP archive. All entries use method 0 (STORE), which
// every ZIP reader supports; this avoids shipping a DEFLATE compressor.
// Entry names are validated like the reader (relative, no "..", no absolute,
// no duplicates) and sorted for deterministic output.
std::expected<std::vector<std::byte>, std::string> build_archive(
    std::vector<WriteEntry> entries);

// Convenience: build and write to disk (atomic temp-file replace).
std::expected<void, std::string> write_archive(
    const std::filesystem::path& output, std::vector<WriteEntry> entries);

// Recursively collects regular files under `root` into entries with paths
// relative to `root` (forward slashes). Skips hidden files/directories whose
// name starts with '.' and common OS junk. Fails on unreadable files.
std::expected<std::vector<WriteEntry>, std::string> collect_directory(
    const std::filesystem::path& root);

} // namespace gf::zip
