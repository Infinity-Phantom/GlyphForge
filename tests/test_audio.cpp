// GlyphForge - tests for the looping WAV background music player.
//
// These tests never require a working audio device: header validation is
// fully platform independent, and playback is allowed to fail with a backend
// error when no device / external player is available.
#include "framework.hpp"

#include "ui/audio.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace {

using Bytes = std::vector<std::byte>;

std::byte byte_of(unsigned value) {
    return static_cast<std::byte>(value & 0xFFu);
}

void put_u16(Bytes& out, std::uint16_t value) {
    out.push_back(byte_of(value & 0xFFu));
    out.push_back(byte_of((value >> 8) & 0xFFu));
}

void put_u32(Bytes& out, std::uint32_t value) {
    out.push_back(byte_of(value & 0xFFu));
    out.push_back(byte_of((value >> 8) & 0xFFu));
    out.push_back(byte_of((value >> 16) & 0xFFu));
    out.push_back(byte_of((value >> 24) & 0xFFu));
}

void put_text(Bytes& out, std::string_view text) {
    for (const char ch : text) {
        out.push_back(static_cast<std::byte>(static_cast<unsigned char>(ch)));
    }
}

void patch_u32(Bytes& out, std::size_t offset, std::uint32_t value) {
    out[offset + 0] = byte_of(value & 0xFFu);
    out[offset + 1] = byte_of((value >> 8) & 0xFFu);
    out[offset + 2] = byte_of((value >> 16) & 0xFFu);
    out[offset + 3] = byte_of((value >> 24) & 0xFFu);
}

std::size_t find_text(const Bytes& data, std::string_view text) {
    if (text.empty() || data.size() < text.size()) {
        return std::string::npos;
    }
    for (std::size_t i = 0; i + text.size() <= data.size(); ++i) {
        bool matches = true;
        for (std::size_t j = 0; j < text.size(); ++j) {
            if (data[i + j] !=
                static_cast<std::byte>(static_cast<unsigned char>(text[j]))) {
                matches = false;
                break;
            }
        }
        if (matches) {
            return i;
        }
    }
    return std::string::npos;
}

struct WavSpec {
    std::uint16_t format = 1;
    std::uint16_t channels = 1;
    std::uint16_t bits = 8;
    std::uint32_t sample_rate = 8000;
    std::uint32_t data_size = 8;
    std::uint16_t fmt_extra = 0;
    std::uint16_t junk_size = 0;
    bool include_fmt = true;
    bool include_data = true;
    bool pad_data = true;
};

// Builds a well formed RIFF/WAVE file (with knobs for malformed variants).
Bytes make_wav(const WavSpec& spec) {
    Bytes out;
    put_text(out, "RIFF");
    put_u32(out, 0); // patched below
    put_text(out, "WAVE");
    if (spec.junk_size > 0) {
        put_text(out, "JUNK");
        put_u32(out, spec.junk_size);
        for (std::uint16_t i = 0; i < spec.junk_size; ++i) {
            out.push_back(byte_of(0));
        }
        if ((spec.junk_size & 1u) != 0) {
            out.push_back(byte_of(0)); // RIFF pad byte
        }
    }
    if (spec.include_fmt) {
        put_text(out, "fmt ");
        put_u32(out, static_cast<std::uint32_t>(16u + spec.fmt_extra));
        put_u16(out, spec.format);
        put_u16(out, spec.channels);
        put_u32(out, spec.sample_rate);
        const std::uint32_t bytes_per_sample = spec.bits / 8u;
        put_u32(out, static_cast<std::uint32_t>(
                         static_cast<std::uint64_t>(spec.sample_rate) *
                         spec.channels * bytes_per_sample));
        put_u16(out, static_cast<std::uint16_t>(spec.channels *
                                               bytes_per_sample));
        put_u16(out, spec.bits);
        for (std::uint16_t i = 0; i < spec.fmt_extra; ++i) {
            out.push_back(byte_of(0));
        }
    }
    if (spec.include_data) {
        put_text(out, "data");
        put_u32(out, spec.data_size);
        for (std::uint32_t i = 0; i < spec.data_size; ++i) {
            out.push_back(byte_of(0));
        }
        if ((spec.data_size & 1u) != 0 && spec.pad_data) {
            out.push_back(byte_of(0)); // RIFF pad byte
        }
    }
    patch_u32(out, 4, static_cast<std::uint32_t>(out.size() - 8));
    return out;
}

void fail_here(const std::string& message) {
    ::gftest::fail(__FILE__, __LINE__, message);
}

// WAV header errors must never crash and never touch the backend.
void expect_rejected(gf::MusicPlayer& player, const Bytes& wav,
                     const std::string& what) {
    auto result = player.play(wav, "bad");
    if (result.has_value()) {
        player.stop();
        fail_here("expected WAV header rejection for " + what);
    }
    if (result.error().empty()) {
        fail_here("empty error message for " + what);
    }
    if (player.playing()) {
        fail_here("player reported playing after rejected WAV for " + what);
    }
}

// A valid WAV may still fail to start if the machine has no audio device or
// no external player; what must never happen is a header ("WAV:") error.
void expect_header_accepted(gf::MusicPlayer& player, const Bytes& wav,
                            const std::string& what) {
    auto result = player.play(wav, "good");
    if (!result.has_value()) {
        if (result.error().rfind("WAV:", 0) == 0) {
            fail_here("valid WAV rejected for " + what + ": " + result.error());
        }
        if (player.playing()) {
            fail_here("player reported playing after backend error for " + what);
        }
        return;
    }
    if (!player.playing()) {
        fail_here("player not marked playing after starting " + what);
    }
    if (player.current() != "good") {
        fail_here("current() did not report the track label for " + what);
    }
    player.stop();
    if (player.playing()) {
        fail_here("player still marked playing after stop() for " + what);
    }
    if (!player.current().empty()) {
        fail_here("current() not cleared after stop() for " + what);
    }
}

} // namespace

GF_TEST(audio_rejects_invalid_wav_headers) {
    gf::MusicPlayer player;

    expect_rejected(player, Bytes{}, "empty buffer");
    expect_rejected(player, Bytes{byte_of('R')}, "one byte buffer");
    expect_rejected(player, Bytes(64, byte_of(0)), "no RIFF signature");

    Bytes bad_form = make_wav({});
    bad_form[8] = static_cast<std::byte>('A'); // "WAVE" -> "AWVE"
    expect_rejected(player, bad_form, "RIFF form type not WAVE");

    Bytes huge_riff = make_wav({});
    patch_u32(huge_riff, 4, 0xFFFFFFFFu);
    expect_rejected(player, huge_riff, "RIFF size beyond file");

    Bytes tiny_riff = make_wav({});
    patch_u32(tiny_riff, 4, 0u);
    expect_rejected(player, tiny_riff, "RIFF size too small");

    WavSpec missing_fmt;
    missing_fmt.include_fmt = false;
    expect_rejected(player, make_wav(missing_fmt), "missing fmt chunk");

    WavSpec missing_data;
    missing_data.include_data = false;
    expect_rejected(player, make_wav(missing_data), "missing data chunk");

    WavSpec empty_data;
    empty_data.data_size = 0;
    expect_rejected(player, make_wav(empty_data), "empty data chunk");

    WavSpec float_format;
    float_format.format = 3; // WAVE_FORMAT_IEEE_FLOAT
    expect_rejected(player, make_wav(float_format), "non PCM format tag");

    WavSpec no_channels;
    no_channels.channels = 0;
    expect_rejected(player, make_wav(no_channels), "zero channels");

    WavSpec too_many_channels;
    too_many_channels.channels = 3;
    expect_rejected(player, make_wav(too_many_channels), "three channels");

    WavSpec bits_24;
    bits_24.bits = 24;
    expect_rejected(player, make_wav(bits_24), "24 bit samples");

    WavSpec bits_0;
    bits_0.bits = 0;
    expect_rejected(player, make_wav(bits_0), "zero bit samples");

    WavSpec zero_rate;
    zero_rate.sample_rate = 0;
    expect_rejected(player, make_wav(zero_rate), "zero sample rate");

    Bytes data_past_end = make_wav({});
    const std::size_t data_pos = find_text(data_past_end, "data");
    GF_CHECK(data_pos != std::string::npos);
    patch_u32(data_past_end, data_pos + 4, 0x7FFFFFFFu);
    expect_rejected(player, data_past_end, "data size beyond file bounds");

    Bytes truncated = make_wav({});
    truncated.resize(truncated.size() - 5);
    expect_rejected(player, truncated, "truncated file");

    // A header claiming three trailing bytes that are not a full chunk.
    Bytes bogus_tail = make_wav({});
    bogus_tail.push_back(byte_of(0));
    bogus_tail.push_back(byte_of(0));
    bogus_tail.push_back(byte_of(0));
    patch_u32(bogus_tail, 4, static_cast<std::uint32_t>(bogus_tail.size() - 8));
    expect_rejected(player, bogus_tail, "truncated trailing chunk header");

    // fmt chunk smaller than the 16 byte PCM description.
    Bytes tiny_fmt;
    put_text(tiny_fmt, "RIFF");
    put_u32(tiny_fmt, 0);
    put_text(tiny_fmt, "WAVE");
    put_text(tiny_fmt, "fmt ");
    put_u32(tiny_fmt, 8); // too small
    for (int i = 0; i < 8; ++i) {
        tiny_fmt.push_back(byte_of(0));
    }
    put_text(tiny_fmt, "data");
    put_u32(tiny_fmt, 2);
    tiny_fmt.push_back(byte_of(0));
    tiny_fmt.push_back(byte_of(0));
    patch_u32(tiny_fmt, 4, static_cast<std::uint32_t>(tiny_fmt.size() - 8));
    expect_rejected(player, tiny_fmt, "fmt chunk smaller than 16 bytes");

    // data before fmt.
    Bytes data_first;
    put_text(data_first, "RIFF");
    put_u32(data_first, 0);
    put_text(data_first, "WAVE");
    put_text(data_first, "data");
    put_u32(data_first, 2);
    data_first.push_back(byte_of(0));
    data_first.push_back(byte_of(0));
    put_text(data_first, "fmt ");
    put_u32(data_first, 16);
    put_u16(data_first, 1);
    put_u16(data_first, 1);
    put_u32(data_first, 8000);
    put_u32(data_first, 8000);
    put_u16(data_first, 1);
    put_u16(data_first, 8);
    patch_u32(data_first, 4,
              static_cast<std::uint32_t>(data_first.size() - 8));
    expect_rejected(player, data_first, "data chunk before fmt chunk");
}

GF_TEST(audio_accepts_valid_pcm_wav_headers) {
    gf::MusicPlayer player;

    expect_header_accepted(player, make_wav({}), "8-bit mono");

    WavSpec stereo_16;
    stereo_16.channels = 2;
    stereo_16.bits = 16;
    stereo_16.data_size = 16;
    stereo_16.sample_rate = 44100;
    expect_header_accepted(player, make_wav(stereo_16), "16-bit stereo");

    WavSpec odd_padded;
    odd_padded.data_size = 7; // odd payload, RIFF pad byte present
    expect_header_accepted(player, make_wav(odd_padded),
                           "odd data size with pad byte");

    WavSpec odd_unpadded;
    odd_unpadded.data_size = 7;
    odd_unpadded.pad_data = false;
    expect_header_accepted(player, make_wav(odd_unpadded),
                           "odd data size without final pad byte");

    WavSpec junk;
    junk.junk_size = 3; // odd sized unknown chunk before fmt
    junk.data_size = 11;
    expect_header_accepted(player, make_wav(junk),
                           "unknown odd sized chunk skipping");

    WavSpec extended_fmt;
    extended_fmt.fmt_extra = 2; // 18 byte fmt chunk (cbSize present)
    expect_header_accepted(player, make_wav(extended_fmt),
                           "fmt chunk with extension bytes");

    // Stray bytes past the declared RIFF payload are ignored by decoders.
    Bytes trailing = make_wav({});
    for (int i = 0; i < 5; ++i) {
        trailing.push_back(byte_of(0xEE));
    }
    expect_header_accepted(player, trailing,
                           "trailing bytes beyond RIFF payload");
}

GF_TEST(audio_truncated_wav_prefixes_are_rejected) {
    gf::MusicPlayer player;
    // Every proper prefix of a valid file must be rejected cleanly (no
    // out-of-bounds read, no backend call). The JUNK chunk variant exercises
    // the chunk-walk/padding paths while being shortened.
    WavSpec spec;
    spec.junk_size = 3;
    spec.data_size = 7; // odd, so the pad handling is involved too
    const Bytes full = make_wav(spec);
    for (std::size_t length = 0; length < full.size(); ++length) {
        const Bytes prefix(full.begin(),
                           full.begin() + static_cast<std::ptrdiff_t>(length));
        expect_rejected(player, prefix,
                        "truncated to " + std::to_string(length) + " bytes");
    }
}

GF_TEST(audio_backend_name_is_reported) {
    const std::string name = gf::MusicPlayer::backend_name();
    GF_CHECK(!name.empty());
#if defined(_WIN32)
    GF_CHECK_EQ(name, std::string("winmm"));
#endif
}

GF_TEST(audio_initial_state_and_stop_are_safe) {
    gf::MusicPlayer player;
    GF_CHECK(!player.playing());
    GF_CHECK(player.current().empty());
    player.stop();
    player.stop();
    GF_CHECK(!player.playing());

    // Rejection before any backend call leaves the player idle.
    expect_rejected(player, Bytes{}, "empty buffer");
    GF_CHECK(!player.playing());
    GF_CHECK(player.current().empty());
}

GF_TEST(audio_invalid_wav_does_not_replace_current_track) {
    gf::MusicPlayer player;
    auto first = player.play(make_wav({}), "title");
    if (!first.has_value()) {
        // No audio backend on this machine: nothing to preserve.
        GF_CHECK(!player.playing());
        return;
    }
    GF_CHECK(player.playing());
    GF_CHECK_EQ(player.current(), std::string("title"));

    auto second = player.play(Bytes{}, "broken");
    GF_CHECK(!second.has_value());
    GF_CHECK(!second.error().empty());
    GF_CHECK(player.playing());
    GF_CHECK_EQ(player.current(), std::string("title"));

    player.stop();
    GF_CHECK(!player.playing());
    GF_CHECK(player.current().empty());
}
