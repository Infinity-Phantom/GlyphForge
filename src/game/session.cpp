#include "session.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <format>
#include <fstream>
#include <random>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "core/utf8.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#ifdef LoadMenu
#undef LoadMenu
#endif
#else
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace gf::game {
namespace {

int wrap_index(int value, int count) {
    if (count <= 0) {
        return 0;
    }
    int result = value % count;
    if (result < 0) {
        result += count;
    }
    return result;
}

int random_between(std::mt19937& rng, int low, int high) {
    std::uniform_int_distribution<int> distribution(low, high);
    return distribution(rng);
}

std::string playtime_text(std::int64_t milliseconds) {
    const std::int64_t total_seconds = milliseconds / 1000;
    const std::int64_t hours = total_seconds / 3600;
    const std::int64_t minutes = (total_seconds % 3600) / 60;
    const std::int64_t seconds = total_seconds % 60;
    if (hours > 0) {
        return std::format("{}h {:02}m", hours, minutes);
    }
    return std::format("{}m {:02}s", minutes, seconds);
}

constexpr const char* kPlatform =
#ifdef _WIN32
    "windows";
#elif defined(__APPLE__)
    "macos";
#else
    "linux";
#endif

struct CommandResult {
    std::string output;
    int exit_code = -1;
    bool timed_out = false;
};

constexpr std::size_t kMaxExecOutput = 64 * 1024;
constexpr int kExecTimeoutMs = 30000;

std::string sanitize_output(std::string_view raw) {
    return utf8_encode(utf8_decode(raw));
}

// Command output from cmd.exe/foreign programs is usually UTF-8 on modern
// consoles but may be in the system OEM code page on non-English Windows. Use
// strict UTF-8 when possible and fall back to the OEM code page, then to lenient
// sanitising, so non-ASCII output is readable where possible and never crashes.
[[maybe_unused]] std::string decode_native_output(std::string_view raw) {
#ifdef _WIN32
    if (!raw.empty()) {
        const int utf8_probe = MultiByteToWideChar(
            CP_UTF8, MB_ERR_INVALID_CHARS, raw.data(),
            static_cast<int>(raw.size()), nullptr, 0);
        if (utf8_probe > 0) {
            return std::string(raw);
        }
        const UINT codepage = GetOEMCP();
        const int wide_length = MultiByteToWideChar(
            codepage, 0, raw.data(), static_cast<int>(raw.size()), nullptr, 0);
        if (wide_length > 0) {
            std::wstring wide(static_cast<std::size_t>(wide_length), L'\0');
            MultiByteToWideChar(codepage, 0, raw.data(),
                                static_cast<int>(raw.size()), wide.data(),
                                wide_length);
            const int utf8_length = WideCharToMultiByte(
                CP_UTF8, 0, wide.data(), wide_length, nullptr, 0, nullptr,
                nullptr);
            if (utf8_length > 0) {
                std::string decoded(static_cast<std::size_t>(utf8_length), '\0');
                WideCharToMultiByte(CP_UTF8, 0, wide.data(), wide_length,
                                    decoded.data(), utf8_length, nullptr,
                                    nullptr);
                return decoded;
            }
        }
    }
    return sanitize_output(raw);
#else
    return sanitize_output(raw);
#endif
}

#ifdef _WIN32

std::wstring widen(std::string_view text) {
    if (text.empty()) {
        return {};
    }
    const int needed = MultiByteToWideChar(CP_UTF8, 0, text.data(),
                                           static_cast<int>(text.size()),
                                           nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring result(static_cast<std::size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(),
                        static_cast<int>(text.size()), result.data(), needed);
    return result;
}

CommandResult run_shell_command(const std::string& command) {
    CommandResult result;
    SECURITY_ATTRIBUTES attributes{};
    attributes.nLength = sizeof(attributes);
    attributes.bInheritHandle = TRUE;
    HANDLE read_pipe = nullptr;
    HANDLE write_pipe = nullptr;
    if (!CreatePipe(&read_pipe, &write_pipe, &attributes, 0)) {
        result.output = "failed to create output pipe";
        return result;
    }
    SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdOutput = write_pipe;
    startup.hStdError = write_pipe;
    startup.hStdInput = nullptr;

    PROCESS_INFORMATION process{};
    std::wstring command_line = L"cmd.exe /C " + widen(command);
    std::vector<wchar_t> mutable_command(command_line.begin(),
                                         command_line.end());
    mutable_command.push_back(L'\0');
    const BOOL created =
        CreateProcessW(nullptr, mutable_command.data(), nullptr, nullptr, TRUE,
                       CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process);
    CloseHandle(write_pipe);
    if (!created) {
        CloseHandle(read_pipe);
        result.output = std::format("failed to start cmd.exe (error {})",
                                    static_cast<unsigned long>(GetLastError()));
        return result;
    }

    // Kill descendants too if the command hangs or leaves them behind. The job
    // must own the process before it can spawn children (we assign immediately
    // after creation; the race is harmless for normal commands).
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation,
                                     &limits, sizeof(limits)) ||
            !AssignProcessToJobObject(job, process.hProcess)) {
            CloseHandle(job);
            job = nullptr;
        }
    }

    const auto started = std::chrono::steady_clock::now();
    bool timeout = false;
    for (;;) {
        DWORD available = 0;
        const BOOL peek_ok =
            PeekNamedPipe(read_pipe, nullptr, 0, nullptr, &available, nullptr);
        if (peek_ok && available > 0) {
            char buffer[4096];
            DWORD read = 0;
            const DWORD to_read =
                std::min<DWORD>(available, static_cast<DWORD>(sizeof(buffer)));
            if (ReadFile(read_pipe, buffer, to_read, &read, nullptr) && read > 0) {
                if (result.output.size() < kMaxExecOutput) {
                    const std::size_t room = kMaxExecOutput - result.output.size();
                    result.output.append(buffer, std::min<std::size_t>(room, read));
                }
                continue;
            }
        }
        DWORD exit_code = STILL_ACTIVE;
        GetExitCodeProcess(process.hProcess, &exit_code);
        if (exit_code != STILL_ACTIVE) {
            // Drain what is already buffered without blocking: a lingering
            // grandchild could still hold the pipe open.
            for (;;) {
                DWORD buffered = 0;
                if (!PeekNamedPipe(read_pipe, nullptr, 0, nullptr, &buffered,
                                   nullptr) ||
                    buffered == 0) {
                    break;
                }
                char buffer[4096];
                DWORD read = 0;
                const DWORD to_read = std::min<DWORD>(
                    buffered, static_cast<DWORD>(sizeof(buffer)));
                if (!ReadFile(read_pipe, buffer, to_read, &read, nullptr) ||
                    read == 0) {
                    break;
                }
                if (result.output.size() < kMaxExecOutput) {
                    const std::size_t room =
                        kMaxExecOutput - result.output.size();
                    result.output.append(
                        buffer, std::min<std::size_t>(room, read));
                }
            }
            result.exit_code = static_cast<int>(exit_code);
            break;
        }
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now() - started)
                                 .count();
        if (elapsed > kExecTimeoutMs) {
            if (job) {
                TerminateJobObject(job, 1);
            } else {
                TerminateProcess(process.hProcess, 1);
            }
            WaitForSingleObject(process.hProcess, 2000);
            timeout = true;
            result.exit_code = -1;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CloseHandle(read_pipe);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    if (job) {
        CloseHandle(job);
    }
    result.timed_out = timeout;
    if (timeout) {
        if (!result.output.empty()) {
            result.output += '\n';
        }
        result.output += "[command timed out after 30 seconds]";
    }
    result.output = decode_native_output(result.output);
    return result;
}

#else

#include <cerrno>

CommandResult run_shell_command(const std::string& command) {
    CommandResult result;
    int pipe_fds[2];
    if (pipe(pipe_fds) != 0) {
        result.output = "failed to create output pipe";
        return result;
    }
    const pid_t pid = fork();
    if (pid < 0) {
        close(pipe_fds[0]);
        close(pipe_fds[1]);
        result.output = "failed to fork";
        return result;
    }
    if (pid == 0) {
        setpgid(0, 0);
        close(pipe_fds[0]);
        dup2(pipe_fds[1], STDOUT_FILENO);
        dup2(pipe_fds[1], STDERR_FILENO);
        close(pipe_fds[1]);
        execl("/bin/sh", "sh", "-c", command.c_str(),
              static_cast<char*>(nullptr));
        _exit(127);
    }
    setpgid(pid, pid);
    close(pipe_fds[1]);
    const auto started = std::chrono::steady_clock::now();
    bool timeout = false;
    bool pipe_closed = false;
    auto close_pipe = [&]() {
        if (!pipe_closed) {
            close(pipe_fds[0]);
            pipe_closed = true;
        }
    };
    for (;;) {
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now() - started)
                                 .count();
        if (elapsed > kExecTimeoutMs) {
            kill(-pid, SIGKILL);
            timeout = true;
            result.exit_code = -1;
            break;
        }
        if (!pipe_closed) {
            pollfd descriptor{};
            descriptor.fd = pipe_fds[0];
            descriptor.events = POLLIN;
            const int ready = poll(&descriptor, 1, 50);
            // POLLHUP can be reported without POLLIN when the child closes the
            // pipe, so treat hangup/error as readable and detect EOF via read().
            if (ready > 0 &&
                (descriptor.revents & (POLLIN | POLLHUP | POLLERR | POLLNVAL))) {
                char buffer[4096];
                const ssize_t bytes =
                    ::read(pipe_fds[0], buffer, sizeof(buffer));
                if (bytes > 0) {
                    if (result.output.size() < kMaxExecOutput) {
                        const std::size_t room =
                            kMaxExecOutput - result.output.size();
                        result.output.append(
                            buffer, std::min<std::size_t>(
                                        room,
                                        static_cast<std::size_t>(bytes)));
                    }
                    continue;
                }
                if (bytes == 0) {
                    close_pipe();
                } else if (errno != EAGAIN && errno != EINTR) {
                    close_pipe();
                }
            } else if (ready < 0 && errno == EINTR) {
                continue;
            }
        }
        int status = 0;
        const pid_t reaped = waitpid(pid, &status, WNOHANG);
        if (reaped == pid) {
            // Drain already-buffered output without blocking on a pipe that a
            // lingering grandchild might still hold open.
            if (!pipe_closed) {
                const int flags = fcntl(pipe_fds[0], F_GETFL, 0);
                if (flags >= 0) {
                    fcntl(pipe_fds[0], F_SETFL, flags | O_NONBLOCK);
                }
                char buffer[4096];
                ssize_t bytes = 0;
                while ((bytes = ::read(pipe_fds[0], buffer, sizeof(buffer))) >
                       0) {
                    if (result.output.size() < kMaxExecOutput) {
                        const std::size_t room =
                            kMaxExecOutput - result.output.size();
                        result.output.append(
                            buffer, std::min<std::size_t>(
                                        room,
                                        static_cast<std::size_t>(bytes)));
                    }
                }
                close_pipe();
            }
            result.exit_code =
                WIFEXITED(status) ? WEXITSTATUS(status) : -1;
            break;
        }
        if (reaped < 0 && errno != EINTR) {
            close_pipe();
            result.exit_code = -1;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    close_pipe();
    if (timeout) {
        int status = 0;
        waitpid(pid, &status, 0);
        if (!result.output.empty()) {
            result.output += '\n';
        }
        result.output += "[command timed out after 30 seconds]";
    }
    result.timed_out = timeout;
    result.output = sanitize_output(result.output);
    return result;
}

#endif

std::expected<std::string, std::string> read_text_file_limited(
    const std::filesystem::path& path, std::size_t maximum) {
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error)) {
        return std::unexpected(std::format("{} is not a regular file",
                                           path.string()));
    }
    const auto size = std::filesystem::file_size(path, error);
    if (error) {
        return std::unexpected(
            std::format("cannot stat {}: {}", path.string(), error.message()));
    }
    if (size > maximum) {
        return std::unexpected(
            std::format("file is larger than {} bytes", maximum));
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return std::unexpected(
            std::format("cannot open {}", path.string()));
    }
    std::string content(static_cast<std::size_t>(size), '\0');
    input.read(content.data(), static_cast<std::streamsize>(content.size()));
    if (!input && !content.empty()) {
        return std::unexpected(
            std::format("failed to read {}", path.string()));
    }
    return content;
}

std::expected<void, std::string> write_text_file(
    const std::filesystem::path& path, std::string_view content) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) {
        return std::unexpected(
            std::format("cannot open {} for writing", path.string()));
    }
    output.write(content.data(), static_cast<std::streamsize>(content.size()));
    output.flush();
    if (!output) {
        return std::unexpected(
            std::format("failed to write {}", path.string()));
    }
    return {};
}

script::Value json_to_value(const json::Value& value) {
    if (value.is_bool()) {
        return script::Value::bool_value(value.as_bool());
    }
    if (value.is_number()) {
        return script::Value::number_value(value.as_int(0));
    }
    if (value.is_string()) {
        return script::Value::string_value(std::string(value.as_string()));
    }
    return script::Value::number_value(0);
}

json::Value value_to_json(const script::Value& value) {
    switch (value.kind) {
    case script::Value::Kind::Number:
        return json::Value::make_number(value.number);
    case script::Value::Kind::Bool:
        return json::Value::make_bool(value.boolean);
    case script::Value::Kind::String:
        return json::Value::make_string(value.text);
    }
    return json::Value::make_number(0);
}

} // namespace

// ---------------------------------------------------------------------------
// Construction / state transitions
// ---------------------------------------------------------------------------

Session::Session(SessionConfig config)
    : config_(std::move(config)),
      package_(config_.package),
      store_(config_.saves_root, config_.package ? config_.package->game_id()
                                                : std::string()),
      theme_(config_.theme),
      rng_(config_.seed != 0
               ? config_.seed
               : std::random_device{}()) {
    if (config_.programs) {
        programs_ = *config_.programs;
    }
    refresh_slots();
    title_index_ = 0;
    reset_world();
    state_ = SessionState::Title;
    if (package_->find_music("title") && package_->music_data("title")) {
        queue_music("title");
    }
}

Session::~Session() = default;

void Session::reset_world() {
    const auto& definition = package_->manifest().player;
    player_ = PlayerState{};
    player_.name = definition.name;
    player_.glyph = definition.glyph;
    player_.level = definition.level;
    player_.max_hp = definition.hp;
    player_.hp = definition.hp;
    player_.max_mp = definition.mp;
    player_.mp = definition.mp;
    player_.atk = definition.atk;
    player_.def = definition.def;
    player_.gold = definition.gold;
    player_.xp = definition.xp;

    inventory_.clear();
    for (const auto& [item, count] : definition.items) {
        inventory_[item] = std::max(0, count);
    }
    flags_.clear();
    vars_.clear();
    fired_triggers_.clear();
    frames_.clear();
    script_active_ = false;
    dialogue_ = DialogueData{};
    choice_ = ChoiceData{};
    battle_ = BattleData{};
    output_ = OutputData{};
    ending_ = EndingData{};
    wait_remaining_ms_ = 0;
    last_battle_result_.clear();
    exec_exit_ = -1;
    fs_ok_ = false;
    playtime_ms_ = 0;
    toasts_.clear();
    music_before_battle_.clear();
    current_music_.clear();
    pending_music_.reset();
    map_ = &package_->start_map();
    px_ = package_->manifest().start_x;
    py_ = package_->manifest().start_y;
    facing_ = package_->manifest().start_facing;
    state_ = SessionState::Title;
}

void Session::new_game() {
    reset_world();
    state_ = SessionState::Explore;
    if (!map_->music.empty()) {
        queue_music(map_->music);
    } else {
        queue_stop_music();
    }
    fire_on_enter();
}

bool Session::continue_latest() {
    const int slot = store_.latest_slot();
    if (slot == 0) {
        push_toast("No saved game found.");
        return false;
    }
    return load_game(slot);
}

void Session::tick(int elapsed_ms) {
    if (elapsed_ms < 0) {
        elapsed_ms = 0;
    }
    if (state_ != SessionState::Title) {
        playtime_ms_ += elapsed_ms;
    }
    for (auto& toast : toasts_) {
        toast.remaining_ms -= elapsed_ms;
    }
    std::erase_if(toasts_, [](const Toast& toast) {
        return toast.remaining_ms <= 0;
    });
    if (state_ == SessionState::Dialogue && !config_.instant_text &&
        dialogue_.visible < static_cast<double>(dialogue_.total_chars)) {
        dialogue_.visible += static_cast<double>(elapsed_ms) * 0.06;
        if (dialogue_.visible > static_cast<double>(dialogue_.total_chars)) {
            dialogue_.visible = static_cast<double>(dialogue_.total_chars);
        }
    }
    if (state_ == SessionState::Wait && !config_.instant_text) {
        wait_remaining_ms_ -= elapsed_ms;
        if (wait_remaining_ms_ <= 0) {
            wait_remaining_ms_ = 0;
            state_ = SessionState::Explore;
            run_script();
        }
    }
}

bool Session::consume_theme_change() {
    const bool changed = theme_changed_;
    theme_changed_ = false;
    return changed;
}

std::optional<MusicCommand> Session::take_music_command() {
    auto command = std::move(pending_music_);
    pending_music_.reset();
    return command;
}

bool Session::has_saves() const {
    return store_.any_save();
}

int Session::inventory_count(std::string_view item_id) const {
    const auto found = inventory_.find(item_id);
    return found == inventory_.end() ? 0 : found->second;
}

void Session::refresh_slots() {
    slot_cache_ = store_.slots();
    save_index_ = wrap_index(save_index_, static_cast<int>(slot_cache_.size()));
    load_index_ = wrap_index(load_index_, static_cast<int>(slot_cache_.size()));
}

std::string Session::state_name() const {
    switch (state_) {
    case SessionState::Title:
        return "title";
    case SessionState::Explore:
        return "explore";
    case SessionState::Pause:
        return "pause";
    case SessionState::Items:
        return "items";
    case SessionState::Status:
        return "status";
    case SessionState::SaveMenu:
        return "save_menu";
    case SessionState::LoadMenu:
        return "load_menu";
    case SessionState::Info:
        return "info";
    case SessionState::Dialogue:
        return "dialogue";
    case SessionState::Choice:
        return "choice";
    case SessionState::Wait:
        return "wait";
    case SessionState::Battle:
        return "battle";
    case SessionState::CommandOutput:
        return "command_output";
    case SessionState::Ending:
        return "ending";
    }
    return "unknown";
}

// ---------------------------------------------------------------------------
// Actions
// ---------------------------------------------------------------------------

void Session::action(Action action) {
    if (action == Action::ToggleTheme) {
        toggle_theme();
        return;
    }
    switch (state_) {
    case SessionState::Title:
        action_title(action);
        break;
    case SessionState::Explore:
        action_explore(action);
        break;
    case SessionState::Pause:
        action_pause(action);
        break;
    case SessionState::Items:
        action_items(action);
        break;
    case SessionState::Status:
        action_status(action);
        break;
    case SessionState::SaveMenu:
        action_save_menu(action);
        break;
    case SessionState::LoadMenu:
        action_load_menu(action);
        break;
    case SessionState::Info:
        action_info(action);
        break;
    case SessionState::Dialogue:
        action_dialogue(action);
        break;
    case SessionState::Choice:
        action_choice(action);
        break;
    case SessionState::Wait:
        break;
    case SessionState::Battle:
        action_battle(action);
        break;
    case SessionState::CommandOutput:
        action_output(action);
        break;
    case SessionState::Ending:
        action_ending(action);
        break;
    }
}

void Session::toggle_theme() {
    theme_ = theme_ == Theme::Dark ? Theme::Light : Theme::Dark;
    theme_changed_ = true;
}

std::vector<Session::TitleEntry> Session::title_menu() const {
    std::vector<TitleEntry> entries;
    entries.push_back({TitleItem::NewGame, "New Game", true});
    entries.push_back(
        {TitleItem::Continue, "Continue", has_saves()});
    entries.push_back({TitleItem::Load, "Load Game", true});
    entries.push_back({TitleItem::Info, "Scenario Info", true});
    entries.push_back({TitleItem::Change, "Change Scenario", true});
    entries.push_back({TitleItem::Quit, "Quit", true});
    return entries;
}

void Session::action_title(Action action) {
    const auto entries = title_menu();
    const int count = static_cast<int>(entries.size());
    title_index_ = wrap_index(title_index_, count);
    switch (action) {
    case Action::Up:
        title_index_ = wrap_index(title_index_ - 1, count);
        break;
    case Action::Down:
        title_index_ = wrap_index(title_index_ + 1, count);
        break;
    case Action::Confirm: {
        const auto& entry = entries[static_cast<std::size_t>(title_index_)];
        if (!entry.enabled) {
            push_toast("No saved game yet.");
            break;
        }
        switch (entry.item) {
        case TitleItem::NewGame:
            new_game();
            break;
        case TitleItem::Continue:
            continue_latest();
            break;
        case TitleItem::Load:
            open_load(MenuOrigin::Title);
            break;
        case TitleItem::Info:
            open_info(MenuOrigin::Title);
            break;
        case TitleItem::Change:
            scenario_menu_requested_ = true;
            break;
        case TitleItem::Quit:
            quit_requested_ = true;
            break;
        }
        break;
    }
    default:
        break;
    }
}

void Session::action_explore(Action action) {
    switch (action) {
    case Action::Up:
        try_move(Facing::Up);
        break;
    case Action::Down:
        try_move(Facing::Down);
        break;
    case Action::Left:
        try_move(Facing::Left);
        break;
    case Action::Right:
        try_move(Facing::Right);
        break;
    case Action::Confirm:
        interact();
        break;
    case Action::Menu:
    case Action::Cancel:
        if (!script_active_) {
            state_ = SessionState::Pause;
            pause_index_ = 0;
        }
        break;
    default:
        break;
    }
}

std::vector<Session::PauseEntry> Session::pause_menu() const {
    std::vector<PauseEntry> entries;
    entries.push_back({PauseItem::Resume, "Resume", true});
    entries.push_back({PauseItem::Items, "Items", true});
    entries.push_back({PauseItem::Status, "Status", true});
    entries.push_back({PauseItem::Save, "Save", true});
    entries.push_back({PauseItem::Load, "Load", true});
    entries.push_back({PauseItem::Theme, "Toggle Theme", true});
    entries.push_back({PauseItem::Info, "Scenario Info", true});
    entries.push_back({PauseItem::Title, "Quit to Title", true});
    return entries;
}

void Session::action_pause(Action action) {
    const auto entries = pause_menu();
    const int count = static_cast<int>(entries.size());
    pause_index_ = wrap_index(pause_index_, count);
    switch (action) {
    case Action::Up:
        pause_index_ = wrap_index(pause_index_ - 1, count);
        break;
    case Action::Down:
        pause_index_ = wrap_index(pause_index_ + 1, count);
        break;
    case Action::Confirm:
        switch (entries[static_cast<std::size_t>(pause_index_)].item) {
        case PauseItem::Resume:
            state_ = SessionState::Explore;
            break;
        case PauseItem::Items:
            items_index_ = 0;
            state_ = SessionState::Items;
            break;
        case PauseItem::Status:
            state_ = SessionState::Status;
            break;
        case PauseItem::Save:
            open_save(MenuOrigin::Pause);
            break;
        case PauseItem::Load:
            open_load(MenuOrigin::Pause);
            break;
        case PauseItem::Theme:
            toggle_theme();
            break;
        case PauseItem::Info:
            open_info(MenuOrigin::Pause);
            break;
        case PauseItem::Title:
            state_ = SessionState::Title;
            title_index_ = 0;
            if (package_->find_music("title") &&
                package_->music_data("title")) {
                queue_music("title");
            } else {
                queue_stop_music();
            }
            break;
        }
        break;
    case Action::Menu:
    case Action::Cancel:
        state_ = SessionState::Explore;
        break;
    default:
        break;
    }
}

void Session::action_items(Action action) {
    const auto items = inventory_list();
    const int count = static_cast<int>(items.size());
    items_index_ = wrap_index(items_index_, std::max(count, 1));
    switch (action) {
    case Action::Up:
        items_index_ = wrap_index(items_index_ - 1, std::max(count, 1));
        break;
    case Action::Down:
        items_index_ = wrap_index(items_index_ + 1, std::max(count, 1));
        break;
    case Action::Confirm:
        if (count > 0) {
            use_item(static_cast<std::size_t>(items_index_));
        }
        break;
    case Action::Menu:
    case Action::Cancel:
        state_ = SessionState::Pause;
        break;
    default:
        break;
    }
}

void Session::action_status(Action action) {
    if (action == Action::Menu || action == Action::Cancel) {
        state_ = SessionState::Pause;
    }
}

void Session::action_save_menu(Action action) {
    refresh_slots();
    const int count = static_cast<int>(slot_cache_.size());
    save_index_ = wrap_index(save_index_, count);
    switch (action) {
    case Action::Up:
        save_index_ = wrap_index(save_index_ - 1, count);
        break;
    case Action::Down:
        save_index_ = wrap_index(save_index_ + 1, count);
        break;
    case Action::Confirm:
        if (!script_active_ && save_game(save_index_ + 1)) {
            refresh_slots();
            close_submenu();
        }
        break;
    case Action::Menu:
    case Action::Cancel:
        close_submenu();
        break;
    default:
        break;
    }
}

void Session::action_load_menu(Action action) {
    refresh_slots();
    const int count = static_cast<int>(slot_cache_.size());
    load_index_ = wrap_index(load_index_, count);
    switch (action) {
    case Action::Up:
        load_index_ = wrap_index(load_index_ - 1, count);
        break;
    case Action::Down:
        load_index_ = wrap_index(load_index_ + 1, count);
        break;
    case Action::Confirm:
        if (load_game(load_index_ + 1)) {
            refresh_slots();
        }
        break;
    case Action::Menu:
    case Action::Cancel:
        close_submenu();
        break;
    default:
        break;
    }
}

void Session::action_info(Action action) {
    switch (action) {
    case Action::Up:
        info_scroll_ = std::max(0, info_scroll_ - 1);
        break;
    case Action::Down:
        ++info_scroll_;
        break;
    case Action::PageUp:
        info_scroll_ = std::max(0, info_scroll_ - 8);
        break;
    case Action::PageDown:
        info_scroll_ += 8;
        break;
    case Action::Menu:
    case Action::Cancel:
        if (info_origin_ == MenuOrigin::Pause) {
            state_ = SessionState::Pause;
        } else {
            state_ = SessionState::Title;
        }
        break;
    default:
        break;
    }
}

void Session::open_info(MenuOrigin origin) {
    info_origin_ = origin;
    info_scroll_ = 0;
    state_ = SessionState::Info;
}

void Session::open_save(MenuOrigin origin) {
    save_origin_ = origin;
    save_index_ = 0;
    refresh_slots();
    state_ = SessionState::SaveMenu;
}

void Session::open_load(MenuOrigin origin) {
    load_origin_ = origin;
    load_index_ = 0;
    refresh_slots();
    state_ = SessionState::LoadMenu;
}

void Session::close_submenu() {
    MenuOrigin origin = MenuOrigin::Title;
    if (state_ == SessionState::SaveMenu) {
        origin = save_origin_;
    } else if (state_ == SessionState::LoadMenu) {
        origin = load_origin_;
    }
    if (origin == MenuOrigin::Pause) {
        state_ = SessionState::Pause;
    } else {
        state_ = SessionState::Title;
    }
}

// ---------------------------------------------------------------------------
// World / exploration
// ---------------------------------------------------------------------------

void Session::enter_map(const std::string& map_id, int x, int y, Facing facing,
                        bool run_on_enter) {
    const MapDef* target = package_->find_map(map_id);
    if (!target) {
        runtime_error(std::format("unknown map \"{}\"", map_id));
        return;
    }
    if (!target->in_bounds(x, y)) {
        runtime_error(std::format("position ({}, {}) is outside map \"{}\"", x,
                                  y, map_id));
        return;
    }
    map_ = target;
    px_ = x;
    py_ = y;
    facing_ = facing;
    state_ = SessionState::Explore;
    if (!map_->music.empty()) {
        queue_music(map_->music);
    }
    if (run_on_enter) {
        fire_on_enter();
        if (state_ == SessionState::Explore) {
            fire_enter_trigger();
        }
    }
}

void Session::try_move(Facing direction) {
    facing_ = direction;
    const int target_x = px_ + facing_dx(direction);
    const int target_y = py_ + facing_dy(direction);
    if (!map_->in_bounds(target_x, target_y)) {
        return;
    }
    if (!map_->walkable(target_x, target_y)) {
        return;
    }
    if (const NpcDef* npc = map_->npc_at(target_x, target_y);
        npc && npc->solid) {
        return;
    }
    px_ = target_x;
    py_ = target_y;
    ++step_counter_;
    after_move();
}

void Session::after_move() {
    if (const ExitDef* exit = map_->exit_at(px_, py_)) {
        enter_map(exit->to, exit->tx, exit->ty, exit->facing, true);
        return;
    }
    fire_enter_trigger();
}

bool Session::trigger_fired(const std::string& map_id,
                            const std::string& id) const {
    return fired_triggers_.contains(map_id + "/" + id);
}

void Session::mark_trigger_fired(const std::string& map_id,
                                 const std::string& id) {
    fired_triggers_.insert(map_id + "/" + id);
}

void Session::fire_enter_trigger() {
    if (!map_ || script_active_) {
        return;
    }
    const TriggerDef* trigger = map_->trigger_at(px_, py_);
    if (!trigger || trigger->mode != TriggerDef::Mode::Enter ||
        trigger->script.empty()) {
        return;
    }
    if (trigger->once && trigger_fired(map_->id, trigger->id)) {
        return;
    }
    if (trigger->once) {
        mark_trigger_fired(map_->id, trigger->id);
    }
    start_script(trigger->script);
}

void Session::fire_on_enter() {
    if (!map_ || map_->on_enter.empty() || script_active_) {
        return;
    }
    start_script(map_->on_enter);
}

void Session::interact() {
    if (!map_ || script_active_) {
        return;
    }
    const NpcDef* npc = nullptr;
    const int fx = px_ + facing_dx(facing_);
    const int fy = py_ + facing_dy(facing_);
    if (map_->in_bounds(fx, fy)) {
        npc = map_->npc_at(fx, fy);
    }
    if (!npc) {
        npc = map_->npc_at(px_, py_);
    }
    if (npc) {
        if (!npc->script.empty()) {
            start_script(npc->script);
        } else {
            push_toast(std::format("{} has nothing to say.", npc->name));
        }
        return;
    }
    const TriggerDef* trigger = map_->trigger_at(px_, py_);
    if (trigger && trigger->mode == TriggerDef::Mode::Interact &&
        !trigger->script.empty()) {
        if (trigger->once && trigger_fired(map_->id, trigger->id)) {
            return;
        }
        if (trigger->once) {
            mark_trigger_fired(map_->id, trigger->id);
        }
        start_script(trigger->script);
    }
}

// ---------------------------------------------------------------------------
// Script runtime
// ---------------------------------------------------------------------------

void Session::start_script(const std::string& path) {
    const auto found = programs_.find(path);
    if (found == programs_.end()) {
        runtime_error(std::format("script \"{}\" is not compiled", path));
        return;
    }
    frames_.clear();
    frames_.push_back(ScriptFrame{found->second, 0});
    script_active_ = true;
    script_start_path_ = path;
    state_ = SessionState::Explore;
    run_script();
}

void Session::end_script() {
    frames_.clear();
    script_active_ = false;
    if (state_ == SessionState::Dialogue || state_ == SessionState::Choice ||
        state_ == SessionState::Wait || state_ == SessionState::Battle ||
        state_ == SessionState::CommandOutput) {
        state_ = SessionState::Explore;
    }
}

bool Session::runtime_error(std::string_view message) {
    push_toast(std::format("Script error: {}", message));
    frames_.clear();
    script_active_ = false;
    if (state_ == SessionState::Wait) {
        state_ = SessionState::Explore;
    }
    return false;
}

script::Value Session::eval(const script::ExprPtr& expression) const {
    if (!expression) {
        return script::Value::number_value(0);
    }
    return script::evaluate(*expression, *this);
}

std::string Session::render_text(const script::TextTemplate& text) const {
    return text.render(*this);
}

void Session::run_script() {
    script_yielded_ = false;
    int guard = 0;
    while (script_active_ && !script_yielded_) {
        if (frames_.empty()) {
            end_script();
            break;
        }
        const script::ProgramPtr program = frames_.back().program;
        const std::size_t pc = frames_.back().pc;
        if (pc >= program->code.size()) {
            frames_.pop_back();
            if (frames_.empty()) {
                end_script();
            }
            continue;
        }
        const script::Instruction& instruction = program->code[pc];
        frames_.back().pc = pc + 1;
        if (!execute(instruction)) {
            break;
        }
        if (++guard > 200000) {
            runtime_error("script executed too many instructions");
            break;
        }
    }
}

bool Session::execute(const script::Instruction& instruction) {
    switch (instruction.op) {
    case script::Op::Say: {
        dialogue_.speaker = instruction.speaker;
        dialogue_.rendered = render_text(instruction.text);
        dialogue_.total_chars = utf8_decode(dialogue_.rendered).size();
        dialogue_.visible =
            config_.instant_text ? static_cast<double>(dialogue_.total_chars)
                                 : 0.0;
        state_ = SessionState::Dialogue;
        script_yielded_ = true;
        return true;
    }
    case script::Op::Choice: {
        choice_.prompt = render_text(instruction.prompt);
        choice_.options = instruction.options;
        choice_.selected = 0;
        state_ = SessionState::Choice;
        script_yielded_ = true;
        return true;
    }
    case script::Op::Jump: {
        const auto label = frames_.back().program->labels.find(instruction.target);
        if (label == frames_.back().program->labels.end()) {
            return runtime_error(
                std::format("missing label \"{}\"", instruction.target));
        }
        frames_.back().pc = static_cast<std::size_t>(label->second);
        return true;
    }
    case script::Op::Call: {
        const auto found = programs_.find(instruction.target);
        if (found == programs_.end()) {
            return runtime_error(
                std::format("script \"{}\" is not compiled",
                            instruction.target));
        }
        frames_.push_back(ScriptFrame{found->second, 0});
        return true;
    }
    case script::Op::Return:
        frames_.pop_back();
        if (frames_.empty()) {
            end_script();
        }
        return true;
    case script::Op::Set:
        set_variable(instruction.target, eval(instruction.expression));
        return true;
    case script::Op::Give: {
        int count = 1;
        if (instruction.expression) {
            count = static_cast<int>(eval(instruction.expression).as_number());
        }
        add_item(instruction.target, std::max(0, count));
        return true;
    }
    case script::Op::Take: {
        int count = 1;
        if (instruction.expression) {
            count = static_cast<int>(eval(instruction.expression).as_number());
        }
        remove_item(instruction.target, std::max(0, count));
        return true;
    }
    case script::Op::Heal: {
        const int amount = static_cast<int>(eval(instruction.expression).as_number());
        player_.hp = std::clamp(player_.hp + amount, 0, player_.max_hp);
        return true;
    }
    case script::Op::Restore: {
        const int amount = static_cast<int>(eval(instruction.expression).as_number());
        player_.mp = std::clamp(player_.mp + amount, 0, player_.max_mp);
        return true;
    }
    case script::Op::Wait: {
        if (config_.instant_text) {
            return true;
        }
        const int wait = static_cast<int>(eval(instruction.expression).as_number());
        if (wait <= 0) {
            return true;
        }
        wait_remaining_ms_ = wait;
        state_ = SessionState::Wait;
        script_yielded_ = true;
        return true;
    }
    case script::Op::Warp:
        enter_map(instruction.target, instruction.number, instruction.number2,
                  instruction.facing, false);
        return true;
    case script::Op::Music:
        if (instruction.target == "stop") {
            queue_stop_music();
        } else {
            queue_music(instruction.target);
        }
        return true;
    case script::Op::Battle: {
        const EnemyDef* enemy = package_->find_enemy(instruction.target);
        if (!enemy) {
            return runtime_error(
                std::format("unknown enemy \"{}\"", instruction.target));
        }
        start_battle(*enemy);
        return true;
    }
    case script::Op::EndGame: {
        ending_.message = instruction.text.segments.empty()
                              ? "The End."
                              : render_text(instruction.text);
        frames_.clear();
        script_active_ = false;
        state_ = SessionState::Ending;
        script_yielded_ = true;
        return true;
    }
    case script::Op::Notify:
        push_toast(render_text(instruction.text));
        return true;
    case script::Op::Exec:
        perform_exec(render_text(instruction.command));
        return true;
    case script::Op::ReadFile:
        perform_read_file(render_text(instruction.path),
                          instruction.read_target);
        return true;
    case script::Op::WriteFile:
        perform_write_file(render_text(instruction.path),
                           render_text(instruction.content));
        return true;
    case script::Op::IfFalse:
        if (!script::truthy(eval(instruction.expression))) {
            frames_.back().pc =
                static_cast<std::size_t>(instruction.jump_target);
        }
        return true;
    case script::Op::Goto:
        frames_.back().pc = static_cast<std::size_t>(instruction.jump_target);
        return true;
    }
    return true;
}

void Session::advance_dialogue() {
    if (!script_active_) {
        state_ = SessionState::Explore;
        return;
    }
    state_ = SessionState::Explore;
    run_script();
}

void Session::reveal_dialogue() {
    dialogue_.visible = static_cast<double>(dialogue_.total_chars);
}

void Session::action_dialogue(Action action) {
    if (action != Action::Confirm) {
        return;
    }
    if (dialogue_.visible < static_cast<double>(dialogue_.total_chars)) {
        reveal_dialogue();
        return;
    }
    advance_dialogue();
}

void Session::choose_option(int index) {
    if (choice_.options.empty()) {
        state_ = SessionState::Explore;
        run_script();
        return;
    }
    index = wrap_index(index, static_cast<int>(choice_.options.size()));
    const std::string target = choice_.options[static_cast<std::size_t>(index)].target;
    if (frames_.empty()) {
        end_script();
        return;
    }
    const auto label = frames_.back().program->labels.find(target);
    if (label == frames_.back().program->labels.end()) {
        runtime_error(std::format("choice target \"{}\" is missing", target));
        return;
    }
    frames_.back().pc = static_cast<std::size_t>(label->second);
    state_ = SessionState::Explore;
    run_script();
}

void Session::action_choice(Action action) {
    const int count = static_cast<int>(choice_.options.size());
    switch (action) {
    case Action::Up:
        choice_.selected = wrap_index(choice_.selected - 1, std::max(count, 1));
        break;
    case Action::Down:
        choice_.selected = wrap_index(choice_.selected + 1, std::max(count, 1));
        break;
    case Action::Confirm:
        choose_option(choice_.selected);
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------------------
// Battles
// ---------------------------------------------------------------------------

void Session::start_battle(const EnemyDef& enemy) {
    battle_ = BattleData{};
    battle_.enemy = &enemy;
    battle_.enemy_hp = enemy.hp;
    battle_.log.push_back(std::format("{} blocks your path!", enemy.name));
    battle_.phase = BattleData::Phase::PlayerTurn;
    music_before_battle_ = current_music_;
    if (package_->find_music("battle") && package_->music_data("battle")) {
        queue_music("battle");
    }
    state_ = SessionState::Battle;
    script_yielded_ = true;
}

void Session::battle_victory() {
    battle_.phase = BattleData::Phase::Victory;
    const EnemyDef& enemy = *battle_.enemy;
    battle_.log.push_back(std::format("{} is defeated!", enemy.name));
    player_.xp += enemy.xp;
    player_.gold += enemy.gold;
    if (enemy.xp > 0) {
        battle_.log.push_back(std::format("Gained {} XP.", enemy.xp));
    }
    if (enemy.gold > 0) {
        battle_.log.push_back(std::format("Found {} gold.", enemy.gold));
    }
    for (const auto& drop : enemy.drops) {
        std::uniform_real_distribution<double> chance(0.0, 1.0);
        if (chance(rng_) <= drop.chance) {
            add_item(drop.item, 1);
            if (const ItemDef* item = package_->find_item(drop.item)) {
                battle_.log.push_back(
                    std::format("Obtained {}!", item->name));
            }
        }
    }
    while (player_.xp >= player_.level * 20 && player_.level < 99) {
        player_.xp -= player_.level * 20;
        ++player_.level;
        player_.max_hp += 8;
        player_.max_mp += 4;
        player_.atk += 2;
        player_.def += 1;
        player_.hp = player_.max_hp;
        player_.mp = player_.max_mp;
        battle_.log.push_back(
            std::format("Level up! You are now level {}.", player_.level));
    }
}

void Session::battle_player_attack() {
    if (!battle_.enemy) {
        return;
    }
    int damage = player_.atk * 2 - battle_.enemy->def +
                 random_between(rng_, -1, 2);
    damage = std::max(1, damage);
    battle_.enemy_hp -= damage;
    battle_.log.push_back(
        std::format("You strike {} for {} damage.", battle_.enemy->name,
                    damage));
    if (battle_.enemy_hp <= 0) {
        battle_.enemy_hp = 0;
        battle_victory();
        return;
    }
    battle_enemy_turn(false);
}

void Session::battle_defend() {
    battle_.log.push_back("You raise your guard.");
    battle_enemy_turn(true);
}

void Session::battle_enemy_turn(bool player_defending) {
    if (!battle_.enemy) {
        return;
    }
    int damage =
        battle_.enemy->atk * 2 - player_.def + random_between(rng_, -1, 1);
    damage = std::max(1, damage);
    if (player_defending) {
        damage = std::max(1, (damage + 1) / 2);
        battle_.log.push_back("You absorb part of the blow.");
    }
    player_.hp = std::max(0, player_.hp - damage);
    battle_.log.push_back(
        std::format("{} hits you for {} damage.", battle_.enemy->name, damage));
    if (player_.hp <= 0) {
        battle_.log.push_back("You collapse...");
        battle_.phase = BattleData::Phase::Defeat;
    }
}

void Session::battle_use_item(std::size_t index) {
    const auto items = inventory_list();
    if (index >= items.size()) {
        return;
    }
    const ItemDef& item = *items[index].first;
    if (item.kind == ItemDef::Kind::Heal) {
        player_.hp = std::clamp(player_.hp + item.amount, 0, player_.max_hp);
        battle_.log.push_back(std::format("You use {} and recover HP.", item.name));
    } else if (item.kind == ItemDef::Kind::Mana) {
        player_.mp = std::clamp(player_.mp + item.amount, 0, player_.max_mp);
        battle_.log.push_back(std::format("You use {} and recover MP.", item.name));
    } else {
        battle_.log.push_back("That item cannot be used.");
        return;
    }
    remove_item(item.id, 1);
    battle_.item_menu = false;
    battle_enemy_turn(false);
}

void Session::battle_flee() {
    std::uniform_int_distribution<int> chance(0, 1);
    if (chance(rng_) == 0) {
        battle_.log.push_back("You slip away from the fight.");
        battle_.phase = BattleData::Phase::Fled;
        return;
    }
    battle_.log.push_back("You failed to flee!");
    battle_enemy_turn(false);
}

void Session::action_battle(Action action) {
    battle_action(action);
}

void Session::battle_action(Action action) {
    if (!battle_.enemy) {
        finish_battle();
        return;
    }
    if (battle_.phase != BattleData::Phase::PlayerTurn) {
        if (action == Action::Confirm) {
            finish_battle();
        }
        return;
    }
    if (battle_.item_menu) {
        const auto items = inventory_list();
        const int count = static_cast<int>(items.size());
        switch (action) {
        case Action::Up:
            battle_.item_index =
                wrap_index(battle_.item_index - 1, std::max(count, 1));
            break;
        case Action::Down:
            battle_.item_index =
                wrap_index(battle_.item_index + 1, std::max(count, 1));
            break;
        case Action::Confirm:
            if (count == 0) {
                battle_.item_menu = false;
            } else {
                battle_use_item(
                    static_cast<std::size_t>(battle_.item_index));
            }
            break;
        case Action::Menu:
        case Action::Cancel:
            battle_.item_menu = false;
            break;
        default:
            break;
        }
        return;
    }
    switch (action) {
    case Action::Up:
        battle_.menu_index = wrap_index(battle_.menu_index - 1, 4);
        break;
    case Action::Down:
        battle_.menu_index = wrap_index(battle_.menu_index + 1, 4);
        break;
    case Action::Confirm:
        switch (battle_.menu_index) {
        case 0:
            battle_player_attack();
            break;
        case 1:
            battle_defend();
            break;
        case 2: {
            const auto items = inventory_list();
            if (items.empty()) {
                push_toast("You have no usable items.");
            } else {
                battle_.item_menu = true;
                battle_.item_index = 0;
            }
            break;
        }
        case 3:
            battle_flee();
            break;
        }
        break;
    default:
        break;
    }
}

void Session::finish_battle() {
    last_battle_result_ = battle_.phase == BattleData::Phase::Victory ? "win"
                          : battle_.phase == BattleData::Phase::Defeat
                              ? "defeat"
                              : "flee";
    battle_ = BattleData{};
    state_ = SessionState::Explore;
    if (!music_before_battle_.empty()) {
        queue_music(music_before_battle_);
    } else if (!map_->music.empty()) {
        queue_music(map_->music);
    } else {
        queue_stop_music();
    }
    music_before_battle_.clear();
    if (script_active_) {
        run_script();
    }
}

// ---------------------------------------------------------------------------
// Danger zone
// ---------------------------------------------------------------------------

void Session::perform_exec(const std::string& command) {
    OutputData data;
    data.command = command;
    if (!config_.trust.exec) {
        data.blocked = true;
        data.exit_code = -1;
        data.text =
            "Blocked: this scenario was not granted the 'exec' permission.\n"
            "Restart the scenario and allow dangerous permissions, or launch "
            "the engine with --trust.";
        exec_exit_ = -1;
        output_ = std::move(data);
        state_ = SessionState::CommandOutput;
        script_yielded_ = true;
        return;
    }
    const CommandResult result = run_shell_command(command);
    data.exit_code = result.exit_code;
    data.text = result.output;
    if (data.text.empty()) {
        data.text = "(no output)";
    }
    exec_exit_ = result.exit_code;
    output_ = std::move(data);
    state_ = SessionState::CommandOutput;
    script_yielded_ = true;
}

void Session::perform_read_file(const std::string& path,
                                const std::string& target) {
    fs_ok_ = false;
    if (!(config_.trust.files_read || config_.trust.files_write)) {
        set_variable(target, script::Value::string_value({}));
        push_toast("read_file blocked by permissions.");
        return;
    }
    const auto content = read_text_file_limited(path, 256 * 1024);
    if (!content) {
        set_variable(target, script::Value::string_value({}));
        push_toast(std::format("read_file failed: {}", content.error()));
        return;
    }
    set_variable(target, script::Value::string_value(*content));
    fs_ok_ = true;
}

void Session::perform_write_file(const std::string& path,
                                 const std::string& content) {
    fs_ok_ = false;
    if (!config_.trust.files_write) {
        push_toast("write_file blocked by permissions.");
        return;
    }
    const auto written = write_text_file(path, content);
    if (!written) {
        push_toast(std::format("write_file failed: {}", written.error()));
        return;
    }
    fs_ok_ = true;
}

// ---------------------------------------------------------------------------
// Variables
// ---------------------------------------------------------------------------

script::Value Session::get_variable(std::string_view path) const {
    auto stat = [&](std::string_view name) -> std::optional<script::Value> {
        if (name == "hp") {
            return script::Value::number_value(player_.hp);
        }
        if (name == "max_hp") {
            return script::Value::number_value(player_.max_hp);
        }
        if (name == "mp") {
            return script::Value::number_value(player_.mp);
        }
        if (name == "max_mp") {
            return script::Value::number_value(player_.max_mp);
        }
        if (name == "atk") {
            return script::Value::number_value(player_.atk);
        }
        if (name == "def") {
            return script::Value::number_value(player_.def);
        }
        if (name == "gold") {
            return script::Value::number_value(player_.gold);
        }
        if (name == "level") {
            return script::Value::number_value(player_.level);
        }
        if (name == "xp") {
            return script::Value::number_value(player_.xp);
        }
        if (name == "name") {
            return script::Value::string_value(player_.name);
        }
        return std::nullopt;
    };
    if (path == "map") {
        return script::Value::string_value(map_ ? map_->id : std::string());
    }
    if (path == "x") {
        return script::Value::number_value(px_);
    }
    if (path == "y") {
        return script::Value::number_value(py_);
    }
    if (path == "os") {
        return script::Value::string_value(kPlatform);
    }
    if (path == "battle.result") {
        return script::Value::string_value(last_battle_result_);
    }
    if (path == "exec.exit") {
        return script::Value::number_value(exec_exit_);
    }
    if (path == "fs.ok") {
        return script::Value::bool_value(fs_ok_);
    }
    if (const auto value = stat(path)) {
        return *value;
    }
    if (path.starts_with("player.")) {
        if (const auto value = stat(path.substr(7))) {
            return *value;
        }
    }
    if (path.starts_with("flag.")) {
        const auto found = flags_.find(path.substr(5));
        return found == flags_.end() ? script::Value::number_value(0)
                                     : found->second;
    }
    if (path.starts_with("var.")) {
        const auto found = vars_.find(path.substr(4));
        return found == vars_.end() ? script::Value::number_value(0)
                                    : found->second;
    }
    return script::Value::number_value(0);
}

void Session::set_variable(std::string_view path,
                           const script::Value& value) {
    auto set_stat = [&](std::string_view name) -> bool {
        const std::int64_t number = value.as_number();
        if (name == "hp") {
            player_.hp = std::clamp(static_cast<int>(number), 0, player_.max_hp);
            return true;
        }
        if (name == "mp") {
            player_.mp = std::clamp(static_cast<int>(number), 0, player_.max_mp);
            return true;
        }
        if (name == "gold") {
            player_.gold = std::clamp(static_cast<int>(number), 0, 9999999);
            return true;
        }
        if (name == "atk") {
            player_.atk = std::clamp(static_cast<int>(number), 0, 9999);
            return true;
        }
        if (name == "def") {
            player_.def = std::clamp(static_cast<int>(number), 0, 9999);
            return true;
        }
        if (name == "level") {
            player_.level = std::clamp(static_cast<int>(number), 1, 99);
            return true;
        }
        if (name == "xp") {
            player_.xp = std::clamp(static_cast<int>(number), 0, 9999999);
            return true;
        }
        if (name == "name") {
            player_.name = value.to_text();
            return true;
        }
        return false;
    };
    if (path.starts_with("player.")) {
        if (set_stat(path.substr(7))) {
            return;
        }
    }
    if (set_stat(path)) {
        return;
    }
    if (path.starts_with("flag.")) {
        flags_[std::string(path.substr(5))] = value;
        return;
    }
    if (path.starts_with("var.")) {
        vars_[std::string(path.substr(4))] = value;
    }
}

void Session::clamp_player() {
    player_.max_hp = std::max(1, player_.max_hp);
    player_.max_mp = std::max(0, player_.max_mp);
    player_.hp = std::clamp(player_.hp, 0, player_.max_hp);
    player_.mp = std::clamp(player_.mp, 0, player_.max_mp);
    player_.level = std::clamp(player_.level, 1, 99);
    player_.gold = std::max(0, player_.gold);
    player_.xp = std::max(0, player_.xp);
}

// ---------------------------------------------------------------------------
// Inventory
// ---------------------------------------------------------------------------

int Session::add_item(std::string_view item_id, int count) {
    if (count <= 0) {
        return 0;
    }
    int& held = inventory_[std::string(item_id)];
    const int added = std::min(count, 9999 - held);
    held += added;
    return added;
}

int Session::remove_item(std::string_view item_id, int count) {
    const auto found = inventory_.find(item_id);
    if (found == inventory_.end() || count <= 0) {
        return 0;
    }
    const int removed = std::min(found->second, count);
    found->second -= removed;
    if (found->second <= 0) {
        inventory_.erase(found);
    }
    return removed;
}

std::vector<std::pair<const ItemDef*, int>> Session::inventory_list() const {
    std::vector<std::pair<const ItemDef*, int>> result;
    for (const auto& item : package_->manifest().items) {
        const auto found = inventory_.find(item.id);
        if (found != inventory_.end() && found->second > 0) {
            result.emplace_back(&item, found->second);
        }
    }
    return result;
}

bool Session::use_item(std::size_t inventory_index) {
    const auto items = inventory_list();
    if (inventory_index >= items.size()) {
        return false;
    }
    const ItemDef& item = *items[inventory_index].first;
    if (item.kind == ItemDef::Kind::Heal) {
        player_.hp = std::clamp(player_.hp + item.amount, 0, player_.max_hp);
        remove_item(item.id, 1);
        push_toast(std::format("Used {} (+{} HP).", item.name, item.amount));
        return true;
    }
    if (item.kind == ItemDef::Kind::Mana) {
        player_.mp = std::clamp(player_.mp + item.amount, 0, player_.max_mp);
        remove_item(item.id, 1);
        push_toast(std::format("Used {} (+{} MP).", item.name, item.amount));
        return true;
    }
    push_toast("That item cannot be used.");
    return false;
}

// ---------------------------------------------------------------------------
// Save / load
// ---------------------------------------------------------------------------

bool Session::save_game(int slot) {
    if (script_active_) {
        push_toast("You cannot save right now.");
        return false;
    }
    const auto written = store_.save(slot, build_save_json());
    if (!written) {
        push_toast(std::format("Save failed: {}", written.error()));
        return false;
    }
    refresh_slots();
    push_toast(std::format("Saved to slot {}.", slot));
    return true;
}

json::Value Session::build_save_json() const {
    json::Value root = json::Value::make_object();
    root.set("format", json::Value::make_number(1));
    root.set("game_id", json::Value::make_string(package_->game_id()));
    root.set("game_version",
             json::Value::make_string(package_->manifest().version));
    root.set("saved_at", json::Value::make_string(now_iso8601()));
    root.set("location",
             json::Value::make_string(map_ ? map_->name : std::string()));
    root.set("level", json::Value::make_number(player_.level));
    root.set("playtime_ms", json::Value::make_number(playtime_ms_));
    root.set("map", json::Value::make_string(map_ ? map_->id : std::string()));
    root.set("x", json::Value::make_number(px_));
    root.set("y", json::Value::make_number(py_));
    root.set("facing", json::Value::make_string(
                           std::string(facing_name(facing_))));

    json::Value player = json::Value::make_object();
    player.set("name", json::Value::make_string(player_.name));
    player.set("level", json::Value::make_number(player_.level));
    player.set("hp", json::Value::make_number(player_.hp));
    player.set("max_hp", json::Value::make_number(player_.max_hp));
    player.set("mp", json::Value::make_number(player_.mp));
    player.set("max_mp", json::Value::make_number(player_.max_mp));
    player.set("atk", json::Value::make_number(player_.atk));
    player.set("def", json::Value::make_number(player_.def));
    player.set("gold", json::Value::make_number(player_.gold));
    player.set("xp", json::Value::make_number(player_.xp));
    root.set("player", std::move(player));

    json::Value inventory = json::Value::make_array();
    for (const auto& [item_id, count] : inventory_) {
        if (count <= 0) {
            continue;
        }
        json::Value entry = json::Value::make_object();
        entry.set("item", json::Value::make_string(item_id));
        entry.set("count", json::Value::make_number(count));
        inventory.push(std::move(entry));
    }
    root.set("inventory", std::move(inventory));

    json::Value flags = json::Value::make_array();
    for (const auto& [key, value] : flags_) {
        json::Value entry = json::Value::make_object();
        entry.set("key", json::Value::make_string(key));
        entry.set("value", value_to_json(value));
        flags.push(std::move(entry));
    }
    root.set("flags", std::move(flags));

    json::Value triggers = json::Value::make_array();
    for (const auto& trigger : fired_triggers_) {
        triggers.push(json::Value::make_string(trigger));
    }
    root.set("fired_triggers", std::move(triggers));
    return root;
}

std::expected<void, std::string> Session::apply_save_json(
    const json::Value& root) {
    if (!root.is_object()) {
        return std::unexpected("save file is not a JSON object");
    }
    const json::Value* format = root.find("format");
    if (!format || !format->is_number() || format->as_int(0) != 1) {
        return std::unexpected("unsupported save format");
    }
    const json::Value* game_id = root.find("game_id");
    if (!game_id || !game_id->is_string() ||
        game_id->as_string() != package_->game_id()) {
        return std::unexpected("save belongs to a different scenario");
    }
    const json::Value* version = root.find("game_version");
    if (version && version->is_string() &&
        !package_->manifest().version.empty() &&
        version->as_string() != package_->manifest().version) {
        return std::unexpected(
            "save was created for a different scenario version");
    }
    const json::Value* map_id = root.find("map");
    if (!map_id || !map_id->is_string()) {
        return std::unexpected("save is missing its map");
    }
    const MapDef* map = package_->find_map(map_id->as_string());
    if (!map) {
        return std::unexpected("save references an unknown map");
    }
    const json::Value* x_value = root.find("x");
    const json::Value* y_value = root.find("y");
    if (!x_value || !y_value || !x_value->is_number() || !y_value->is_number()) {
        return std::unexpected("save is missing its position");
    }
    const int x = static_cast<int>(x_value->as_int(0));
    const int y = static_cast<int>(y_value->as_int(0));
    if (!map->in_bounds(x, y) || !map->walkable(x, y)) {
        return std::unexpected("save position is not walkable");
    }
    Facing facing = Facing::Down;
    if (const json::Value* facing_value = root.find("facing");
        facing_value && facing_value->is_string()) {
        if (const auto parsed = parse_facing(facing_value->as_string())) {
            facing = *parsed;
        }
    }
    const json::Value* player_value = root.find("player");
    if (!player_value || !player_value->is_object()) {
        return std::unexpected("save is missing player data");
    }
    const json::Value* playtime = root.find("playtime_ms");
    const std::int64_t saved_playtime =
        playtime && playtime->is_number() ? playtime->as_int(0) : 0;

    PlayerState player;
    auto read_int = [&](std::string_view key, int& target, int minimum,
                        int maximum) -> bool {
        const json::Value* value = player_value->find(key);
        if (!value || !value->is_number()) {
            return false;
        }
        target = std::clamp(static_cast<int>(value->as_int(target)), minimum,
                            maximum);
        return true;
    };
    const json::Value* name_value = player_value->find("name");
    if (name_value && name_value->is_string()) {
        player.name = std::string(name_value->as_string());
    }
    read_int("level", player.level, 1, 99);
    read_int("max_hp", player.max_hp, 1, 9999);
    read_int("max_mp", player.max_mp, 0, 9999);
    read_int("hp", player.hp, 0, player.max_hp);
    read_int("mp", player.mp, 0, player.max_mp);
    read_int("atk", player.atk, 0, 9999);
    read_int("def", player.def, 0, 9999);
    read_int("gold", player.gold, 0, 9999999);
    read_int("xp", player.xp, 0, 9999999);
    player.glyph = package_->manifest().player.glyph;

    std::map<std::string, int, std::less<>> inventory;
    if (const json::Value* inventory_value = root.find("inventory");
        inventory_value && inventory_value->is_array()) {
        for (std::size_t index = 0; index < inventory_value->size(); ++index) {
            const json::Value& entry = (*inventory_value)[index];
            const json::Value* item_id = entry.find("item");
            const json::Value* count = entry.find("count");
            if (!item_id || !item_id->is_string() || !count ||
                !count->is_number()) {
                return std::unexpected("save has an invalid inventory entry");
            }
            if (!package_->find_item(item_id->as_string())) {
                return std::unexpected(
                    "save references an unknown item");
            }
            const int amount = std::clamp(
                static_cast<int>(count->as_int(0)), 0, 9999);
            if (amount > 0) {
                inventory[std::string(item_id->as_string())] = amount;
            }
        }
    }

    std::map<std::string, script::Value, std::less<>> flags;
    if (const json::Value* flags_value = root.find("flags");
        flags_value && flags_value->is_array()) {
        for (std::size_t index = 0; index < flags_value->size(); ++index) {
            const json::Value& entry = (*flags_value)[index];
            const json::Value* key = entry.find("key");
            const json::Value* value = entry.find("value");
            if (!key || !key->is_string() || !value) {
                return std::unexpected("save has an invalid flag entry");
            }
            flags[std::string(key->as_string())] = json_to_value(*value);
        }
    }

    std::set<std::string, std::less<>> fired;
    if (const json::Value* triggers_value = root.find("fired_triggers");
        triggers_value && triggers_value->is_array()) {
        for (std::size_t index = 0; index < triggers_value->size(); ++index) {
            const json::Value& entry = (*triggers_value)[index];
            if (entry.is_string()) {
                fired.emplace(entry.as_string());
            }
        }
    }

    // Commit.
    player_ = player;
    clamp_player();
    inventory_ = std::move(inventory);
    flags_ = std::move(flags);
    vars_.clear();
    fired_triggers_ = std::move(fired);
    map_ = map;
    px_ = x;
    py_ = y;
    facing_ = facing;
    playtime_ms_ = saved_playtime;
    frames_.clear();
    script_active_ = false;
    dialogue_ = DialogueData{};
    choice_ = ChoiceData{};
    battle_ = BattleData{};
    wait_remaining_ms_ = 0;
    state_ = SessionState::Explore;
    if (!map_->music.empty()) {
        queue_music(map_->music);
    } else {
        queue_stop_music();
    }
    return {};
}

bool Session::load_game(int slot) {
    const auto loaded = store_.load(slot);
    if (!loaded) {
        push_toast(std::format("Load failed: {}", loaded.error()));
        return false;
    }
    const auto applied = apply_save_json(*loaded);
    if (!applied) {
        push_toast(std::format("Load failed: {}", applied.error()));
        return false;
    }
    refresh_slots();
    push_toast(std::format("Loaded slot {}.", slot));
    return true;
}

std::string Session::slot_line(const SaveSlotInfo& info) const {
    if (!info.exists) {
        return std::format("Slot {}  -- empty --", info.slot);
    }
    const std::string location =
        info.location.empty() ? "unknown" : info.location;
    return std::format("Slot {}  {}  Lv {}  {}  {}", info.slot, location,
                       info.level, playtime_text(info.playtime_ms),
                       info.saved_at);
}

// ---------------------------------------------------------------------------
// Music / toasts
// ---------------------------------------------------------------------------

void Session::queue_music(std::string name) {
    current_music_ = name;
    pending_music_ = MusicCommand{MusicCommand::Kind::Play, std::move(name)};
}

void Session::queue_stop_music() {
    current_music_.clear();
    pending_music_ = MusicCommand{MusicCommand::Kind::Stop, {}};
}

void Session::push_toast(std::string text) {
    if (text.empty()) {
        return;
    }
    toasts_.push_back(Toast{std::move(text), 3200});
    if (toasts_.size() > 4) {
        toasts_.erase(toasts_.begin());
    }
}

// ---------------------------------------------------------------------------
// Command output / ending
// ---------------------------------------------------------------------------

void Session::action_output(Action action) {
    switch (action) {
    case Action::Up:
        output_.scroll = std::max(0, output_.scroll - 1);
        break;
    case Action::Down:
        ++output_.scroll;
        break;
    case Action::PageUp:
        output_.scroll = std::max(0, output_.scroll - 8);
        break;
    case Action::PageDown:
        output_.scroll += 8;
        break;
    case Action::Confirm:
    case Action::Cancel:
    case Action::Menu:
        output_ = OutputData{};
        state_ = SessionState::Explore;
        if (script_active_) {
            run_script();
        }
        break;
    default:
        break;
    }
}

void Session::action_ending(Action action) {
    if (action == Action::Confirm || action == Action::Cancel) {
        state_ = SessionState::Title;
        title_index_ = 0;
        refresh_slots();
        if (package_->find_music("title") && package_->music_data("title")) {
            queue_music("title");
        } else {
            queue_stop_music();
        }
    }
}

// ---------------------------------------------------------------------------
// Debug snapshot
// ---------------------------------------------------------------------------

std::string Session::debug_snapshot() const {
    json::Value root = json::Value::make_object();
    root.set("state", json::Value::make_string(state_name()));
    root.set("map", json::Value::make_string(map_ ? map_->id : std::string()));
    root.set("x", json::Value::make_number(px_));
    root.set("y", json::Value::make_number(py_));
    root.set("facing",
             json::Value::make_string(std::string(facing_name(facing_))));
    root.set("playtime_ms", json::Value::make_number(playtime_ms_));
    root.set("script_active", json::Value::make_bool(script_active_));
    root.set("exec_exit", json::Value::make_number(exec_exit_));
    root.set("fs_ok", json::Value::make_bool(fs_ok_));
    if (state_ == SessionState::Dialogue) {
        root.set("dialogue", json::Value::make_string(dialogue_.rendered));
        root.set("dialogue_speaker",
                 json::Value::make_string(dialogue_.speaker));
    }
    root.set("last_battle_result",
             json::Value::make_string(last_battle_result_));
    if (state_ == SessionState::Choice && !choice_.options.empty()) {
        json::Value options = json::Value::make_array();
        for (const auto& option : choice_.options) {
            options.push(json::Value::make_string(option.label));
        }
        root.set("choice_options", std::move(options));
        root.set("choice_selected", json::Value::make_number(choice_.selected));
    }
    if (state_ == SessionState::CommandOutput) {
        root.set("command", json::Value::make_string(output_.command));
        root.set("command_output", json::Value::make_string(output_.text));
        root.set("command_exit", json::Value::make_number(output_.exit_code));
        root.set("command_blocked", json::Value::make_bool(output_.blocked));
    }
    if (state_ == SessionState::Ending) {
        root.set("ending", json::Value::make_string(ending_.message));
    }
    if (!battle_.log.empty()) {
        json::Value log = json::Value::make_array();
        for (const auto& line : battle_.log) {
            log.push(json::Value::make_string(line));
        }
        root.set("battle_log", std::move(log));
        if (battle_.enemy) {
            root.set("battle_enemy",
                     json::Value::make_string(battle_.enemy->id));
            root.set("battle_enemy_hp",
                     json::Value::make_number(battle_.enemy_hp));
        }
    }

    json::Value player = json::Value::make_object();
    player.set("name", json::Value::make_string(player_.name));
    player.set("level", json::Value::make_number(player_.level));
    player.set("hp", json::Value::make_number(player_.hp));
    player.set("max_hp", json::Value::make_number(player_.max_hp));
    player.set("mp", json::Value::make_number(player_.mp));
    player.set("max_mp", json::Value::make_number(player_.max_mp));
    player.set("atk", json::Value::make_number(player_.atk));
    player.set("def", json::Value::make_number(player_.def));
    player.set("gold", json::Value::make_number(player_.gold));
    player.set("xp", json::Value::make_number(player_.xp));
    root.set("player", std::move(player));

    json::Value inventory = json::Value::make_object();
    for (const auto& [item_id, count] : inventory_) {
        inventory.set(item_id, json::Value::make_number(count));
    }
    root.set("inventory", std::move(inventory));

    json::Value flags = json::Value::make_object();
    for (const auto& [key, value] : flags_) {
        flags.set(key, value_to_json(value));
    }
    root.set("flags", std::move(flags));

    json::Value toasts = json::Value::make_array();
    for (const auto& toast : toasts_) {
        toasts.push(json::Value::make_string(toast.text));
    }
    root.set("toasts", std::move(toasts));
    root.set("music", json::Value::make_string(current_music_));
    return json::dump_compact(root);
}

} // namespace gf::game
