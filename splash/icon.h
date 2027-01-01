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

/** Updates of the mod do not replace shortcuts, so this changes those that start a program in `root`. */
inline void updateShortcuts(const std::wstring &root, const std::wstring &icon) {
    PWSTR folder;
    const std::pair<const KNOWNFOLDERID &, const wchar_t *> places[] = {
        {FOLDERID_Desktop, L""}, {FOLDERID_Programs, L""}, {FOLDERID_RoamingAppData, L"\\Microsoft\\Internet Explorer\\Quick Launch\\User Pinned\\TaskBar"}};
    for (auto &[id, subfolder] : places) {
        if (FAILED(SHGetKnownFolderPath(id, 0, nullptr, &folder))) {
            continue;
        }
        std::wstring path = std::wstring(folder) + subfolder + L"\\Discord P3R.lnk";
        CoTaskMemFree(folder);
        IShellLinkW *link = nullptr;
        IPersistFile *file = nullptr;
        wchar_t target[MAX_PATH] = L"", current[MAX_PATH] = L"";
        int index = 0;
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void **)&link)) &&
            SUCCEEDED(link->QueryInterface(IID_IPersistFile, (void **)&file)) && SUCCEEDED(file->Load(path.c_str(), STGM_READWRITE)) &&
            SUCCEEDED(link->GetPath(target, MAX_PATH, nullptr, SLGP_RAWPATH)) && !_wcsnicmp(target, root.c_str(), root.size()) &&
            SUCCEEDED(link->GetIconLocation(current, MAX_PATH, &index)) && _wcsicmp(current, icon.c_str())) {
            link->SetIconLocation(icon.c_str(), 0);
            file->Save(nullptr, TRUE);
            SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW, path.c_str(), nullptr);
        }
        if (file) {
            file->Release();
        }
        if (link) {
            link->Release();
        }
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
