// Gives the shortcuts and Discord's window the icon of the mod.
#pragma once
#include <windows.h>
#include <shlobj.h>
#include <string>
#include "palette.h"

enum class IconKind { app = 11, file = 21, menu = 31 };

inline PCWSTR iconResource(IconKind kind) { return MAKEINTRESOURCEW((int)kind + (palette - palettes)); }

/** Writes the icon of the palette into `root`. Each has its own name, because Windows remembers icons by their path. Returns its path, or nothing if that fails. */
inline std::wstring writeIcon(HINSTANCE instance, const std::wstring &root) {
    HRSRC resource = FindResourceW(instance, iconResource(IconKind::file), (PCWSTR)RT_RCDATA);
    if (!resource) {
        return L"";
    }
    DWORD size = SizeofResource(instance, resource), written = 0;
    const void *content = LockResource(LoadResource(instance, resource));
    std::wstring path = root + L"runtime\\icon-" + palette->setting + L".ico";
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return L"";
    }
    BOOL complete = WriteFile(file, content, size, &written, nullptr);
    CloseHandle(file);
    return complete && written == size ? path : L"";
}

/** Gives the shortcut `path` the icon if it starts Discord or the launcher in `root`. Returns whether it changed. */
inline bool updateShortcut(const std::wstring &path, const std::wstring &root, const std::wstring &icon) {
    IShellLinkW *link = nullptr;
    IPersistFile *file = nullptr;
    wchar_t target[MAX_PATH] = L"", current[MAX_PATH] = L"";
    int index = 0;
    auto startsWith = [&](const std::wstring &start) { return !_wcsnicmp(target, start.c_str(), start.size()); };
    bool changed = SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void **)&link)) &&
                   SUCCEEDED(link->QueryInterface(IID_IPersistFile, (void **)&file)) && SUCCEEDED(file->Load(path.c_str(), STGM_READWRITE)) &&
                   SUCCEEDED(link->GetPath(target, MAX_PATH, nullptr, SLGP_RAWPATH)) && (startsWith(root + L"Discord P3R.exe") || startsWith(root + L"builds\\")) &&
                   SUCCEEDED(link->GetIconLocation(current, MAX_PATH, &index)) && _wcsicmp(current, icon.c_str()) &&
                   SUCCEEDED(link->SetIconLocation(icon.c_str(), 0)) && SUCCEEDED(file->Save(nullptr, TRUE));
    if (changed) {
        SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW, path.c_str(), nullptr);
    }
    if (file) {
        file->Release();
    }
    if (link) {
        link->Release();
    }
    return changed;
}

inline bool updateShortcutsIn(const std::wstring &folder, bool deep, const std::wstring &root, const std::wstring &icon) {
    WIN32_FIND_DATAW entry;
    HANDLE search = FindFirstFileW((folder + L"\\*").c_str(), &entry);
    bool changed = false;
    for (BOOL found = search != INVALID_HANDLE_VALUE; found; found = FindNextFileW(search, &entry)) {
        std::wstring name = entry.cFileName, path = folder + L"\\" + name;
        if (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            changed |= deep && name != L"." && name != L".." && updateShortcutsIn(path, true, root, icon);
        } else if (name.size() > 4 && !_wcsicmp(name.c_str() + name.size() - 4, L".lnk")) {
            changed |= updateShortcut(path, root, icon);
        }
    }
    if (search != INVALID_HANDLE_VALUE) {
        FindClose(search);
    }
    return changed;
}

/** Updates of the mod do not replace shortcuts. A pinned window has one with a name that Windows chose. */
inline void updateShortcuts(const std::wstring &root, const std::wstring &icon) {
    const struct {
        const KNOWNFOLDERID &id;
        const wchar_t *subfolder;
        bool deep;
    } places[] = {{FOLDERID_Desktop, L"", false}, {FOLDERID_Programs, L"", false}, {FOLDERID_RoamingAppData, L"\\Microsoft\\Internet Explorer\\Quick Launch\\User Pinned", true}};
    bool changed = false;
    for (auto &[id, subfolder, deep] : places) {
        PWSTR folder = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &folder))) {
            changed |= updateShortcutsIn(std::wstring(folder) + subfolder, deep, root, icon);
        }
        CoTaskMemFree(folder);
    }
    if (changed) {
        // The taskbar keeps the old icon of a pinned shortcut without this.
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    }
}

/** A palette changes the icon inside the program, but Windows remembers the old one by its path. */
inline void refreshProgramIcon(const wchar_t *program) {
    int index = Shell_GetCachedImageIndexW(program, 0, 0);
    if (index >= 0) {
        SHUpdateImageW(program, 0, 0, index);
    }
}

/** Shows the icon of the mod in the taskbar and the task switcher. It lasts for as long as this program runs. */
inline void setWindowIcon(HINSTANCE instance, HWND window) {
    DWORD_PTR answer;
    for (auto [type, metric] : {std::pair{ICON_BIG, SM_CXICON}, std::pair{ICON_SMALL, SM_CXSMICON}}) {
        int size = GetSystemMetricsForDpi(metric, GetDpiForWindow(window));
        if (HANDLE icon = LoadImageW(instance, iconResource(IconKind::app), IMAGE_ICON, size, size, LR_SHARED)) {
            SendMessageTimeoutW(window, WM_SETICON, type, (LPARAM)icon, SMTO_ABORTIFHUNG, 1000, &answer);
        }
    }
}
