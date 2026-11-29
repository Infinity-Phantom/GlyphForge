#include "game/content.hpp"
#include "game/script.hpp"

#include <filesystem>
#include <string>

#include "framework.hpp"

namespace {

gf::game::Package load_or_fail(const char* path) {
    auto package = gf::game::Package::load(path);
    if (!package) {
        gftest::fail(__FILE__, __LINE__,
                     std::string("failed to load ") + path + ":\n" +
                         package.error());
    }
    return std::move(*package);
}

} // namespace

GF_TEST(content_loads_tutorial_package) {
    auto package = load_or_fail("games/tutorial.zip");
    GF_CHECK_EQ(package.game_id(), std::string("tutorial"));
    GF_CHECK_EQ(package.manifest().title, std::string("First Steps"));
    GF_CHECK_EQ(package.manifest().theme, std::string("light"));
    GF_CHECK_EQ(package.maps().size(), static_cast<std::size_t>(1));
    GF_CHECK(package.script_paths().size() >= 3);
    GF_CHECK(package.manifest().items.size() == 1);
    GF_CHECK(package.manifest().enemies.size() == 1);
    GF_CHECK(package.manifest().music.size() == 1);
    GF_CHECK(!package.manifest().permissions.dangerous());
    GF_CHECK(package.find_map("garden") != nullptr);
    GF_CHECK(package.find_map("missing") == nullptr);
    GF_CHECK(package.start_map().id == "garden");
    GF_CHECK(package.find_item("potion") != nullptr);
    GF_CHECK(package.find_enemy("slime") != nullptr);
    GF_CHECK(package.find_music("garden") != nullptr);
    const auto* data = package.music_data("garden");
    GF_CHECK(data != nullptr);
    if (data) {
        std::string wav_error;
        GF_CHECK(gf::game::validate_wav(*data, &wav_error));
    }

    const auto programs = gf::game::script::compile_all(package);
    GF_CHECK(programs.has_value());
    if (!programs) {
        gftest::fail(__FILE__, __LINE__, programs.error());
    }
    GF_CHECK_EQ(programs->size(), package.script_paths().size());
    GF_CHECK(programs->contains("scripts/guide.gfs"));
}

GF_TEST(content_loads_emberfall_package) {
    auto package = load_or_fail("games/emberfall.zip");
    GF_CHECK_EQ(package.game_id(), std::string("emberfall"));
    GF_CHECK_EQ(package.manifest().theme, std::string("dark"));
    GF_CHECK_EQ(package.maps().size(), static_cast<std::size_t>(3));
    GF_CHECK(package.script_paths().size() >= 8);
    GF_CHECK(package.manifest().permissions.dangerous());
    GF_CHECK(package.manifest().permissions.exec);
    GF_CHECK_EQ(package.manifest().music.size(), static_cast<std::size_t>(5));
    GF_CHECK(package.find_music("battle") != nullptr);
    GF_CHECK(package.find_enemy("warden") != nullptr);
    GF_CHECK(package.find_item("ember_shard") != nullptr);
    GF_CHECK(package.find_map("ruins") != nullptr);
    const auto* map = package.find_map("village");
    GF_CHECK(map != nullptr);
    if (map) {
        GF_CHECK_EQ(map->width, 25);
        GF_CHECK_EQ(map->height, 13);
        GF_CHECK(map->npc_at(10, 5) != nullptr);
        GF_CHECK(map->exit_at(12, 0) == nullptr);
        GF_CHECK(map->trigger_at(12, 0) != nullptr);
    }
    const auto programs = gf::game::script::compile_all(package);
    GF_CHECK(programs.has_value());
    if (!programs) {
        gftest::fail(__FILE__, __LINE__, programs.error());
    }
    GF_CHECK(programs->contains("scripts/elder.gfs"));
    GF_CHECK(programs->contains("scripts/oracle.gfs"));
}

GF_TEST(content_file_permission_fixture_compiles) {
    auto package = load_or_fail("tests/data/files_permission.zip");
    GF_CHECK_EQ(package.manifest().id, std::string("filepermissions"));
    GF_CHECK(package.manifest().permissions.files ==
             gf::game::Permissions::Files::Write);
    const auto programs = gf::game::script::compile_all(package);
    GF_CHECK(programs.has_value());
    if (!programs) {
        gftest::fail(__FILE__, __LINE__, programs.error());
    }
    GF_CHECK(programs->contains("scripts/files.gfs"));
}

GF_TEST(content_missing_package_reports_error) {
    const auto package =
        gf::game::Package::load("games/definitely-not-a-package.zip");
    GF_CHECK(!package.has_value());
    GF_CHECK(package.error().find("package not found") != std::string::npos);
}

GF_TEST(content_rejects_non_zip_bytes) {
    std::vector<std::byte> bytes(64, std::byte{0x41});
    const auto package =
        gf::game::Package::load_bytes(std::move(bytes), "garbage.zip");
    GF_CHECK(!package.has_value());
    GF_CHECK(package.error().find("ZIP") != std::string::npos);
}
