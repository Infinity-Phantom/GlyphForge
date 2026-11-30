// GlyphForge - looping WAV background music playback.
#pragma once

#include <cstddef>
#include <expected>
#include <memory>
#include <string>
#include <vector>

namespace gf {

// Best-effort looping BGM playback for PCM WAV data held in memory.
//  - Windows: winmm PlaySoundW with SND_MEMORY | SND_ASYNC | SND_LOOP.
//  - POSIX: external player (ffplay / aplay / paplay / mpv) on a temp file.
// Unsupported platforms simply report an error; the game keeps running mute.
class MusicPlayer {
public:
    MusicPlayer();
    ~MusicPlayer();
    MusicPlayer(const MusicPlayer&) = delete;
    MusicPlayer& operator=(const MusicPlayer&) = delete;

    // Replaces any current track. `data` must outlive playback internally;
    // MusicPlayer takes ownership. Returns an error if the backend is
    // unavailable or the WAV header is invalid.
    std::expected<void, std::string> play(std::vector<std::byte> wav,
                                          std::string label = {});
    void stop();
    bool playing() const;
    std::string current() const;

    // Human readable backend name ("winmm", "ffplay", "none", ...).
    static std::string backend_name();

private:
    // Backend-owned playback state (WAV bytes for winmm, child pid for POSIX).
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace gf
