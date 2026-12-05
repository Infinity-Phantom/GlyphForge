// Tests for generated packaging assets: the application icon, the Windows
// resource scripts and their shared version numbers.

#include "framework.hpp"
#include "version.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

using Bytes = std::vector<std::uint8_t>;

Bytes read_bytes(const std::filesystem::path& path) {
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

std::string read_text(const std::filesystem::path& path) {
    const Bytes bytes = read_bytes(path);
    return std::string(reinterpret_cast<const char*>(bytes.data()),
                       bytes.size());
}

std::uint16_t u16(const Bytes& bytes, std::size_t offset) {
    GF_CHECK(offset + 2 <= bytes.size());
    return static_cast<std::uint16_t>(bytes[offset] |
                                      (bytes[offset + 1] << 8));
}

std::uint32_t u32(const Bytes& bytes, std::size_t offset) {
    GF_CHECK(offset + 4 <= bytes.size());
    return static_cast<std::uint32_t>(
        bytes[offset] | (bytes[offset + 1] << 8) | (bytes[offset + 2] << 16) |
        (bytes[offset + 3] << 24));
}

bool contains(const std::string& haystack, std::string_view needle) {
    return haystack.find(needle) != std::string::npos;
}

// The tests may be launched from the repository root or from a build
// directory (CMake ctest), so locate the checkout by walking up to the
// directory that contains the packaging assets.
const std::filesystem::path& repo_root() {
    static const std::filesystem::path root = [] {
        std::filesystem::path candidate = std::filesystem::current_path();
        for (int depth = 0; depth < 8; ++depth) {
            if (std::filesystem::exists(candidate / "assets" /
                                        "glyphforge.ico") &&
                std::filesystem::exists(candidate / "src" / "resources" /
                                        "glyphforge.rc")) {
                return candidate;
            }
            if (!candidate.has_parent_path() ||
                candidate.parent_path() == candidate) {
                break;
            }
            candidate = candidate.parent_path();
        }
        return std::filesystem::path(".");
    }();
    return root;
}

struct IconEntry {
    int width = 0;
    int height = 0;
    std::uint32_t size = 0;
    std::uint32_t offset = 0;
};

bool has_amber(const Bytes& bytes) {
    for (std::size_t index = 0; index + 3 < bytes.size(); index += 4) {
        const int blue = bytes[index];
        const int green = bytes[index + 1];
        const int red = bytes[index + 2];
        if (red > 200 && green > 120 && blue < 120) {
            return true;
        }
    }
    return false;
}

bool has_white(const Bytes& bytes) {
    for (std::size_t index = 0; index + 3 < bytes.size(); index += 4) {
        if (bytes[index] > 200 && bytes[index + 1] > 200 &&
            bytes[index + 2] > 200) {
            return true;
        }
    }
    return false;
}

} // namespace

GF_TEST(packaging_icon_structure) {
    const std::filesystem::path path =
        repo_root() / "assets" / "glyphforge.ico";
    GF_CHECK(std::filesystem::exists(path));
    const Bytes ico = read_bytes(path);
    GF_CHECK(ico.size() > 1000);

    GF_CHECK_EQ(u16(ico, 0), std::uint16_t{0}); // reserved
    GF_CHECK_EQ(u16(ico, 2), std::uint16_t{1}); // type: icon
    const std::uint16_t count = u16(ico, 4);
    GF_CHECK_EQ(count, std::uint16_t{4});

    const std::vector<int> expected_sizes = {16, 32, 48, 256};
    std::vector<IconEntry> entries;
    for (std::size_t index = 0; index < expected_sizes.size(); ++index) {
        const std::size_t offset = 6 + index * 16;
        const int width = ico[offset] == 0 ? 256 : ico[offset];
        const int height = ico[offset + 1] == 0 ? 256 : ico[offset + 1];
        GF_CHECK_EQ(width, expected_sizes[index]);
        GF_CHECK_EQ(height, expected_sizes[index]);
        GF_CHECK_EQ(ico[offset + 2], std::uint8_t{0}); // color count
        GF_CHECK_EQ(ico[offset + 3], std::uint8_t{0}); // reserved
        GF_CHECK_EQ(u16(ico, offset + 4), std::uint16_t{1});  // planes
        GF_CHECK_EQ(u16(ico, offset + 6), std::uint16_t{32}); // bit count
        entries.push_back(IconEntry{width, height, u32(ico, offset + 8),
                                    u32(ico, offset + 12)});
    }

    std::uint32_t expected_offset =
        6 + static_cast<std::uint32_t>(expected_sizes.size()) * 16u;
    for (const IconEntry& entry : entries) {
        GF_CHECK_EQ(entry.offset, expected_offset);
        const std::size_t mask_stride =
            static_cast<std::size_t>((entry.width + 31) / 32) * 4u;
        const std::size_t expected_size =
            40 + static_cast<std::size_t>(entry.width) * entry.height * 4u +
            mask_stride * entry.width;
        GF_CHECK_EQ(entry.size, static_cast<std::uint32_t>(expected_size));
        GF_CHECK(entry.offset + entry.size <= ico.size());
        expected_offset += entry.size;

        // BITMAPINFOHEADER
        const std::size_t bmp = entry.offset;
        GF_CHECK_EQ(u32(ico, bmp), std::uint32_t{40}); // biSize
        GF_CHECK_EQ(u32(ico, bmp + 4),
                    static_cast<std::uint32_t>(entry.width)); // biWidth
        GF_CHECK_EQ(u32(ico, bmp + 8),
                    static_cast<std::uint32_t>(entry.height * 2)); // biHeight
        GF_CHECK_EQ(u16(ico, bmp + 12), std::uint16_t{1});  // biPlanes
        GF_CHECK_EQ(u16(ico, bmp + 14), std::uint16_t{32}); // biBitCount
        GF_CHECK_EQ(u32(ico, bmp + 16), std::uint32_t{0});  // BI_RGB
        GF_CHECK_EQ(u32(ico, bmp + 20),
                    static_cast<std::uint32_t>(entry.width * entry.height *
                                               4)); // biSizeImage
    }
    GF_CHECK_EQ(expected_offset, static_cast<std::uint32_t>(ico.size()));
}

GF_TEST(packaging_icon_pixels) {
    const Bytes ico =
        read_bytes(repo_root() / "assets" / "glyphforge.ico");
    GF_CHECK_EQ(u16(ico, 4), std::uint16_t{4});

    // Find the 256x256 image (fourth directory entry).
    const std::size_t directory = 6 + 3 * 16;
    const std::uint32_t offset = u32(ico, directory + 12);
    const int size = 256;
    const std::size_t pixels = offset + 40;
    GF_CHECK(pixels + static_cast<std::size_t>(size) * size * 4 <= ico.size());

    auto alpha_at = [&](int column, int row) {
        // BMP rows are stored bottom-up.
        const std::size_t index =
            pixels + (static_cast<std::size_t>(size - 1 - row) * size +
                      static_cast<std::size_t>(column)) *
                         4u +
            3;
        return ico[index];
    };
    // Rounded corners are transparent; the middle of the tile is opaque.
    GF_CHECK_EQ(alpha_at(0, 0), std::uint8_t{0});
    GF_CHECK_EQ(alpha_at(size - 1, 0), std::uint8_t{0});
    GF_CHECK_EQ(alpha_at(0, size - 1), std::uint8_t{0});
    GF_CHECK_EQ(alpha_at(size - 1, size - 1), std::uint8_t{0});
    GF_CHECK_EQ(alpha_at(size / 2, size / 2), std::uint8_t{255});

    // The image is not blank: it contains both white and amber pixels.
    const Bytes image(ico.begin() + static_cast<std::ptrdiff_t>(pixels),
                      ico.begin() + static_cast<std::ptrdiff_t>(
                                        pixels + static_cast<std::size_t>(size) *
                                                     size * 4));
    GF_CHECK(has_white(image));
    GF_CHECK(has_amber(image));

    std::size_t opaque = 0;
    for (std::size_t index = 3; index < image.size(); index += 4) {
        if (image[index] == 255) {
            ++opaque;
        }
    }
    GF_CHECK(opaque > static_cast<std::size_t>(size) * size / 2);
}

GF_TEST(packaging_resource_scripts) {
    const std::filesystem::path resources =
        repo_root() / "src" / "resources";
    GF_CHECK(std::filesystem::is_directory(resources));
    GF_CHECK(std::filesystem::exists(repo_root() / "assets" /
                                     "glyphforge.ico"));
    GF_CHECK(std::filesystem::exists(repo_root() / "tools" /
                                     "icon_gen.cpp"));

    const std::string engine = read_text(resources / "glyphforge.rc");
    GF_CHECK(contains(engine, "1 ICON \"glyphforge.ico\""));
    GF_CHECK(contains(engine, "1 VERSIONINFO"));
    GF_CHECK(contains(engine, "VALUE \"ProductName\", GF_PRODUCT_NAME"));
    GF_CHECK(contains(engine,
                      "VALUE \"FileDescription\", \"GlyphForge - terminal RPG "
                      "engine\""));
    GF_CHECK(contains(engine, "GF_COMPANY_NAME"));
    GF_CHECK(contains(engine, "INFINITY") == false); // company comes from macro
    GF_CHECK(contains(engine, "0x40004L"));          // VOS_NT_WINDOWS32
    GF_CHECK(contains(engine, "0x1L"));              // VFT_APP

    const std::string setup = read_text(resources / "setup.rc");
    GF_CHECK(contains(setup, "1 ICON \"glyphforge.ico\""));
    GF_CHECK(contains(setup, "VALUE \"FileDescription\", \"GlyphForge Setup\""));

    const std::string uninstall = read_text(resources / "uninstall.rc");
    GF_CHECK(contains(uninstall, "1 ICON \"glyphforge.ico\""));
    GF_CHECK(contains(uninstall,
                      "VALUE \"FileDescription\", \"GlyphForge Uninstaller\""));
}

GF_TEST(packaging_version_sync) {
    // src/version.hpp is the single source of truth.
    GF_CHECK_EQ(std::string(gf::kVersion), std::string("1.1.1"));
    GF_CHECK_EQ(std::string(gf::kProductName), std::string("GlyphForge"));
    GF_CHECK_EQ(std::string(gf::kProductCompany),
                std::string("Infinity-Phantom"));
    GF_CHECK_EQ(std::string(gf::kProductFileVersion),
                std::string("1.1.1.0"));
    GF_CHECK_EQ(gf::kVersionMajor, 1);
    GF_CHECK_EQ(gf::kVersionMinor, 1);
    GF_CHECK_EQ(gf::kVersionPatch, 1);

    // The .rc scripts mirror those numbers as preprocessor macros because
    // windres cannot evaluate C++ constants.
    for (const char* name :
         {"src/resources/glyphforge.rc", "src/resources/setup.rc",
          "src/resources/uninstall.rc"}) {
        const std::string text = read_text(repo_root() / name);
        GF_CHECK(contains(text, "#define GF_VERSION_MAJOR " +
                                    std::to_string(gf::kVersionMajor)));
        GF_CHECK(contains(text, "#define GF_VERSION_MINOR " +
                                    std::to_string(gf::kVersionMinor)));
        GF_CHECK(contains(text, "#define GF_VERSION_PATCH " +
                                    std::to_string(gf::kVersionPatch)));
        GF_CHECK(contains(text, "#define GF_VERSION_BUILD 0"));
        GF_CHECK(contains(text, std::string("#define GF_FILE_VERSION_STRING \"") +
                                    gf::kProductFileVersion + "\""));
        GF_CHECK(contains(text, std::string("#define GF_PRODUCT_NAME \"") +
                                    gf::kProductName + "\""));
        GF_CHECK(contains(text, std::string("#define GF_COMPANY_NAME \"") +
                                    gf::kProductCompany + "\""));
    }
}

GF_TEST(packaging_game_icon_source) {
    // The generator is our own code and names the committed asset as default.
    const std::string source =
        read_text(repo_root() / "tools" / "icon_gen.cpp");
    GF_CHECK(contains(source, "assets/glyphforge.ico"));
    GF_CHECK(contains(source, "16, 32, 48, 256"));
    // Our design accents: dark rounded tile with an amber forge spark.
    GF_CHECK(contains(source, "rounded"));
    GF_CHECK(contains(source, "spark"));
    GF_CHECK(contains(source, "spark_color"));
    GF_CHECK(contains(source, "4x4 supersampling"));
}
