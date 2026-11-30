// GlyphForge - generates assets/glyphforge.ico from hand-coded pixels.
//
// The icon is drawn procedurally with 4x4 supersampling (for anti-aliased
// edges) and needs no external libraries. Design: a dark rounded tile with a
// subtle amber rim, a white stylized "G" (ring with an upper-right opening and
// a crossbar) and a bright amber forge spark. Four images are emitted: 16, 32,
// 48 and 256 pixels, all 32-bit BGRA BMP-in-ICO so Windows Explorer, the shell
// and the executable resource compiler can use them.
//
// Usage: icon_gen [output.ico]     (default: assets/glyphforge.ico)

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

constexpr double kPi = 3.14159265358979323846;

struct Color {
    double r = 0.0;
    double g = 0.0;
    double b = 0.0;
};

struct Point {
    double x = 0.0;
    double y = 0.0;
};

double clamp01(double value) {
    return value < 0.0 ? 0.0 : (value > 1.0 ? 1.0 : value);
}

Color mix(const Color& a, const Color& b, double t) {
    t = clamp01(t);
    return Color{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t,
                 a.b + (b.b - a.b) * t};
}

// Signed distance to a box with rounded corners (negative inside).
double sd_rounded_box(const Point& point, double half_width, double half_height,
                      double radius) {
    const double qx = std::abs(point.x) - half_width + radius;
    const double qy = std::abs(point.y) - half_height + radius;
    const double outside = std::hypot(std::max(qx, 0.0), std::max(qy, 0.0));
    return outside + std::min(std::max(qx, qy), 0.0) - radius;
}

bool inside_polygon(const Point& point, const std::vector<Point>& polygon) {
    bool inside = false;
    for (std::size_t index = 0, previous = polygon.size() - 1;
         index < polygon.size(); previous = index++) {
        const Point& a = polygon[index];
        const Point& b = polygon[previous];
        if (((a.y > point.y) != (b.y > point.y)) &&
            (point.x < (b.x - a.x) * (point.y - a.y) / (b.y - a.y) + a.x)) {
            inside = !inside;
        }
    }
    return inside;
}

struct Design {
    int size = 16;
    double ring_center_x = 48.0;
    double ring_center_y = 52.0;
    double ring_outer = 27.5;
    double ring_thickness = 10.0;
    double bar_left = 46.0;
    double bar_right = 0.0; // ring_center_x + ring_outer
    double bar_half = 5.0;
    Point spark_center{77.0, 23.0};
    double spark_outer = 12.5;
    double spark_inner = 4.5;
    bool has_spark = false;
};

Design design_for(int size) {
    Design design;
    design.size = size;
    design.ring_thickness = size <= 16 ? 13.0 : (size <= 32 ? 11.0 : 10.0);
    design.bar_right = design.ring_center_x + design.ring_outer;
    design.bar_half = design.ring_thickness / 2.0;
    design.has_spark = size >= 24;
    return design;
}

Color tile_color(double v, double distance) {
    const Color top{30.0, 36.0, 58.0};
    const Color bottom{10.0, 13.0, 22.0};
    Color color = mix(top, bottom, v / 100.0);
    // Subtle amber rim right at the rounded edge.
    const double rim = 1.0 - clamp01(-distance / 2.6);
    color = mix(color, Color{92.0, 68.0, 32.0}, rim * 0.55);
    return color;
}

bool inside_g(const Design& design, const Point& point) {
    // Horizontal crossbar (forged into the counter of the G).
    if (point.x >= design.bar_left && point.x <= design.bar_right &&
        std::abs(point.y - design.ring_center_y) <= design.bar_half) {
        return true;
    }
    const double dx = point.x - design.ring_center_x;
    const double dy = point.y - design.ring_center_y;
    const double distance = std::hypot(dx, dy);
    if (distance > design.ring_outer ||
        distance < design.ring_outer - design.ring_thickness) {
        return false;
    }
    // Opening in the upper-right quadrant: keep the arc from 0 degrees around
    // through the left and bottom back up to 55 degrees.
    double angle = std::atan2(-dy, dx) * 180.0 / kPi;
    if (angle < 0.0) {
        angle += 360.0;
    }
    return !(angle > 0.0 && angle < 55.0);
}

bool inside_spark(const Design& design, const Point& point) {
    if (!design.has_spark) {
        return false;
    }
    const double dx = point.x - design.spark_center.x;
    const double dy = point.y - design.spark_center.y;
    const double diagonal = design.spark_inner;
    const std::vector<Point> star = {
        {0.0, -design.spark_outer},   // north
        {diagonal, -diagonal},        // north-east inner
        {design.spark_outer, 0.0},    // east
        {diagonal, diagonal},         // south-east inner
        {0.0, design.spark_outer},    // south
        {-diagonal, diagonal},        // south-west inner
        {-design.spark_outer, 0.0},   // west
        {-diagonal, -diagonal},       // north-west inner
    };
    return inside_polygon(Point{dx, dy}, star);
}

Color spark_color(const Design& design, const Point& point) {
    const double distance =
        std::hypot(point.x - design.spark_center.x,
                   point.y - design.spark_center.y);
    return mix(Color{255.0, 244.0, 200.0}, Color{255.0, 150.0, 40.0},
               clamp01(distance / design.spark_outer));
}

Color g_color(double v) {
    return mix(Color{248.0, 249.0, 255.0}, Color{206.0, 214.0, 235.0},
               clamp01((v - 22.0) / 58.0));
}

struct Image {
    int size = 0;
    std::vector<std::uint8_t> rgba; // top-down RGBA, size*size*4
};

Image render_image(int size) {
    const Design design = design_for(size);
    constexpr int kSamples = 4; // 4x4 supersampling
    Image image;
    image.size = size;
    image.rgba.assign(static_cast<std::size_t>(size) * size * 4u, 0u);

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            double red = 0.0;
            double green = 0.0;
            double blue = 0.0;
            int covered = 0;
            for (int sample_y = 0; sample_y < kSamples; ++sample_y) {
                for (int sample_x = 0; sample_x < kSamples; ++sample_x) {
                    const double u =
                        (x + (sample_x + 0.5) / kSamples) / size * 100.0;
                    const double v =
                        (y + (sample_y + 0.5) / kSamples) / size * 100.0;
                    const Point point{u, v};
                    const double distance =
                        sd_rounded_box(Point{u - 50.0, v - 50.0}, 48.0, 48.0,
                                       20.0);
                    if (distance > 0.0) {
                        continue; // outside the rounded tile: transparent
                    }
                    Color color = tile_color(v, distance);
                    if (inside_g(design, point)) {
                        color = g_color(v);
                    }
                    if (inside_spark(design, point)) {
                        color = spark_color(design, point);
                    }
                    red += color.r;
                    green += color.g;
                    blue += color.b;
                    ++covered;
                }
            }
            const std::size_t offset =
                (static_cast<std::size_t>(y) * size + x) * 4u;
            if (covered == 0) {
                continue;
            }
            image.rgba[offset] = static_cast<std::uint8_t>(
                std::lround(clamp01(red / covered / 255.0) * 255.0));
            image.rgba[offset + 1] = static_cast<std::uint8_t>(
                std::lround(clamp01(green / covered / 255.0) * 255.0));
            image.rgba[offset + 2] = static_cast<std::uint8_t>(
                std::lround(clamp01(blue / covered / 255.0) * 255.0));
            image.rgba[offset + 3] = static_cast<std::uint8_t>(
                std::lround(static_cast<double>(covered) /
                            (kSamples * kSamples) * 255.0));
        }
    }
    return image;
}

void put_u16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>(value & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
}

void put_u32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>(value & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFFu));
}

// One 32-bit RGBA BMP-in-ICO image: BITMAPINFOHEADER + bottom-up BGRA pixels +
// a 1-bit AND mask (1 = transparent).
std::vector<std::uint8_t> encode_bmp(const Image& image) {
    const int size = image.size;
    const std::size_t mask_stride =
        static_cast<std::size_t>((size + 31) / 32) * 4u;
    std::vector<std::uint8_t> bmp;
    bmp.reserve(40 + static_cast<std::size_t>(size) * size * 4u +
                mask_stride * size);

    put_u32(bmp, 40);                                    // biSize
    put_u32(bmp, static_cast<std::uint32_t>(size));      // biWidth
    put_u32(bmp, static_cast<std::uint32_t>(size * 2));  // biHeight (XOR+AND)
    put_u16(bmp, 1);                                     // biPlanes
    put_u16(bmp, 32);                                    // biBitCount
    put_u32(bmp, 0);                                     // BI_RGB
    put_u32(bmp, static_cast<std::uint32_t>(size) * size * 4u); // biSizeImage
    put_u32(bmp, 0); // biXPelsPerMeter
    put_u32(bmp, 0); // biYPelsPerMeter
    put_u32(bmp, 0); // biClrUsed
    put_u32(bmp, 0); // biClrImportant

    for (int row = size - 1; row >= 0; --row) {
        for (int column = 0; column < size; ++column) {
            const std::size_t offset =
                (static_cast<std::size_t>(row) * size + column) * 4u;
            bmp.push_back(image.rgba[offset + 2]); // B
            bmp.push_back(image.rgba[offset + 1]); // G
            bmp.push_back(image.rgba[offset]);     // R
            bmp.push_back(image.rgba[offset + 3]); // A
        }
    }

    for (int row = size - 1; row >= 0; --row) {
        for (std::size_t byte = 0; byte < mask_stride; ++byte) {
            std::uint8_t value = 0;
            for (int bit = 0; bit < 8; ++bit) {
                const int column = static_cast<int>(byte) * 8 + bit;
                if (column >= size) {
                    break;
                }
                const std::size_t offset =
                    (static_cast<std::size_t>(row) * size + column) * 4u;
                if (image.rgba[offset + 3] < 128) {
                    value |= static_cast<std::uint8_t>(1u << (7 - bit));
                }
            }
            bmp.push_back(value);
        }
    }
    return bmp;
}

std::vector<std::uint8_t> encode_ico(const std::vector<Image>& images) {
    struct Encoded {
        int size = 0;
        std::vector<std::uint8_t> bmp;
    };
    std::vector<Encoded> encoded;
    encoded.reserve(images.size());
    for (const Image& image : images) {
        encoded.push_back(Encoded{image.size, encode_bmp(image)});
    }

    std::vector<std::uint8_t> ico;
    put_u16(ico, 0); // reserved
    put_u16(ico, 1); // type: icon
    put_u16(ico, static_cast<std::uint16_t>(encoded.size()));

    std::uint32_t offset = 6 + static_cast<std::uint32_t>(encoded.size()) * 16u;
    for (const Encoded& entry : encoded) {
        ico.push_back(static_cast<std::uint8_t>(entry.size == 256
                                                    ? 0
                                                    : entry.size));
        ico.push_back(static_cast<std::uint8_t>(entry.size == 256
                                                    ? 0
                                                    : entry.size));
        ico.push_back(0); // color count
        ico.push_back(0); // reserved
        put_u16(ico, 1);  // planes
        put_u16(ico, 32); // bit count
        put_u32(ico, static_cast<std::uint32_t>(entry.bmp.size()));
        put_u32(ico, offset);
        offset += static_cast<std::uint32_t>(entry.bmp.size());
    }
    for (const Encoded& entry : encoded) {
        ico.insert(ico.end(), entry.bmp.begin(), entry.bmp.end());
    }
    return ico;
}

} // namespace

int main(int argc, char** argv) {
    const std::filesystem::path output =
        argc > 1 ? std::filesystem::path(argv[1])
                 : std::filesystem::path("assets/glyphforge.ico");

    std::vector<Image> images;
    for (const int size : {16, 32, 48, 256}) {
        images.push_back(render_image(size));
    }
    const std::vector<std::uint8_t> ico = encode_ico(images);

    std::error_code error;
    if (!output.parent_path().empty()) {
        std::filesystem::create_directories(output.parent_path(), error);
        if (error) {
            std::fprintf(stderr, "icon_gen: cannot create '%s': %s\n",
                         output.parent_path().string().c_str(),
                         error.message().c_str());
            return 1;
        }
    }
    std::ofstream stream(output, std::ios::binary | std::ios::trunc);
    if (!stream) {
        std::fprintf(stderr, "icon_gen: cannot open '%s'\n",
                     output.string().c_str());
        return 1;
    }
    stream.write(reinterpret_cast<const char*>(ico.data()),
                 static_cast<std::streamsize>(ico.size()));
    stream.flush();
    if (!stream) {
        std::fprintf(stderr, "icon_gen: failed to write '%s'\n",
                     output.string().c_str());
        return 1;
    }
    std::printf("icon_gen: wrote %s (%zu bytes, images: 16, 32, 48, 256)\n",
                output.string().c_str(), ico.size());
    return 0;
}
