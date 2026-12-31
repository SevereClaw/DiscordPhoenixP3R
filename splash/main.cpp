// Usage: splash.exe BUILDS_DIRECTORY [--offer VERSION | --replace | --unthemed] [OPTIONS OF THE LAUNCHER]
// Plays the opening animation until a window of a program inside BUILDS_DIRECTORY appears.
// Then stays until that program ends, and plays a transition whenever it opens another page.
// Now and then it asks the launcher for a new version, which starts this program with --offer to show a card.
// --unthemed only tells the user that the theme could not be applied.
#include "icon.h"
#include "notices.h"
#include "offer.h"
#include "overlay.h"
#include "page.h"
#include "transition.h"
#include <memory>
#include <shellapi.h>
#include <string>
#include <timeapi.h>
#include <tlhelp32.h>
#include <vector>

namespace {
const double splashTimeout = 25, searchTimeout = 60, updateInterval = 30 * 60;
const DWORD updateFound = 10;
HINSTANCE instance;
std::wstring builds, root, options;
bool splash = true, transitions = true, updates = true, cards = true, animated = true, skipped = false, quitting = false;

bool belongsToDiscord(HANDLE process) {
    wchar_t path[2048];
    DWORD length = 2048;
    return QueryFullProcessImageNameW(process, 0, path, &length) && length > builds.size() &&
           CompareStringOrdinal(path, (int)builds.size(), builds.c_str(), (int)builds.size(), TRUE) == CSTR_EQUAL;
}

bool isDiscord(HWND window) {
    RECT area;
    if (!IsWindowVisible(window) || !GetWindowRect(window, &area) || area.right - area.left < 200 || area.bottom - area.top < 200) {
        return false;
    }
    DWORD id;
    GetWindowThreadProcessId(window, &id);
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
    if (!process) {
        return false;
    }
    bool result = belongsToDiscord(process);
    CloseHandle(process);
    return result;
}

HWND findDiscord() {
    HWND found = nullptr;
    EnumWindows(
        [](HWND window, LPARAM found) -> BOOL {
            if (isDiscord(window)) {
                *(HWND *)found = window;
            }
            return !*(HWND *)found;
        },
        (LPARAM)&found);
    return found;
}

LRESULT CALLBACK handle(HWND window, UINT message, WPARAM wide, LPARAM low) {
    switch (message) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_CLOSE:
        quitting = true;
        return 0;
    case WM_LBUTTONDOWN:
        skipped = true;
        return 0;
    }
    return DefWindowProcW(window, message, wide, low);
}

void dispatchMessages() {
    MSG message;
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        DispatchMessageW(&message);
    }
}

double now() {
    static LARGE_INTEGER frequency;
    LARGE_INTEGER counter;
    if (!frequency.QuadPart) {
        QueryPerformanceFrequency(&frequency);
    }
    QueryPerformanceCounter(&counter);
    return (double)counter.QuadPart / frequency.QuadPart;
}

void waitForNextFrame(double frameStart) {
    double rest = 1. / 60 - (now() - frameStart);
    Sleep(rest > .001 ? (DWORD)(rest * 1000) : 1);
}

void playSplash() {
    HDC screen = GetDC(nullptr);
    float scale = GetDeviceCaps(screen, LOGPIXELSX) / 96.f;
    ReleaseDC(nullptr, screen);
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    scale = std::min(scale, (work.right - work.left) * .8f / scene::width);
    SIZE size = {(LONG)(scene::width * scale), (LONG)(scene::height * scale)};
    Overlay overlay(instance, {(work.left + work.right - size.cx) / 2, (work.top + work.bottom - size.cy) / 2}, size);
    if (!overlay.ready()) {
        return;
    }

    double start = now(), checked = 0, closed = 0;
    while (true) {
        dispatchMessages();
        double time = now() - start;
        bool closing = skipped || quitting;
        if (!closing && !closed && time > scene::introLength && time - checked > .1) {
            checked = time;
            closing = time > splashTimeout || findDiscord();
        }
        if (closing && !closed) {
            closed = time;
        }
        double outro = closed ? (time - closed) / scene::outroLength : 0;
        if (outro >= 1) {
            break;
        }
        overlay.present([&](Gdiplus::Graphics &graphics) {
            graphics.ScaleTransform(scale, scale);
            scene::draw(graphics, time, outro);
        });
        waitForNextFrame(start + time);
    }
}

bool isDown(int key) { return GetAsyncKeyState(key) & 0x8000; }

/** Plays a transition when a click or key in Discord's window opens another page. */
class Watcher {
  public:
    /** Looks at the window in front. Returns how many milliseconds the next look can wait. */
    int look(HWND window) {
        RECT client;
        POINT corner = {0, 0};
        if (!GetClientRect(window, &client) || !ClientToScreen(window, &corner) || client.right < 200 || client.bottom < 200) {
            forget();
            return 250;
        }
        if (window != discord || client.right != width || client.bottom != height || corner.x != origin.x || corner.y != origin.y) {
            forget();
            discord = window;
            width = client.right;
            height = client.bottom;
            origin = corner;
            scale = GetDpiForWindow(window) / 96.f;
            header = headerArea(width, height, scale);
            remember();
            // Prepares the graphics card now, because that takes too long after a click.
            transition.load(page.pixels, width, height);
        }

        // A tap on a touchpad can end between two looks. Windows still reports it once.
        SHORT button = GetAsyncKeyState(VK_LBUTTON);
        bool tapped = button & 1;
        bool mouse = button & 0x8000 || isDown(VK_XBUTTON1) || isDown(VK_XBUTTON2);
        bool keys = isDown(VK_CONTROL) || isDown(VK_MENU) || isDown(VK_RETURN);
        double time = now();
        if ((mouse && !mouseWasDown) || (keys && !keysWereDown) || (tapped && !mouse && !mouseWasDown)) {
            press(time, mouse);
        }
        if (mouse || keys) {
            waiting = time + waitLength;
        }
        if (mouse) {
            released = time;
        }
        mouseWasDown = mouse;
        keysWereDown = keys;

        if (time < waiting) {
            if (holding && (time - pressed > .3 || time - released > .12 || hasMoved())) {
                release();
            }
            if (headerChange() == Change::page) {
                play();
            }
            return 8;
        }
        release();
        if (time - checked > 1) {
            checked = time;
            if (headerChange() != Change::none) {
                remember();
            }
        }
        return 15;
    }

    void forget() {
        release();
        discord = nullptr;
        waiting = 0;
    }

  private:
    // How long after a click another page can still appear.
    static constexpr double waitLength = .6;
    Transition transition{instance, windowClass};
    Picture page, fresh, strip;
    HWND discord = nullptr;
    int width = 0, height = 0;
    POINT origin = {}, cursor = {};
    RECT header = {};
    float scale = 1;
    double pressed = 0, released = 0, waiting = 0, checked = 0;
    bool mouseWasDown = false, keysWereDown = false, holding = false;

    void remember() {
        page.capture(origin, width, height);
        checked = now();
    }

    Change headerChange() {
        POINT corner = {origin.x + header.left, origin.y};
        if (!page.pixels || !strip.capture(corner, header.right - header.left, header.bottom)) {
            return Change::none;
        }
        return compareHeader(page, strip, {header.left, 0}, header, scale);
    }

    bool hasMoved() const {
        POINT place;
        GetCursorPos(&place);
        return abs(place.x - cursor.x) > 6 * scale || abs(place.y - cursor.y) > 6 * scale;
    }

    void press(double time, bool mouse) {
        release();
        waiting = time + waitLength;
        pressed = released = time;
        GetCursorPos(&cursor);
        if (!page.pixels || !fresh.capture(origin, width, height)) {
            return;
        }
        if (compareHeader(page, fresh, {0, 0}, header, scale) == Change::page) {
            // The page has already changed.
            play();
            return;
        }
        page.swap(fresh);
        // Keeps the old page on the screen while Discord switches, so the new one does not flash before the bands.
        // Only clicks on the server list, the channel list and the tabs do that.
        float x = (cursor.x - origin.x) / scale, y = (cursor.y - origin.y) / scale;
        bool navigation = x >= 0 && y >= 0 && cursor.x < origin.x + width && cursor.y < origin.y + height - 70 * scale &&
                          (x < 380 || (y < 40 && cursor.x < origin.x + width - 180 * scale));
        if (mouse && navigation && transition.isUnseen() && transition.load(page.pixels, width, height)) {
            holding = transition.present(origin, scale, 0, 0);
        }
    }

    void release() {
        if (holding) {
            transition.hide();
        }
        holding = false;
    }

    void play() {
        if (holding || transition.load(page.pixels, width, height)) {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
            double start = now(), time = 0;
            while (!quitting && time < Transition::length && GetForegroundWindow() == discord) {
                double progress = time / Transition::length;
                if (!transition.present(origin, scale, progress * progress * (3 - 2 * progress), time)) {
                    break;
                }
                dispatchMessages();
                // Presenting does not wait while the screen is off.
                if (now() - start - time < .001) {
                    Sleep(1);
                }
                time = now() - start;
            }
            transition.hide();
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL);
        }
        holding = false;
        waiting = 0;
        if (!transition.isUnseen()) {
            // Windows needs a moment to take the hidden window off the screen.
            Sleep(50);
        }
        remember();
    }
};

/** Starts a program without a console window. Returns its process, or null. */
HANDLE run(std::wstring command) {
    STARTUPINFOW startup = {};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process;
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, root.c_str(), &startup, &process)) {
        return nullptr;
    }
    CloseHandle(process.hThread);
    return process.hProcess;
}

/** Asks the launcher for a new version of the mod every half an hour, until it has offered one. */
class UpdateCheck {
  public:
    ~UpdateCheck() { CloseHandle(process); }

    void look() {
        if (process) {
            DWORD code;
            if (WaitForSingleObject(process, 0) != WAIT_TIMEOUT) {
                done = GetExitCodeProcess(process, &code) && code == updateFound;
                CloseHandle(process);
                process = nullptr;
            }
        } else if (updates && !done && now() - checked > updateInterval) {
            checked = now();
            process = run(L"\"" + root + L"runtime\\node.exe\" \"" + root + L"mod\\scripts\\launch.ts\" --directory \"" +
                          root.substr(0, root.size() - 1) + L"\" --check-update" + options);
        }
    }

  private:
    HANDLE process = nullptr;
    double checked = now();
    bool done = false;
};

void watchDiscord() {
    HANDLE process = nullptr;
    HWND known = nullptr;
    std::unique_ptr<Watcher> watcher(transitions ? new Watcher : nullptr);
    std::unique_ptr<Notices> notices(cards ? new Notices(instance, animated) : nullptr);
    UpdateCheck update;
    double searching = now();
    while (!quitting) {
        if (!process) {
            if (HWND window = findDiscord()) {
                DWORD id;
                GetWindowThreadProcessId(window, &id);
                process = OpenProcess(SYNCHRONIZE, FALSE, id);
                setWindowIcon(instance, window);
            }
            if (!process && now() - searching > searchTimeout) {
                return;
            }
        } else if (WaitForSingleObject(process, 0) != WAIT_TIMEOUT) {
            // Discord may be restarting itself.
            CloseHandle(process);
            process = nullptr;
            searching = now();
        }

        if (process) {
            update.look();
        }

        HWND window = GetForegroundWindow();
        int rest = 250;
        if (watcher && process && window && (window == known || isDiscord(window))) {
            known = window;
            rest = watcher->look(window);
        } else if (watcher) {
            known = nullptr;
            watcher->forget();
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, rest, QS_ALLINPUT);
        dispatchMessages();
    }
    if (process) {
        CloseHandle(process);
    }
}

std::vector<HANDLE> discordProcesses() {
    std::vector<HANDLE> processes;
    HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry;
    entry.dwSize = sizeof(entry);
    for (BOOL found = Process32FirstW(all, &entry); found && processes.size() < MAXIMUM_WAIT_OBJECTS; found = Process32NextW(all, &entry)) {
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE | SYNCHRONIZE, FALSE, entry.th32ProcessID);
        if (process && belongsToDiscord(process)) {
            processes.push_back(process);
        } else if (process) {
            CloseHandle(process);
        }
    }
    CloseHandle(all);
    return processes;
}

bool discordRuns() {
    std::vector<HANDLE> processes = discordProcesses();
    for (HANDLE process : processes) {
        CloseHandle(process);
    }
    return !processes.empty();
}

/** Closing its window only hides Discord, so this ends it like Windows does when it shuts down. */
void endDiscord() {
    EnumWindows(
        [](HWND window, LPARAM) -> BOOL {
            DWORD id;
            GetWindowThreadProcessId(window, &id);
            HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
            if (process && belongsToDiscord(process)) {
                DWORD_PTR answer;
                SendMessageTimeoutW(window, WM_QUERYENDSESSION, 0, ENDSESSION_CLOSEAPP, SMTO_ABORTIFHUNG, 1000, &answer);
                SendMessageTimeoutW(window, WM_ENDSESSION, TRUE, ENDSESSION_CLOSEAPP, SMTO_ABORTIFHUNG, 1000, &answer);
            }
            CloseHandle(process);
            return TRUE;
        },
        0);
    std::vector<HANDLE> processes = discordProcesses();
    if (!processes.empty()) {
        WaitForMultipleObjects((DWORD)processes.size(), processes.data(), TRUE, 4000);
    }
    for (HANDLE process : processes) {
        TerminateProcess(process, 0);
        WaitForSingleObject(process, 2000);
        CloseHandle(process);
    }
}

/** Whether a full-screen game, a presentation or the lock screen is in front. */
bool isBusy() {
    QUERY_USER_NOTIFICATION_STATE state;
    return SUCCEEDED(SHQueryUserNotificationState(&state)) &&
           (state == QUNS_NOT_PRESENT || state == QUNS_BUSY || state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_PRESENTATION_MODE);
}

/** Shows the card until the user answers or Discord ends. */
offer::Button askForUpdate(const std::wstring &version) {
    HDC screen = GetDC(nullptr);
    float scale = GetDeviceCaps(screen, LOGPIXELSX) / 96.f;
    ReleaseDC(nullptr, screen);
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    SIZE size = {(LONG)(offer::width * scale), (LONG)(offer::height * scale)};
    POINT place = {work.right - size.cx - (LONG)(12 * scale), work.bottom - size.cy - (LONG)(12 * scale)};
    Overlay overlay(instance, place, size, offerClass);
    double start = now(), checked = start;
    while (overlay.ready() && !quitting) {
        double time = now() - start, away = 1 - scene::easeOut(scene::clamp(time / .45));
        overlay.move({place.x + (LONG)(away * (size.cx + 12 * scale)), place.y});
        POINT cursor;
        GetCursorPos(&cursor);
        offer::Button hovered = offer::buttonAt((cursor.x - place.x) / scale, (cursor.y - place.y) / scale);
        overlay.present([&](Gdiplus::Graphics &graphics) {
            graphics.ScaleTransform(scale, scale);
            offer::draw(graphics, version, hovered, time);
        });
        dispatchMessages();
        if (skipped && hovered != offer::Button::none) {
            return hovered;
        }
        skipped = false;
        if (now() - checked > 2) {
            checked = now();
            if (!discordRuns()) {
                break;
            }
        }
        Sleep(16);
    }
    return offer::Button::later;
}

void offerUpdate(const std::wstring &version) {
    CreateMutexW(nullptr, FALSE, L"DiscordP3ROffer");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        return;
    }
    while (isBusy()) {
        if (!discordRuns()) {
            return;
        }
        Sleep(3000);
    }
    if (askForUpdate(version) != offer::Button::update) {
        return;
    }
    // Discord stays open during the download. The launcher shows its own window if something fails.
    std::wstring launcher = L"\"" + root + L"Discord P3R.exe\"";
    HANDLE process = run(launcher + L" --update-only" + options);
    DWORD code = 1;
    if (process) {
        WaitForSingleObject(process, INFINITE);
        GetExitCodeProcess(process, &code);
        CloseHandle(process);
    }
    if (code == 0) {
        endDiscord();
        CloseHandle(run(launcher + options));
    }
}

void explainMissingTheme() {
    MessageBoxW(nullptr,
                offer::russian() ? L"Discord изменил формат тем, поэтому эта версия запущена без темы Persona 3 Reload. Тема вернётся с обновлением мода."
                                 : L"Discord changed its theme format, so this version runs without the Persona 3 Reload theme. An update of the mod will bring it back.",
                L"Discord P3R", MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST);
}

/** Ends the players of earlier starts, which can belong to an older version. */
void endOtherPlayers() {
    for (int attempt = 0; attempt < 30; attempt++) {
        HWND window = FindWindowW(windowClass, nullptr);
        if (!window) {
            return;
        }
        PostMessageW(window, WM_CLOSE, 0, 0);
        Sleep(100);
    }
}
} // namespace

int WINAPI wWinMain(HINSTANCE handleOfInstance, HINSTANCE, PWSTR, int) {
    int count;
    PWSTR *arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!arguments || count < 2) {
        return 2;
    }
    instance = handleOfInstance;
    builds = std::wstring(arguments[1]) + L"\\";
    root = builds.substr(0, builds.find_last_of(L"\\/", builds.size() - 2) + 1);
    bool replace = false;
    std::wstring version;
    for (int index = 2; index < count; index++) {
        std::wstring argument = arguments[index];
        if (argument == L"--offer" && index + 1 < count) {
            version = arguments[++index];
        } else if (argument == L"--unthemed") {
            explainMissingTheme();
            return 0;
        } else if (argument == L"--replace") {
            replace = true;
        } else {
            options += L" " + argument;
            splash &= argument != L"--no-splash";
            transitions &= argument != L"--no-transitions";
            updates &= argument != L"--no-update-notice" && argument != L"--no-mod-update";
            cards &= argument != L"--windows-notifications";
        }
    }

    // Respect "Animation effects" in Windows settings.
    BOOL animations = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0);
    splash = splash && animations && !replace;
    transitions = transitions && animations;
    animated = animations;

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW type = {};
    type.lpfnWndProc = handle;
    type.hInstance = instance;
    type.hCursor = LoadCursorW(nullptr, (PCWSTR)IDC_ARROW);
    type.lpszClassName = windowClass;
    if (!version.empty()) {
        type.lpszClassName = offerClass;
    } else {
        endOtherPlayers();
    }
    RegisterClassW(&type);
    // Lets the launcher and the installer ask this program to end at any time.
    CreateWindowExW(WS_EX_TOOLWINDOW, type.lpszClassName, L"Discord P3R", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token;
    if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) {
        return 1;
    }

    if (!version.empty()) {
        offerUpdate(version);
        return 0;
    }
    // Do not cover a Discord that is already open.
    if (splash && !findDiscord()) {
        // Without this Windows rounds every pause up to 16 ms, which halves the frame rate.
        timeBeginPeriod(1);
        playSplash();
        timeEndPeriod(1);
    }
    if (!quitting) {
        std::wstring icon = writeIcon(instance, root);
        if (!icon.empty() && SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
            updateShortcuts(root, icon);
        }
        watchDiscord();
    }
    return 0;
}
