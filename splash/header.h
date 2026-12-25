// Notices that Discord opened another page by comparing the strip that holds its title and channel name.
#pragma once
#include <windows.h>
#include <algorithm>
#include <unordered_map>
#include <vector>

class Header {
  public:
    /** Reads the strip from the screen. Returns whether it now shows another page of the same window. */
    bool changed(HWND window, float scale) {
        RECT client;
        POINT corner = {0, 0};
        GetClientRect(window, &client);
        ClientToScreen(window, &corner);
        // Skips the server and channel lists on the left, and the search box and buttons on the right.
        int left = (int)(380 * scale), right = std::max(left + (int)(150 * scale), (int)(client.right - 500 * scale));
        RECT area = {corner.x + left, corner.y, corner.x + std::min(right, (int)client.right), corner.y + (int)(80 * scale)};
        std::vector<DWORD> pixels = capture(area);

        bool same = window == lastWindow && EqualRect(&area, &lastArea) && !pixels.empty();
        size_t different = 0;
        for (size_t index = 0; same && index < pixels.size(); index++) {
            different += distance(pixels[index], last[index]) > 24;
        }
        // A dialog dims the background, while another page keeps it.
        bool result = different >= 24 * scale * scale && distance(background(pixels), background(last)) <= 2;
        lastWindow = window;
        lastArea = area;
        last.swap(pixels);
        return result;
    }

    void forget() { lastWindow = nullptr; }

  private:
    HWND lastWindow = nullptr;
    RECT lastArea = {};
    std::vector<DWORD> last;

    static int distance(DWORD one, DWORD other) {
        int result = 0;
        for (int shift = 0; shift < 24; shift += 8) {
            result = std::max(result, abs((int)(one >> shift & 255) - (int)(other >> shift & 255)));
        }
        return result;
    }

    static DWORD background(const std::vector<DWORD> &pixels) {
        std::unordered_map<DWORD, int> counts;
        DWORD best = 0;
        int most = 0;
        for (DWORD pixel : pixels) {
            int count = ++counts[pixel & 0xffffff];
            if (count > most) {
                most = count;
                best = pixel & 0xffffff;
            }
        }
        return best;
    }

    static std::vector<DWORD> capture(const RECT &area) {
        int width = area.right - area.left, height = area.bottom - area.top;
        std::vector<DWORD> pixels;
        if (width <= 0 || height <= 0) {
            return pixels;
        }
        BITMAPINFO info = {};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        HDC screen = GetDC(nullptr), memory = CreateCompatibleDC(screen);
        void *bits;
        if (HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0)) {
            HGDIOBJ previous = SelectObject(memory, bitmap);
            if (BitBlt(memory, 0, 0, width, height, screen, area.left, area.top, SRCCOPY)) {
                GdiFlush();
                pixels.assign((DWORD *)bits, (DWORD *)bits + width * height);
            }
            SelectObject(memory, previous);
            DeleteObject(bitmap);
        }
        DeleteDC(memory);
        ReleaseDC(nullptr, screen);
        return pixels;
    }
};
