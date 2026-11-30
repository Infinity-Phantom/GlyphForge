// GlyphForge - in-engine scenario validation/packing (no Python, no external ZIP).
#pragma once

#include "core/zip_writer.hpp"

#include <cstddef>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace gf::game {

struct PackResult {
    std::vector<std::byte> archive;
    std::size_t file_count = 0;
    std::string game_id;
    std::string title;
};

// Reads a scenario source directory (game.json at its root), builds a ZIP in
// memory, validates it with the normal package loader and script compiler, and
// returns the archive bytes. `write_output` additionally writes the archive.
std::expected<PackResult, std::string> pack_scenario(
    const std::filesystem::path& source_directory, bool write_output = false,
    const std::filesystem::path& output_path = {});

// Same, writing to `output_path` (created/replaced atomically).
std::expected<PackResult, std::string> pack_scenario_to(
    const std::filesystem::path& source_directory,
    const std::filesystem::path& output_path);

} // namespace gf::game
