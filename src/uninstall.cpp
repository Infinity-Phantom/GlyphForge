// GlyphForge - per-user GUI uninstaller (no console).
//
// Removes what src/setup.cpp created: the Start Menu and Desktop shortcuts, the
// per-user uninstall registry entry and the installation directory. It requires
// a confirmation first. A running executable cannot delete its own file, so
// when the uninstaller lives inside the install directory it copies itself to
// %TEMP%, relaunches that copy with --cleanup and lets the copy remove the
// directory after this process exits.
//
// Build (MinGW, Win32 GUI subsystem):
//   windres src/resources/uninstall.rc -Iassets -O coff -o build/uninstall_res.o
//   g++ -std=c++23 -O2 -Wall -Wextra -Isrc -mwindows -static
//       src/uninstall.cpp build/uninstall_res.o
//       -o build/GlyphForgeUninstall.exe -lole32 -luuid -lshell32 -ladvapi32

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shlobj.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;

constexpr wchar_t kWindowTitle[] = L"GlyphForge Uninstaller";
constexpr wchar_t kProductName[] = L"GlyphForge";
constexpr wchar_t kUninstallKey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\GlyphForge";
constexpr wchar_t kShortcutName[] = L"GlyphForge.lnk";

void show_message(const std::wstring& text, UINT flags) {
    ::MessageBoxW(nullptr, text.c_str(), kWindowTitle,
                  flags | MB_SETFOREGROUND);
}

bool read_self_path(fs::path& path) {
    std::vector<wchar_t> buffer(32768, L'\0');
    const DWORD length = ::GetModuleFileNameW(
        nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (length == 0 || length >= buffer.size()) {
        return false;
    }
    path = fs::path(std::wstring(buffer.data(), length));
    return true;
}

std::wstring known_folder(REFKNOWNFOLDERID id) {
    PWSTR raw = nullptr;
    std::wstring result;
    if (SUCCEEDED(::SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &raw)) &&
        raw != nullptr) {
        result.assign(raw);
    }
    if (raw != nullptr) {
        ::CoTaskMemFree(raw);
    }
    return result;
}

bool equal_ignore_case(std::wstring_view left, std::wstring_view right) {
    if (left.size() != right.size()) {
        return false;
    }
    if (left.empty()) {
        return true;
    }
    return ::CompareStringOrdinal(left.data(), static_cast<int>(left.size()),
                                  right.data(), static_cast<int>(right.size()),
                                  TRUE) == CSTR_EQUAL;
}

// True when `path` is a strict descendant of `base` (component-wise, Windows
// path semantics: case-insensitive).
bool is_within(const fs::path& base, const fs::path& path) {
    const fs::path normalized_base = base.lexically_normal();
    const fs::path normalized_path = path.lexically_normal();
    auto path_iterator = normalized_path.begin();
    for (auto base_iterator = normalized_base.begin();
         base_iterator != normalized_base.end(); ++base_iterator) {
        if (path_iterator == normalized_path.end()) {
            return false;
        }
        if (!equal_ignore_case(base_iterator->native(),
                               path_iterator->native())) {
            return false;
        }
        ++path_iterator;
    }
    return path_iterator != normalized_path.end();
}

bool same_path_ignore_case(const fs::path& left, const fs::path& right) {
    const fs::path normalized_left = left.lexically_normal();
    const fs::path normalized_right = right.lexically_normal();
    return equal_ignore_case(normalized_left.native(),
                             normalized_right.native());
}

// Guard against ever deleting anything that is not a per-user GlyphForge
// directory: the path must be absolute, its last component must be
// "GlyphForge" and it must be at least two levels below %LOCALAPPDATA%.
bool is_safe_install_dir(const fs::path& directory) {
    if (!directory.is_absolute()) {
        return false;
    }
    if (!equal_ignore_case(directory.filename().native(), kProductName)) {
        return false;
    }
    const std::wstring local_app_data = known_folder(FOLDERID_LocalAppData);
    if (local_app_data.empty()) {
        return false;
    }
    const fs::path base(local_app_data);
    if (!is_within(base, directory)) {
        return false;
    }
    const fs::path normalized_base = base.lexically_normal();
    const fs::path normalized_directory = directory.lexically_normal();
    const auto base_count =
        std::distance(normalized_base.begin(), normalized_base.end());
    const auto directory_count = std::distance(normalized_directory.begin(),
                                               normalized_directory.end());
    return directory_count >= base_count + 2;
}

std::wstring read_registry_string(const wchar_t* value_name) {
    HKEY key = nullptr;
    if (::RegOpenKeyExW(HKEY_CURRENT_USER, kUninstallKey, 0, KEY_QUERY_VALUE,
                        &key) != ERROR_SUCCESS) {
        return {};
    }
    std::wstring result;
    DWORD type = 0;
    DWORD size = 0;
    if (::RegQueryValueExW(key, value_name, nullptr, &type, nullptr, &size) ==
            ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ) && size > 0) {
        std::vector<wchar_t> buffer(
            static_cast<std::size_t>(size) / sizeof(wchar_t) + 1, L'\0');
        if (::RegQueryValueExW(key, value_name, nullptr, &type,
                               reinterpret_cast<BYTE*>(buffer.data()),
                               &size) == ERROR_SUCCESS) {
            result.assign(buffer.data());
        }
    }
    ::RegCloseKey(key);
    return result;
}

bool delete_uninstall_registry() {
    const LSTATUS status = ::RegDeleteTreeW(HKEY_CURRENT_USER, kUninstallKey);
    return status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND;
}

// Removes the Start Menu/Desktop shortcuts created by the setup stub. Missing
// shortcuts are not an error.
bool remove_shortcuts(std::wstring& warnings) {
    bool ok = true;
    for (const GUID& folder_id : {FOLDERID_Desktop, FOLDERID_Programs}) {
        const std::wstring folder = known_folder(folder_id);
        if (folder.empty()) {
            continue;
        }
        std::error_code error;
        fs::remove(fs::path(folder) / kShortcutName, error);
        if (error) {
            ok = false;
            warnings += L"\n- could not remove shortcut: " +
                        (fs::path(folder) / kShortcutName).wstring() + L" (" +
                        fs::path(error.message()).wstring() + L")";
        }
    }
    return ok;
}

// Parses `"<exe>" --cleanup "<install dir>" <parent pid>` from the real
// (Unicode) command line. Only used by the temp copy launched by
// spawn_cleanup().
bool parse_cleanup_arguments(std::wstring& directory, DWORD& parent_pid) {
    const std::wstring command = ::GetCommandLineW();
    const std::size_t marker = command.find(L"--cleanup");
    if (marker == std::wstring::npos) {
        return false;
    }
    std::size_t position = marker + 9; // length of "--cleanup"
    auto skip_spaces = [&] {
        while (position < command.size() && command[position] == L' ') {
            ++position;
        }
    };
    skip_spaces();
    if (position >= command.size()) {
        return false;
    }
    if (command[position] == L'"') {
        const std::size_t end = command.find(L'"', position + 1);
        if (end == std::wstring::npos) {
            return false;
        }
        directory = command.substr(position + 1, end - position - 1);
        position = end + 1;
    } else {
        const std::size_t end = command.find(L' ', position);
        directory = command.substr(position, end == std::wstring::npos
                                                   ? std::wstring::npos
                                                   : end - position);
        position = end == std::wstring::npos ? command.size() : end;
    }
    skip_spaces();
    std::uint64_t pid = 0;
    bool has_digits = false;
    while (position < command.size() && command[position] >= L'0' &&
           command[position] <= L'9') {
        pid = pid * 10 + static_cast<std::uint64_t>(command[position] - L'0');
        has_digits = true;
        ++position;
    }
    if (!has_digits || pid > 0xFFFFFFFFull) {
        return false;
    }
    parent_pid = static_cast<DWORD>(pid);
    return !directory.empty();
}

// Recursively deletes the installation directory. Called from the temp copy,
// which is not inside the directory and waits for the original uninstaller to
// exit (the original executable still lives in the directory until then).
int run_cleanup(const fs::path& directory, DWORD parent_pid) {
    if (!is_safe_install_dir(directory)) {
        return 2; // refuse to delete an unexpected path
    }
    if (parent_pid != 0) {
        HANDLE parent = ::OpenProcess(SYNCHRONIZE, FALSE, parent_pid);
        if (parent != nullptr) {
            ::WaitForSingleObject(parent, 120000);
            ::CloseHandle(parent);
        }
    }
    for (int attempt = 0; attempt < 40; ++attempt) {
        std::error_code error;
        fs::remove_all(directory, error);
        std::error_code exists_error;
        if (!fs::exists(directory, exists_error)) {
            break;
        }
        ::Sleep(250);
    }
    // Try to remove the temp copy itself once this process is gone; without
    // administrator rights this can only happen at the next reboot (or the
    // file is left for the OS temp cleanup).
    fs::path self;
    if (read_self_path(self)) {
        ::MoveFileExW(self.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    }
    return 0;
}

// Copies this uninstaller to %TEMP% and starts it with --cleanup so the
// installation directory (including this executable) can be deleted.
bool spawn_cleanup(const fs::path& install_directory, const fs::path& self) {
    std::vector<wchar_t> temp_buffer(MAX_PATH + 1, L'\0');
    const DWORD temp_length =
        ::GetTempPathW(static_cast<DWORD>(temp_buffer.size()),
                       temp_buffer.data());
    if (temp_length == 0 || temp_length >= temp_buffer.size()) {
        return false;
    }
    const fs::path copy =
        fs::path(std::wstring(temp_buffer.data(), temp_length)) /
        (L"GlyphForgeUninstall_" +
         std::to_wstring(::GetCurrentProcessId()) + L".exe");
    if (!::CopyFileW(self.c_str(), copy.c_str(), FALSE)) {
        return false;
    }
    std::wstring command_line = L"\"" + copy.wstring() + L"\" --cleanup \"" +
                                install_directory.wstring() + L"\" " +
                                std::to_wstring(::GetCurrentProcessId());
    std::vector<wchar_t> mutable_command_line(command_line.begin(),
                                              command_line.end());
    mutable_command_line.push_back(L'\0');
    STARTUPINFOW startup_info{};
    startup_info.cb = sizeof(startup_info);
    PROCESS_INFORMATION process_info{};
    const BOOL created = ::CreateProcessW(
        copy.c_str(), mutable_command_line.data(), nullptr, nullptr, FALSE,
        CREATE_NO_WINDOW, nullptr, nullptr, &startup_info, &process_info);
    if (!created) {
        return false;
    }
    ::CloseHandle(process_info.hThread);
    ::CloseHandle(process_info.hProcess);
    return true;
}

int run_uninstall() {
    std::wstring registered_location = read_registry_string(L"InstallLocation");
    fs::path install_directory;
    if (!registered_location.empty()) {
        install_directory = fs::path(registered_location).lexically_normal();
    } else {
        const std::wstring local_app_data = known_folder(FOLDERID_LocalAppData);
        if (local_app_data.empty()) {
            show_message(
                L"Could not locate the per-user application data folder.",
                MB_OK | MB_ICONERROR);
            return 1;
        }
        install_directory =
            (fs::path(local_app_data) / L"Programs" / L"GlyphForge")
                .lexically_normal();
    }
    if (!is_safe_install_dir(install_directory)) {
        show_message(
            L"Refusing to uninstall: the recorded installation location is not "
            L"a per-user GlyphForge directory.\n\n" +
                install_directory.wstring(),
            MB_OK | MB_ICONERROR);
        return 1;
    }

    const std::wstring question =
        L"Uninstall GlyphForge?\n\nThis removes:\n" +
        install_directory.wstring() +
        L"\n\n- the Start Menu and Desktop shortcuts\n"
        L"- the per-user uninstall registry entry\n\n"
        L"Saved games and profiles outside the installation directory are not "
        L"touched.";
    if (::MessageBoxW(nullptr, question.c_str(), kWindowTitle,
                      MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2 |
                          MB_SETFOREGROUND) != IDYES) {
        return 0;
    }

    bool ok = true;
    std::wstring warnings;
    ok = remove_shortcuts(warnings) && ok;
    if (!delete_uninstall_registry()) {
        ok = false;
        warnings +=
            L"\n- could not remove the uninstall registry entry (it may have "
            L"already been removed)";
    }

    fs::path self;
    const bool have_self_path = read_self_path(self);
    if (have_self_path && is_within(install_directory, self)) {
        // The running exe is inside the install directory: use the temp copy.
        if (spawn_cleanup(install_directory, self)) {
            show_message(
                L"GlyphForge was uninstalled.\n\n"
                L"The remaining files are being removed automatically.",
                MB_OK | MB_ICONINFORMATION);
            return ok ? 0 : 1;
        }
        // Fallback: remove everything except this executable, then ask the OS
        // to delete the executable at the next reboot.
        std::error_code error;
        for (fs::directory_iterator iterator(install_directory, error), end;
             !error && iterator != end; iterator.increment(error)) {
            if (same_path_ignore_case(iterator->path(), self)) {
                continue;
            }
            std::error_code remove_error;
            fs::remove_all(iterator->path(), remove_error);
            if (remove_error) {
                ok = false;
                warnings += L"\n- could not remove: " +
                            iterator->path().wstring() + L" (" +
                            fs::path(remove_error.message()).wstring() + L")";
            }
        }
        ::MoveFileExW(self.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
        show_message(
            L"GlyphForge was uninstalled, but the uninstaller executable "
            L"itself will be removed on the next restart.",
            MB_OK | (ok ? MB_ICONINFORMATION : MB_ICONWARNING));
        return ok ? 0 : 1;
    }

    std::error_code error;
    fs::remove_all(install_directory, error);
    if (error) {
        ok = false;
        warnings += L"\n- could not remove the installation directory: " +
                    fs::path(error.message()).wstring();
    }
    if (!ok) {
        show_message(L"GlyphForge was uninstalled with warnings:" + warnings,
                     MB_OK | MB_ICONWARNING);
        return 1;
    }
    show_message(L"GlyphForge was uninstalled successfully.",
                 MB_OK | MB_ICONINFORMATION);
    return 0;
}

} // namespace

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    std::wstring cleanup_directory;
    DWORD parent_pid = 0;
    if (parse_cleanup_arguments(cleanup_directory, parent_pid)) {
        return run_cleanup(fs::path(cleanup_directory), parent_pid);
    }
    return run_uninstall();
}
