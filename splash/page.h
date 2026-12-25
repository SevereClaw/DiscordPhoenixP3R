// Pictures of Discord's window, and the check whether it shows another page than before.
#pragma once
#include <windows.h>
#include <algorithm>
#include <unordered_map>
#include <utility>

/** A copy of an area of the screen. */
class Picture {
  public:
    int width = 0, height = 0;
    DWORD *pixels = nullptr;

    Picture() = default;
    Picture(const Picture &) = delete;
    ~Picture() { release(); }

    bool capture(POINT corner, int newWidth, int newHeight) {
        HDC screen = GetDC(nullptr);
        if (newWidth != width || newHeight != height) {
            release();
            BITMAPINFO info = {};
            info.bmiHeader = {sizeof(BITMAPINFOHEADER), newWidth, -newHeight, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
            bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, (void **)&pixels, nullptr, 0);
            if (bitmap) {
                memory = CreateCompatibleDC(screen);
                previous = SelectObject(memory, bitmap);
                width = newWidth;
                height = newHeight;
            }
        }
        bool copied = bitmap && BitBlt(memory, 0, 0, width, height, screen, corner.x, corner.y, SRCCOPY);
        GdiFlush();
        ReleaseDC(nullptr, screen);
        return copied;
    }

    void swap(Picture &other) {
        std::swap(width, other.width);
        std::swap(height, other.height);
        std::swap(pixels, other.pixels);
        std::swap(memory, other.memory);
        std::swap(bitmap, other.bitmap);
        std::swap(previous, other.previous);
    }

  private:
    HDC memory = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ previous = nullptr;

    void release() {
        if (bitmap) {
            SelectObject(memory, previous);
            DeleteObject(bitmap);
            DeleteDC(memory);
        }
        bitmap = nullptr;
        width = height = 0;
    }
};

/** The strip with the page title and channel name, relative to the window. */
inline RECT headerArea(int width, int height, float scale) {
    // Skips the server and channel lists on the left, and the search box and buttons on the right.
    LONG left = std::min((LONG)(380 * scale), (LONG)width / 2), right = std::max(left + (LONG)(150 * scale), (LONG)(width - 500 * scale));
    return {left, 0, std::min(right, (LONG)width), std::min((LONG)(80 * scale), (LONG)height)};
}

enum class Change { none, details, page };

/** Compares the header of `before` with `after`, which starts at `offset` in the same window. */
inline Change compareHeader(const Picture &before, const Picture &after, POINT offset, const RECT &header, float scale) {
    auto distance = [](DWORD one, DWORD other) {
        int result = 0;
        for (int shift = 0; shift < 24; shift += 8) {
            result = std::max(result, abs((int)(one >> shift & 255) - (int)(other >> shift & 255)));
        }
        return result;
    };
    auto oldRow = [&](int y) { return before.pixels + (size_t)y * before.width; };
    auto newRow = [&](int y) { return after.pixels + (size_t)(y - offset.y) * after.width - offset.x; };
    size_t different = 0;
    for (int y = header.top; y < header.bottom; y++) {
        for (int x = header.left; x < header.right; x++) {
            different += distance(oldRow(y)[x], newRow(y)[x]) > 24;
        }
    }
    if (!different) {
        return Change::none;
    }

    // A dialog dims the background, while another page keeps it.
    auto background = [&](auto row) {
        std::unordered_map<DWORD, int> counts;
        std::pair<int, DWORD> most;
        for (int y = header.top; y < header.bottom; y++) {
            for (int x = header.left; x < header.right; x++) {
                DWORD color = row(y)[x] & 0xffffff;
                most = std::max(most, {++counts[color], color});
            }
        }
        return most.second;
    };
    bool enough = different >= 24 * scale * scale;
    return enough && distance(background(oldRow), background(newRow)) <= 2 ? Change::page : Change::details;
}
