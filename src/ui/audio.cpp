// GlyphForge - looping WAV background music playback.
//
// Header validation is completely platform independent and always runs before
// any backend is touched, so an invalid WAV track never disturbs the currently
// playing one. Playback itself is best effort: when no audio device or no
// external player exists, play() reports an error (or the player exits on its
// own) and the game keeps running without music.
#include "ui/audio.hpp"

#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <mmsystem.h>
#elif defined(__unix__) || defined(__APPLE__)
#  include <cerrno>
#  include <csignal>
#  include <cstdlib>
#  include <cstring>
#  include <fcntl.h>
#  include <sys/stat.h>
#  include <sys/types.h>
#  include <sys/wait.h>
#  include <time.h>
#  include <unistd.h>
#endif

namespace gf {
namespace {

constexpr std::uint16_t kPcmFormat = 1;
constexpr std::size_t kRiffHeaderSize = 12; // "RIFF" + size + "WAVE"
constexpr std::size_t kChunkHeaderSize = 8;

std::uint16_t read_u16(const std::byte* data) {
    const auto lo = std::to_integer<std::uint16_t>(data[0]);
    const auto hi = std::to_integer<std::uint16_t>(data[1]);
    return static_cast<std::uint16_t>(lo | (hi << 8));
}

std::uint32_t read_u32(const std::byte* data) {
    const auto b0 = std::to_integer<std::uint32_t>(data[0]);
    const auto b1 = std::to_integer<std::uint32_t>(data[1]);
    const auto b2 = std::to_integer<std::uint32_t>(data[2]);
    const auto b3 = std::to_integer<std::uint32_t>(data[3]);
    return b0 | (b1 << 8) | (b2 << 16) | (b3 << 24);
}

// Printable form of a four character chunk id, for error messages.
std::string chunk_id(const std::byte* data) {
    std::string id;
    id.reserve(4);
    for (std::size_t i = 0; i < 4; ++i) {
        const auto value = std::to_integer<unsigned>(data[i]);
        id.push_back(value >= 0x20 && value < 0x7f ? static_cast<char>(value)
                                                   : '?');
    }
    return id;
}

struct WavInfo {
    std::uint16_t channels = 0;
    std::uint16_t bits_per_sample = 0;
    std::uint32_t sample_rate = 0;
    std::size_t data_bytes = 0;
};

// Walks the RIFF chunk list. Only PCM (format 1), mono/stereo, 8/16 bit,
// non-empty data with sane chunk bounds is accepted. RIFF chunk payloads are
// word aligned, so odd sized chunks are advanced past their pad byte.
std::expected<WavInfo, std::string> inspect_wav(
    const std::vector<std::byte>& wav) {
    if (wav.size() < kRiffHeaderSize) {
        return std::unexpected(
            "WAV: file too small to be a RIFF/WAVE file (need at least 12 "
            "bytes, got " +
            std::to_string(wav.size()) + ")");
    }
    const std::byte* base = wav.data();
    if (std::memcmp(base, "RIFF", 4) != 0) {
        return std::unexpected("WAV: missing 'RIFF' signature");
    }
    const std::uint32_t riff_size = read_u32(base + 4);
    if (std::memcmp(base + 8, "WAVE", 4) != 0) {
        return std::unexpected("WAV: RIFF form type is not 'WAVE'");
    }
    if (riff_size < 4) {
        return std::unexpected("WAV: invalid RIFF size field " +
                               std::to_string(riff_size));
    }
    const std::uint64_t declared_end = 8ull + riff_size;
    if (declared_end > wav.size()) {
        return std::unexpected(
            "WAV: truncated file: RIFF header declares " +
            std::to_string(declared_end) + " bytes but only " +
            std::to_string(wav.size()) + " are present");
    }
    // Trailing bytes beyond the declared RIFF payload are ignored, matching
    // how most decoders treat stray padding at the end of a file.
    const std::size_t end = static_cast<std::size_t>(declared_end);

    std::optional<WavInfo> format;
    bool have_data = false;
    WavInfo info{};

    std::size_t offset = kRiffHeaderSize;
    while (offset < end) {
        if (end - offset < kChunkHeaderSize) {
            return std::unexpected("WAV: truncated chunk header at offset " +
                                   std::to_string(offset));
        }
        const std::string id = chunk_id(base + offset);
        const std::uint32_t chunk_size = read_u32(base + offset + 4);
        const std::uint64_t payload_end_64 =
            static_cast<std::uint64_t>(offset) + kChunkHeaderSize + chunk_size;
        if (payload_end_64 > end) {
            return std::unexpected("WAV: chunk '" + id + "' (size " +
                                   std::to_string(chunk_size) +
                                   ") exceeds RIFF bounds");
        }
        const std::size_t payload_end = static_cast<std::size_t>(payload_end_64);

        if (id == "fmt ") {
            if (format.has_value()) {
                return std::unexpected("WAV: duplicate 'fmt ' chunk");
            }
            if (chunk_size < 16) {
                return std::unexpected(
                    "WAV: 'fmt ' chunk too small (need 16 bytes, got " +
                    std::to_string(chunk_size) + ")");
            }
            const std::byte* p = base + offset + kChunkHeaderSize;
            const std::uint16_t audio_format = read_u16(p);
            if (audio_format != kPcmFormat) {
                return std::unexpected(
                    "WAV: unsupported audio format " +
                    std::to_string(audio_format) +
                    " (only PCM format 1 is supported)");
            }
            WavInfo candidate;
            candidate.channels = read_u16(p + 2);
            candidate.sample_rate = read_u32(p + 4);
            candidate.bits_per_sample = read_u16(p + 14);
            if (candidate.channels != 1 && candidate.channels != 2) {
                return std::unexpected(
                    "WAV: unsupported channel count " +
                    std::to_string(candidate.channels) +
                    " (expected 1 (mono) or 2 (stereo))");
            }
            if (candidate.bits_per_sample != 8 &&
                candidate.bits_per_sample != 16) {
                return std::unexpected(
                    "WAV: unsupported bit depth " +
                    std::to_string(candidate.bits_per_sample) +
                    " (expected 8 or 16 bits)");
            }
            if (candidate.sample_rate == 0) {
                return std::unexpected("WAV: invalid sample rate 0");
            }
            format = candidate;
        } else if (id == "data") {
            if (!format.has_value()) {
                return std::unexpected(
                    "WAV: 'data' chunk appears before the 'fmt ' chunk");
            }
            if (have_data) {
                return std::unexpected("WAV: duplicate 'data' chunk");
            }
            if (chunk_size == 0) {
                return std::unexpected("WAV: 'data' chunk is empty");
            }
            info.data_bytes = chunk_size;
            have_data = true;
        }

        offset = payload_end + (chunk_size & 1u);
        if (offset > end) {
            if (payload_end == end) {
                // Odd sized final chunk without its pad byte: tolerate.
                offset = end;
            } else {
                return std::unexpected("WAV: chunk '" + id +
                                       "' padding exceeds RIFF bounds");
            }
        }
    }

    if (!format.has_value()) {
        return std::unexpected("WAV: missing required 'fmt ' chunk");
    }
    if (!have_data) {
        return std::unexpected("WAV: missing required 'data' chunk");
    }
    info.channels = format->channels;
    info.bits_per_sample = format->bits_per_sample;
    info.sample_rate = format->sample_rate;
    return info;
}

#if defined(__unix__) || defined(__APPLE__)

struct PosixPlayer {
    enum class Kind { none, ffplay, mpv, aplay, paplay };
    Kind kind = Kind::none;
    std::string name;
    std::string executable;
};

std::string find_executable(const char* name) {
    const char* path_env = std::getenv("PATH");
    if (path_env == nullptr || *path_env == '\0') {
        return {};
    }
    const std::string paths(path_env);
    std::size_t start = 0;
    while (true) {
        const std::size_t separator = paths.find(':', start);
        std::string dir =
            paths.substr(start, separator == std::string::npos
                                    ? std::string::npos
                                    : separator - start);
        if (dir.empty()) {
            dir = ".";
        }
        const std::string candidate = dir + "/" + name;
        struct stat info {};
        if (::stat(candidate.c_str(), &info) == 0 &&
            S_ISREG(info.st_mode) &&
            ::access(candidate.c_str(), X_OK) == 0) {
            return candidate;
        }
        if (separator == std::string::npos) {
            break;
        }
        start = separator + 1;
    }
    return {};
}

// Preference order: looping players first, then single-shot players.
PosixPlayer select_posix_player() {
    struct Candidate {
        const char* name;
        PosixPlayer::Kind kind;
    };
    static constexpr Candidate candidates[] = {
        {"ffplay", PosixPlayer::Kind::ffplay},
        {"mpv", PosixPlayer::Kind::mpv},
        {"aplay", PosixPlayer::Kind::aplay},
        {"paplay", PosixPlayer::Kind::paplay},
    };
    for (const Candidate& candidate : candidates) {
        std::string path = find_executable(candidate.name);
        if (!path.empty()) {
            return PosixPlayer{candidate.kind, candidate.name,
                               std::move(path)};
        }
    }
    return {};
}

std::string make_temp_wav_path() {
    // Not thread safe by design (the player is single threaded).
    static unsigned long counter = 0;
    const char* tmp_dir = std::getenv("TMPDIR");
    std::string dir =
        (tmp_dir != nullptr && *tmp_dir != '\0') ? std::string(tmp_dir)
                                                 : std::string("/tmp");
    while (dir.size() > 1 && dir.back() == '/') {
        dir.pop_back();
    }
    return dir + "/glyphforge-" +
           std::to_string(static_cast<long long>(::getpid())) + "-" +
           std::to_string(++counter) + ".wav";
}

bool write_all(int fd, const std::byte* data, std::size_t size) {
    std::size_t written = 0;
    while (written < size) {
        const ssize_t n = ::write(fd, data + written, size - written);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (n == 0) {
            errno = EIO;
            return false;
        }
        written += static_cast<std::size_t>(n);
    }
    return true;
}

// Forks the chosen player with stdin/stdout/stderr on /dev/null (so it never
// steals terminal input or writes over the game) and returns the child pid.
pid_t spawn_player(const PosixPlayer& player, const std::string& wav_path) {
    std::vector<std::string> args;
    args.push_back(player.executable);
    switch (player.kind) {
    case PosixPlayer::Kind::ffplay:
        args.insert(args.end(),
                    {"-loop", "0", "-nodisp", "-autoexit", "-loglevel",
                     "quiet"});
        break;
    case PosixPlayer::Kind::mpv:
        args.insert(args.end(),
                    {"--loop=inf", "--no-video", "--really-quiet"});
        break;
    case PosixPlayer::Kind::aplay:
        args.insert(args.end(), {"-q"});
        break;
    case PosixPlayer::Kind::paplay:
        break;
    case PosixPlayer::Kind::none:
        return -1;
    }
    args.push_back(wav_path);

    // The child duplicates this onto fds 0/1/2 and the parent closes its copy,
    // so it is safe to inherit across exec until then.
    int dev_null = ::open("/dev/null", O_RDWR);
    const pid_t pid = ::fork();
    if (pid < 0) {
        if (dev_null >= 0) {
            ::close(dev_null);
        }
        return -1;
    }
    if (pid == 0) {
        // New session: detach from the terminal process group. The parent
        // already points the standard streams at /dev/null.
        (void)::setsid();
        if (dev_null >= 0) {
            (void)::dup2(dev_null, STDIN_FILENO);
            (void)::dup2(dev_null, STDOUT_FILENO);
            (void)::dup2(dev_null, STDERR_FILENO);
        }
        std::vector<char*> argv;
        argv.reserve(args.size() + 1);
        for (std::string& arg : args) {
            argv.push_back(arg.data());
        }
        argv.push_back(nullptr);
        ::execvp(player.executable.c_str(), argv.data());
        ::_exit(127); // exec failed; nothing safe to report from here
    }
    if (dev_null >= 0) {
        ::close(dev_null);
    }
    return pid;
}

// SIGTERM, short grace period, SIGKILL, then reap. Bounded work so stop()
// never hangs the game on a wedged player.
void terminate_player(pid_t& pid) {
    if (pid <= 0) {
        pid = -1;
        return;
    }
    const pid_t target = pid;
    pid = -1;
    if (::kill(target, SIGTERM) == 0) {
        bool reaped = false;
        for (int attempt = 0; attempt < 10; ++attempt) {
            int status = 0;
            const pid_t result = ::waitpid(target, &status, WNOHANG);
            if (result == target) {
                reaped = true;
                break;
            }
            if (result < 0 && errno == ECHILD) {
                reaped = true;
                break;
            }
            if (result < 0 && errno != EINTR) {
                break;
            }
            struct timespec delay {};
            delay.tv_nsec = 5 * 1000 * 1000; // 5 ms
            ::nanosleep(&delay, nullptr);
        }
        if (!reaped) {
            (void)::kill(target, SIGKILL);
            int status = 0;
            while (::waitpid(target, &status, 0) < 0 && errno == EINTR) {
            }
        }
    } else {
        int status = 0;
        while (::waitpid(target, &status, 0) < 0 && errno == EINTR) {
        }
    }
}

#endif // POSIX

} // namespace

// Platform-owned state. On Windows the WAV bytes must stay alive for the whole
// asynchronous PlaySoundW; on POSIX the temp file / child pid lives here.
struct MusicPlayer::Impl {
    std::vector<std::byte> wav;
    std::string label;
    bool playing = false;
#if defined(__unix__) || defined(__APPLE__)
    pid_t pid = -1;
    std::string temp_path;
#endif
};

MusicPlayer::MusicPlayer() : impl_(std::make_unique<Impl>()) {}

MusicPlayer::~MusicPlayer() { stop(); }

#if defined(_WIN32)

std::expected<void, std::string> MusicPlayer::play(std::vector<std::byte> wav,
                                                   std::string label) {
    auto inspected = inspect_wav(wav);
    if (!inspected) {
        return std::unexpected(inspected.error());
    }
    stop();
    impl_->wav = std::move(wav);
    impl_->label = std::move(label);
    const BOOL ok = ::PlaySoundW(
        reinterpret_cast<LPCWSTR>(impl_->wav.data()), nullptr,
        SND_MEMORY | SND_ASYNC | SND_LOOP);
    if (!ok) {
        impl_->wav.clear();
        impl_->label.clear();
        return std::unexpected(
            "winmm: PlaySoundW failed (no audio device available?)");
    }
    impl_->playing = true;
    return {};
}

void MusicPlayer::stop() {
    (void)::PlaySoundW(nullptr, nullptr, 0);
    impl_->playing = false;
    impl_->wav.clear();
    impl_->label.clear();
}

std::string MusicPlayer::backend_name() { return "winmm"; }

#elif defined(__unix__) || defined(__APPLE__)

std::expected<void, std::string> MusicPlayer::play(std::vector<std::byte> wav,
                                                   std::string label) {
    auto inspected = inspect_wav(wav);
    if (!inspected) {
        return std::unexpected(inspected.error());
    }
    const PosixPlayer player = select_posix_player();
    if (player.kind == PosixPlayer::Kind::none) {
        return std::unexpected(
            "audio: no supported WAV player found on PATH (tried ffplay, "
            "mpv, aplay, paplay)");
    }

    // Write the track to a private temp file first (players are argv-only, no
    // shell interpolation). Validation and write failures leave any current
    // track untouched; only a successfully written file replaces it.
    std::string path;
    int fd = -1;
    for (int attempt = 0; attempt < 16; ++attempt) {
        path = make_temp_wav_path();
        fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_TRUNC, 0600);
        if (fd >= 0 || errno != EEXIST) {
            break;
        }
    }
    if (fd < 0) {
        return std::unexpected("audio: cannot create temporary WAV file '" +
                               path + "': " + std::string(std::strerror(errno)));
    }
    if (!write_all(fd, wav.data(), wav.size())) {
        const int saved_errno = errno;
        ::close(fd);
        ::unlink(path.c_str());
        return std::unexpected("audio: failed writing temporary WAV file '" +
                               path + "': " +
                               std::string(std::strerror(saved_errno)));
    }
    if (::close(fd) != 0) {
        const int saved_errno = errno;
        ::unlink(path.c_str());
        return std::unexpected("audio: failed to close temporary WAV file '" +
                               path + "': " +
                               std::string(std::strerror(saved_errno)));
    }

    stop();
    const pid_t pid = spawn_player(player, path);
    if (pid < 0) {
        const int saved_errno = errno;
        ::unlink(path.c_str());
        return std::unexpected("audio: failed to start player '" + player.name +
                               "': " + std::string(std::strerror(saved_errno)));
    }
    impl_->pid = pid;
    impl_->temp_path = std::move(path);
    impl_->label = std::move(label);
    impl_->wav.clear(); // the temp file holds the samples on POSIX
    impl_->playing = true;
    return {};
}

void MusicPlayer::stop() {
    terminate_player(impl_->pid);
    if (!impl_->temp_path.empty()) {
        ::unlink(impl_->temp_path.c_str());
        impl_->temp_path.clear();
    }
    impl_->playing = false;
    impl_->label.clear();
    impl_->wav.clear();
}

std::string MusicPlayer::backend_name() {
    const PosixPlayer player = select_posix_player();
    return player.kind == PosixPlayer::Kind::none ? "none" : player.name;
}

#else

std::expected<void, std::string> MusicPlayer::play(std::vector<std::byte> wav,
                                                   std::string label) {
    auto inspected = inspect_wav(wav);
    if (!inspected) {
        return std::unexpected(inspected.error());
    }
    (void)wav;
    (void)label;
    return std::unexpected(
        "audio: no music backend is available on this platform");
}

void MusicPlayer::stop() {
    impl_->playing = false;
    impl_->wav.clear();
    impl_->label.clear();
}

std::string MusicPlayer::backend_name() { return "none"; }

#endif

bool MusicPlayer::playing() const { return impl_ != nullptr && impl_->playing; }

std::string MusicPlayer::current() const {
    if (impl_ == nullptr || !impl_->playing) {
        return {};
    }
    return impl_->label;
}

} // namespace gf
