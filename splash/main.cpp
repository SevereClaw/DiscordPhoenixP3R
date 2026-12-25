// Usage: splash.exe BUILDS_DIRECTORY
// Plays the opening animation until a window of a program inside BUILDS_DIRECTORY appears.
#include "scene.h"
#include <shellapi.h>
#include <string>

namespace {
const double timeout = 25;
std::wstring builds;
bool closing = false;

BOOL CALLBACK findDiscord(HWND window, LPARAM found) {
    RECT area;
    if (!IsWindowVisible(window) || !GetWindowRect(window, &area) || area.right - area.left < 200 || area.bottom - area.top < 200) {
        return TRUE;
    }
    DWORD id;
    GetWindowThreadProcessId(window, &id);
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
    if (!process) {
        return TRUE;
    }
    wchar_t path[2048];
    DWORD length = 2048;
    if (QueryFullProcessImageNameW(process, 0, path, &length) && length > builds.size() &&
        CompareStringOrdinal(path, (int)builds.size(), builds.c_str(), (int)builds.size(), TRUE) == CSTR_EQUAL) {
        *(bool *)found = true;
    }
    CloseHandle(process);
    return !*(bool *)found;
}

bool discordIsOpen() {
    bool found = false;
    EnumWindows(findDiscord, (LPARAM)&found);
    return found;
}

LRESULT CALLBACK handle(HWND window, UINT message, WPARAM wide, LPARAM low) {
    switch (message) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_CLOSE:
    case WM_LBUTTONDOWN:
        closing = true;
        return 0;
    }
    return DefWindowProcW(window, message, wide, low);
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
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    int count;
    PWSTR *arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!arguments || count != 2) {
        return 2;
    }
    builds = std::wstring(arguments[1]) + L"\\";

    // Respect "Animation effects" in Windows settings, and do not cover a Discord that is already open.
    BOOL animations = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0);
    if (!animations || discordIsOpen()) {
        return 0;
    }

    SetProcessDPIAware();
    HDC screen = GetDC(nullptr);
    float scale = GetDeviceCaps(screen, LOGPIXELSX) / 96.f;
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    float available = (work.right - work.left) * .8f / scene::width;
    scale = scale < available ? scale : available;
    SIZE size = {(LONG)(scene::width * scale), (LONG)(scene::height * scale)};
    POINT position = {(work.left + work.right - size.cx) / 2, (work.top + work.bottom - size.cy) / 2}, origin = {0, 0};

    WNDCLASSW type = {};
    type.lpfnWndProc = handle;
    type.hInstance = instance;
    type.hCursor = LoadCursorW(nullptr, (PCWSTR)IDC_ARROW);
    type.lpszClassName = L"DiscordP3RSplash";
    RegisterClassW(&type);
    HWND window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, type.lpszClassName, L"Discord P3R",
                                  WS_POPUP, position.x, position.y, size.cx, size.cy, nullptr, nullptr, instance, nullptr);

    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token;
    if (!window || Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) {
        return 1;
    }

    BITMAPINFO info = {};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), size.cx, -size.cy, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void *pixels;
    HDC memory = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    if (!bitmap) {
        return 1;
    }
    SelectObject(memory, bitmap);
    ShowWindow(window, SW_SHOWNOACTIVATE);

    double start = now(), checked = 0, closed = 0;
    while (true) {
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            DispatchMessageW(&message);
        }
        double time = now() - start;
        if (!closing && time > scene::introLength && time - checked > .1) {
            checked = time;
            closing = time > timeout || discordIsOpen();
        }
        if (closing && !closed) {
            closed = time;
        }
        double outro = closed ? (time - closed) / scene::outroLength : 0;
        if (outro >= 1) {
            break;
        }

        {
            Gdiplus::Bitmap frame(size.cx, size.cy, size.cx * 4, PixelFormat32bppPARGB, (BYTE *)pixels);
            Gdiplus::Graphics graphics(&frame);
            graphics.Clear(Gdiplus::Color(0, 0, 0, 0));
            graphics.ScaleTransform(scale, scale);
            scene::draw(graphics, time, outro);
        }
        BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(window, screen, &position, &size, memory, &origin, 0, &blend, ULW_ALPHA);

        double rest = 1. / 60 - (now() - start - time);
        Sleep(rest > .001 ? (DWORD)(rest * 1000) : 1);
    }
    return 0;
}
