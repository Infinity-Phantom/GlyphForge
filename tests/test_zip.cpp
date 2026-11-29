// GlyphForge - tests for the raw DEFLATE decompressor and the ZIP reader.

#include "core/inflate.hpp"
#include "core/zip.hpp"

#include "framework.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using Bytes = std::vector<std::byte>;

// ZIP fixture produced with Python's zipfile module:
//
//   input = {
//       "greeting.txt":     b"Hello, DEFLATE!"              (fixed Huffman block)
//       "big.txt":          "line <n>: the quick brown fox ..." x 400
//                                                          (dynamic Huffman block)
//       "random.bin":       bytes((i * 37 + 11) & 0xFF for i in range(256))
//                                                          (stored blocks inside deflate)
//       "empty.txt":        b""                            (empty deflate stream)
//       "maps/village.json": b'{"format": 1, "id": "village"}'
//   }
//
// The archive is embedded so the test needs no external data files and works
// from any working directory.
const unsigned char kFixtureZip[] = {
    0x50, 0x4b, 0x03, 0x04, 0x14, 0x00, 0x00, 0x00, 0x08, 0x00, 0xd6, 0x9e,
    0x7d, 0x5d, 0xac, 0xcc, 0xee, 0x01, 0x11, 0x00, 0x00, 0x00, 0x0f, 0x00,
    0x00, 0x00, 0x0c, 0x00, 0x00, 0x00, 0x67, 0x72, 0x65, 0x65, 0x74, 0x69,
    0x6e, 0x67, 0x2e, 0x74, 0x78, 0x74, 0xf3, 0x48, 0xcd, 0xc9, 0xc9, 0xd7,
    0x51, 0x70, 0x71, 0x75, 0xf3, 0x71, 0x0c, 0x71, 0x55, 0x04, 0x00, 0x50,
    0x4b, 0x03, 0x04, 0x14, 0x00, 0x00, 0x00, 0x08, 0x00, 0xd6, 0x9e, 0x7d,
    0x5d, 0xba, 0xa4, 0x80, 0x06, 0xc1, 0x01, 0x00, 0x00, 0x9e, 0x52, 0x00,
    0x00, 0x07, 0x00, 0x00, 0x00, 0x62, 0x69, 0x67, 0x2e, 0x74, 0x78, 0x74,
    0xed, 0xd8, 0x39, 0x52, 0xc3, 0x40, 0x00, 0x05, 0xd1, 0x9c, 0x53, 0xcc,
    0x11, 0x98, 0x7d, 0x86, 0xdb, 0xb0, 0x18, 0x30, 0x18, 0x1b, 0x0c, 0x66,
    0x3b, 0x3d, 0x05, 0xb1, 0x12, 0x75, 0x46, 0x55, 0xc7, 0xaa, 0x1f, 0xe9,
    0x49, 0x1a, 0xf5, 0x6e, 0xbb, 0xdf, 0x84, 0xf3, 0x8b, 0xf0, 0x76, 0xbf,
    0x09, 0x2f, 0xa7, 0xed, 0xf5, 0x63, 0xb8, 0x3a, 0x1e, 0x3e, 0xf6, 0xe1,
    0xf6, 0xf0, 0x19, 0x1e, 0x4e, 0x4f, 0xcf, 0xaf, 0xe1, 0xf0, 0xbe, 0x39,
    0xfe, 0x5d, 0xde, 0x5d, 0x7e, 0x7f, 0x85, 0x9b, 0xc3, 0xdd, 0xd9, 0xee,
    0x77, 0x13, 0xc1, 0x26, 0x81, 0x4d, 0x06, 0x9b, 0x02, 0x36, 0x15, 0x6c,
    0x1a, 0xd8, 0x74, 0xb0, 0x19, 0x60, 0x33, 0xc9, 0x3d, 0x45, 0x10, 0x88,
    0x84, 0x48, 0x28, 0x44, 0x62, 0x21, 0x12, 0x0c, 0x91, 0x68, 0x88, 0x84,
    0x43, 0x24, 0x1e, 0x22, 0x01, 0x11, 0x89, 0x88, 0x44, 0x44, 0x24, 0xf4,
    0x6e, 0x20, 0x22, 0x12, 0x11, 0x91, 0x88, 0x88, 0x44, 0x44, 0x24, 0x22,
    0x22, 0x11, 0x11, 0x89, 0x88, 0x48, 0x44, 0x44, 0x26, 0x22, 0x32, 0x11,
    0x91, 0xd1, 0xe7, 0x82, 0x88, 0xc8, 0x44, 0x44, 0x26, 0x22, 0x32, 0x11,
    0x91, 0x89, 0x88, 0x4c, 0x44, 0x64, 0x22, 0xa2, 0x10, 0x11, 0x85, 0x88,
    0x28, 0x44, 0x44, 0x41, 0x27, 0x08, 0x22, 0xa2, 0x10, 0x11, 0x85, 0x88,
    0x28, 0x44, 0x44, 0x21, 0x22, 0x0a, 0x11, 0x51, 0x89, 0x88, 0x4a, 0x44,
    0x54, 0x22, 0xa2, 0x12, 0x11, 0x15, 0x1d, 0x2a, 0x89, 0x88, 0x4a, 0x44,
    0x54, 0x22, 0xa2, 0x12, 0x11, 0x95, 0x88, 0x68, 0x44, 0x44, 0x23, 0x22,
    0x1a, 0x11, 0xd1, 0x88, 0x88, 0x46, 0x44, 0x34, 0xf4, 0x9f, 0x41, 0x44,
    0x34, 0x22, 0xa2, 0x11, 0x11, 0x8d, 0x88, 0xe8, 0x44, 0x44, 0x27, 0x22,
    0x3a, 0x11, 0xd1, 0x89, 0x88, 0x4e, 0x44, 0x74, 0x22, 0xa2, 0xa3, 0x5f,
    0x4f, 0x22, 0xa2, 0x13, 0x11, 0x9d, 0x88, 0x18, 0x44, 0xc4, 0x20, 0x22,
    0x06, 0x11, 0x31, 0x88, 0x88, 0x41, 0x44, 0x0c, 0x22, 0x62, 0x10, 0x11,
    0x03, 0xd5, 0x08, 0x22, 0x62, 0x10, 0x11, 0x93, 0x88, 0x98, 0x44, 0xc4,
    0x24, 0x22, 0x26, 0x11, 0x31, 0x89, 0x88, 0x49, 0x44, 0x4c, 0x22, 0xc2,
    0x14, 0x68, 0x0a, 0x34, 0x05, 0x9a, 0x02, 0x17, 0x9e, 0x58, 0x53, 0xa0,
    0x29, 0xd0, 0x14, 0x68, 0x0a, 0x34, 0x05, 0x9a, 0x02, 0x4d, 0x81, 0xab,
    0x47, 0xa6, 0x40, 0x53, 0xa0, 0x29, 0xd0, 0x14, 0x68, 0x0a, 0x34, 0x05,
    0x9a, 0x02, 0xd7, 0x8e, 0x4c, 0x81, 0xa6, 0x40, 0x53, 0xa0, 0x29, 0x70,
    0x61, 0x64, 0x0a, 0x34, 0x05, 0x9a, 0x02, 0x4d, 0x81, 0xa6, 0x40, 0x53,
    0xa0, 0x29, 0x70, 0xf5, 0xc8, 0x14, 0x68, 0x0a, 0x34, 0x05, 0x9a, 0x02,
    0x4d, 0x81, 0xa6, 0x40, 0x53, 0xe0, 0xea, 0x91, 0x29, 0xd0, 0x14, 0x68,
    0x0a, 0x5c, 0xd8, 0x98, 0x02, 0x4d, 0x81, 0xa6, 0x40, 0x53, 0xe0, 0xd2,
    0xc8, 0x14, 0x68, 0x0a, 0x34, 0x05, 0x9a, 0x02, 0x4d, 0x81, 0xa6, 0x40,
    0x53, 0xe0, 0xea, 0x91, 0x29, 0xd0, 0x14, 0x68, 0x0a, 0x34, 0x05, 0x9a,
    0x02, 0x4d, 0x81, 0xa6, 0xc0, 0xd5, 0x23, 0x53, 0xa0, 0x29, 0xd0, 0x14,
    0xf8, 0x1f, 0x52, 0xe0, 0x0f, 0x50, 0x4b, 0x03, 0x04, 0x14, 0x00, 0x00,
    0x00, 0x08, 0x00, 0xd6, 0x9e, 0x7d, 0x5d, 0x50, 0xa3, 0xd7, 0x8e, 0x05,
    0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x0a, 0x00, 0x00, 0x00, 0x72,
    0x61, 0x6e, 0x64, 0x6f, 0x6d, 0x2e, 0x62, 0x69, 0x6e, 0x01, 0x00, 0x01,
    0xff, 0xfe, 0x0b, 0x30, 0x55, 0x7a, 0x9f, 0xc4, 0xe9, 0x0e, 0x33, 0x58,
    0x7d, 0xa2, 0xc7, 0xec, 0x11, 0x36, 0x5b, 0x80, 0xa5, 0xca, 0xef, 0x14,
    0x39, 0x5e, 0x83, 0xa8, 0xcd, 0xf2, 0x17, 0x3c, 0x61, 0x86, 0xab, 0xd0,
    0xf5, 0x1a, 0x3f, 0x64, 0x89, 0xae, 0xd3, 0xf8, 0x1d, 0x42, 0x67, 0x8c,
    0xb1, 0xd6, 0xfb, 0x20, 0x45, 0x6a, 0x8f, 0xb4, 0xd9, 0xfe, 0x23, 0x48,
    0x6d, 0x92, 0xb7, 0xdc, 0x01, 0x26, 0x4b, 0x70, 0x95, 0xba, 0xdf, 0x04,
    0x29, 0x4e, 0x73, 0x98, 0xbd, 0xe2, 0x07, 0x2c, 0x51, 0x76, 0x9b, 0xc0,
    0xe5, 0x0a, 0x2f, 0x54, 0x79, 0x9e, 0xc3, 0xe8, 0x0d, 0x32, 0x57, 0x7c,
    0xa1, 0xc6, 0xeb, 0x10, 0x35, 0x5a, 0x7f, 0xa4, 0xc9, 0xee, 0x13, 0x38,
    0x5d, 0x82, 0xa7, 0xcc, 0xf1, 0x16, 0x3b, 0x60, 0x85, 0xaa, 0xcf, 0xf4,
    0x19, 0x3e, 0x63, 0x88, 0xad, 0xd2, 0xf7, 0x1c, 0x41, 0x66, 0x8b, 0xb0,
    0xd5, 0xfa, 0x1f, 0x44, 0x69, 0x8e, 0xb3, 0xd8, 0xfd, 0x22, 0x47, 0x6c,
    0x91, 0xb6, 0xdb, 0x00, 0x25, 0x4a, 0x6f, 0x94, 0xb9, 0xde, 0x03, 0x28,
    0x4d, 0x72, 0x97, 0xbc, 0xe1, 0x06, 0x2b, 0x50, 0x75, 0x9a, 0xbf, 0xe4,
    0x09, 0x2e, 0x53, 0x78, 0x9d, 0xc2, 0xe7, 0x0c, 0x31, 0x56, 0x7b, 0xa0,
    0xc5, 0xea, 0x0f, 0x34, 0x59, 0x7e, 0xa3, 0xc8, 0xed, 0x12, 0x37, 0x5c,
    0x81, 0xa6, 0xcb, 0xf0, 0x15, 0x3a, 0x5f, 0x84, 0xa9, 0xce, 0xf3, 0x18,
    0x3d, 0x62, 0x87, 0xac, 0xd1, 0xf6, 0x1b, 0x40, 0x65, 0x8a, 0xaf, 0xd4,
    0xf9, 0x1e, 0x43, 0x68, 0x8d, 0xb2, 0xd7, 0xfc, 0x21, 0x46, 0x6b, 0x90,
    0xb5, 0xda, 0xff, 0x24, 0x49, 0x6e, 0x93, 0xb8, 0xdd, 0x02, 0x27, 0x4c,
    0x71, 0x96, 0xbb, 0xe0, 0x05, 0x2a, 0x4f, 0x74, 0x99, 0xbe, 0xe3, 0x08,
    0x2d, 0x52, 0x77, 0x9c, 0xc1, 0xe6, 0x50, 0x4b, 0x03, 0x04, 0x14, 0x00,
    0x00, 0x00, 0x08, 0x00, 0xd6, 0x9e, 0x7d, 0x5d, 0x00, 0x00, 0x00, 0x00,
    0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x09, 0x00, 0x00, 0x00,
    0x65, 0x6d, 0x70, 0x74, 0x79, 0x2e, 0x74, 0x78, 0x74, 0x03, 0x00, 0x50,
    0x4b, 0x03, 0x04, 0x14, 0x00, 0x00, 0x00, 0x08, 0x00, 0xd6, 0x9e, 0x7d,
    0x5d, 0x62, 0xd7, 0x90, 0x20, 0x1e, 0x00, 0x00, 0x00, 0x1e, 0x00, 0x00,
    0x00, 0x11, 0x00, 0x00, 0x00, 0x6d, 0x61, 0x70, 0x73, 0x2f, 0x76, 0x69,
    0x6c, 0x6c, 0x61, 0x67, 0x65, 0x2e, 0x6a, 0x73, 0x6f, 0x6e, 0xab, 0x56,
    0x4a, 0xcb, 0x2f, 0xca, 0x4d, 0x2c, 0x51, 0xb2, 0x52, 0x30, 0xd4, 0x51,
    0x50, 0xca, 0x4c, 0x01, 0x32, 0x94, 0xca, 0x32, 0x73, 0x72, 0x12, 0xd3,
    0x53, 0x95, 0x6a, 0x01, 0x50, 0x4b, 0x01, 0x02, 0x14, 0x00, 0x14, 0x00,
    0x00, 0x00, 0x08, 0x00, 0xd6, 0x9e, 0x7d, 0x5d, 0xac, 0xcc, 0xee, 0x01,
    0x11, 0x00, 0x00, 0x00, 0x0f, 0x00, 0x00, 0x00, 0x0c, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x01, 0x00, 0x00,
    0x00, 0x00, 0x67, 0x72, 0x65, 0x65, 0x74, 0x69, 0x6e, 0x67, 0x2e, 0x74,
    0x78, 0x74, 0x50, 0x4b, 0x01, 0x02, 0x14, 0x00, 0x14, 0x00, 0x00, 0x00,
    0x08, 0x00, 0xd6, 0x9e, 0x7d, 0x5d, 0xba, 0xa4, 0x80, 0x06, 0xc1, 0x01,
    0x00, 0x00, 0x9e, 0x52, 0x00, 0x00, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x01, 0x3b, 0x00, 0x00, 0x00,
    0x62, 0x69, 0x67, 0x2e, 0x74, 0x78, 0x74, 0x50, 0x4b, 0x01, 0x02, 0x14,
    0x00, 0x14, 0x00, 0x00, 0x00, 0x08, 0x00, 0xd6, 0x9e, 0x7d, 0x5d, 0x50,
    0xa3, 0xd7, 0x8e, 0x05, 0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x0a,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80,
    0x01, 0x21, 0x02, 0x00, 0x00, 0x72, 0x61, 0x6e, 0x64, 0x6f, 0x6d, 0x2e,
    0x62, 0x69, 0x6e, 0x50, 0x4b, 0x01, 0x02, 0x14, 0x00, 0x14, 0x00, 0x00,
    0x00, 0x08, 0x00, 0xd6, 0x9e, 0x7d, 0x5d, 0x00, 0x00, 0x00, 0x00, 0x02,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x09, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x01, 0x4e, 0x03, 0x00,
    0x00, 0x65, 0x6d, 0x70, 0x74, 0x79, 0x2e, 0x74, 0x78, 0x74, 0x50, 0x4b,
    0x01, 0x02, 0x14, 0x00, 0x14, 0x00, 0x00, 0x00, 0x08, 0x00, 0xd6, 0x9e,
    0x7d, 0x5d, 0x62, 0xd7, 0x90, 0x20, 0x1e, 0x00, 0x00, 0x00, 0x1e, 0x00,
    0x00, 0x00, 0x11, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x80, 0x01, 0x77, 0x03, 0x00, 0x00, 0x6d, 0x61, 0x70, 0x73,
    0x2f, 0x76, 0x69, 0x6c, 0x6c, 0x61, 0x67, 0x65, 0x2e, 0x6a, 0x73, 0x6f,
    0x6e, 0x50, 0x4b, 0x05, 0x06, 0x00, 0x00, 0x00, 0x00, 0x05, 0x00, 0x05,
    0x00, 0x1d, 0x01, 0x00, 0x00, 0xc4, 0x03, 0x00, 0x00, 0x00, 0x00,
};

Bytes fixture_zip() {
    Bytes bytes(sizeof(kFixtureZip));
    for (std::size_t i = 0; i < sizeof(kFixtureZip); ++i) {
        bytes[i] = static_cast<std::byte>(kFixtureZip[i]);
    }
    return bytes;
}

Bytes to_bytes(std::string_view text) {
    Bytes bytes;
    bytes.reserve(text.size());
    for (const char character : text) {
        bytes.push_back(std::byte(static_cast<unsigned char>(character)));
    }
    return bytes;
}

std::string bytes_to_text(std::span<const std::byte> bytes) {
    std::string text;
    text.reserve(bytes.size());
    for (const std::byte value : bytes) {
        text.push_back(
            static_cast<char>(std::to_integer<unsigned char>(value)));
    }
    return text;
}

std::uint32_t crc32_bytes(std::span<const std::byte> bytes) {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (const std::byte value : bytes) {
        crc ^= std::to_integer<std::uint8_t>(value);
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc & 1u) != 0 ? (0xEDB88320u ^ (crc >> 1)) : (crc >> 1);
        }
    }
    return ~crc;
}

void put16(Bytes& out, std::uint16_t value) {
    out.push_back(std::byte(static_cast<unsigned char>(value & 0xFFu)));
    out.push_back(std::byte(static_cast<unsigned char>((value >> 8) & 0xFFu)));
}

void put32(Bytes& out, std::uint32_t value) {
    out.push_back(std::byte(static_cast<unsigned char>(value & 0xFFu)));
    out.push_back(std::byte(static_cast<unsigned char>((value >> 8) & 0xFFu)));
    out.push_back(std::byte(static_cast<unsigned char>((value >> 16) & 0xFFu)));
    out.push_back(std::byte(static_cast<unsigned char>((value >> 24) & 0xFFu)));
}

std::uint32_t get32(const Bytes& bytes, std::size_t offset) {
    return static_cast<std::uint32_t>(
        std::to_integer<std::uint8_t>(bytes[offset]) |
        (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[offset + 1]))
         << 8) |
        (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[offset + 2]))
         << 16) |
        (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[offset + 3]))
         << 24));
}

void patch16(Bytes& bytes, std::size_t offset, std::uint16_t value) {
    bytes[offset] = std::byte(static_cast<unsigned char>(value & 0xFFu));
    bytes[offset + 1] = std::byte(static_cast<unsigned char>((value >> 8) & 0xFFu));
}

void patch32(Bytes& bytes, std::size_t offset, std::uint32_t value) {
    bytes[offset] = std::byte(static_cast<unsigned char>(value & 0xFFu));
    bytes[offset + 1] = std::byte(static_cast<unsigned char>((value >> 8) & 0xFFu));
    bytes[offset + 2] = std::byte(static_cast<unsigned char>((value >> 16) & 0xFFu));
    bytes[offset + 3] = std::byte(static_cast<unsigned char>((value >> 24) & 0xFFu));
}

std::size_t central_directory_offset(const Bytes& bytes) {
    return get32(bytes, bytes.size() - 22 + 16);
}

std::size_t central_header_size(std::string_view name) {
    return 46 + name.size();
}

void append_bytes(Bytes& out, std::span<const std::byte> bytes) {
    out.insert(out.end(), bytes.begin(), bytes.end());
}

void append_name(Bytes& out, std::string_view name) {
    for (const char character : name) {
        out.push_back(std::byte(static_cast<unsigned char>(character)));
    }
}

struct EntrySpec {
    std::string name;
    Bytes data;
    std::uint16_t method = 0;
    std::uint16_t flags = 0;
    Bytes payload{}; // raw compressed bytes when method != 0
    bool override_crc = false;
    std::uint32_t crc = 0;
};

struct CentralRecord {
    std::string name;
    std::uint16_t flags = 0;
    std::uint16_t method = 0;
    std::uint32_t crc = 0;
    std::uint32_t compressed = 0;
    std::uint32_t uncompressed = 0;
    std::uint32_t offset = 0;
};

// Hand-builds a small single-volume ZIP archive (local headers, central
// directory and EOCD) so tests can control every field.
Bytes build_zip(const std::vector<EntrySpec>& specs) {
    Bytes out;
    std::vector<CentralRecord> records;
    records.reserve(specs.size());

    for (const EntrySpec& spec : specs) {
        const std::span<const std::byte> payload =
            spec.method == 0 ? std::span<const std::byte>(spec.data)
                             : std::span<const std::byte>(spec.payload);
        CentralRecord record;
        record.name = spec.name;
        record.flags = spec.flags;
        record.method = spec.method;
        record.crc = spec.override_crc ? spec.crc : crc32_bytes(spec.data);
        record.compressed = static_cast<std::uint32_t>(payload.size());
        record.uncompressed = static_cast<std::uint32_t>(spec.data.size());
        record.offset = static_cast<std::uint32_t>(out.size());

        put32(out, 0x04034b50); // local file header signature
        put16(out, 20);         // version needed to extract
        put16(out, spec.flags);
        put16(out, spec.method);
        put16(out, 0); // last mod time
        put16(out, 0); // last mod date
        put32(out, record.crc);
        put32(out, record.compressed);
        put32(out, record.uncompressed);
        put16(out, static_cast<std::uint16_t>(spec.name.size()));
        put16(out, 0); // extra field length
        append_name(out, spec.name);
        append_bytes(out, payload);

        records.push_back(std::move(record));
    }

    const std::size_t central_offset = out.size();
    for (const CentralRecord& record : records) {
        put32(out, 0x02014b50); // central directory header signature
        put16(out, 20);         // version made by
        put16(out, 20);         // version needed
        put16(out, record.flags);
        put16(out, record.method);
        put16(out, 0); // last mod time
        put16(out, 0); // last mod date
        put32(out, record.crc);
        put32(out, record.compressed);
        put32(out, record.uncompressed);
        put16(out, static_cast<std::uint16_t>(record.name.size()));
        put16(out, 0); // extra field length
        put16(out, 0); // file comment length
        put16(out, 0); // disk number start
        put16(out, 0); // internal attributes
        put32(out, 0); // external attributes
        put32(out, record.offset);
        append_name(out, record.name);
    }
    const std::size_t central_size = out.size() - central_offset;

    put32(out, 0x06054b50); // end of central directory signature
    put16(out, 0);          // disk number
    put16(out, 0);          // disk with central directory
    put16(out, static_cast<std::uint16_t>(records.size()));
    put16(out, static_cast<std::uint16_t>(records.size()));
    put32(out, static_cast<std::uint32_t>(central_size));
    put32(out, static_cast<std::uint32_t>(central_offset));
    put16(out, 0); // comment length
    return out;
}

const gf::zip::Entry* find_entry(const gf::zip::Archive& archive,
                                 std::string_view name) {
    for (const gf::zip::Entry& entry : archive.entries()) {
        if (entry.name == name) {
            return &entry;
        }
    }
    return nullptr;
}

Bytes must_read(const gf::zip::Archive& archive, std::string_view name) {
    auto result = archive.read(name);
    if (!result.has_value()) {
        ::gftest::fail(__FILE__, __LINE__,
                       "read('" + std::string(name) +
                           "') failed: " + result.error());
    }
    return std::move(*result);
}

std::string must_read_text(const gf::zip::Archive& archive,
                           std::string_view name) {
    auto result = archive.read_text(name);
    if (!result.has_value()) {
        ::gftest::fail(__FILE__, __LINE__,
                       "read_text('" + std::string(name) +
                           "') failed: " + result.error());
    }
    return std::move(*result);
}

template <typename T>
void expect_error_contains(const std::expected<T, std::string>& result,
                           std::string_view fragment) {
    if (result.has_value()) {
        ::gftest::fail(__FILE__, __LINE__,
                       "expected an error containing '" + std::string(fragment) +
                           "', but the operation succeeded");
    }
    if (result.error().find(fragment) == std::string::npos) {
        ::gftest::fail(__FILE__, __LINE__,
                       "expected an error containing '" + std::string(fragment) +
                           "', got: " + result.error());
    }
}

void expect_names(const std::vector<std::string>& actual,
                  std::initializer_list<std::string_view> expected) {
    std::vector<std::string> expected_names;
    expected_names.reserve(expected.size());
    for (const std::string_view name : expected) {
        expected_names.emplace_back(name);
    }
    if (actual == expected_names) {
        return;
    }
    std::string message = "entry name list mismatch; expected:";
    for (const std::string& name : expected_names) {
        message += "\n    - " + name;
    }
    message += "\n  actual:";
    for (const std::string& name : actual) {
        message += "\n    - " + name;
    }
    ::gftest::fail(__FILE__, __LINE__, message);
}

std::string expected_big_text() {
    std::string text;
    for (int i = 0; i < 400; ++i) {
        text += "line ";
        text += std::to_string(i % 97);
        text += ": the quick brown fox jumps over the lazy dog\n";
    }
    return text;
}

Bytes expected_random_bytes() {
    Bytes bytes(256);
    for (int i = 0; i < 256; ++i) {
        bytes[static_cast<std::size_t>(i)] =
            std::byte(static_cast<unsigned char>((i * 37 + 11) & 0xFF));
    }
    return bytes;
}

gf::zip::Archive open_ok(Bytes bytes) {
    auto archive = gf::zip::Archive::open(std::move(bytes));
    if (!archive.has_value()) {
        ::gftest::fail(__FILE__, __LINE__, "open failed: " + archive.error());
    }
    return std::move(*archive);
}

} // namespace

GF_TEST(zip_stored_roundtrip) {
    const Bytes bytes = build_zip({
        {"hello.txt", to_bytes("Hello, ZIP!")},
        {"data/blob.bin", to_bytes(std::string_view{"\x00\x01\x02\xff", 4})},
    });
    const gf::zip::Archive archive = open_ok(bytes);

    GF_CHECK_EQ(archive.size(), 2u);
    GF_CHECK(archive.contains("hello.txt"));
    GF_CHECK(archive.contains("data/blob.bin"));
    GF_CHECK(!archive.contains("missing.txt"));
    const gf::zip::Entry* entry = find_entry(archive, "hello.txt");
    GF_CHECK(entry != nullptr);
    if (entry != nullptr) {
        GF_CHECK_EQ(entry->method, 0);
        GF_CHECK_EQ(entry->uncompressed_size, 11u);
        GF_CHECK(!entry->directory);
    }

    GF_CHECK_EQ(bytes_to_text(must_read(archive, "hello.txt")), "Hello, ZIP!");
    const std::string blob = bytes_to_text(must_read(archive, "data/blob.bin"));
    GF_CHECK_EQ(blob.size(), 4u);
    GF_CHECK_EQ(static_cast<unsigned char>(blob[0]), 0u);
    GF_CHECK_EQ(static_cast<unsigned char>(blob[3]), 0xFFu);
    GF_CHECK_EQ(must_read_text(archive, "hello.txt"), "Hello, ZIP!");
}

GF_TEST(zip_deflate_archive) {
    const gf::zip::Archive archive = open_ok(fixture_zip());

    GF_CHECK_EQ(archive.size(), 5u);
    GF_CHECK(archive.contains("greeting.txt"));
    GF_CHECK(archive.contains("big.txt"));
    GF_CHECK(archive.contains("random.bin"));
    GF_CHECK(archive.contains("empty.txt"));
    GF_CHECK(archive.contains("maps/village.json"));

    const gf::zip::Entry* big = find_entry(archive, "big.txt");
    GF_CHECK(big != nullptr);
    if (big != nullptr) {
        GF_CHECK_EQ(big->method, 8);
        GF_CHECK_EQ(big->uncompressed_size, 21150u);
        GF_CHECK(big->compressed_size < big->uncompressed_size);
    }

    GF_CHECK_EQ(must_read_text(archive, "greeting.txt"), "Hello, DEFLATE!");
    GF_CHECK_EQ(must_read_text(archive, "big.txt"), expected_big_text());
    GF_CHECK_EQ(must_read_text(archive, "empty.txt"), "");
    GF_CHECK_EQ(must_read_text(archive, "maps/village.json"),
                "{\"format\": 1, \"id\": \"village\"}");
    GF_CHECK_EQ(bytes_to_text(must_read(archive, "random.bin")),
                bytes_to_text(expected_random_bytes()));
}

GF_TEST(zip_unicode_names) {
    const Bytes bytes = build_zip({
        {"\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E/\xE3\x83\x95\xE3\x82\xA1\xE3"
         "\x82\xA4\xE3\x83\xAB.txt",
         to_bytes("unicode content"), 0, 0x0800, {}, false, 0},
        {"\xC3\xBCn\xC3\xAF" "code/na\xC3\xAF" "ve.txt", to_bytes("umlaut"),
         0, 0x0800, {}, false, 0},
    });
    const gf::zip::Archive archive = open_ok(bytes);
    GF_CHECK_EQ(archive.size(), 2u);
    GF_CHECK(archive.contains(
        "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E/\xE3\x83\x95\xE3\x82\xA1\xE3"
        "\x82\xA4\xE3\x83\xAB.txt"));
    GF_CHECK_EQ(must_read_text(archive,
                               "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E/"
                               "\xE3\x83\x95\xE3\x82\xA1\xE3\x82\xA4\xE3\x83"
                               "\xAB.txt"),
                "unicode content");
    GF_CHECK_EQ(must_read_text(archive, "\xC3\xBCn\xC3\xAF" "code/na\xC3\xAF" "ve.txt"),
                "umlaut");
}

GF_TEST(zip_missing_entry) {
    const gf::zip::Archive archive =
        open_ok(build_zip({{"present.txt", to_bytes("here")}}));
    expect_error_contains(archive.read("missing.txt"), "not found");
    expect_error_contains(archive.read_text("missing.txt"), "not found");
}

GF_TEST(zip_crc_corruption) {
    Bytes bytes = build_zip({{"file.txt", to_bytes("correct payload")}});
    // Corrupt the first payload byte; the local header is 30 bytes followed by
    // the 8-byte file name.
    const std::size_t data_offset = 30 + std::string("file.txt").size();
    GF_CHECK(data_offset < bytes.size());
    bytes[data_offset] = std::byte{0x00}; // 'c' -> NUL

    const gf::zip::Archive archive = open_ok(bytes);
    expect_error_contains(archive.read("file.txt"), "CRC");

    // The correct bytes still read fine when the payload is untouched.
    const gf::zip::Archive good =
        open_ok(build_zip({{"file.txt", to_bytes("correct payload")}}));
    GF_CHECK_EQ(must_read_text(good, "file.txt"), "correct payload");
}

GF_TEST(zip_truncated_archive) {
    Bytes full = fixture_zip();
    full.resize(full.size() - 40);
    expect_error_contains(gf::zip::Archive::open(std::move(full)),
                          "end of central directory");

    expect_error_contains(gf::zip::Archive::open(Bytes{}), "too small");
    expect_error_contains(gf::zip::Archive::open(to_bytes("not a zip at all")),
                          "end of central directory");
}

GF_TEST(zip_path_traversal_rejected) {
    for (const std::string& name : {std::string("../evil.txt"),
                                    std::string("..\\evil.txt"),
                                    std::string("a/../b.txt"),
                                    std::string("safe/../../evil.txt")}) {
        expect_error_contains(
            gf::zip::Archive::open(build_zip({{name, to_bytes("x")}})),
            "path traversal");
    }
    expect_error_contains(gf::zip::Archive::open(build_zip(
                              {{"/absolute.txt", to_bytes("x")}})),
                          "absolute");
    expect_error_contains(gf::zip::Archive::open(build_zip(
                              {{"C:/windows/system32", to_bytes("x")}})),
                          "drive-letter");
}

GF_TEST(zip_backslash_and_dot_normalized) {
    const gf::zip::Archive archive = open_ok(build_zip({
        {"./safe.txt", to_bytes("dot slash")},
        {"dir\\nested\\file.txt", to_bytes("backslashes")},
    }));
    GF_CHECK(archive.contains("safe.txt"));
    GF_CHECK(archive.contains("dir/nested/file.txt"));
    GF_CHECK_EQ(must_read_text(archive, "safe.txt"), "dot slash");
    GF_CHECK_EQ(must_read_text(archive, "dir/nested/file.txt"), "backslashes");
    expect_names(archive.list(""), {"dir/nested/file.txt", "safe.txt"});
}

GF_TEST(zip_duplicate_names_rejected) {
    expect_error_contains(
        gf::zip::Archive::open(build_zip({
            {"a/b.txt", to_bytes("one")},
            {"a\\b.txt", to_bytes("two")},
        })),
        "duplicate");
    expect_error_contains(
        gf::zip::Archive::open(build_zip({
            {"same.txt", to_bytes("one")},
            {"./same.txt", to_bytes("two")},
        })),
        "duplicate");
}

GF_TEST(zip_list_sorted) {
    const gf::zip::Archive archive = open_ok(build_zip({
        {"z.txt", to_bytes("z")},
        {"maps/b.json", to_bytes("b")},
        {"a.txt", to_bytes("a")},
        {"maps/a.json", to_bytes("a")},
        {"nested/deep/c.txt", to_bytes("c")},
    }));
    expect_names(archive.list(""),
                 {"a.txt", "maps/a.json", "maps/b.json", "nested/deep/c.txt",
                  "z.txt"});
    expect_names(archive.list("maps/"), {"maps/a.json", "maps/b.json"});
    expect_names(archive.list("nested/"), {"nested/deep/c.txt"});
    GF_CHECK(archive.list("does-not-exist/").empty());
}

GF_TEST(zip_directory_entries_excluded) {
    const gf::zip::Archive archive = open_ok(build_zip({
        {"dir/", Bytes{}},
        {"dir/inner.txt", to_bytes("inner")},
        {"top.txt", to_bytes("top")},
    }));
    GF_CHECK_EQ(archive.size(), 3u);
    const gf::zip::Entry* directory = find_entry(archive, "dir/");
    GF_CHECK(directory != nullptr);
    if (directory != nullptr) {
        GF_CHECK(directory->directory);
    }
    expect_names(archive.list(""), {"dir/inner.txt", "top.txt"});
    expect_error_contains(archive.read("dir/"), "directory");
}

GF_TEST(zip_empty_archive) {
    const gf::zip::Archive archive = open_ok(build_zip({}));
    GF_CHECK_EQ(archive.size(), 0u);
    GF_CHECK(archive.entries().empty());
    GF_CHECK(archive.list("").empty());
    GF_CHECK(!archive.contains("anything"));
    expect_error_contains(archive.read("anything"), "not found");
}

GF_TEST(zip_encrypted_rejected) {
    expect_error_contains(
        gf::zip::Archive::open(build_zip(
            {{"secret.txt", to_bytes("data"), 0, 0x0001, {}, false, 0}})),
        "encrypted");
}

GF_TEST(zip_unsupported_method_rejected) {
    expect_error_contains(
        gf::zip::Archive::open(build_zip(
            {{"weird.bin", Bytes{}, 99, 0, to_bytes("payload"), false, 0}})),
        "unsupported compression method");
}

GF_TEST(zip_zip64_rejected) {
    Bytes bytes = build_zip({});
    GF_CHECK_EQ(bytes.size(), 22u);
    // Entry count field in the EOCD record: 0xFFFF flags a ZIP64 archive.
    bytes[10] = std::byte{0xFF};
    bytes[11] = std::byte{0xFF};
    expect_error_contains(gf::zip::Archive::open(std::move(bytes)), "ZIP64");
}

GF_TEST(zip_multi_disk_rejected) {
    Bytes bytes = build_zip({});
    bytes[4] = std::byte{0x01}; // "number of this disk"
    expect_error_contains(gf::zip::Archive::open(std::move(bytes)),
                          "multi-disk");
}

GF_TEST(zip_per_file_limit_enforced) {
    Bytes bytes = build_zip({{"big.bin", to_bytes("x")}});
    const std::size_t central = central_directory_offset(bytes);
    const std::uint32_t too_big = 256u * 1024u * 1024u + 1u;
    patch32(bytes, central + 24, too_big); // uncompressed size field
    expect_error_contains(gf::zip::Archive::open(std::move(bytes)),
                          "per-file size limit");
}

GF_TEST(zip_total_uncompressed_limit_enforced) {
    // Three entries that each fit the per-file limit but add up to more than the
    // 512 MiB total budget.
    const std::vector<EntrySpec> specs = {
        {"a.bin", Bytes{}}, {"b.bin", Bytes{}}, {"c.bin", Bytes{}}};
    Bytes bytes = build_zip(specs);
    std::size_t position = central_directory_offset(bytes);
    const std::uint32_t each = 200u * 1024u * 1024u;
    for (const EntrySpec& spec : specs) {
        patch32(bytes, position + 24, each); // uncompressed size field
        position += central_header_size(spec.name);
    }
    expect_error_contains(gf::zip::Archive::open(std::move(bytes)),
                          "total uncompressed size");
}

GF_TEST(zip_entry_count_limit_enforced) {
    Bytes bytes = build_zip({});
    const std::size_t eocd = bytes.size() - 22;
    patch16(bytes, eocd + 8, 4097u);  // entries on this disk
    patch16(bytes, eocd + 10, 4097u); // total entries
    expect_error_contains(gf::zip::Archive::open(std::move(bytes)),
                          "too many entries");
}

GF_TEST(zip_open_file_roundtrip) {
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / "glyphforge_zip_test.zip";
    const Bytes bytes = fixture_zip();
    {
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        GF_CHECK(static_cast<bool>(stream));
        stream.write(reinterpret_cast<const char*>(bytes.data()),
                     static_cast<std::streamsize>(bytes.size()));
        GF_CHECK(static_cast<bool>(stream));
    }
    auto archive = gf::zip::Archive::open_file(path);
    std::error_code removed;
    std::filesystem::remove(path, removed);
    GF_CHECK(archive.has_value());
    if (!archive.has_value()) {
        return;
    }
    GF_CHECK_EQ(must_read_text(*archive, "greeting.txt"), "Hello, DEFLATE!");
}

GF_TEST(zip_open_file_missing) {
    expect_error_contains(
        gf::zip::Archive::open_file(
            std::filesystem::temp_directory_path() / "missing_glyphforge.zip"),
        "cannot open");
}

GF_TEST(inflate_stored_block) {
    // BFINAL=1, BTYPE=00, then LEN=3, NLEN=0xFFFC, then "abc".
    const Bytes raw = {std::byte{0x01}, std::byte{0x03}, std::byte{0x00},
                       std::byte{0xFC}, std::byte{0xFF}, std::byte{'a'},
                       std::byte{'b'}, std::byte{'c'}};
    auto result = gf::zip::inflate_raw(raw, 1024);
    GF_CHECK(result.has_value());
    if (!result.has_value()) {
        return;
    }
    GF_CHECK_EQ(bytes_to_text(*result), "abc");

    // An empty final stored block is valid and produces no output.
    const Bytes empty = {std::byte{0x01}, std::byte{0x00}, std::byte{0x00},
                         std::byte{0xFF}, std::byte{0xFF}};
    auto empty_result = gf::zip::inflate_raw(empty, 0);
    GF_CHECK(empty_result.has_value());
    if (empty_result.has_value()) {
        GF_CHECK(empty_result->empty());
    }
}

GF_TEST(inflate_empty_deflate_stream) {
    // Python/zlib encodes an empty deflate stream as 0x03 0x00.
    const Bytes raw = to_bytes(std::string_view{"\x03\x00", 2});
    auto result = gf::zip::inflate_raw(raw, 0);
    GF_CHECK(result.has_value());
    if (result.has_value()) {
        GF_CHECK(result->empty());
    }
    expect_error_contains(gf::zip::inflate_raw(Bytes{}, 0), "truncated");
}

GF_TEST(inflate_rejects_malformed) {
    expect_error_contains(gf::zip::inflate_raw(Bytes{}, 1024), "truncated");
    expect_error_contains(gf::zip::inflate_raw(
                              Bytes{std::byte{0x01}, std::byte{0x05}}, 1024),
                          "truncated");
    expect_error_contains(gf::zip::inflate_raw(Bytes{std::byte{0x07}}, 1024),
                          "invalid block type");
    // Stored block whose LEN/NLEN complement does not match.
    expect_error_contains(
        gf::zip::inflate_raw(Bytes{std::byte{0x01}, std::byte{0x03}, std::byte{0x00},
                                   std::byte{0x00}, std::byte{0x00}},
                             1024),
        "length check failed");
    // Garbage that is not a valid DEFLATE stream at all.
    expect_error_contains(
        gf::zip::inflate_raw(to_bytes("definitely not deflate"), 1024),
        "DEFLATE");
}

GF_TEST(inflate_respects_max_output) {
    // Stored block holding "abcdef" but the caller allows only 3 bytes.
    const Bytes raw = {std::byte{0x01}, std::byte{0x06}, std::byte{0x00},
                       std::byte{0xF9}, std::byte{0xFF}, std::byte{'a'},
                       std::byte{'b'}, std::byte{'c'},    std::byte{'d'},
                       std::byte{'e'}, std::byte{'f'}};
    expect_error_contains(gf::zip::inflate_raw(raw, 3), "maximum size");
    auto exact = gf::zip::inflate_raw(raw, 6);
    GF_CHECK(exact.has_value());
    if (exact.has_value()) {
        GF_CHECK_EQ(bytes_to_text(*exact), "abcdef");
    }
}
