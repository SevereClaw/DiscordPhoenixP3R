// Draws the card that offers an update.
#pragma once
#include "scene.h"
#include <string>

namespace offer {
using namespace Gdiplus;

const float width = 440, height = 168;
enum class Button { none, update, later };

inline LANGID language = GetUserDefaultUILanguage();
inline bool russian() { return PRIMARYLANGID(language) == LANG_RUSSIAN; }

/** The left edges of the buttons at their top. They lean like everything else. */
const float buttonTop = 104, buttonBottom = 138, buttonLean = 9, updateLeft = 118, laterLeft = 268, buttonWidth = 138;

inline Button buttonAt(float x, float y) {
    if (y < buttonTop || y > buttonBottom) {
        return Button::none;
    }
    x += buttonLean * (y - buttonTop) / (buttonBottom - buttonTop);
    return x > updateLeft && x < updateLeft + buttonWidth ? Button::update : x > laterLeft && x < laterLeft + buttonWidth ? Button::later : Button::none;
}

inline void draw(Graphics &g, const std::wstring &version, Button hovered, double time) {
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);

    const PointF panel[] = {{38, 12}, {width - 8, 12}, {width - 38, height - 12}, {8, height - 12}};
    const PointF shade[] = {{30, 20}, {width - 1, 20}, {width - 31, height - 3}, {0, height - 3}};
    SolidBrush blue(scene::rgba(palette->main, .9));
    g.FillPolygon(&blue, shade, 4);
    LinearGradientBrush sky(PointF(0, 0), PointF(width, height), scene::rgba(palette->night), scene::rgba(palette->offerSky));
    g.FillPolygon(&sky, panel, 4);

    // A light crosses the card while it waits for an answer.
    GraphicsPath shape;
    shape.AddPolygon(panel, 4);
    GraphicsState state = g.Save();
    g.SetClip(&shape);
    float head = (float)fmod(time * 210, 900) - 120;
    const PointF light[] = {{head + 34, 0}, {head + 94, 0}, {head + 60, height}, {head, height}};
    SolidBrush glow(scene::rgba(palette->accent, .16));
    g.FillPolygon(&glow, light, 4);
    SolidBrush moon(scene::rgba(palette->moon, .95)), halo(scene::rgba(palette->accent, .2));
    g.FillEllipse(&halo, 38.f, 34.f, 64.f, 64.f);
    g.FillEllipse(&moon, 46.f, 42.f, 48.f, 48.f);
    g.Restore(state);
    Pen hand(scene::rgba(palette->hand), 3.5f);
    g.DrawLine(&hand, 70, 67, 70, 49);
    g.DrawLine(&hand, 70, 66, 81, 73);
    Pen edge(scene::rgba(0xffffff), 2.5f);
    edge.SetLineJoin(LineJoinMiter);
    g.DrawPolygon(&edge, panel, 4);

    SolidBrush white(scene::rgba(0xffffff)), pale(scene::rgba(palette->pale)), navy(scene::rgba(palette->night));
    Font title(L"Segoe UI", 19, FontStyleBold, UnitPixel), text(L"Segoe UI", 14, FontStyleRegular, UnitPixel), label(L"Segoe UI", 14, FontStyleBold, UnitPixel);
    std::wstring heading = (russian() ? L"Вышло обновление " : L"Update available: ") + version;
    g.DrawString(heading.c_str(), -1, &title, PointF(114, 32), &white);
    g.DrawString(russian() ? L"Скачаю его и перезапущу Discord." : L"Discord restarts when it is downloaded.", -1, &text, PointF(115, 62), &pale);

    auto button = [&](Button which, float left, const wchar_t *caption) {
        bool main = which == Button::update, bright = which == hovered;
        const PointF outline[] = {{left, buttonTop}, {left + buttonWidth, buttonTop}, {left + buttonWidth - buttonLean, buttonBottom}, {left - buttonLean, buttonBottom}};
        SolidBrush fill(main ? scene::rgba(bright ? palette->light : 0xffffff) : scene::rgba(palette->accent, bright ? .35 : .08));
        g.FillPolygon(&fill, outline, 4);
        if (!main) {
            Pen border(scene::rgba(palette->light), 1.5f);
            g.DrawPolygon(&border, outline, 4);
        }
        StringFormat centered;
        centered.SetAlignment(StringAlignmentCenter);
        centered.SetLineAlignment(StringAlignmentCenter);
        g.DrawString(caption, -1, &label, RectF(left - buttonLean / 2, buttonTop, buttonWidth, buttonBottom - buttonTop), &centered, main ? &navy : &white);
    };
    button(Button::update, updateLeft, russian() ? L"Обновить" : L"Update");
    button(Button::later, laterLeft, russian() ? L"Позже" : L"Later");
}
} // namespace offer
