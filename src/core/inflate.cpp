// GlyphForge - DEFLATE (RFC 1951) decompressor.
//
// A self-contained raw DEFLATE decoder: stored blocks, fixed Huffman blocks,
// dynamic Huffman blocks, a 32 KiB back-reference window implemented through the
// already-produced output, and bounds checks so malformed or truncated input can
// never produce out-of-range reads or unlimited output.

#include "core/inflate.hpp"

#include <array>
#include <cstdint>
#include <format>
#include <string>
#include <utility>
#include <vector>

namespace gf::zip {
namespace {

constexpr int kMaxCodeLength = 15;
constexpr int kNumLengthSymbols = 29;
constexpr int kNumDistanceSymbols = 30;

// Order in which code-length-code lengths are stored (RFC 1951 3.2.7).
constexpr std::array<std::uint16_t, 19> kCodeLengthOrder = {
    16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

constexpr std::array<std::uint16_t, kNumLengthSymbols> kLengthBase = {
    3,  4,  5,  6,  7,  8,  9,  10, 11, 13, 15, 17, 19, 23, 27,
    31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};

constexpr std::array<std::uint8_t, kNumLengthSymbols> kLengthExtra = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
    2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};

constexpr std::array<std::uint16_t, kNumDistanceSymbols> kDistanceBase = {
    1,    2,    3,    4,    5,    7,    9,    13,   17,   25,
    33,   49,   65,   97,   129,  193,  257,  385,  513,  769,
    1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};

constexpr std::array<std::uint8_t, kNumDistanceSymbols> kDistanceExtra = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6,
    6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

// Reads a DEFLATE bit stream, least-significant bit first.
class BitReader {
public:
    explicit BitReader(std::span<const std::byte> input) : input_(input) {}

    // Returns the next `count` bits, or -1 when the input is exhausted.
    int read_bits(int count) {
        if (count <= 0) {
            return 0;
        }
        if (!fill(count)) {
            return -1;
        }
        const std::uint32_t mask = (std::uint32_t{1} << count) - 1;
        const int value = static_cast<int>(buffer_ & mask);
        buffer_ >>= count;
        bits_ -= count;
        return value;
    }

    // Drops the remaining bits of the current partial byte (stored blocks).
    void align_to_byte() {
        const int drop = bits_ % 8;
        if (drop != 0) {
            buffer_ >>= drop;
            bits_ -= drop;
        }
    }

private:
    bool fill(int count) {
        while (bits_ < count) {
            if (position_ >= input_.size()) {
                return false;
            }
            buffer_ |= static_cast<std::uint32_t>(
                           std::to_integer<std::uint8_t>(input_[position_]))
                       << bits_;
            ++position_;
            bits_ += 8;
        }
        return true;
    }

    std::span<const std::byte> input_;
    std::size_t position_ = 0;
    std::uint32_t buffer_ = 0; // unread bits, next bit in the lowest position
    int bits_ = 0;
};

// Canonical Huffman decoding table built from per-symbol code lengths.
class HuffmanTable {
public:
    // Returns false when the code lengths over-subscribe the code space.
    bool build(const std::uint8_t* lengths, std::size_t count) {
        counts_.fill(0);
        for (std::size_t i = 0; i < count; ++i) {
            if (lengths[i] > kMaxCodeLength) {
                return false;
            }
            ++counts_[lengths[i]];
        }
        counts_[0] = 0;

        std::uint32_t available = 1;
        for (int length = 1; length <= kMaxCodeLength; ++length) {
            available <<= 1;
            if (counts_[static_cast<std::size_t>(length)] > available) {
                return false; // over-subscribed tree
            }
            available -= counts_[static_cast<std::size_t>(length)];
        }

        std::array<std::uint16_t, kMaxCodeLength + 1> offsets{};
        std::uint32_t total = 0;
        for (int length = 1; length <= kMaxCodeLength; ++length) {
            offsets[static_cast<std::size_t>(length)] =
                static_cast<std::uint16_t>(total);
            total += counts_[static_cast<std::size_t>(length)];
        }
        symbols_.assign(total, 0);
        for (std::size_t i = 0; i < count; ++i) {
            const std::uint8_t length = lengths[i];
            if (length != 0) {
                symbols_[offsets[length]++] = static_cast<std::uint16_t>(i);
            }
        }
        return true;
    }

    // Returns the next symbol, or -1 on truncation or an invalid code.
    int decode(BitReader& reader) const {
        if (symbols_.empty()) {
            return -1;
        }
        int code = 0;
        int first = 0;
        int index = 0;
        for (int length = 1; length <= kMaxCodeLength; ++length) {
            const int bit = reader.read_bits(1);
            if (bit < 0) {
                return -1; // truncated
            }
            code |= bit;
            const int count = counts_[static_cast<std::size_t>(length)];
            if (code - first < count) {
                const int symbol_index = index + (code - first);
                if (symbol_index < 0 ||
                    static_cast<std::size_t>(symbol_index) >= symbols_.size()) {
                    return -1;
                }
                return symbols_[static_cast<std::size_t>(symbol_index)];
            }
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        return -1; // code not present in an incomplete tree
    }

private:
    std::array<std::uint16_t, kMaxCodeLength + 1> counts_{};
    std::vector<std::uint16_t> symbols_;
};

struct FixedTables {
    HuffmanTable literals;
    HuffmanTable distances;
};

const FixedTables& fixed_tables() {
    static const FixedTables tables = [] {
        FixedTables result;
        std::array<std::uint8_t, 288> literal_lengths{};
        for (std::size_t symbol = 0; symbol < 144; ++symbol) {
            literal_lengths[symbol] = 8;
        }
        for (std::size_t symbol = 144; symbol < 256; ++symbol) {
            literal_lengths[symbol] = 9;
        }
        for (std::size_t symbol = 256; symbol < 280; ++symbol) {
            literal_lengths[symbol] = 7;
        }
        for (std::size_t symbol = 280; symbol < 288; ++symbol) {
            literal_lengths[symbol] = 8;
        }
        result.literals.build(literal_lengths.data(), literal_lengths.size());
        std::array<std::uint8_t, 32> distance_lengths{};
        distance_lengths.fill(5);
        result.distances.build(distance_lengths.data(), distance_lengths.size());
        return result;
    }();
    return tables;
}

std::expected<std::vector<std::byte>, std::string> inflate_impl(
    std::span<const std::byte> input, std::size_t max_output) {
    BitReader reader(input);
    std::vector<std::byte> output;
    output.reserve(max_output < 65536 ? max_output : 65536);

    // Decodes one Huffman-coded block body; returns false on error.
    const auto decode_huffman_block = [&](const HuffmanTable& literals,
                                          const HuffmanTable& distances) {
        for (;;) {
            const int symbol = literals.decode(reader);
            if (symbol < 0) {
                return false;
            }
            if (symbol < 256) {
                if (output.size() >= max_output) {
                    return false;
                }
                output.push_back(static_cast<std::byte>(symbol));
                continue;
            }
            if (symbol == 256) {
                return true; // end of block
            }

            const int length_code = symbol - 257;
            if (length_code < 0 || length_code >= kNumLengthSymbols) {
                return false; // reserved length symbol 286/287
            }
            const int length_extra =
                reader.read_bits(kLengthExtra[static_cast<std::size_t>(length_code)]);
            if (length_extra < 0) {
                return false;
            }
            const std::size_t length =
                static_cast<std::size_t>(
                    kLengthBase[static_cast<std::size_t>(length_code)]) +
                static_cast<std::size_t>(length_extra);

            const int distance_symbol = distances.decode(reader);
            if (distance_symbol < 0 || distance_symbol >= kNumDistanceSymbols) {
                return false;
            }
            const int distance_extra = reader.read_bits(
                kDistanceExtra[static_cast<std::size_t>(distance_symbol)]);
            if (distance_extra < 0) {
                return false;
            }
            const std::size_t distance =
                static_cast<std::size_t>(
                    kDistanceBase[static_cast<std::size_t>(distance_symbol)]) +
                static_cast<std::size_t>(distance_extra);

            if (distance > output.size()) {
                return false; // back-reference before the start of the stream
            }
            if (length > max_output - output.size()) {
                return false; // would exceed the output limit
            }
            const std::size_t source = output.size() - distance;
            for (std::size_t i = 0; i < length; ++i) {
                // Overlapping copies are intentional (LZ77 semantics).
                output.push_back(output[source + i]);
            }
        }
    };

    bool final_block = false;
    while (!final_block) {
        const int final_bit = reader.read_bits(1);
        if (final_bit < 0) {
            return std::unexpected(std::string{"DEFLATE: truncated stream (block header)!"});
        }
        final_block = final_bit != 0;
        const int block_type = reader.read_bits(2);
        if (block_type < 0) {
            return std::unexpected(std::string{"DEFLATE: truncated stream (block type)"});
        }

        if (block_type == 0) {
            // Stored (uncompressed) block.
            reader.align_to_byte();
            int len_lo = reader.read_bits(8);
            int len_hi = reader.read_bits(8);
            int nlen_lo = reader.read_bits(8);
            int nlen_hi = reader.read_bits(8);
            if (len_lo < 0 || len_hi < 0 || nlen_lo < 0 || nlen_hi < 0) {
                return std::unexpected(
                    std::string{"DEFLATE: truncated stored block header"});
            }
            const std::size_t length =
                static_cast<std::size_t>(len_lo | (len_hi << 8));
            const std::size_t nlength =
                static_cast<std::size_t>(nlen_lo | (nlen_hi << 8));
            if ((length ^ 0xFFFFu) != nlength) {
                return std::unexpected(std::format(
                    "DEFLATE: stored block length check failed (LEN={} NLEN={})",
                    length, nlength));
            }
            if (length > max_output - output.size()) {
                return std::unexpected(std::format(
                    "DEFLATE: output exceeds maximum size of {} bytes", max_output));
            }
            for (std::size_t i = 0; i < length; ++i) {
                const int value = reader.read_bits(8);
                if (value < 0) {
                    return std::unexpected(
                        std::string{"DEFLATE: truncated stored block data"});
                }
                output.push_back(static_cast<std::byte>(value));
            }
        } else if (block_type == 1) {
            // Fixed Huffman block.
            const FixedTables& tables = fixed_tables();
            if (!decode_huffman_block(tables.literals, tables.distances)) {
                return std::unexpected(std::format(
                    "DEFLATE: corrupt or truncated block data (output so far: {} bytes)",
                    output.size()));
            }
        } else if (block_type == 2) {
            // Dynamic Huffman block: read the code-length tables first.
            const int literal_count_bits = reader.read_bits(5);
            const int distance_count_bits = reader.read_bits(5);
            const int code_length_count_bits = reader.read_bits(4);
            if (literal_count_bits < 0 || distance_count_bits < 0 ||
                code_length_count_bits < 0) {
                return std::unexpected(
                    std::string{"DEFLATE: truncated dynamic block header"});
            }
            const std::size_t literal_symbols =
                static_cast<std::size_t>(literal_count_bits) + 257;
            const std::size_t distance_symbols =
                static_cast<std::size_t>(distance_count_bits) + 1;
            const std::size_t code_length_symbols =
                static_cast<std::size_t>(code_length_count_bits) + 4;
            if (literal_symbols > 286 || distance_symbols > 30) {
                return std::unexpected(std::string{
                    "DEFLATE: invalid dynamic block symbol counts"});
            }

            std::array<std::uint8_t, 19> code_length_lengths{};
            for (std::size_t i = 0; i < code_length_symbols; ++i) {
                const int value = reader.read_bits(3);
                if (value < 0) {
                    return std::unexpected(
                        std::string{"DEFLATE: truncated code-length table"});
                }
                code_length_lengths[kCodeLengthOrder[i]] =
                    static_cast<std::uint8_t>(value);
            }
            HuffmanTable code_length_table;
            if (!code_length_table.build(code_length_lengths.data(),
                                         code_length_lengths.size())) {
                return std::unexpected(
                    std::string{"DEFLATE: invalid code-length Huffman tree"});
            }

            const std::size_t total_symbols = literal_symbols + distance_symbols;
            std::vector<std::uint8_t> lengths(total_symbols, 0);
            std::size_t index = 0;
            while (index < total_symbols) {
                const int symbol = code_length_table.decode(reader);
                if (symbol < 0) {
                    return std::unexpected(
                        std::string{"DEFLATE: corrupt code-length data"});
                }
                if (symbol < 16) {
                    lengths[index++] = static_cast<std::uint8_t>(symbol);
                    continue;
                }
                std::size_t repeat = 0;
                std::uint8_t value = 0;
                if (symbol == 16) {
                    if (index == 0) {
                        return std::unexpected(std::string{
                            "DEFLATE: repeat code without a previous length"});
                    }
                    const int extra = reader.read_bits(2);
                    if (extra < 0) {
                        return std::unexpected(
                            std::string{"DEFLATE: truncated code-length repeat"});
                    }
                    repeat = 3 + static_cast<std::size_t>(extra);
                    value = lengths[index - 1];
                } else if (symbol == 17) {
                    const int extra = reader.read_bits(3);
                    if (extra < 0) {
                        return std::unexpected(
                            std::string{"DEFLATE: truncated code-length repeat"});
                    }
                    repeat = 3 + static_cast<std::size_t>(extra);
                } else if (symbol == 18) {
                    const int extra = reader.read_bits(7);
                    if (extra < 0) {
                        return std::unexpected(
                            std::string{"DEFLATE: truncated code-length repeat"});
                    }
                    repeat = 11 + static_cast<std::size_t>(extra);
                } else {
                    return std::unexpected(
                        std::string{"DEFLATE: invalid code-length symbol"});
                }
                if (repeat > total_symbols - index) {
                    return std::unexpected(
                        std::string{"DEFLATE: code-length repeat overruns table"});
                }
                for (std::size_t i = 0; i < repeat; ++i) {
                    lengths[index++] = value;
                }
            }

            if (lengths[256] == 0) {
                return std::unexpected(
                    std::string{"DEFLATE: literal tree has no end-of-block code"});
            }
            HuffmanTable literals;
            if (!literals.build(lengths.data(), literal_symbols)) {
                return std::unexpected(
                    std::string{"DEFLATE: invalid literal/length Huffman tree"});
            }
            HuffmanTable distances;
            if (!distances.build(lengths.data() + literal_symbols,
                                 distance_symbols)) {
                return std::unexpected(
                    std::string{"DEFLATE: invalid distance Huffman tree"});
            }
            if (!decode_huffman_block(literals, distances)) {
                return std::unexpected(std::format(
                    "DEFLATE: corrupt or truncated block data (output so far: {} bytes)",
                    output.size()));
            }
        } else {
            return std::unexpected(
                std::string{"DEFLATE: invalid block type 3"});
        }
    }

    return output;
}

} // namespace

std::expected<std::vector<std::byte>, std::string> inflate_raw(
    std::span<const std::byte> input, std::size_t max_output) {
    return inflate_impl(input, max_output);
}

} // namespace gf::zip
