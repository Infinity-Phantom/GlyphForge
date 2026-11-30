// Tests for the deterministic STORE-method ZIP writer.

#include "core/zip.hpp"
#include "core/zip_writer.hpp"
#include "framework.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {

using Bytes = std::vector<std::byte>;

Bytes bytes_of(std::string_view text) {
    Bytes out(text.size());
    for (std::size_t index = 0; index < text.size(); ++index) {
        out[index] = static_cast<std::byte>(
            static_cast<unsigned char>(text[index]));
    }
    return out;
}

std::string text_of(const Bytes& bytes) {
    return std::string(reinterpret_cast<const char*>(bytes.data()),
                       bytes.size());
}

std::string u8str(std::u8string_view text) {
    return std::string(reinterpret_cast<const char*>(text.data()), text.size());
}

std::filesystem::path make_temp_dir(std::string_view label) {
    static int counter = 0;
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() /
        ("gf_zip_writer_" + std::string(label) + "_" +
         std::to_string(++counter));
    std::error_code error;
    std::filesystem::remove_all(dir, error);
    std::filesystem::create_directories(dir, error);
    GF_CHECK(!error);
    return dir;
}

void remove_dir(const std::filesystem::path& dir) {
    std::error_code error;
    std::filesystem::remove_all(dir, error);
}

void write_file(const std::filesystem::path& path, std::string_view text) {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    GF_CHECK(!error);
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    GF_CHECK(static_cast<bool>(stream));
    stream.write(text.data(), static_cast<std::streamsize>(text.size()));
    stream.flush();
    GF_CHECK(static_cast<bool>(stream));
}

std::uint32_t read_le32(const Bytes& bytes, std::size_t offset) {
    GF_CHECK(offset + 4 <= bytes.size());
    return static_cast<std::uint32_t>(
        std::to_integer<std::uint8_t>(bytes[offset]) |
        (std::to_integer<std::uint8_t>(bytes[offset + 1]) << 8) |
        (std::to_integer<std::uint8_t>(bytes[offset + 2]) << 16) |
        (std::to_integer<std::uint8_t>(bytes[offset + 3]) << 24));
}

gf::zip::WriteEntry entry(std::string name, std::string_view text) {
    return gf::zip::WriteEntry{std::move(name), bytes_of(text)};
}

} // namespace

GF_TEST(zip_writer_roundtrip) {
    std::vector<gf::zip::WriteEntry> entries;
    entries.push_back(entry("hello.txt", "hello world"));
    entries.push_back(entry("data/nested.json", "{\"name\":\"GlyphForge\"}"));
    entries.push_back(gf::zip::WriteEntry{"empty.bin", Bytes{}});
    entries.push_back(entry("z-last.txt", "last"));

    auto archive_bytes = gf::zip::build_archive(std::move(entries));
    GF_CHECK(archive_bytes.has_value());
    GF_CHECK(!archive_bytes->empty());

    auto archive = gf::zip::Archive::open(*archive_bytes);
    GF_CHECK(archive.has_value());
    GF_CHECK_EQ(archive->size(), std::size_t{4});
    GF_CHECK_EQ(archive->entries()[0].name, std::string("data/nested.json"));
    GF_CHECK_EQ(archive->entries()[1].name, std::string("empty.bin"));
    GF_CHECK_EQ(archive->entries()[2].name, std::string("hello.txt"));
    GF_CHECK_EQ(archive->entries()[3].name, std::string("z-last.txt"));
    GF_CHECK(archive->entries()[0].method == 0);
    GF_CHECK(archive->contains("hello.txt"));
    GF_CHECK(!archive->contains("missing.txt"));

    auto hello = archive->read("hello.txt");
    GF_CHECK(hello.has_value());
    GF_CHECK_EQ(text_of(*hello), std::string("hello world"));
    auto nested = archive->read("data/nested.json");
    GF_CHECK(nested.has_value());
    GF_CHECK_EQ(text_of(*nested), std::string("{\"name\":\"GlyphForge\"}"));
    auto empty = archive->read("empty.bin");
    GF_CHECK(empty.has_value());
    GF_CHECK(empty->empty());

    const auto listed = archive->list("");
    GF_CHECK_EQ(listed.size(), std::size_t{4});
    GF_CHECK_EQ(listed[0], std::string("data/nested.json"));
    GF_CHECK_EQ(listed[3], std::string("z-last.txt"));
}

GF_TEST(zip_writer_empty_archive) {
    auto archive_bytes =
        gf::zip::build_archive(std::vector<gf::zip::WriteEntry>{});
    GF_CHECK(archive_bytes.has_value());
    auto archive = gf::zip::Archive::open(*archive_bytes);
    GF_CHECK(archive.has_value());
    GF_CHECK_EQ(archive->size(), std::size_t{0});
    GF_CHECK(archive->list("").empty());
}

GF_TEST(zip_writer_unicode_names) {
    const std::string name = u8str(u8"漫画/说明.txt");
    auto archive_bytes =
        gf::zip::build_archive({entry(name, u8str(u8"中文内容"))});
    GF_CHECK(archive_bytes.has_value());
    auto archive = gf::zip::Archive::open(*archive_bytes);
    GF_CHECK(archive.has_value());
    GF_CHECK_EQ(archive->entries()[0].name, name);
    GF_CHECK(archive->contains(name));
    auto content = archive->read(name);
    GF_CHECK(content.has_value());
    GF_CHECK_EQ(text_of(*content), u8str(u8"中文内容"));
}

GF_TEST(zip_writer_rejects_duplicates) {
    auto duplicate = gf::zip::build_archive(
        {entry("a.txt", "one"), entry("a.txt", "two")});
    GF_CHECK(!duplicate.has_value());

    // Backslash and slash spellings normalize to the same package path.
    auto normalized_duplicate = gf::zip::build_archive(
        {entry("a/b.txt", "one"), entry("a\\b.txt", "two")});
    GF_CHECK(!normalized_duplicate.has_value());

    // "./a.txt" normalizes to "a.txt" as well.
    auto dotted_duplicate = gf::zip::build_archive(
        {entry("a.txt", "one"), entry("./a.txt", "two")});
    GF_CHECK(!dotted_duplicate.has_value());
}

GF_TEST(zip_writer_rejects_bad_paths) {
    const std::vector<std::string> bad_names = {
        "",            // empty
        "../evil.txt", // traversal
        "..\\evil.txt",
        "a/../../evil.txt",
        "/absolute.txt",
        "C:/windows/system32/evil.txt",
        "C:\\windows\\evil.txt",
        "a/./b.txt",
        "a//b.txt",
        "a/", // trailing slash: file entries may not be directories
    };
    for (const std::string& name : bad_names) {
        auto result = gf::zip::build_archive({entry(name, "x")});
        GF_CHECK(!result.has_value());
    }

    std::string with_nul("a\0b.txt", 7);
    auto nul_result = gf::zip::build_archive(
        {gf::zip::WriteEntry{with_nul, bytes_of("x")}});
    GF_CHECK(!nul_result.has_value());
}

GF_TEST(zip_writer_crc32_matches_standard) {
    // The canonical CRC-32 check value for "123456789" is 0xCBF43926.
    auto archive_bytes = gf::zip::build_archive({entry("check.txt", "123456789")});
    GF_CHECK(archive_bytes.has_value());
    // local header (30) + name (9) + data (9) = 48, then the central header.
    const std::size_t central_offset = 30 + 9 + 9;
    GF_CHECK_EQ(read_le32(*archive_bytes, central_offset), 0x02014B50u);
    GF_CHECK_EQ(read_le32(*archive_bytes, central_offset + 16), 0xCBF43926u);
}

GF_TEST(zip_writer_deterministic) {
    auto first = gf::zip::build_archive(
        {entry("b.txt", "bbb"), entry("a.txt", "aaa"), entry("c/d.txt", "ddd")});
    auto second = gf::zip::build_archive(
        {entry("c/d.txt", "ddd"), entry("a.txt", "aaa"), entry("b.txt", "bbb")});
    GF_CHECK(first.has_value());
    GF_CHECK(second.has_value());
    GF_CHECK(*first == *second);
}

GF_TEST(zip_writer_write_archive_to_disk) {
    const std::filesystem::path dir = make_temp_dir("disk");
    const std::filesystem::path output = dir / "nested" / "deep" / "output.zip";
    auto written = gf::zip::write_archive(
        output, {entry("game.json", "{\"format\":1}"), entry("maps/a.json", "[]")});
    GF_CHECK(written.has_value());
    GF_CHECK(std::filesystem::exists(output));
    GF_CHECK(std::filesystem::exists(output.string() + ".tmp") == false);

    auto from_disk = gf::zip::Archive::open_file(output);
    GF_CHECK(from_disk.has_value());
    GF_CHECK_EQ(from_disk->size(), std::size_t{2});
    auto text = from_disk->read_text("game.json");
    GF_CHECK(text.has_value());
    GF_CHECK_EQ(*text, std::string("{\"format\":1}"));

    // Overwriting an existing archive is allowed and replaces its contents.
    auto replaced = gf::zip::write_archive(output, {entry("only.txt", "one")});
    GF_CHECK(replaced.has_value());
    auto reopened = gf::zip::Archive::open_file(output);
    GF_CHECK(reopened.has_value());
    GF_CHECK_EQ(reopened->size(), std::size_t{1});
    GF_CHECK(reopened->contains("only.txt"));
    GF_CHECK(!reopened->contains("game.json"));
    remove_dir(dir);
}

GF_TEST(zip_writer_collect_directory) {
    const std::filesystem::path dir = make_temp_dir("collect");
    write_file(dir / "keep.txt", "keep");
    write_file(dir / "sub" / "child.bin", std::string("\x00\x01\x02", 3));
    write_file(dir / "sub" / "deep" / "nested.txt", "nested");
    write_file(dir / ".hidden", "skip");
    write_file(dir / ".git" / "config", "skip");
    write_file(dir / "desktop.ini", "skip");
    write_file(dir / "Thumbs.db", "skip");

    auto entries = gf::zip::collect_directory(dir);
    GF_CHECK(entries.has_value());
    GF_CHECK_EQ(entries->size(), std::size_t{3});
    GF_CHECK_EQ((*entries)[0].name, std::string("keep.txt"));
    GF_CHECK_EQ((*entries)[1].name, std::string("sub/child.bin"));
    GF_CHECK_EQ((*entries)[2].name, std::string("sub/deep/nested.txt"));
    GF_CHECK_EQ(text_of((*entries)[0].data), std::string("keep"));
    GF_CHECK_EQ(text_of((*entries)[2].data), std::string("nested"));

    auto archive_bytes = gf::zip::build_archive(std::move(*entries));
    GF_CHECK(archive_bytes.has_value());
    auto archive = gf::zip::Archive::open(*archive_bytes);
    GF_CHECK(archive.has_value());
    GF_CHECK(archive->contains("sub/child.bin"));
    GF_CHECK(!archive->contains(".hidden"));
    remove_dir(dir);
}

GF_TEST(zip_writer_collect_directory_errors) {
    const std::filesystem::path missing =
        std::filesystem::temp_directory_path() / "gf_zip_writer_missing_dir";
    std::error_code error;
    std::filesystem::remove_all(missing, error);
    GF_CHECK(!gf::zip::collect_directory(missing).has_value());

    const std::filesystem::path dir = make_temp_dir("empty");
    auto empty = gf::zip::collect_directory(dir);
    GF_CHECK(empty.has_value());
    GF_CHECK(empty->empty());
    remove_dir(dir);
}

GF_TEST(zip_writer_opens_as_package) {
    // A writer-produced archive can be opened directly as a scenario package:
    // the reader sees the expected entries, directory prefixes and text.
    const std::string manifest = R"({"format":1,"id":"demo","name":"Demo"})";
    auto archive_bytes = gf::zip::build_archive(
        {entry("game.json", manifest), entry("maps/start.json", "{}"),
         entry("README.txt", "hello")});
    GF_CHECK(archive_bytes.has_value());

    auto archive = gf::zip::Archive::open(*archive_bytes);
    GF_CHECK(archive.has_value());
    GF_CHECK_EQ(archive->list("").size(), std::size_t{3});
    GF_CHECK_EQ(archive->list("maps/").size(), std::size_t{1});
    GF_CHECK_EQ(archive->list("maps/")[0], std::string("maps/start.json"));
    auto game = archive->read_text("game.json");
    GF_CHECK(game.has_value());
    GF_CHECK_EQ(*game, manifest);
    GF_CHECK_EQ(archive->entries()[0].name, std::string("README.txt"));
}
