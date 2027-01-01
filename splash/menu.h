// Draws the menu of the mod in the style of the game's pause menu.
#pragma once
#include "offer.h"
#include "text.h"

namespace menu {
using namespace Gdiplus;

struct Item {
    const wchar_t *setting, *option, *russian, *english, *russianHint, *englishHint;
};
const Item items[] = {
    {L"splash", L"--no-splash", L"Заставка", L"Opening animation", L"Анимация, пока Discord загружается.", L"Plays while Discord loads."},
    {L"transitions", L"--no-transitions", L"Переходы", L"Page transitions", L"Новый канал или сервер каждый раз открывается по-другому.", L"Another channel or server opens in a new way each time."},
    {L"cards", L"--windows-notifications", L"Карточки уведомлений", L"Notification cards", L"Если выключить, вернутся обычные уведомления Windows.",
     L"Without them you get the usual pop-ups of Windows."},
    {L"update-notice", L"--no-update-notice", L"Предлагать обновления", L"Offer updates", L"Карточка, когда обновление скачано. Без неё оно включится при следующем запуске.", L"A card when an update is ready. Without it the update waits for the next start."},
    {L"theme", L"--no-theme-pin", L"Тема Persona", L"Persona theme", L"Если выключить, Discord возьмёт тему из своих настроек. Сработает после перезапуска.",
     L"Without it Discord uses the theme from its own settings. Applies after a restart."},
    {L"palette", L"--palette", L"Палитра", L"Palette", L"P3R, P4G или P5R. Discord перекрасится после перезапуска.", L"P3R, P4G or P5R. Discord changes after a restart."},
    {nullptr, nullptr, L"Проверить обновления", L"Check for updates", L"Ищет и скачивает новые версии Discord и мода.", L"Looks for new versions of Discord and the mod, and downloads them."},
    {nullptr, nullptr, L"Скачать Discord заново", L"Download Discord again", L"Скачивает самую новую сборку целиком, около 250 МБ, даже если она уже стоит.", L"Downloads all of the newest build, about 250 MB, even if it is already installed."},
    {nullptr, nullptr, L"Сменить сборку Discord", L"Switch Discord build", L"", L""},
    {nullptr, nullptr, L"Отчёт об ошибке", L"Bug report", L"Собирает версии и журнал в текстовый файл. Ничего не отправляет.", L"Puts versions and the log into a text file. Sends nothing."},
    {nullptr, nullptr, L"Перезапустить Discord", L"Restart Discord", L"Закрывает и снова открывает Discord.", L"Closes Discord and opens it again."},
};
enum : int { closeButton = -2, none = -1, toggles = 5, paletteRow = 5, checkUpdate, download, switchBuild, report, restartDiscord, count };

const float width = 820, height = 555, rowHeight = 35, lean = .16f;
const double introLength = .5, textDelay = .22;

struct View {
    int selected = 0, armed = none;
    bool on[toggles] = {}, closeHovered = false;
    float marker = 0;
    std::wstring versions, other, status;
};

/** The left edge of everything leans to the left on its way down. */
inline float edgeAt(float y) { return 92 - lean * y; }
inline float rowTop(int item) { return 112 + item * rowHeight + (item >= checkUpdate ? 14 : 0); }
inline bool isHandle(float x, float y) { return y < 100 && x < width - 70; }

inline int itemAt(float x, float y) {
    if (x > width - 62 && x < width - 18 && y > 14 && y < 54) {
        return closeButton;
    }
    for (int item = 0; item < count; item++) {
        float left = edgeAt(y);
        if (y >= rowTop(item) && y < rowTop(item) + rowHeight && x > left && x < left + 440) {
            return item;
        }
    }
    return none;
}

inline void draw(Graphics &g, const View &view, double age) {
    using scene::rgba;
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    float open = (float)scene::easeOut(scene::clamp(age / introLength));
    auto slab = [&](float left, float right, float top, float bottom, const Brush &brush) {
        // `left` and `right` belong to the height 0.
        PointF points[] = {{left - lean * top, top}, {right - lean * top, top}, {right - lean * bottom, bottom}, {left - lean * bottom, bottom}};
        g.FillPolygon(&brush, points, 4);
    };

    const float right = width - 8, reach = 94 + (right - 94) * open;
    SolidBrush blue(rgba(palette->main, .92)), cyan(rgba(palette->accent)), white(rgba(0xffffff));
    slab(84, reach + 6, 18, height - 2, blue);
    LinearGradientBrush sky(PointF(0, 0), PointF(width, height), rgba(palette->night), rgba(palette->sky));
    const float top = 8, bottom = height - 14;
    const PointF outline[] = {{94 - lean * top, top}, {reach - lean * top, top}, {reach - lean * bottom, bottom}, {94 - lean * bottom, bottom}};
    g.FillPolygon(&sky, outline, 4);

    GraphicsPath shape;
    shape.AddPolygon(outline, 4);
    GraphicsState state = g.Save();
    g.SetClip(&shape);
    // Water and light behind the moon.
    SolidBrush deep(rgba(palette->deep, .4)), light(rgba(palette->accent, .14)), thin(rgba(0xffffff, .25));
    slab(610, 780, 0, height, deep);
    slab(700, 735, 0, height, light);
    slab(742, 746, 0, height, thin);
    GraphicsState still = g.Save();
    g.TranslateTransform(238, 14);
    g.ScaleTransform(.7f, .7f);
    scene::moon(g, 1.6);
    g.Restore(still);
    for (int index = 0; index < 16; index++) {
        float size = 2 + (float)fmod(index * 1.7, 5), x = 560 + (float)fmod(index * 73.3, 230), y = 20 + (float)fmod(index * 131.7, 225);
        Pen bubble(rgba(palette->pale, .35), 1.4f);
        g.DrawEllipse(&bubble, x, y, size * 2, size * 2);
    }
    slab(94, 106, 0, height, cyan);

    // The marker behind the selected row.
    float marker = view.marker;
    slab(100, 100 + 446 * open, marker + 5, marker + rowHeight + 2, blue);
    slab(94, 94 + 446 * open, marker + 1, marker + rowHeight - 3, white);
    SolidBrush line(rgba(palette->light, .5));
    float divider = rowTop(checkUpdate) - 9;
    slab(120, 530, divider, divider + 1.5f, line);

    if (age > textDelay) {
        for (int item = 0; item < toggles; item++) {
            bool selected = item == view.selected;
            float y = rowTop(item) + 9, left = 470, half = 26;
            SolidBrush track(selected ? rgba(view.on[item] ? palette->main : palette->selectedOff) : rgba(view.on[item] ? palette->accent : palette->off));
            slab(left, left + half * 2, y, y + 18, track);
            SolidBrush knob(rgba(view.on[item] ? 0xffffff : selected ? 0xffffff : palette->offKnob));
            slab(left + 3 + (view.on[item] ? half - 3 : 0), left + half + (view.on[item] ? half - 3 : 0), y + 3, y + 15, knob);
        }
        SolidBrush arrow(view.selected == paletteRow ? rgba(palette->night) : rgba(palette->accent));
        float middle = rowTop(paletteRow) + rowHeight / 2, side = edgeAt(middle);
        for (float direction : {-1.f, 1.f}) {
            float tip = side + 394 + direction * 34;
            PointF points[] = {{tip, middle}, {tip - direction * 7, middle - 6}, {tip - direction * 7, middle + 6}};
            g.FillPolygon(&arrow, points, 3);
        }
    }
    double flash = 1 - scene::span(age, .1, introLength);
    if (flash > 0) {
        SolidBrush bright(rgba(0xffffff, flash * .7));
        g.FillPath(&bright, &shape);
    }
    g.Restore(state);
    Pen edge(rgba(0xffffff), 3);
    edge.SetLineJoin(LineJoinMiter);
    g.DrawPolygon(&edge, outline, 4);
    Pen cross(rgba(view.closeHovered ? 0xffffff : palette->light), 3);
    g.DrawLine(&cross, width - 48, 26.f, width - 34, 40.f);
    g.DrawLine(&cross, width - 34, 26.f, width - 48, 40.f);
}

inline void write(TextWriter &text, const View &view) {
    const TextWriter::Style heading = {38, 46, true, false, false}, small = {14, 19, false, false, false}, row = {18, 26, true, false, false}, hint = {15, 21, false, true, false},
                            strong = {15, 21, true, true, false};
    bool russian = offer::russian();
    text.write(russian ? L"МЕНЮ P3R" : L"P3R MENU", heading, 116, 22, 400, 46, 0xffffff);
    text.write(view.versions, small, 112, 70, 420, 19, palette->light);
    for (int item = 0; item < count; item++) {
        float top = rowTop(item);
        bool selected = item == view.selected, dim = item == switchBuild && view.other.empty();
        UINT32 color = selected ? dim ? palette->selectedOffText : palette->night : dim ? palette->offText : 0xffffff;
        text.write(russian ? items[item].russian : items[item].english, row, edgeAt(top) + 30, top + 5, 330, 26, color);
    }
    const TextWriter::Style value = {18, 26, true, false, true};
    std::wstring name(palette->word, palette->word + strlen(palette->word));
    text.write(name, value, edgeAt(rowTop(paletteRow)) + 361, rowTop(paletteRow) + 5, 60, 26, view.selected == paletteRow ? palette->night : 0xffffff);

    const Item &item = items[view.selected];
    std::wstring about = russian ? item.russianHint : item.englishHint;
    if (view.selected == switchBuild) {
        about = view.other.empty() ? (russian ? L"Здесь появится прошлая сборка, когда Discord обновится." : L"The previous build appears here after an update of Discord.")
                                   : (russian ? L"Перезапустит Discord в сборке " : L"Restarts Discord with build ") + view.other +
                                         (russian ? L". Пригодится, если новая работает плохо." : L". Useful when the new one misbehaves.");
    }
    text.write(about, hint, 548, 270, 170, 130, 0xffffff);
    text.write(view.status, strong, 528, 402, 180, 88, palette->light);
}
} // namespace menu
