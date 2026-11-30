// GlyphForge - DEFLATE (RFC 1951) decompressor.
#pragma once

#include <cstddef>
#include <expected>
#include <span>
#include <string>
#include <vector>

namespace gf::zip {

// Decodes a raw DEFLATE stream (no zlib/gzip wrapper) whose decompressed size
// must not exceed `max_output`. Returns a descriptive error for malformed
// streams, truncation, or an output-size limit violation.
std::expected<std::vector<std::byte>, std::string> inflate_raw(
    std::span<const std::byte> input, std::size_t max_output);

} // namespace gf::zip
