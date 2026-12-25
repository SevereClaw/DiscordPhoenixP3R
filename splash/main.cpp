// Usage: splash.exe BUILDS_DIRECTORY [--no-splash] [--no-transitions]
// Plays the opening animation until a window of a program inside BUILDS_DIRECTORY appears.
// Then stays until that program ends, and plays a transition whenever it opens another page.
#include "overlay.h"
#include "page.h"
#include "transition.h"
#include <shellapi.h>
#include <string>
#include <timeapi.h>

namespace {
const double splashTimeout = 25, searchTimeout = 60;
HINSTANCE instance;
std::wstring builds;
bool skipped = false, quitting = false;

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
    wchar_t path[2048];
    DWORD length = 2048;
    bool result = QueryFullProcessImageNameW(process, 0, path, &length) && length > builds.size() &&
                  CompareStringOrdinal(path, (int)builds.size(), builds.c_str(), (int)builds.size(), TRUE) == CSTR_EQUAL;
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

void watchDiscord() {
    HANDLE process = nullptr;
    HWND known = nullptr;
    Watcher watcher;
    double searching = now();
    while (!quitting) {
        if (!process) {
            if (HWND window = findDiscord()) {
                DWORD id;
                GetWindowThreadProcessId(window, &id);
                process = OpenProcess(SYNCHRONIZE, FALSE, id);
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

        HWND window = GetForegroundWindow();
        int rest = 250;
        if (process && window && (window == known || isDiscord(window))) {
            known = window;
            rest = watcher.look(window);
        } else {
            known = nullptr;
            watcher.forget();
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, rest, QS_ALLINPUT);
        dispatchMessages();
    }
    if (process) {
        CloseHandle(process);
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
    bool splash = true, transitions = true;
    for (int index = 2; index < count; index++) {
        splash &= wcscmp(arguments[index], L"--no-splash") != 0;
        transitions &= wcscmp(arguments[index], L"--no-transitions") != 0;
    }

    // Respect "Animation effects" in Windows settings.
    BOOL animations = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0);
    if (!animations) {
        return 0;
    }

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW type = {};
    type.lpfnWndProc = handle;
    type.hInstance = instance;
    type.hCursor = LoadCursorW(nullptr, (PCWSTR)IDC_ARROW);
    type.lpszClassName = windowClass;
    RegisterClassW(&type);
    // Lets the launcher and the installer ask this program to end at any time.
    CreateWindowExW(WS_EX_TOOLWINDOW, windowClass, L"Discord P3R", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token;
    if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) {
        return 1;
    }

    // Do not cover a Discord that is already open.
    if (splash && !findDiscord()) {
        // Without this Windows rounds every pause up to 16 ms, which halves the frame rate.
        timeBeginPeriod(1);
        playSplash();
        timeEndPeriod(1);
    }
    if (transitions && !quitting) {
        CreateMutexW(nullptr, FALSE, L"DiscordP3RTransitions");
        if (GetLastError() != ERROR_ALREADY_EXISTS) {
            watchDiscord();
        }
    }
    return 0;
}
