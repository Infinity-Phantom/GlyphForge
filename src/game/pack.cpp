#include "pack.hpp"

#include "content.hpp"
#include "script.hpp"

#include <format>
#include <fstream>
#include <system_error>
#include <utility>

namespace gf::game {

namespace {

std::expected<std::vector<zip::WriteEntry>, std::string> collect_sources(
    const std::filesystem::path& directory) {
    std::error_code error;
    if (!std::filesystem::is_directory(directory, error)) {
        return std::unexpected(
            std::format("not a directory: {}", directory.string()));
    }
    if (!std::filesystem::is_regular_file(directory / "game.json", error)) {
        return std::unexpected(std::format(
            "{} does not contain game.json at its root", directory.string()));
    }
    return zip::collect_directory(directory);
}

} // namespace

std::expected<PackResult, std::string> pack_scenario(
    const std::filesystem::path& source_directory, bool write_output,
    const std::filesystem::path& output_path) {
    auto entries = collect_sources(source_directory);
    if (!entries) {
        return std::unexpected(entries.error());
    }
    const std::size_t file_count = entries->size();
    auto archive = zip::build_archive(std::move(*entries));
    if (!archive) {
        return std::unexpected(archive.error());
    }
    auto package = Package::load_bytes(*archive, "packed-scenario.zip");
    if (!package) {
        return std::unexpected(package.error());
    }
    auto programs = script::compile_all(*package);
    if (!programs) {
        return std::unexpected(programs.error());
    }
    if (write_output) {
        if (output_path.empty()) {
            return std::unexpected("no output path given");
        }
        std::error_code error;
        std::filesystem::create_directories(output_path.parent_path(), error);
        const std::filesystem::path temporary =
            output_path.string() + ".tmp";
        {
            std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
            if (!output) {
                return std::unexpected(
                    std::format("cannot write {}", temporary.string()));
            }
            output.write(reinterpret_cast<const char*>(archive->data()),
                         static_cast<std::streamsize>(archive->size()));
            output.flush();
            if (!output) {
                std::filesystem::remove(temporary, error);
                return std::unexpected(
                    std::format("failed writing {}", temporary.string()));
            }
        }
        std::filesystem::remove(output_path, error);
        error.clear();
        std::filesystem::rename(temporary, output_path, error);
        if (error) {
            std::filesystem::remove(temporary, error);
            return std::unexpected(std::format("cannot replace {}: {}",
                                               output_path.string(),
                                               error.message()));
        }
    }
    PackResult result;
    result.archive = std::move(*archive);
    result.file_count = file_count;
    result.game_id = package->game_id();
    result.title = package->manifest().title;
    return result;
}

std::expected<PackResult, std::string> pack_scenario_to(
    const std::filesystem::path& source_directory,
    const std::filesystem::path& output_path) {
    return pack_scenario(source_directory, true, output_path);
}

} // namespace gf::game
