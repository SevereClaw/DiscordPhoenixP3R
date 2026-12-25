// Reads the notifications that Discord hands to Windows, and answers them in its place.
#pragma once
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <shlobj.h>
#include <string>
#include <vector>

// MinGW-w64 does not describe these parts of Windows. Only the methods in use have their real parameters.
namespace winrt_api {
struct INotificationXml : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetXml(HSTRING *xml) = 0;
};
struct INotification : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Content(IInspectable **content) = 0;
};
struct INotification2 : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE put_Tag(HSTRING tag) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Tag(HSTRING *tag) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Group(HSTRING group) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Group(HSTRING *group) = 0;
};
struct INotificationList : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetAt(UINT32 index, INotification **notification) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Size(UINT32 *size) = 0;
};
struct IHistory : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE RemoveGroup(HSTRING group) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveGroupWithId(HSTRING group, HSTRING app) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveGroupedTagWithId(HSTRING tag, HSTRING group, HSTRING app) = 0;
};
struct IHistory2 : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetHistory(INotificationList **list) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetHistoryWithId(HSTRING app, INotificationList **list) = 0;
};
struct IManager2 : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_History(IHistory **history) = 0;
};
struct IActivationCallback : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Activate(LPCWSTR app, LPCWSTR arguments, const void *inputs, ULONG count) = 0;
};
const GUID notificationXmlId = {0x5cc5b382, 0xe6dd, 0x4991, {0xab, 0xef, 0x06, 0xd8, 0xd2, 0xe7, 0xbd, 0x0c}};
const GUID notification2Id = {0x9dfb9fd1, 0x143a, 0x490e, {0x90, 0xbf, 0xb9, 0xfb, 0xa7, 0x13, 0x2d, 0xe7}};
const GUID history2Id = {0x3bc3d253, 0x2f31, 0x4092, {0x91, 0x29, 0x8a, 0xd5, 0xab, 0xf0, 0x67, 0xda}};
const GUID manager2Id = {0x7ab93c52, 0x0e48, 0x4750, {0xba, 0x9d, 0x1a, 0x41, 0x13, 0x98, 0x18, 0x47}};
const GUID activationCallbackId = {0x53e31837, 0x6600, 0x4a81, {0x93, 0x95, 0x75, 0xcf, 0xfe, 0x74, 0x6f, 0x94}};
} // namespace winrt_api

struct Toast {
    std::wstring key, tag, group, launch, picture;
    std::vector<std::wstring> lines;
    /** Captions and arguments of the buttons, for example to answer a call. */
    std::vector<std::pair<std::wstring, std::wstring>> buttons;
    bool call = false;
};

/** Reads the few elements of a notification that a card shows. */
inline Toast parseToast(const std::wstring &xml) {
    auto decode = [](std::wstring text) {
        std::wstring result;
        for (size_t at = 0; at < text.size(); at++) {
            size_t end = text[at] == L'&' ? text.find(L';', at) : std::wstring::npos;
            if (end == std::wstring::npos) {
                result += text[at];
                continue;
            }
            std::wstring name = text.substr(at + 1, end - at - 1);
            unsigned long code = name == L"amp" ? L'&' : name == L"lt" ? L'<' : name == L"gt" ? L'>' : name == L"quot" ? L'"' : name == L"apos" ? L'\'' : 0;
            if (name.size() > 1 && name[0] == L'#') {
                code = name[1] == L'x' ? wcstoul(name.c_str() + 2, nullptr, 16) : wcstoul(name.c_str() + 1, nullptr, 10);
            }
            if (code > 0xffff) {
                result += (wchar_t)(0xd7c0 + (code >> 10));
                code = 0xdc00 + (code & 0x3ff);
            }
            result += (wchar_t)code;
            at = end;
        }
        return result;
    };
    auto attribute = [&](const std::wstring &element, const std::wstring &name) {
        for (wchar_t quote : {L'"', L'\''}) {
            size_t start = element.find(L" " + name + L"=" + quote);
            if (start != std::wstring::npos) {
                start += name.size() + 3;
                return decode(element.substr(start, element.find(quote, start) - start));
            }
        }
        return std::wstring();
    };

    Toast toast;
    for (size_t start = xml.find(L'<'); start != std::wstring::npos;) {
        // A ">" can be part of a quoted value.
        size_t end = start;
        wchar_t quote = 0;
        for (; end < xml.size() && (quote || xml[end] != L'>'); end++) {
            if (quote ? xml[end] == quote : xml[end] == L'"' || xml[end] == L'\'') {
                quote = quote ? 0 : xml[end];
            }
        }
        std::wstring element = xml.substr(start, end - start), name = element.substr(1, element.find_first_of(L" /", 1) - 1);
        size_t next = xml.find(L'<', end);
        if (name == L"toast") {
            toast.launch = attribute(element, L"launch");
            toast.call = attribute(element, L"scenario") == L"incomingCall";
        } else if (name == L"text" && next != std::wstring::npos) {
            toast.lines.push_back(decode(xml.substr(end + 1, next - end - 1)));
        } else if (name == L"image" && toast.picture.empty()) {
            toast.picture = attribute(element, L"src");
        } else if (name == L"action" && attribute(element, L"hint-inputId").empty()) {
            toast.buttons.push_back({attribute(element, L"content"), attribute(element, L"arguments")});
        }
        start = next;
    }
    return toast;
}

/** Discord's notifications in the notification center. Needs a thread in the multithreaded apartment. */
class ToastCenter {
  public:
    static constexpr const wchar_t *app = L"com.discord.libdiscord";

    ToastCenter() {
        winrt_api::IManager2 *manager = nullptr;
        HSTRING name = text(L"Windows.UI.Notifications.ToastNotificationManager");
        if (SUCCEEDED(RoGetActivationFactory(name, winrt_api::manager2Id, (void **)&manager)) && SUCCEEDED(manager->get_History(&history))) {
            history->QueryInterface(winrt_api::history2Id, (void **)&reader);
        }
        WindowsDeleteString(name);
        release(manager);
    }
    ToastCenter(const ToastCenter &) = delete;
    ~ToastCenter() {
        release(reader);
        release(history);
        WindowsDeleteString(id);
    }

    /** Returns false when Windows does not tell. */
    bool read(std::vector<Toast> &toasts) {
        toasts.clear();
        winrt_api::INotificationList *list = nullptr;
        if (!reader || FAILED(reader->GetHistoryWithId(id, &list)) || !list) {
            return false;
        }
        UINT32 size = 0;
        list->get_Size(&size);
        for (UINT32 index = 0; index < size; index++) {
            winrt_api::INotification *notification = nullptr;
            winrt_api::INotification2 *names = nullptr;
            IInspectable *content = nullptr;
            winrt_api::INotificationXml *serializer = nullptr;
            HSTRING xml = nullptr, tag = nullptr, group = nullptr;
            if (SUCCEEDED(list->GetAt(index, &notification)) && SUCCEEDED(notification->get_Content(&content)) &&
                SUCCEEDED(content->QueryInterface(winrt_api::notificationXmlId, (void **)&serializer)) && SUCCEEDED(serializer->GetXml(&xml))) {
                if (SUCCEEDED(notification->QueryInterface(winrt_api::notification2Id, (void **)&names))) {
                    names->get_Tag(&tag);
                    names->get_Group(&group);
                }
                std::wstring source = WindowsGetStringRawBuffer(xml, nullptr);
                Toast toast = parseToast(source);
                toast.tag = WindowsGetStringRawBuffer(tag, nullptr);
                toast.group = WindowsGetStringRawBuffer(group, nullptr);
                toast.key = toast.group + L"\n" + toast.tag + L"\n" + source;
                toasts.push_back(toast);
            }
            for (HSTRING value : {xml, tag, group}) {
                WindowsDeleteString(value);
            }
            release(serializer);
            release(content);
            release(names);
            release(notification);
        }
        release(list);
        return true;
    }

    /** Tells Discord about a click, like Windows does. */
    void answer(const Toast &toast, const std::wstring &arguments) {
        const CLSID activator = {0x3ee2c53d, 0xc737, 0x4a59, {0xaf, 0x2f, 0x93, 0xc4, 0x9a, 0x3a, 0x38, 0x68}};
        winrt_api::IActivationCallback *callback = nullptr;
        if (SUCCEEDED(CoCreateInstance(activator, nullptr, CLSCTX_LOCAL_SERVER, winrt_api::activationCallbackId, (void **)&callback))) {
            AllowSetForegroundWindow(ASFW_ANY);
            CoAllowSetForegroundWindow(callback, nullptr);
            callback->Activate(app, arguments.c_str(), nullptr, 0);
        }
        release(callback);
        if (history && !toast.tag.empty()) {
            HSTRING tag = text(toast.tag), group = text(toast.group);
            history->RemoveGroupedTagWithId(tag, group, id);
            WindowsDeleteString(tag);
            WindowsDeleteString(group);
        }
    }

  private:
    HSTRING id = text(app);
    winrt_api::IHistory *history = nullptr;
    winrt_api::IHistory2 *reader = nullptr;

    static HSTRING text(const std::wstring &value) {
        HSTRING result = nullptr;
        WindowsCreateString(value.c_str(), (UINT32)value.size(), &result);
        return result;
    }

    static void release(IUnknown *object) {
        if (object) {
            object->Release();
        }
    }
};

/** Hides the pop-ups that Windows shows for Discord. They still arrive in the notification center. */
class QuietBanners {
  public:
    QuietBanners() {
        RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\DiscordPhoenixP3R", 0, nullptr, 0, KEY_READ | KEY_WRITE, nullptr, &own, nullptr);
        RegCreateKeyExW(HKEY_CURRENT_USER, (L"Software\\Microsoft\\Windows\\CurrentVersion\\Notifications\\Settings\\" + std::wstring(ToastCenter::app)).c_str(), 0,
                        nullptr, 0, KEY_READ | KEY_WRITE, nullptr, &settings, nullptr);
        // A value is left over if this program could not restore the setting the last time.
        if (own && settings && !read(own, before)) {
            before = 2;
            read(settings, before);
            write(own, before);
        }
        // Someone who turned the pop-ups off wants none from here either.
        active = own && settings && before != 0;
        if (active) {
            write(settings, 0);
        }
    }
    QuietBanners(const QuietBanners &) = delete;
    ~QuietBanners() {
        if (own && settings) {
            if (before == 2) {
                RegDeleteValueW(settings, L"ShowBanner");
            } else {
                write(settings, before);
            }
            RegDeleteValueW(own, L"ShowBanner");
        }
        RegCloseKey(own);
        RegCloseKey(settings);
    }

    bool isActive() const { return active; }
    HKEY key() const { return settings; }

  private:
    HKEY own = nullptr, settings = nullptr;
    /** 2 stands for no value. */
    DWORD before = 0;
    bool active;

    static bool read(HKEY key, DWORD &value) {
        DWORD size = sizeof(value);
        return RegGetValueW(key, nullptr, L"ShowBanner", RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS;
    }
    static void write(HKEY key, DWORD value) { RegSetValueExW(key, L"ShowBanner", 0, REG_DWORD, (const BYTE *)&value, sizeof(value)); }
};
