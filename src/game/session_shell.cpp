// GlyphForge 1.1 - dangerous scenario actions: shell, file IO, output panel.
#include "session.hpp"

#include "core/lang.hpp"
#include "core/utf8.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace gf::game {
namespace {

constexpr std::size_t kMaxExecOutput = 64 * 1024;
constexpr int kExecTimeoutMs = 30000;

struct CommandResult {
    std::string output;
    int exit_code = -1;
    bool timed_out = false;
};

std::string sanitize_output(std::string_view raw) {
    return utf8_encode(utf8_decode(raw));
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

// Command output from cmd.exe/foreign programs is usually UTF-8 on modern
// consoles but may be in the system OEM code page on non-English Windows.
std::string decode_native_output(std::string_view raw) {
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
                std::string decoded(static_cast<std::size_t>(utf8_length),
                                    '\0');
                WideCharToMultiByte(CP_UTF8, 0, wide.data(), wide_length,
                                    decoded.data(), utf8_length, nullptr,
                                    nullptr);
                return decoded;
            }
        }
    }
    return sanitize_output(raw);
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

    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags =
            JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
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
            if (ReadFile(read_pipe, buffer, to_read, &read, nullptr) &&
                read > 0) {
                if (result.output.size() < kMaxExecOutput) {
                    const std::size_t room =
                        kMaxExecOutput - result.output.size();
                    result.output.append(
                        buffer, std::min<std::size_t>(room, read));
                }
                continue;
            }
        }
        DWORD exit_code = STILL_ACTIVE;
        GetExitCodeProcess(process.hProcess, &exit_code);
        if (exit_code != STILL_ACTIVE) {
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
        const auto elapsed =
            std::chrono::duration_cast<std::chrono::milliseconds>(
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
        result.output += gf::tr("shell.timeout_note");
    }
    result.output = decode_native_output(result.output);
    return result;
}

#else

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
        const auto elapsed =
            std::chrono::duration_cast<std::chrono::milliseconds>(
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
            if (ready > 0 &&
                (descriptor.revents &
                 (POLLIN | POLLHUP | POLLERR | POLLNVAL))) {
                char buffer[4096];
                const ssize_t bytes =
                    ::read(pipe_fds[0], buffer, sizeof(buffer));
                if (bytes > 0) {
                    if (result.output.size() < kMaxExecOutput) {
                        const std::size_t room =
                            kMaxExecOutput - result.output.size();
                        result.output.append(
                            buffer, std::min<std::size_t>(
                                        room, static_cast<std::size_t>(bytes)));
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
                                        room, static_cast<std::size_t>(bytes)));
                    }
                }
                close_pipe();
            }
            result.exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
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
        result.output += gf::tr("shell.timeout_note");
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
        return std::unexpected(
            std::format("{} is not a regular file", path.string()));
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
        return std::unexpected(std::format("cannot open {}", path.string()));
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

} // namespace

void Session::perform_exec(const std::string& command) {
    OutputData data;
    data.command = command;
    if (!config_.trust.exec) {
        data.blocked = true;
        data.exit_code = -1;
        data.text = gf::tr("shell.exec_blocked");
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
        data.text = gf::tr("shell.no_output");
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
        push_toast(gf::tr("shell.read_blocked"));
        return;
    }
    const auto content = read_text_file_limited(path, 256 * 1024);
    if (!content) {
        set_variable(target, script::Value::string_value({}));
        push_toast(gf::trf("shell.read_failed", content.error()));
        return;
    }
    set_variable(target, script::Value::string_value(*content));
    fs_ok_ = true;
}

void Session::perform_write_file(const std::string& path,
                                 const std::string& content) {
    fs_ok_ = false;
    if (!config_.trust.files_write) {
        push_toast(gf::tr("shell.write_blocked"));
        return;
    }
    const auto written = write_text_file(path, content);
    if (!written) {
        push_toast(gf::trf("shell.write_failed", written.error()));
        return;
    }
    fs_ok_ = true;
}

} // namespace gf::game
