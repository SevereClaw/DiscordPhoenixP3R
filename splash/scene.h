// Draws the frames of both animations. All artwork is original and drawn in code.
#pragma once
#include <windows.h>
#include <gdiplus.h>
#include <math.h>
#include <vector>

namespace scene {
using namespace Gdiplus;

const float width = 800, height = 440;
const double introLength = 2.1, outroLength = 0.45, transitionLength = 0.46;
const double pi = 3.14159265358979;

struct Glyph {
    float advance;
    int counts[2];
    PointF points[14];
};

// Angular letters on a 4 × 6 grid, so the animation needs no installed font.
inline const Glyph *glyph(char letter) {
    static const Glyph D = {4, {7, 0}, {{0, 0}, {2.6f, 0}, {4, 1.4f}, {4, 4.6f}, {2.6f, 6}, {0, 6}, {0, -.5f}}};
    static const Glyph I = {0, {2, 0}, {{0, -.5f}, {0, 6.5f}}};
    static const Glyph S = {4, {6, 0}, {{4.5f, 0}, {0, 0}, {0, 3}, {4, 3}, {4, 6}, {-.5f, 6}}};
    static const Glyph C = {4, {6, 0}, {{4.5f, 0}, {1.2f, 0}, {0, 1.2f}, {0, 4.8f}, {1.2f, 6}, {4.5f, 6}}};
    static const Glyph O = {4, {10, 0}, {{2, 0}, {2.8f, 0}, {4, 1.2f}, {4, 4.8f}, {2.8f, 6}, {1.2f, 6}, {0, 4.8f}, {0, 1.2f}, {1.2f, 0}, {2.1f, 0}}};
    static const Glyph R = {4, {5, 2}, {{0, 6.5f}, {0, 0}, {4, 0}, {4, 3.3f}, {0, 3.3f}, {1.9f, 3.3f}, {4.2f, 6.5f}}};
    static const Glyph P = {4, {5, 0}, {{0, 6.5f}, {0, 0}, {4, 0}, {4, 3.4f}, {0, 3.4f}}};
    static const Glyph Three = {4, {4, 2}, {{-.5f, 0}, {4, 0}, {4, 6}, {-.5f, 6}, {.8f, 3}, {4, 3}}};
    switch (letter) {
    case 'D': return &D;
    case 'I': return &I;
    case 'S': return &S;
    case 'C': return &C;
    case 'O': return &O;
    case 'R': return &R;
    case 'P': return &P;
    default: return &Three;
    }
}

inline double clamp(double value) { return value < 0 ? 0 : value > 1 ? 1 : value; }
inline double span(double time, double start, double end) { return clamp((time - start) / (end - start)); }
inline double easeOut(double value) { return 1 - pow(1 - value, 4); }
inline double easeIn(double value) { return value * value * value; }
inline Color rgba(int rgb, double alpha = 1) {
    return Color((BYTE)(255 * clamp(alpha)), (BYTE)(rgb >> 16), (BYTE)(rgb >> 8), (BYTE)rgb);
}

// Everything follows one slash that rises to the right.
const float slope = 0.17f;
inline float slash(float x, float offset) { return height / 2 - slope * (x - width / 2) + offset; }

inline void stripe(Graphics &g, float left, float right, float offset, float thickness, Color color) {
    PointF points[] = {{left, slash(left, offset)}, {right, slash(right, offset)},
                       {right - thickness * .5f, slash(right, offset + thickness)}, {left - thickness * .5f, slash(left, offset + thickness)}};
    SolidBrush brush(color);
    g.FillPolygon(&brush, points, 4);
}

inline void word(Graphics &g, const char *letters, float x, float y, float size, float weight, Color color, double time, double start) {
    Pen pen(color, weight);
    pen.SetLineJoin(LineJoinMiter);
    for (int index = 0; letters[index]; index++) {
        const Glyph *shape = glyph(letters[index]);
        double progress = easeOut(span(time, start + index * .045, start + index * .045 + .4));
        if (progress > 0) {
            GraphicsState state = g.Save();
            // Letters lean and climb along the slash.
            Matrix lean(size, -slope * size, -.2f * size, size, x - (float)(1 - progress) * 160, y + (float)(1 - progress) * 160 * slope);
            g.MultiplyTransform(&lean);
            Pen scaled(rgba(color.GetValue() & 0xffffff, progress * color.GetA() / 255), weight);
            scaled.SetLineJoin(LineJoinMiter);
            g.DrawLines(&scaled, shape->points, shape->counts[0]);
            if (shape->counts[1]) {
                g.DrawLines(&scaled, shape->points + shape->counts[0], shape->counts[1]);
            }
            g.Restore(state);
        }
        float step = (shape->advance + weight + .75f) * size;
        x += step;
        y -= step * slope;
    }
}

inline void moon(Graphics &g, double time) {
    double rise = easeOut(span(time, .25, 1.15));
    float x = 598, y = 176 + (float)(1 - rise) * 260, radius = 92;

    for (int ring = 0; ring < 6; ring++) {
        float size = radius + 10 + ring * 11;
        SolidBrush glow(rgba(0x45d9ff, .06 * rise));
        g.FillEllipse(&glow, x - size, y - size, size * 2, size * 2);
    }
    for (int ring = 0; ring < 2; ring++) {
        double phase = fmod(time * .55 + ring * .5, 1);
        float size = radius + 6 + (float)phase * 130;
        Pen ripple(rgba(0x7eeaff, .5 * (1 - phase) * span(time, 1, 1.5)), 2);
        g.DrawEllipse(&ripple, x - size, y - size, size * 2, size * 2);
    }

    LinearGradientBrush face(PointF(x - radius, y - radius), PointF(x + radius, y + radius), rgba(0xffffff), rgba(0x9fdcff));
    g.FillEllipse(&face, x - radius, y - radius, radius * 2, radius * 2);
    SolidBrush crater(rgba(0x7fbdf0, .5));
    const float craters[][3] = {{-46, -30, 15}, {38, 40, 20}, {-24, 48, 10}, {52, -28, 9}, {-62, 18, 7}};
    for (auto &spot : craters) {
        g.FillEllipse(&crater, x + spot[0] - spot[2], y + spot[1] - spot[2], spot[2] * 2, spot[2] * 2);
    }

    // The moon is a clock whose hands meet at midnight.
    double show = span(time, .5, .8);
    for (int hour = 0; hour < 12; hour++) {
        double angle = hour * pi / 6;
        float inner = hour % 3 ? 78.f : 70.f, direction[] = {(float)sin(angle), (float)-cos(angle)};
        Pen tick(rgba(0x0a2a8c, show), hour % 3 ? 2.f : 4.f);
        g.DrawLine(&tick, x + direction[0] * inner, y + direction[1] * inner, x + direction[0] * 85, y + direction[1] * 85);
    }
    double swing = 1 - easeOut(span(time, .5, 1.5));
    const float hands[][3] = {{(float)(-swing * pi / 2), 42, 7}, {(float)(-swing * pi * 4), 64, 4}};
    for (auto &hand : hands) {
        Pen pen(rgba(0x06185e, show), hand[2]);
        pen.SetStartCap(LineCapRound);
        pen.SetEndCap(LineCapTriangle);
        g.DrawLine(&pen, x, y, x + sinf(hand[0]) * hand[1], y - cosf(hand[0]) * hand[1]);
    }
    SolidBrush hub(rgba(0x1a5cff, show));
    g.FillEllipse(&hub, x - 6, y - 6, 12.f, 12.f);
}

/** `time` counts from the start in seconds, `outro` runs from 0 to 1 while the panel closes. */
inline void draw(Graphics &g, double time, double outro) {
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    double close = easeIn(outro);
    double open = easeOut(span(time, .16, .62)) * (1 - close);
    double reach = easeOut(span(time, 0, .3));
    float half = (float)(3 + 122 * open);
    float left = width / 2 - (float)reach * 350 + (float)close * 700, right = width / 2 + (float)reach * 350;
    if (left >= right) {
        return;
    }

    // Loose stripes outside the panel give the slash depth.
    float drift = (float)easeOut(span(time, .2, .9)), leave = (float)close * 500;
    stripe(g, 60 + leave, 60 + drift * 330 + leave, half + 14, 10, rgba(0x45d9ff, .95 * open));
    stripe(g, 740 - drift * 270 + leave, 740 + leave, -half - 21, 11, rgba(0x1a5cff, .95 * open));
    stripe(g, 740 - drift * 150 + leave, 740 + leave, -half - 32, 5, rgba(0xffffff, .9 * open));

    PointF panel[] = {{left + half * .25f, slash(left, -half)}, {right + half * .25f, slash(right, -half)},
                      {right - half * .25f, slash(right, half)}, {left - half * .25f, slash(left, half)}};
    GraphicsPath shape;
    shape.AddPolygon(panel, 4);
    GraphicsState state = g.Save();
    g.SetClip(&shape);
    LinearGradientBrush sky(PointF(0, 60), PointF(width, 380), rgba(0x030d33), rgba(0x1450e6));
    g.FillRectangle(&sky, 0.f, 0.f, width, height);

    const struct { float offset, thickness, speed; int color; double alpha; } bands[] = {
        {-95, 34, 90, 0x1a5cff, .35}, {-20, 70, 60, 0x0a3ac2, .45}, {62, 18, 150, 0x45d9ff, .28}, {92, 6, 220, 0xffffff, .5}};
    for (auto &band : bands) {
        float head = (float)easeOut(span(time, .2, 1)) * 640 + (float)fmod(time * band.speed, 260);
        stripe(g, head - 420, head, band.offset, band.thickness, rgba(band.color, band.alpha));
        stripe(g, head + 60, head + 180, band.offset, band.thickness, rgba(band.color, band.alpha * .6));
    }
    moon(g, time);

    for (int index = 0; index < 22; index++) {
        double seed = fmod(index * .618034, 1), speed = .16 + .2 * fmod(index * .37, 1);
        double phase = fmod(time * speed + seed, 1);
        float size = 2 + (float)fmod(index * 1.7, 5), x = 60 + (float)fmod(index * 173.3, 690), y = 400 - (float)phase * 380;
        Pen bubble(rgba(0xbdf3ff, .7 * sin(phase * pi) * span(time, .5, 1)), 1.4f);
        g.DrawEllipse(&bubble, x, y, size * 2, size * 2);
    }

    word(g, "DISCORD", 112, 206, 5.2f, 1.25f, rgba(0xbdf3ff), time, .5);
    word(g, "P3R", 122, 276, 13.5f, 1.55f, rgba(0x1a5cff), time, .62);
    word(g, "P3R", 115, 269, 13.5f, 1.55f, rgba(0xffffff), time, .7);

    // A light sweeps along the lower edge for as long as Discord loads.
    if (time > 1.1) {
        float head = (float)fmod((time - 1.1) * 520, 1100) - 100;
        stripe(g, head - 170, head, half - 12, 5, rgba(0x7eeaff, .95));
    }
    g.Restore(state);

    double flash = 1 - span(time, .16, .5);
    if (flash > 0) {
        SolidBrush white(rgba(0xffffff, flash));
        g.FillPolygon(&white, panel, 4);
    }
    // The outline also smooths the clipped edge.
    Pen edge(rgba(0xffffff), 3);
    edge.SetLineJoin(LineJoinMiter);
    g.DrawPolygon(&edge, panel, 4);
}

/** Slanted bands sweep over a page that was just opened. */
class Transition {
  public:
    Transition(int width, int height, float scale)
        : width(width), height(height), scale(scale), lean(height * .32f), main(width * .42f), length((int)(main + 190 * scale)) {
        // Every row shows the same bands at another offset, so they are drawn once for each quarter of a pixel.
        for (int step = 0; step < steps; step++) {
            row[step].resize(length);
            Bitmap bitmap(length, 1, length * 4, PixelFormat32bppPARGB, (BYTE *)row[step].data());
            Graphics g(&bitmap);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetPixelOffsetMode(PixelOffsetModeHalf);
            g.TranslateTransform((float)step / steps, 0);
            auto band = [&](float left, float thickness, const Brush &brush) { g.FillRectangle(&brush, left, -1.f, thickness, 3.f); };
            auto line = [&](float left, float thickness, Color color) { band(left, thickness, SolidBrush(color)); };
            float start = 122 * scale, end = start + main;
            line(2 * scale, 10 * scale, rgba(0x45d9ff, .9));
            line(38 * scale, 46 * scale, rgba(0x1a5cff, .8));
            line(100 * scale, 8 * scale, rgba(0xffffff, .95));
            LinearGradientBrush sea(PointF(start - 1, 0), PointF(end + 1, 0), rgba(0x030d33, .96), rgba(0x1a5cff, .96));
            band(start, main, sea);
            line(start + main * .3f, main * .16f, rgba(0x45d9ff, .22));
            line(end, 26 * scale, rgba(0x45d9ff));
            line(end + 26 * scale, 12 * scale, rgba(0xffffff));
            line(end + 56 * scale, 6 * scale, rgba(0x7eeaff, .9));
        }
    }

    /** Draws into transparent `pixels`, which `g` also draws to. */
    void draw(Graphics &g, DWORD *pixels, double time) const {
        double progress = clamp(time / transitionLength);
        // The bands start outside the left edge and end outside the right edge.
        float left = -(length + lean) + (float)(progress * progress * (3 - 2 * progress)) * (width + length + lean);
        for (int y = 0; y < height; y++) {
            float offset = left + lean * (1 - (float)y / height);
            int whole = (int)floorf(offset), step = (int)((offset - whole) * steps);
            int from = whole < 0 ? -whole : 0, to = whole + length > width ? width - whole : length;
            if (from < to) {
                memcpy(pixels + (size_t)y * width + whole + from, row[step].data() + from, (to - from) * sizeof(DWORD));
            }
        }

        g.SetSmoothingMode(SmoothingModeAntiAlias);
        for (int index = 0; index < 14; index++) {
            float radius = (4 + (float)fmod(index * 5.3, 15)) * scale;
            float y = (float)fmod(1.1 + index * .618034 - progress * .25, 1);
            float x = left + 122 * scale + lean * (1 - y) + main * (.12f + .76f * (float)fmod(index * .37, 1));
            Pen bubble(rgba(0xbdf3ff, .7), 2 * scale);
            g.DrawEllipse(&bubble, x - radius, y * height - radius, radius * 2, radius * 2);
        }
    }

  private:
    static const int steps = 4;
    int width, height;
    float scale, lean, main;
    int length;
    std::vector<DWORD> row[steps];
};
} // namespace scene
