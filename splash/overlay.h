// A transparent window that Windows draws from memory, for the opening animation and the update card.
#pragma once
#include "scene.h"

const wchar_t windowClass[] = L"DiscordP3RSplash", offerClass[] = L"DiscordP3ROffer";

class Overlay {
  public:
    Overlay(HINSTANCE instance, POINT position, SIZE size, const wchar_t *className = windowClass) : position(position), size(size) {
        BITMAPINFO info = {};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), size.cx, -size.cy, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
        previous = SelectObject(memory, bitmap);
        window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, className, L"Discord P3R", WS_POPUP,
                                 position.x, position.y, size.cx, size.cy, nullptr, nullptr, instance, nullptr);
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

    void move(POINT place) { position = place; }

    template <class Draw> void present(Draw draw) {
        present(draw, [](HDC, SIZE) {});
    }

    /** `finish` draws on top of `draw` without GDI+. */
    template <class Draw, class Finish> void present(Draw draw, Finish finish) {
        {
            Gdiplus::Bitmap frame(size.cx, size.cy, size.cx * 4, PixelFormat32bppPARGB, (BYTE *)pixels);
            Gdiplus::Graphics graphics(&frame);
            graphics.Clear(Gdiplus::Color(0, 0, 0, 0));
            draw(graphics);
        }
        finish(memory, size);
        GdiFlush();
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
