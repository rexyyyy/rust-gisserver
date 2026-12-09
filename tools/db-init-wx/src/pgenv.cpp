#include "pgenv.h"

#include <windows.h>

#include <vector>

namespace rgs {

namespace {

std::string WideToUtf8(const std::wstring& text)
{
    if (text.empty()) {
        return std::string();
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(),
                                         static_cast<int>(text.size()),
                                         nullptr, 0, nullptr, nullptr);
    if (size <= 0) {
        return std::string();
    }
    std::string out(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()),
                        &out[0], size, nullptr, nullptr);
    return out;
}

std::wstring ExeDirectory()
{
    std::vector<wchar_t> buffer(MAX_PATH * 4);
    for (;;) {
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(),
                                                static_cast<DWORD>(buffer.size()));
        if (length == 0) {
            return std::wstring();
        }
        if (length < buffer.size() - 1) {
            std::wstring path(buffer.data(), length);
            const size_t pos = path.find_last_of(L"\\/");
            return (pos == std::wstring::npos) ? std::wstring(L".") : path.substr(0, pos);
        }
        buffer.resize(buffer.size() * 2);
    }
}

// Reads Base Directory from HKLM\SOFTWARE\PostgreSQL\Installations\*.
std::vector<std::wstring> RegistryLibPqPaths()
{
    std::vector<std::wstring> paths;
    HKEY installations = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\PostgreSQL\\Installations",
                      0, KEY_READ | KEY_WOW64_64KEY, &installations) != ERROR_SUCCESS) {
        return paths;
    }

    for (DWORD index = 0;; ++index) {
        wchar_t subKey[256] = {};
        DWORD subKeyLength = static_cast<DWORD>(sizeof(subKey) / sizeof(subKey[0]));
        if (RegEnumKeyExW(installations, index, subKey, &subKeyLength,
                          nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) {
            break;
        }

        HKEY instance = nullptr;
        if (RegOpenKeyExW(installations, subKey, 0, KEY_READ | KEY_WOW64_64KEY,
                          &instance) != ERROR_SUCCESS) {
            continue;
        }

        wchar_t base[MAX_PATH * 2] = {};
        DWORD type = 0;
        DWORD size = static_cast<DWORD>(sizeof(base));
        if (RegQueryValueExW(instance, L"Base Directory", nullptr, &type,
                             reinterpret_cast<BYTE*>(base), &size) == ERROR_SUCCESS &&
            (type == REG_SZ || type == REG_EXPAND_SZ) && size > sizeof(wchar_t)) {
            std::wstring dir(base);
            while (!dir.empty() && (dir.back() == L'\\' || dir.back() == L'/')) {
                dir.pop_back();
            }
            paths.push_back(dir + L"\\bin\\libpq.dll");
        }
        RegCloseKey(instance);
    }

    RegCloseKey(installations);
    return paths;
}

// Fallback scan of the default EnterpriseDB install locations.
std::vector<std::wstring> DefaultInstallLibPqPaths()
{
    std::vector<std::wstring> paths;
    const wchar_t* roots[] = {
        L"C:\\Program Files\\PostgreSQL\\*",
        L"C:\\Program Files (x86)\\PostgreSQL\\*"};

    for (const wchar_t* pattern : roots) {
        WIN32_FIND_DATAW data = {};
        HANDLE handle = FindFirstFileW(pattern, &data);
        if (handle == INVALID_HANDLE_VALUE) {
            continue;
        }
        do {
            if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
                continue;
            }
            std::wstring root(pattern);
            root.pop_back(); // trailing '*'
            paths.push_back(root + data.cFileName + L"\\bin\\libpq.dll");
        } while (FindNextFileW(handle, &data));
        FindClose(handle);
    }
    return paths;
}

std::wstring g_libpqPath;

} // namespace

bool PrepareLibpq(std::string* error)
{
    if (g_libpqPath.empty() && GetModuleHandleW(L"libpq.dll") == nullptr) {
        const std::wstring exeDir = ExeDirectory();
        std::vector<std::wstring> candidates;
        if (!exeDir.empty()) {
            candidates.push_back(exeDir + L"\\libpq.dll");
        }
        for (const std::wstring& path : RegistryLibPqPaths()) {
            candidates.push_back(path);
        }
        for (const std::wstring& path : DefaultInstallLibPqPaths()) {
            candidates.push_back(path);
        }

        for (const std::wstring& path : candidates) {
            if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
                continue;
            }
            // LOAD_WITH_ALTERED_SEARCH_PATH lets libpq.dll resolve its sibling
            // dependencies (libssl, libintl, ...) inside the PostgreSQL bin dir.
            if (LoadLibraryExW(path.c_str(), nullptr,
                               LOAD_WITH_ALTERED_SEARCH_PATH) != nullptr) {
                g_libpqPath = path;
                const size_t slash = path.find_last_of(L"\\/");
                if (slash != std::wstring::npos) {
                    SetDllDirectoryW(path.substr(0, slash).c_str());
                }
                break;
            }
        }

        // Honour a libpq.dll that is reachable through PATH.
        if (g_libpqPath.empty() && GetModuleHandleW(L"libpq.dll") == nullptr) {
            if (LoadLibraryW(L"libpq.dll") != nullptr) {
                g_libpqPath = L"libpq.dll";
            }
        }

        if (g_libpqPath.empty() && GetModuleHandleW(L"libpq.dll") == nullptr) {
            if (error != nullptr) {
                *error =
                    "无法加载 PostgreSQL 客户端库 libpq.dll。\n\n"
                    "请先安装 PostgreSQL 16 x64（安装时包含命令行工具与客户端库），"
                    "再运行本工具。\n\n"
                    "查找位置：exe 同目录、注册表 "
                    "HKLM\\SOFTWARE\\PostgreSQL\\Installations、"
                    "C:\\Program Files\\PostgreSQL\\*\\bin、系统 PATH。";
            }
            return false;
        }
    }

    return true;
}

std::string LibpqPath()
{
    return WideToUtf8(g_libpqPath);
}

} // namespace rgs
