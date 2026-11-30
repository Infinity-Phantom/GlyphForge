// Tests for the self-extracting installer builder / payload reader.

#include "core/zip.hpp"
#include "game/installer.hpp"
#include "framework.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {

using Bytes = std::vector<std::byte>;

std::string u8str(std::u8string_view text) {
    return std::string(reinterpret_cast<const char*>(text.data()), text.size());
}

std::filesystem::path make_temp_dir(std::string_view label) {
    static int counter = 0;
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() /
        ("gf_installer_" + std::string(label) + "_" + std::to_string(++counter));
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

Bytes read_file(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    GF_CHECK(static_cast<bool>(stream));
    const std::streamoff size = stream.tellg();
    GF_CHECK(size >= 0);
    stream.seekg(0, std::ios::beg);
    Bytes bytes(static_cast<std::size_t>(size));
    if (!bytes.empty()) {
        stream.read(reinterpret_cast<char*>(bytes.data()),
                    static_cast<std::streamsize>(bytes.size()));
        GF_CHECK(static_cast<bool>(stream));
    }
    return bytes;
}

std::uint32_t read_le32(const Bytes& bytes, std::size_t offset) {
    GF_CHECK(offset + 4 <= bytes.size());
    return static_cast<std::uint32_t>(
        std::to_integer<std::uint8_t>(bytes[offset]) |
        (std::to_integer<std::uint8_t>(bytes[offset + 1]) << 8) |
        (std::to_integer<std::uint8_t>(bytes[offset + 2]) << 16) |
        (std::to_integer<std::uint8_t>(bytes[offset + 3]) << 24));
}

std::uint64_t read_le64(const Bytes& bytes, std::size_t offset) {
    GF_CHECK(offset + 8 <= bytes.size());
    std::uint64_t value = 0;
    for (int index = 7; index >= 0; --index) {
        value = (value << 8) |
                std::to_integer<std::uint8_t>(bytes[offset + index]);
    }
    return value;
}

void write_le32(Bytes& bytes, std::size_t offset, std::uint32_t value) {
    GF_CHECK(offset + 4 <= bytes.size());
    for (int index = 0; index < 4; ++index) {
        bytes[offset + index] =
            static_cast<std::byte>((value >> (index * 8)) & 0xFFu);
    }
}

void write_le64(Bytes& bytes, std::size_t offset, std::uint64_t value) {
    GF_CHECK(offset + 8 <= bytes.size());
    for (int index = 0; index < 8; ++index) {
        bytes[offset + index] =
            static_cast<std::byte>((value >> (index * 8)) & 0xFFu);
    }
}

constexpr std::string_view kStubText =
    "MZ fake GUI setup stub bytes, not a real executable";
constexpr std::size_t kFooterFixedSize = 30;
constexpr std::size_t kMagicSize = 16;

struct Fixture {
    std::filesystem::path root;
    std::filesystem::path stub;
    std::filesystem::path dist;
    std::filesystem::path output;
};

Fixture make_fixture(std::string_view label) {
    Fixture fixture;
    fixture.root = make_temp_dir(label);
    fixture.stub = fixture.root / "setup-stub.exe";
    fixture.dist = fixture.root / "dist";
    fixture.output = fixture.root / "installer" / "GlyphForge-1.1.0-Setup.exe";
    write_file(fixture.stub, kStubText);
    write_file(fixture.dist / "glyphforge.exe", "fake engine executable");
    write_file(fixture.dist / "GlyphForgeUninstall.exe", "fake uninstaller");
    write_file(fixture.dist / "lang" / "en.json", "{\"app.title\":\"GlyphForge\"}");
    write_file(fixture.dist / "docs" / "README.md", "# GlyphForge");
    write_file(fixture.dist / ".hidden", "skip me");
    return fixture;
}

gf::game::InstallerOptions options_for(const Fixture& fixture) {
    gf::game::InstallerOptions options;
    options.dist_directory = fixture.dist;
    options.stub_path = fixture.stub;
    options.output_path = fixture.output;
    options.product_name = "GlyphForge";
    options.version = "1.1.0";
    options.entry_executable = "glyphforge.exe";
    return options;
}

} // namespace

GF_TEST(installer_build_and_roundtrip) {
    const Fixture fixture = make_fixture("roundtrip");
    auto built = gf::game::build_installer(options_for(fixture));
    GF_CHECK(built.has_value());
    GF_CHECK(std::filesystem::exists(fixture.output));

    const std::uint64_t stub_size =
        static_cast<std::uint64_t>(std::filesystem::file_size(fixture.stub));
    const Bytes installer_bytes = read_file(fixture.output);
    GF_CHECK(std::filesystem::file_size(fixture.output) ==
             installer_bytes.size());

    // Payload can be read back from the file on disk.
    auto payload = gf::game::read_installer_payload(fixture.output);
    GF_CHECK(payload.has_value());
    GF_CHECK(!payload->empty());
    auto archive = gf::zip::Archive::open(*payload);
    GF_CHECK(archive.has_value());
    GF_CHECK_EQ(archive->size(), std::size_t{4});
    GF_CHECK(archive->contains("glyphforge.exe"));
    GF_CHECK(archive->contains("GlyphForgeUninstall.exe"));
    GF_CHECK(archive->contains("lang/en.json"));
    GF_CHECK(archive->contains("docs/README.md"));
    GF_CHECK(!archive->contains(".hidden"));
    auto engine = archive->read_text("glyphforge.exe");
    GF_CHECK(engine.has_value());
    GF_CHECK_EQ(*engine, std::string("fake engine executable"));

    // Footer metadata.
    auto info = gf::game::read_installer_info(fixture.output);
    GF_CHECK(info.has_value());
    GF_CHECK_EQ(info->payload_offset, stub_size);
    GF_CHECK_EQ(info->payload_size,
                static_cast<std::uint64_t>(payload->size()));
    GF_CHECK_EQ(info->footer_version, gf::game::kInstallerPayloadVersion);
    GF_CHECK_EQ(info->product_name, std::string("GlyphForge"));
    GF_CHECK_EQ(info->version, std::string("1.1.0"));
    GF_CHECK_EQ(info->entry_executable, std::string("glyphforge.exe"));
    GF_CHECK_EQ(stub_size + info->payload_size + kFooterFixedSize +
                    kMagicSize + info->product_name.size() +
                    info->version.size() + info->entry_executable.size(),
                static_cast<std::uint64_t>(installer_bytes.size()));

    // The in-memory API agrees with the file API.
    auto memory_payload =
        gf::game::read_installer_payload(std::span<const std::byte>(
            installer_bytes.data(), installer_bytes.size()));
    GF_CHECK(memory_payload.has_value());
    GF_CHECK(*memory_payload == *payload);
    auto memory = gf::game::read_installer(std::span<const std::byte>(
        installer_bytes.data(), installer_bytes.size()));
    GF_CHECK(memory.has_value());
    GF_CHECK_EQ(memory->info.payload_offset, stub_size);
    GF_CHECK(memory->archive == *payload);
    remove_dir(fixture.root);
}

GF_TEST(installer_output_directory_is_created) {
    const Fixture fixture = make_fixture("nested_output");
    GF_CHECK(!std::filesystem::exists(fixture.output.parent_path()));
    auto built = gf::game::build_installer(options_for(fixture));
    GF_CHECK(built.has_value());
    GF_CHECK(std::filesystem::is_directory(fixture.output.parent_path()));

    // Rebuilding over an existing installer replaces it cleanly.
    auto rebuilt = gf::game::build_installer(options_for(fixture));
    GF_CHECK(rebuilt.has_value());
    auto payload = gf::game::read_installer_payload(fixture.output);
    GF_CHECK(payload.has_value());
    remove_dir(fixture.root);
}

GF_TEST(installer_unicode_metadata_roundtrip) {
    const Fixture fixture = make_fixture("unicode_meta");
    gf::game::InstallerOptions options = options_for(fixture);
    options.product_name = u8str(u8"GlyphForge 字形工坊");
    options.version = "1.1.0-beta";
    auto built = gf::game::build_installer(options);
    GF_CHECK(built.has_value());
    auto info = gf::game::read_installer_info(fixture.output);
    GF_CHECK(info.has_value());
    GF_CHECK_EQ(info->product_name, u8str(u8"GlyphForge 字形工坊"));
    GF_CHECK_EQ(info->version, std::string("1.1.0-beta"));
    remove_dir(fixture.root);
}

GF_TEST(installer_rejects_missing_footer) {
    const Fixture fixture = make_fixture("missing_footer");

    // A plain stub with no appended payload has no footer at all.
    auto plain = gf::game::read_installer_payload(fixture.stub);
    GF_CHECK(!plain.has_value());

    // Empty and tiny files are rejected. Write an empty file separately since
    // read failures and empty stubs are also build errors.
    const std::filesystem::path empty = fixture.root / "empty.bin";
    write_file(empty, "");
    GF_CHECK(!gf::game::read_installer_payload(empty).has_value());

    const Bytes garbage(200, std::byte{0x41});
    GF_CHECK(!gf::game::read_installer_payload(std::span<const std::byte>(
                  garbage.data(), garbage.size()))
                  .has_value());

    // A nonexistent file reports an error instead of throwing.
    GF_CHECK(!gf::game::read_installer_payload(fixture.root / "nope.exe")
                  .has_value());
    remove_dir(fixture.root);
}

GF_TEST(installer_rejects_corrupt_footer) {
    const Fixture fixture = make_fixture("corrupt_footer");
    GF_CHECK(gf::game::build_installer(options_for(fixture)).has_value());
    const Bytes valid = read_file(fixture.output);
    const std::size_t fixed_offset =
        valid.size() - kMagicSize - kFooterFixedSize;

    // Wrong magic at the absolute end.
    {
        Bytes corrupt = valid;
        corrupt.back() = static_cast<std::byte>(corrupt.back()) ^
                         std::byte{0xFF};
        GF_CHECK(!gf::game::read_installer_payload(std::span<const std::byte>(
                      corrupt.data(), corrupt.size()))
                      .has_value());
    }

    // Truncated file (magic cut off).
    {
        Bytes corrupt(valid.begin(), valid.end() - 3);
        GF_CHECK(!gf::game::read_installer_payload(std::span<const std::byte>(
                      corrupt.data(), corrupt.size()))
                      .has_value());
    }

    // Payload size in the footer does not line up with the file.
    {
        Bytes corrupt = valid;
        write_le64(corrupt, fixed_offset + 8,
                   read_le64(corrupt, fixed_offset + 8) + 7);
        GF_CHECK(!gf::game::read_installer_payload(std::span<const std::byte>(
                      corrupt.data(), corrupt.size()))
                      .has_value());
    }

    // Unsupported footer version.
    {
        Bytes corrupt = valid;
        write_le32(corrupt, fixed_offset + 16, 99);
        auto payload = gf::game::read_installer_payload(
            std::span<const std::byte>(corrupt.data(), corrupt.size()));
        GF_CHECK(!payload.has_value());
        GF_CHECK(payload.error().find("version") != std::string::npos);
    }

    // Footer size field is inconsistent.
    {
        Bytes corrupt = valid;
        write_le32(corrupt, fixed_offset + 20,
                   read_le32(corrupt, fixed_offset + 20) + 1);
        GF_CHECK(!gf::game::read_installer_payload(std::span<const std::byte>(
                      corrupt.data(), corrupt.size()))
                      .has_value());
    }

    // Payload offset of zero (no stub) is rejected.
    {
        Bytes corrupt = valid;
        write_le64(corrupt, fixed_offset, 0);
        GF_CHECK(!gf::game::read_installer_payload(std::span<const std::byte>(
                      corrupt.data(), corrupt.size()))
                      .has_value());
    }
    remove_dir(fixture.root);
}

GF_TEST(installer_build_errors) {
    const Fixture fixture = make_fixture("build_errors");

    gf::game::InstallerOptions missing_stub = options_for(fixture);
    missing_stub.stub_path = fixture.root / "does-not-exist.exe";
    auto stub_error = gf::game::build_installer(missing_stub);
    GF_CHECK(!stub_error.has_value());
    GF_CHECK(stub_error.error().find("does-not-exist.exe") !=
             std::string::npos);

    gf::game::InstallerOptions missing_dist = options_for(fixture);
    missing_dist.dist_directory = fixture.root / "no-dist";
    GF_CHECK(!gf::game::build_installer(missing_dist).has_value());

    const std::filesystem::path empty_stub = fixture.root / "empty-stub.exe";
    write_file(empty_stub, "");
    gf::game::InstallerOptions empty_stub_options = options_for(fixture);
    empty_stub_options.stub_path = empty_stub;
    GF_CHECK(!gf::game::build_installer(empty_stub_options).has_value());

    gf::game::InstallerOptions empty_output = options_for(fixture);
    empty_output.output_path.clear();
    GF_CHECK(!gf::game::build_installer(empty_output).has_value());
    remove_dir(fixture.root);
}

GF_TEST(installer_stub_and_payload_layout) {
    const Fixture fixture = make_fixture("layout");
    GF_CHECK(gf::game::build_installer(options_for(fixture)).has_value());
    const Bytes bytes = read_file(fixture.output);

    // The file starts with the stub bytes...
    const Bytes stub = read_file(fixture.stub);
    GF_CHECK(bytes.size() > stub.size());
    GF_CHECK(std::equal(stub.begin(), stub.end(), bytes.begin()));

    // ...followed immediately by a valid ZIP payload...
    auto info = gf::game::read_installer_info(fixture.output);
    GF_CHECK(info.has_value());
    GF_CHECK_EQ(info->payload_offset, static_cast<std::uint64_t>(stub.size()));
    const Bytes payload(bytes.begin() + static_cast<std::ptrdiff_t>(stub.size()),
                        bytes.begin() + static_cast<std::ptrdiff_t>(
                                            stub.size() + info->payload_size));
    auto archive = gf::zip::Archive::open(payload);
    GF_CHECK(archive.has_value());

    // ...then the footer, with the magic as the final bytes of the file.
    const std::string magic(
        reinterpret_cast<const char*>(bytes.data() + bytes.size() - kMagicSize),
        kMagicSize);
    GF_CHECK_EQ(magic, std::string(gf::game::kInstallerPayloadMagic));
    GF_CHECK_EQ(static_cast<std::size_t>(info->payload_offset +
                                         info->payload_size),
                bytes.size() - kMagicSize - kFooterFixedSize -
                    info->product_name.size() - info->version.size() -
                    info->entry_executable.size());
    remove_dir(fixture.root);
}
