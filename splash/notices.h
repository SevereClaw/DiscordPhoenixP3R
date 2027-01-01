// Shows Discord's notifications as cards in the style of the game.
#pragma once
#include "overlay.h"
#include "text.h"
#include "toasts.h"
#include <algorithm>
#include <atomic>
#include <dwmapi.h>
#include <memory>
#include <shellapi.h>
#include <shlwapi.h>
#include <thread>

const wchar_t noticeClass[] = L"DiscordP3RNotice";

namespace notice {
using namespace Gdiplus;

const float width = 400, height = 112, buttonsHeight = 40, buttonsRight = 344, buttonsWidth = 248, widestButtons = 304, buttonGap = 14;
const TextWriter::Style title = {16, 22, true, false, false}, body = {14, 19, false, true, false}, label = {13, 18, true, false, true};

inline float cardHeight(const Toast &toast) { return height + (toast.buttons.empty() ? 0 : buttonsHeight); }

struct Buttons {
    size_t count;
    float left[2], width[2];
};

/** Buttons are equally wide unless a long caption needs the space of a short one. They grow to the left when both need more. */
inline Buttons arrange(const Toast &toast, TextWriter &text) {
    Buttons buttons = {std::min<size_t>(toast.buttons.size(), 2), {}, {}};
    for (size_t index = 0; index < buttons.count; index++) {
        buttons.width[index] = std::max(48.f, ceilf(text.measure(toast.buttons[index].first, label)) + 20);
    }
    const float total = std::clamp(buttons.width[0] + buttons.width[1], buttonsWidth, widestButtons), half = total / 2;
    if (buttons.count == 1) {
        buttons.width[0] = std::clamp(buttons.width[0], half, total);
    } else if (buttons.count == 2) {
        float &first = buttons.width[0], &second = buttons.width[1];
        first = first > half && second < half ? std::min(first, total - second) : second > half && first < half ? std::max(first, total - second) : half;
        second = total - first;
    }
    buttons.left[0] = buttonsRight - total;
    buttons.left[1] = buttons.left[0] + buttons.width[0] + buttonGap;
    return buttons;
}

/** Whether a message only says that its sender started the call that another card already shows. */
inline bool repeats(const Toast &message, const Toast &call) {
    return call.call && !message.call && message.lines.size() > 1 && !call.lines.empty() && message.lines[0] == call.lines[0] &&
           message.lines[1].compare(0, call.lines[0].size(), call.lines[0]) == 0;
}

enum : int { nowhere = -3, close = -2, whole = -1 };

/** Returns the part of the card at a point: the card itself, the cross, or the index of a button. */
inline int partAt(const Toast &toast, const Buttons &buttons, float x, float y) {
    if (x < 8 || y < 8 || x > width - 8 || y > cardHeight(toast) - 8) {
        return nowhere;
    }
    if (x > width - 44 && y < 36) {
        return close;
    }
    for (size_t index = 0; index < buttons.count; index++) {
        if (y > height - 12 && x > buttons.left[index] - 8 && x < buttons.left[index] + buttons.width[index]) {
            return (int)index;
        }
    }
    return whole;
}

inline float leanOf(const Toast &toast) { return (cardHeight(toast) - 18) * .2f; }

/** Draws everything but the text. */
inline void draw(Graphics &g, const Toast &toast, const Buttons &buttons, Image *picture, int hovered, double age) {
    using scene::rgba;
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    float bottom = cardHeight(toast) - 10, lean = leanOf(toast);
    // `right` belongs to the lower edge.
    auto slab = [&](float right, const Brush &brush) {
        PointF points[] = {{8 + lean, 8}, {right + lean, 8}, {right, bottom}, {8, bottom}};
        g.FillPolygon(&brush, points, 4);
    };

    SolidBrush cyan(rgba(palette->accent));
    PointF shade[] = {{lean, 16}, {width - 1, 16}, {width - 1 - lean, bottom + 8}, {0, bottom + 8}};
    SolidBrush blue(rgba(palette->main, .92));
    g.FillPolygon(&blue, shade, 4);
    LinearGradientBrush sky(PointF(0, 0), PointF(width, bottom), rgba(palette->night), rgba(hovered == nowhere ? palette->dusk : palette->sky));
    slab(width - 8 - lean, sky);
    slab(20, cyan);

    GraphicsPath shape;
    const PointF outline[] = {{8 + lean, 8}, {width - 8, 8}, {width - 8 - lean, bottom}, {8, bottom}};
    shape.AddPolygon(outline, 4);
    GraphicsState state = g.Save();
    g.SetClip(&shape);
    float head = (float)(age * 520) - 80;
    const PointF light[] = {{head + 50, 0}, {head + 130, 0}, {head + 90, bottom + 10}, {head + 10, bottom + 10}};
    SolidBrush glow(rgba(palette->light, .28));
    g.FillPolygon(&glow, light, 4);
    double flash = 1 - scene::span(age, .12, .45);
    if (flash > 0) {
        SolidBrush bright(rgba(0xffffff, flash * .8));
        g.FillPath(&bright, &shape);
    }
    g.Restore(state);
    Pen edge(rgba(0xffffff), 2);
    edge.SetLineJoin(LineJoinMiter);
    g.DrawPolygon(&edge, outline, 4);

    RectF face(17 + lean, 26, 52, 52);
    if (picture && picture->GetLastStatus() == Ok) {
        GraphicsPath circle;
        circle.AddEllipse(face);
        state = g.Save();
        g.SetClip(&circle);
        g.DrawImage(picture, face);
        g.Restore(state);
    } else {
        LinearGradientBrush moon(PointF(face.X, face.Y), PointF(face.X + face.Width, face.Y + face.Height), rgba(0xffffff), rgba(palette->moon));
        g.FillEllipse(&moon, face);
        Pen hand(rgba(palette->hand), 3);
        g.DrawLine(&hand, face.X + 26, 53.f, face.X + 26, 36.f);
        g.DrawLine(&hand, face.X + 26, 52.f, face.X + 35, 58.f);
    }
    Pen ring(rgba(palette->accent), 3);
    g.DrawEllipse(&ring, face);

    if (hovered != nowhere) {
        Pen cross(rgba(hovered == close ? 0xffffff : palette->light), 2);
        g.DrawLine(&cross, width - 33, 18.f, width - 23, 28.f);
        g.DrawLine(&cross, width - 23, 18.f, width - 33, 28.f);
    }
    for (size_t index = 0; index < buttons.count; index++) {
        float left = buttons.left[index], right = left + buttons.width[index], top = height - 10, base = top + 28;
        const PointF button[] = {{left, top}, {right, top}, {right - 6, base}, {left - 6, base}};
        bool bright = hovered == (int)index;
        SolidBrush fill(index ? rgba(palette->accent, bright ? .35 : .1) : rgba(bright ? palette->light : 0xffffff));
        g.FillPolygon(&fill, button, 4);
        if (index) {
            Pen border(rgba(palette->light), 1.5f);
            g.DrawPolygon(&border, button, 4);
        }
    }
}

inline void write(TextWriter &text, const Toast &toast, const Buttons &buttons) {
    float left = 82 + leanOf(toast);
    std::wstring message;
    for (size_t index = 1; index < toast.lines.size(); index++) {
        message += (index > 1 ? L"\n" : L"") + toast.lines[index];
    }
    text.write(toast.lines.empty() ? L"Discord" : toast.lines[0], title, left, 19, width - 46 - left, 22, 0xffffff);
    text.write(message, body, left, 43, width - 34 - left, 38, palette->text);
    for (size_t index = 0; index < buttons.count; index++) {
        text.write(toast.buttons[index].first, label, buttons.left[index] - 1, height - 10, buttons.width[index] - 4, 28, index ? 0xffffff : palette->night);
    }
}
} // namespace notice

/** Shows cards for new notifications on its own thread. */
class Notices {
  public:
    Notices(HINSTANCE instance, bool animated) : instance(instance), animated(animated), thread([this] { run(); }) {}
    ~Notices() {
        ending = true;
        thread.join();
    }

  private:
    struct Card {
        Toast toast;
        notice::Buttons buttons;
        std::unique_ptr<Overlay> overlay;
        std::unique_ptr<Gdiplus::Image> picture;
        double born, left, place = -1;
        POINT drawnAt = {};
        int drawnPart = notice::nowhere;
    };
    static constexpr double shownFor = 6, slide = .32, lightLength = 1.2;
    HINSTANCE instance;
    bool animated, moving = false;
    std::atomic<bool> ending{false};
    std::vector<Card> cards;
    std::unique_ptr<TextWriter> writer;
    static inline thread_local bool clicked = false;
    std::thread thread;

    static double now() {
        LARGE_INTEGER counter, frequency;
        QueryPerformanceCounter(&counter);
        QueryPerformanceFrequency(&frequency);
        return (double)counter.QuadPart / frequency.QuadPart;
    }

    static LRESULT CALLBACK handle(HWND window, UINT message, WPARAM wide, LPARAM low) {
        if (message == WM_MOUSEACTIVATE) {
            return MA_NOACTIVATE;
        }
        clicked |= message == WM_LBUTTONUP;
        return DefWindowProcW(window, message, wide, low);
    }

    /** Whether "Do not disturb" is on. Windows has no documented way to ask, so this can only guess "no" if it changes. */
    static bool isQuiet() {
        using Query = LONG(NTAPI *)(const ULONG64 *name, const GUID *type, const void *scope, ULONG *stamp, void *data, ULONG *size);
        static const Query query = (Query)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryWnfStateData");
        const ULONG64 quietHours = 0xd83063ea3bf1c75;
        ULONG stamp = 0, size = sizeof(DWORD);
        DWORD profile = 0;
        return query && query(&quietHours, nullptr, nullptr, &stamp, &profile, &size) >= 0 && size == sizeof(DWORD) && profile;
    }

    /** Whether Windows itself would show a pop-up now. */
    static bool isWelcome() {
        QUERY_USER_NOTIFICATION_STATE state;
        return !isQuiet() && (FAILED(SHQueryUserNotificationState(&state)) || state == QUNS_ACCEPTS_NOTIFICATIONS || state == QUNS_QUIET_TIME);
    }

    void run() {
        if (FAILED(RoInitialize(RO_INIT_MULTITHREADED))) {
            return;
        }
        {
            QuietBanners banners;
            ToastCenter center;
            std::vector<Toast> toasts;
            if (banners.isActive() && center.read(toasts)) {
                WNDCLASSW type = {};
                type.lpfnWndProc = handle;
                type.hInstance = instance;
                type.hCursor = LoadCursorW(nullptr, (PCWSTR)IDC_HAND);
                type.lpszClassName = noticeClass;
                RegisterClassW(&type);
                writer = std::make_unique<TextWriter>();
                watch(banners, center, toasts);
            }
        }
        writer.reset();
        RoUninitialize();
    }

    void watch(const QuietBanners &banners, ToastCenter &center, std::vector<Toast> known) {
        // Windows notes the time of every notification in the settings of its app.
        HANDLE noted = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        auto listen = [&] { RegNotifyChangeKeyValue(banners.key(), FALSE, REG_NOTIFY_CHANGE_LAST_SET, noted, TRUE); };
        listen();
        double checked = now();
        while (!ending) {
            bool changed = MsgWaitForMultipleObjects(1, &noted, FALSE, cards.empty() ? 250 : moving ? 0 : 30, QS_ALLINPUT) == WAIT_OBJECT_0;
            if (changed) {
                listen();
            }
            MSG message;
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                DispatchMessageW(&message);
            }
            if (changed || now() - checked > (cards.empty() ? 2 : .5)) {
                checked = now();
                std::vector<Toast> toasts;
                if (center.read(toasts)) {
                    compare(known, toasts);
                    known.swap(toasts);
                }
            }
            show(center);
            if (moving) {
                DwmFlush();
            }
        }
        cards.clear();
        CloseHandle(noted);
    }

    void compare(const std::vector<Toast> &known, const std::vector<Toast> &toasts) {
        auto holds = [](const std::vector<Toast> &list, const std::wstring &key) {
            return std::any_of(list.begin(), list.end(), [&](const Toast &toast) { return toast.key == key; });
        };
        // Discord takes a notification back when its message was read or the call ended.
        cards.erase(std::remove_if(cards.begin(), cards.end(), [&](const Card &card) { return !holds(toasts, card.toast.key); }), cards.end());
        // The newest comes first.
        for (size_t index = toasts.size(); index-- > 0;) {
            if (!holds(known, toasts[index].key) && isWelcome()) {
                add(toasts[index]);
            }
        }
    }

    void add(const Toast &toast) {
        if (std::any_of(cards.begin(), cards.end(), [&](const Card &card) { return notice::repeats(toast, card.toast); })) {
            return;
        }
        cards.erase(std::remove_if(cards.begin(), cards.end(), [&](const Card &card) { return notice::repeats(card.toast, toast); }), cards.end());
        if (cards.size() == 3) {
            cards.erase(cards.begin());
        }
        std::wstring path = toast.picture;
        if (path.compare(0, 8, L"file:///") == 0) {
            wchar_t local[MAX_PATH];
            DWORD length = MAX_PATH;
            path = SUCCEEDED(PathCreateFromUrlW(path.c_str(), local, &length, 0)) ? local : L"";
        }
        float scale = GetDpiForSystem() / 96.f;
        SIZE size = {(LONG)(notice::width * scale), (LONG)(notice::cardHeight(toast) * scale)};
        Card card = {toast, notice::arrange(toast, *writer), std::make_unique<Overlay>(instance, POINT{-32000, -32000}, size, noticeClass), nullptr, now(), shownFor};
        if (!path.empty()) {
            card.picture = std::make_unique<Gdiplus::Image>(path.c_str());
        }
        if (card.overlay->ready()) {
            cards.push_back(std::move(card));
        }
    }

    void show(ToastCenter &center) {
        static double last = now();
        double time = now(), passed = time - last;
        last = time;
        moving = false;
        bool click = clicked;
        clicked = false;
        if (cards.empty()) {
            return;
        }
        RECT work;
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        float scale = GetDpiForSystem() / 96.f;
        double base = work.bottom - 10 * scale;
        // The offer of an update is in the same corner.
        for (HWND window = nullptr; (window = FindWindowExW(nullptr, window, offerClass, nullptr));) {
            RECT area;
            if (IsWindowVisible(window) && GetWindowRect(window, &area)) {
                base = std::min(base, area.top - 4. * scale);
            }
        }
        POINT cursor;
        GetCursorPos(&cursor);
        for (size_t index = cards.size(); index-- > 0;) {
            Card &card = cards[index];
            double size = notice::cardHeight(card.toast) * scale, age = time - card.born;
            base -= size;
            // Older cards glide up when a new one arrives.
            card.place = card.place < 0 || !animated ? base : card.place + (base - card.place) * std::min(1., passed * 14);
            double away = animated ? 1 - scene::easeOut(scene::clamp(age / slide)) : 0;
            if (card.left < slide && animated) {
                away = std::max(away, scene::easeIn(1 - std::max(0., card.left) / slide));
            }
            POINT place = {(LONG)(work.right - (notice::width + 8) * scale + away * (notice::width + 12) * scale), (LONG)card.place};
            int part = notice::partAt(card.toast, card.buttons, (cursor.x - place.x) / scale, (cursor.y - place.y) / scale);
            if (part == notice::nowhere ? !card.toast.call : false) {
                card.left -= passed;
            } else if (part != notice::nowhere && card.left > slide) {
                card.left = std::max(card.left, 2.);
            }
            // A card that only waits stays as it is.
            if (age < lightLength || part != card.drawnPart || place.x != card.drawnAt.x || place.y != card.drawnAt.y) {
                card.overlay->move(place);
                card.overlay->present(
                    [&](Gdiplus::Graphics &graphics) {
                        graphics.ScaleTransform(scale, scale);
                        notice::draw(graphics, card.toast, card.buttons, card.picture.get(), part, animated ? age : lightLength);
                    },
                    [&](HDC canvas, SIZE size) { writer->draw(canvas, size, scale, [&](TextWriter &text) { notice::write(text, card.toast, card.buttons); }); });
                card.drawnPart = part;
                card.drawnAt = place;
                moving = true;
            }
            if (click && part != notice::nowhere) {
                if (part != notice::close) {
                    center.answer(card.toast, part == notice::whole ? card.toast.launch : card.toast.buttons[part].second);
                }
                card.left = 0;
                click = false;
            }
            base -= 2 * scale;
        }
        cards.erase(std::remove_if(cards.begin(), cards.end(), [](const Card &card) { return card.left <= 0; }), cards.end());
    }
};
