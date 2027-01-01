// The settings of the menu. The launcher reads the same file.
#pragma once
#include <windows.h>
#include <string>

namespace settings {
/** Tells the player that a setting changed. */
const UINT changed = WM_APP + 2;

inline bool isOn(const std::wstring &root, const wchar_t *name) { return GetPrivateProfileIntW(L"mod", name, 1, (root + L"settings.ini").c_str()); }

inline bool set(const std::wstring &root, const wchar_t *name, bool on) {
    return WritePrivateProfileStringW(L"mod", name, on ? L"1" : L"0", (root + L"settings.ini").c_str());
}

/** The option of the launcher in `options` wins over the menu. */
inline std::wstring paletteName(const std::wstring &root, const std::wstring &options) {
    const std::wstring option = L" --palette ";
    size_t at = options.find(option);
    if (at != std::wstring::npos) {
        at += option.size();
        return options.substr(at, options.find(L' ', at) - at);
    }
    wchar_t name[16];
    GetPrivateProfileStringW(L"mod", L"palette", L"", name, ARRAYSIZE(name), (root + L"settings.ini").c_str());
    return name;
}

/** Reads a small file that only holds ASCII. */
inline std::wstring readText(const std::wstring &path) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    char content[4096];
    DWORD size = 0;
    if (file != INVALID_HANDLE_VALUE) {
        ReadFile(file, content, sizeof(content), &size, nullptr);
        CloseHandle(file);
    }
    return std::wstring(content, content + size);
}

/** Returns the first string named `name` after `section`. That is enough for the files that the launcher writes. */
inline std::wstring jsonValue(const std::wstring &json, const std::wstring &section, const std::wstring &name) {
    size_t at = json.find(section);
    at = at == std::wstring::npos ? at : json.find(L"\"" + name + L"\"", at);
    at = at == std::wstring::npos ? at : json.find(L'"', json.find(L':', at));
    return at == std::wstring::npos ? L"" : json.substr(at + 1, json.find(L'"', at + 1) - at - 1);
}
} // namespace settings
