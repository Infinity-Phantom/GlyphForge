// GlyphForge - per-user GUI setup stub (no console).
//
// This executable is the "stub" half of the self-extracting installer: the
// build appends a ZIP payload of the distributable files plus a footer (see
// game/installer.hpp), so the same stub can install any GlyphForge release.
// It extracts the payload to %LOCALAPPDATA%\Programs\GlyphForge, creates Start
// Menu and Desktop shortcuts and writes a per-user uninstall registry entry.
// No administrator rights are required.
//
// Build (MinGW, Win32 GUI subsystem):
//   windres src/resources/setup.rc -Iassets -O coff -o build/setup_res.o
//   g++ -std=c++23 -O2 -Wall -Wextra -Isrc -mwindows -static
//       src/setup.cpp src/game/installer.cpp src/core/zip_writer.cpp
//       src/core/zip.cpp src/core/inflate.cpp build/setup_res.o
//       -o build/GlyphForge-1.1.1-Setup-stub.exe
//       -lole32 -luuid -lshell32 -ladvapi32 -luser32

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shlobj.h>

#include "core/zip.hpp"
#include "game/installer.hpp"
#include "version.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;

constexpr wchar_t kWindowTitle[] = L"GlyphForge Setup";
constexpr wchar_t kUninstallerFileName[] = L"GlyphForgeUninstall.exe";
constexpr char kUninstallerArchiveName[] = "GlyphForgeUninstall.exe";
constexpr wchar_t kUninstallKey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\GlyphForge";

void show_message(const std::wstring& text, UINT flags) {
    ::MessageBoxW(nullptr, text.c_str(), kWindowTitle,
                  flags | MB_SETFOREGROUND);
}

void show_error(const std::wstring& text) {
    show_message(text, MB_OK | MB_ICONERROR);
}

std::wstring widen(std::string_view text) {
    if (text.empty()) {
        return {};
    }
    const int needed = ::MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
        static_cast<int>(text.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring result(static_cast<std::size_t>(needed), L'\0');
    ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                          static_cast<int>(text.size()), result.data(), needed);
    return result;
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

bool write_bytes(const fs::path& path, const std::vector<std::byte>& bytes) {
    std::error_code error;
    if (!path.parent_path().empty()) {
        fs::create_directories(path.parent_path(), error);
        if (error) {
            return false;
        }
    }
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream) {
        return false;
    }
    if (!bytes.empty()) {
        stream.write(reinterpret_cast<const char*>(bytes.data()),
                     static_cast<std::streamsize>(bytes.size()));
    }
    stream.flush();
    return static_cast<bool>(stream);
}

// Converts a package entry name into a safe relative path. Rejects absolute
// names, drive letters, NUL bytes and "."/".."/empty segments (defense in depth
// even though the archive reader already validates names).
std::expected<fs::path, std::string> package_relative_path(
    std::string_view name) {
    if (name.empty()) {
        return std::unexpected(std::string{"empty file name"});
    }
    if (name.size() > 1024) {
        return std::unexpected(std::string{"file name is too long"});
    }
    fs::path relative;
    std::size_t start = 0;
    while (true) {
        const std::size_t end = name.find('/', start);
        const std::string_view segment =
            end == std::string_view::npos ? name.substr(start)
                                          : name.substr(start, end - start);
        if (segment.empty() || segment == "." || segment == "..") {
            return std::unexpected("unsafe path segment in '" +
                                   std::string(name) + "'");
        }
        for (const char character : segment) {
            if (character == '\0' || character == '\\' || character == ':') {
                return std::unexpected("unsafe character in file name '" +
                                       std::string(name) + "'");
            }
        }
        const std::wstring wide = widen(segment);
        if (wide.empty()) {
            return std::unexpected("file name is not valid UTF-8");
        }
        relative /= fs::path(wide);
        if (end == std::string_view::npos) {
            break;
        }
        start = end + 1;
    }
    return relative;
}

bool extract_payload(const gf::zip::Archive& archive, const fs::path& install_dir,
                     std::uint64_t& total_bytes, std::wstring& error) {
    for (const gf::zip::Entry& entry : archive.entries()) {
        if (entry.directory) {
            continue;
        }
        auto relative = package_relative_path(entry.name);
        if (!relative.has_value()) {
            error = L"The installer package contains an unsafe file name:\n" +
                    widen(relative.error());
            return false;
        }
        auto bytes = archive.read(entry.name);
        if (!bytes.has_value()) {
            error = L"Could not read '" + widen(entry.name) +
                    L"' from the installer:\n" + widen(bytes.error());
            return false;
        }
        const fs::path target = install_dir / *relative;
        if (target.lexically_normal() != target) {
            error = L"The installer package contains a path traversal entry:\n" +
                    widen(entry.name);
            return false;
        }
        if (!write_bytes(target, *bytes)) {
            error = L"Could not write the file:\n" + target.wstring();
            return false;
        }
        total_bytes += bytes->size();
    }
    return true;
}

bool create_shortcut(const fs::path& link_path, const fs::path& target,
                     const fs::path& working_directory,
                     const std::wstring& description) {
    std::error_code error;
    if (!link_path.parent_path().empty()) {
        fs::create_directories(link_path.parent_path(), error);
        if (error) {
            return false;
        }
    }
    IShellLinkW* shell_link = nullptr;
    const HRESULT status =
        ::CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                           IID_IShellLinkW,
                           reinterpret_cast<void**>(&shell_link));
    if (FAILED(status) || shell_link == nullptr) {
        return false;
    }
    bool ok = SUCCEEDED(shell_link->SetPath(target.c_str())) &&
              SUCCEEDED(shell_link->SetWorkingDirectory(
                  working_directory.c_str())) &&
              SUCCEEDED(shell_link->SetDescription(description.c_str())) &&
              SUCCEEDED(shell_link->SetIconLocation(target.c_str(), 0));
    IPersistFile* persist = nullptr;
    if (ok &&
        SUCCEEDED(shell_link->QueryInterface(IID_IPersistFile,
                                             reinterpret_cast<void**>(&persist))) &&
        persist != nullptr) {
        ok = SUCCEEDED(persist->Save(link_path.c_str(), TRUE));
        persist->Release();
    } else {
        ok = false;
    }
    shell_link->Release();
    return ok;
}

bool write_uninstall_registry(const std::wstring& product,
                              const std::wstring& version,
                              const fs::path& install_dir,
                              const fs::path& executable,
                              const fs::path& uninstaller,
                              std::uint64_t total_bytes) {
    HKEY key = nullptr;
    if (::RegCreateKeyExW(HKEY_CURRENT_USER, kUninstallKey, 0, nullptr, 0,
                          KEY_WRITE, nullptr, &key,
                          nullptr) != ERROR_SUCCESS) {
        return false;
    }
    bool ok = true;
    auto set_text = [&](const wchar_t* name, const std::wstring& value) {
        ok = ok && ::RegSetValueExW(
                       key, name, 0, REG_SZ,
                       reinterpret_cast<const BYTE*>(value.c_str()),
                       static_cast<DWORD>((value.size() + 1) *
                                          sizeof(wchar_t))) == ERROR_SUCCESS;
    };
    auto set_dword = [&](const wchar_t* name, DWORD value) {
        ok = ok && ::RegSetValueExW(key, name, 0, REG_DWORD,
                                    reinterpret_cast<const BYTE*>(&value),
                                    sizeof(value)) == ERROR_SUCCESS;
    };
    std::uint64_t estimated_kb = total_bytes / 1024;
    if (estimated_kb == 0 || estimated_kb > 0xFFFFFFFFull) {
        estimated_kb = 1;
    }
    set_text(L"DisplayName", product);
    set_text(L"DisplayVersion", version);
    set_text(L"Publisher", widen(gf::kProductCompany));
    set_text(L"InstallLocation", install_dir.wstring());
    set_text(L"DisplayIcon", executable.wstring());
    set_text(L"UninstallString",
             L"\"" + uninstaller.wstring() + L"\"");
    set_dword(L"NoModify", 1);
    set_dword(L"NoRepair", 1);
    set_dword(L"EstimatedSize", static_cast<DWORD>(estimated_kb));
    ::RegCloseKey(key);
    return ok;
}

int run_setup() {
    fs::path self;
    if (!read_self_path(self)) {
        show_error(L"Could not determine the location of this installer.");
        return 1;
    }
    auto payload = gf::game::read_installer(self);
    if (!payload.has_value()) {
        show_error(L"This executable is not a valid GlyphForge installer.\n\n" +
                   widen(payload.error()));
        return 1;
    }
    auto archive = gf::zip::Archive::open(std::move(payload->archive));
    if (!archive.has_value()) {
        show_error(L"The installer payload is corrupt.\n\n" +
                   widen(archive.error()));
        return 1;
    }

    const std::wstring local_app_data =
        known_folder(FOLDERID_LocalAppData);
    if (local_app_data.empty()) {
        show_error(L"Could not locate the per-user application data folder "
                   L"(%LOCALAPPDATA%).");
        return 1;
    }
    const fs::path install_dir =
        fs::path(local_app_data) / L"Programs" / L"GlyphForge";

    const std::wstring product = widen(payload->info.product_name);
    const std::wstring version = widen(payload->info.version);
    if (product.empty()) {
        show_error(L"The installer payload has no product name.");
        return 1;
    }
    const std::wstring question =
        L"Install " + product +
        (version.empty() ? std::wstring{} : L" " + version) +
        L" for the current user?\n\nDestination:\n" + install_dir.wstring() +
        L"\n\nNo administrator rights are required.";
    if (::MessageBoxW(nullptr, question.c_str(), kWindowTitle,
                      MB_OKCANCEL | MB_ICONQUESTION | MB_SETFOREGROUND) !=
        IDOK) {
        return 0;
    }

    std::uint64_t total_bytes = 0;
    std::wstring error;
    if (!extract_payload(*archive, install_dir, total_bytes, error)) {
        show_error(error);
        return 1;
    }

    // Entry executable recorded in the footer; fall back to glyphforge.exe.
    fs::path executable = install_dir / L"glyphforge.exe";
    if (auto entry = package_relative_path(payload->info.entry_executable)) {
        executable = install_dir / *entry;
    }
    std::error_code exists_error;
    if (!fs::exists(executable, exists_error)) {
        executable = install_dir / L"glyphforge.exe";
    }
    const bool executable_ok = fs::exists(executable, exists_error);

    bool shortcuts_ok = executable_ok;
    const std::wstring programs = known_folder(FOLDERID_Programs);
    const std::wstring desktop = known_folder(FOLDERID_Desktop);
    if (executable_ok && !programs.empty()) {
        shortcuts_ok =
            create_shortcut(fs::path(programs) / L"GlyphForge.lnk", executable,
                            install_dir,
                            L"GlyphForge - terminal RPG engine") &&
            shortcuts_ok;
    } else {
        shortcuts_ok = false;
    }
    if (executable_ok && !desktop.empty()) {
        shortcuts_ok =
            create_shortcut(fs::path(desktop) / L"GlyphForge.lnk", executable,
                            install_dir,
                            L"GlyphForge - terminal RPG engine") &&
            shortcuts_ok;
    } else {
        shortcuts_ok = false;
    }

    // The uninstaller is part of the payload (dist directory); register it so
    // Windows Settings > Apps can remove the installation per user.
    const bool has_uninstaller = archive->contains(kUninstallerArchiveName);
    const fs::path uninstaller = install_dir / kUninstallerFileName;
    bool registry_ok = false;
    if (has_uninstaller) {
        registry_ok = write_uninstall_registry(product, version, install_dir,
                                               executable, uninstaller,
                                               total_bytes);
    }

    std::wstring summary;
    if (shortcuts_ok && registry_ok) {
        summary = product +
                  (version.empty() ? std::wstring{} : L" " + version) +
                  L" was installed successfully for the current user.\n\n"
                  L"Location:\n" +
                  install_dir.wstring() +
                  L"\n\nStart Menu and Desktop shortcuts were created. Use "
                  L"Windows Settings > Apps to uninstall.";
        show_message(summary, MB_OK | MB_ICONINFORMATION);
        return 0;
    }
    summary =
        L"GlyphForge was installed to:\n" + install_dir.wstring() +
        L"\n\nbut some finishing steps failed:";
    if (!executable_ok) {
        summary += L"\n- the installed executable was not found";
    }
    if (!shortcuts_ok) {
        summary += L"\n- the Start Menu/Desktop shortcuts could not be created";
    }
    if (!has_uninstaller) {
        summary += L"\n- the payload has no GlyphForgeUninstall.exe, so no "
                   L"uninstall entry was created";
    } else if (!registry_ok) {
        summary += L"\n- the uninstall registry entry could not be written";
    }
    show_message(summary, MB_OK | MB_ICONWARNING);
    return 1;
}

} // namespace

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    const HRESULT status = ::CoInitializeEx(
        nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const bool initialized = status == S_OK || status == S_FALSE;
    const bool usable = SUCCEEDED(status) || status == RPC_E_CHANGED_MODE;
    int result = 1;
    if (!usable) {
        show_error(L"Could not initialize the Windows shell components needed "
                   L"to create shortcuts.");
    } else {
        result = run_setup();
    }
    if (initialized) {
        ::CoUninitialize();
    }
    return result;
}
