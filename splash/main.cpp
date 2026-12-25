// Usage: splash.exe BUILDS_DIRECTORY [--no-splash] [--no-transitions]
// Plays the opening animation until a window of a program inside BUILDS_DIRECTORY appears.
// Then stays until that program ends, and plays a transition whenever it opens another page.
#include "header.h"
#include "overlay.h"
#include <shellapi.h>
#include <string>

namespace {
const double splashTimeout = 25, searchTimeout = 60, inputTimeout = .8, inputDelay = .15;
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
        overlay.present([&](Gdiplus::Graphics &graphics, DWORD *) {
            graphics.ScaleTransform(scale, scale);
            scene::draw(graphics, time, outro);
        });
        waitForNextFrame(start + time);
    }
}

void playTransition(HWND discord, float scale) {
    RECT client;
    POINT corner = {0, 0};
    GetClientRect(discord, &client);
    ClientToScreen(discord, &corner);
    scene::Transition transition(client.right, client.bottom, scale);
    // Clicks and keys go through to Discord.
    Overlay overlay(instance, corner, {client.right, client.bottom}, WS_EX_TRANSPARENT);
    double start = now(), time = 0;
    while (overlay.ready() && !quitting && time < scene::transitionLength && GetForegroundWindow() == discord) {
        overlay.present([&](Gdiplus::Graphics &graphics, DWORD *pixels) { transition.draw(graphics, pixels, time); });
        waitForNextFrame(start + time);
        dispatchMessages();
        time = now() - start;
    }
}

bool pressedAnything() {
    bool pressed = false;
    for (int key : {VK_LBUTTON, VK_XBUTTON1, VK_XBUTTON2, VK_RETURN, VK_CONTROL, VK_MENU}) {
        pressed |= GetAsyncKeyState(key) != 0;
    }
    return pressed;
}

void watchDiscord() {
    HANDLE process = nullptr;
    Header header;
    double searching = now(), pressed = -inputTimeout, changed = -inputDelay;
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
        bool active = process && window && isDiscord(window);
        if (active) {
            float scale = GetDpiForWindow(window) / 96.f;
            if (pressedAnything()) {
                pressed = now();
            }
            if (header.changed(window, scale)) {
                changed = now();
            }
            // The page can change before Windows reports the click that opened it.
            if (now() - changed < inputDelay && now() - pressed < inputTimeout) {
                pressed = -inputTimeout;
                changed = -inputDelay;
                playTransition(window, scale);
                header.forget();
            }
        } else {
            header.forget();
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, active ? 40 : 250, QS_ALLINPUT);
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
        playSplash();
    }
    if (transitions && !quitting) {
        CreateMutexW(nullptr, FALSE, L"DiscordP3RTransitions");
        if (GetLastError() != ERROR_ALREADY_EXISTS) {
            watchDiscord();
        }
    }
    return 0;
}
