// A transparent window above all others that never takes the focus.
#pragma once
#include "scene.h"

const wchar_t windowClass[] = L"DiscordP3RSplash";

class Overlay {
  public:
    Overlay(HINSTANCE instance, POINT position, SIZE size, DWORD style = 0) : position(position), size(size) {
        BITMAPINFO info = {};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), size.cx, -size.cy, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
        previous = SelectObject(memory, bitmap);
        window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | style, windowClass, L"Discord P3R",
                                 WS_POPUP, position.x, position.y, size.cx, size.cy, nullptr, nullptr, instance, nullptr);
    }
    Overlay(const Overlay &) = delete;
    ~Overlay() {
        DestroyWindow(window);
        SelectObject(memory, previous);
        DeleteObject(bitmap);
        DeleteDC(memory);
        ReleaseDC(nullptr, screen);
    }

    bool ready() const { return window && bitmap; }

    template <class Draw> void present(Draw draw) {
        {
            memset(pixels, 0, (size_t)size.cx * size.cy * 4);
            Gdiplus::Bitmap frame(size.cx, size.cy, size.cx * 4, PixelFormat32bppPARGB, (BYTE *)pixels);
            Gdiplus::Graphics graphics(&frame);
            draw(graphics, (DWORD *)pixels);
        }
        POINT origin = {0, 0};
        BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(window, screen, &position, &size, memory, &origin, 0, &blend, ULW_ALPHA);
        ShowWindow(window, SW_SHOWNOACTIVATE);
    }

  private:
    POINT position;
    SIZE size;
    HDC screen = GetDC(nullptr), memory = CreateCompatibleDC(screen);
    HBITMAP bitmap;
    HGDIOBJ previous;
    void *pixels = nullptr;
    HWND window;
};
