// Draws the menu of the mod in the style of the game's pause menu.
#pragma once
#include "offer.h"
#include "text.h"
#include <algorithm>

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
    {L"palette", L"--palette", L"Палитра", L"Palette", L"Меняет цвета сразу. Если что-то в Discord осталось прежним, перезапустите его.", L"Changes the colors at once. Restart Discord if a part of it keeps the old ones."},
    {L"language", nullptr, L"Язык", L"Language", L"Язык меню и карточек мода. У Discord свой язык, он меняется в его настройках.",
     L"The language of the menu and the cards of the mod. Discord has its own in its settings."},
    {nullptr, nullptr, L"Проверить обновления", L"Check for updates", L"Ищет и скачивает новые версии Discord и мода.", L"Looks for new versions of Discord and the mod, and downloads them."},
    {nullptr, nullptr, L"Скачать Discord заново", L"Download Discord again", L"Скачивает самую новую сборку целиком, около 250 МБ, даже если она уже стоит.", L"Downloads all of the newest build, about 250 MB, even if it is already installed."},
    {nullptr, nullptr, L"Сменить сборку Discord", L"Switch Discord build", L"", L""},
    {nullptr, nullptr, L"Отчёт об ошибке", L"Bug report", L"Собирает версии и журнал в текстовый файл. Ничего не отправляет.", L"Puts versions and the log into a text file. Sends nothing."},
    {nullptr, nullptr, L"Перезапустить Discord", L"Restart Discord", L"Закрывает и снова открывает Discord.", L"Closes Discord and opens it again."},
};
enum : int { closeButton = -2, none = -1, toggles = 5, paletteRow = 5, languageRow, checkUpdate, download, switchBuild, report, restartDiscord, count };

const float width = 1020, height = 640, rowHeight = 34, firstRow = 88, groupGap = 20;
const double introLength = .8;

// The text and the rows lie on a plane that leans left on its way down and rises to the right.
const float originX = 150, originY = 74, lean = .17f, rise = .07f;
const float optionsLeft = 372, optionsWidth = 116, rowLeft = -45, rowRight = 500;
const float closeX = 940, closeY = 60, moonX = 835, moonY = 215, moonRadius = 160;

struct View {
    int selected = 0, armed = none;
    bool on[toggles] = {}, closeHovered = false;
    float marker = 0;
    std::wstring versions, other, status;
};

inline float rowTop(int item) { return firstRow + item * rowHeight + (item >= checkUpdate ? groupGap : 0); }
inline bool isHandle(float x, float y) { return y < 110 && x < closeX - 30; }

inline PointF toPlane(float x, float y) {
    float down = (y - originY + rise * (x - originX)) / (1 - rise * lean);
    return {x - originX + lean * down, down};
}

inline int itemAt(float x, float y) {
    if (fabsf(x - closeX) < 22 && fabsf(y - closeY) < 20) {
        return closeButton;
    }
    PointF point = toPlane(x, y);
    for (int item = 0; item < count; item++) {
        if (point.Y >= rowTop(item) && point.Y < rowTop(item) + rowHeight && point.X > rowLeft && point.X < rowRight) {
            return item;
        }
    }
    return none;
}

/** How far the marker covers a row, from 0 to 1. */
inline float coverage(const View &view, int item) { return (float)scene::clamp(1 - fabs(view.marker - rowTop(item)) / rowHeight); }

/** The rows slide in one after another. */
inline float entrance(double age, int item) { return (float)scene::easeOut(scene::span(age, .1 + item * .025, .5 + item * .025)); }

inline int optionCount(int item) { return item == paletteRow ? paletteCount : 2; }
inline int activeOption(const View &view, int item) { return item == paletteRow ? (int)(palette - palettes) : item == languageRow ? offer::russian() : !view.on[item]; }

/** The palette or language under the pointer, or -1. */
inline int optionAt(float x, float y) {
    int item = itemAt(x, y);
    float across = (toPlane(x, y).X - optionsLeft) / optionsWidth;
    return (item == paletteRow || item == languageRow) && across >= 0 && across < 1 ? (int)(across * optionCount(item)) : -1;
}

inline void draw(Graphics &g, const View &view, double age) {
    using scene::rgba;
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    const float open = (float)scene::easeOut(scene::span(age, 0, .45));
    const Matrix plane(1, -rise, -lean, 1, originX, originY);
    auto shard = [&](std::initializer_list<PointF> points, const Brush &brush) { g.FillPolygon(&brush, points.begin(), (INT)points.size()); };
    SolidBrush main(rgba(palette->main)), accent(rgba(palette->accent)), white(rgba(0xffffff));

    GraphicsState screen = g.Save();
    g.MultiplyTransform(&plane);
    // Loose shards behind the panel.
    shard({{-52, -2}, {300 * open, -44}, {860 * open, 60}, {790 * open, 586}, {-20, 556}}, main);
    shard({{-46, 120}, {-30, -36}, {200 * open, -36}, {-28, 548}, {-50, 552}}, white);
    shard({{500 * open, 540}, {846 * open, 470}, {822 * open, 590}}, accent);
    const PointF outline[] = {{-36, -30}, {830 * open, 14}, {808 * open, 568}, {-36, 536}};
    GraphicsPath panel;
    panel.AddPolygon(outline, 4);
    LinearGradientBrush sky(PointF(60, 120), PointF(860, 500), rgba(palette->night), rgba(palette->sky));
    sky.SetWrapMode(WrapModeTileFlipXY);
    g.FillPath(&sky, &panel);

    GraphicsState unclipped = g.Save();
    g.SetClip(&panel);
    SolidBrush deep(rgba(palette->deep, .45)), light(rgba(palette->accent, .1)), night(rgba(palette->night, .55)), dot(rgba(palette->accent, .4));
    shard({{470, -60}, {690, -60}, {900, 600}, {560, 600}}, deep);
    shard({{610, -60}, {660, -60}, {620, 600}, {470, 600}}, light);
    // A halftone grows towards the lower right corner.
    for (int row = 0; row < 20; row++) {
        for (int column = 0; column < 40; column++) {
            float x = 830 - column * 14.f - row % 2 * 7, y = 566 - row * 12.f, size = 5.6f - column * .15f - row * .24f;
            if (size > .6f) {
                g.FillEllipse(&dot, x - size, y - size, size * 2, size * 2);
            }
        }
    }
    g.Restore(unclipped);
    g.Restore(screen);

    // The moon breaks out of the panel. Its hour hand points at the selected row.
    screen = g.Save();
    panel.Transform(&plane);
    const float radius = moonRadius * (float)scene::easeOut(scene::span(age, .1, .6)) + .1f, zoom = radius / 92;
    const RectF face(moonX - radius, moonY - radius, radius * 2, radius * 2);
    GraphicsPath disc;
    disc.AddEllipse(face);
    g.SetClip(&panel);
    g.SetClip(&disc, CombineModeUnion);
    g.TranslateTransform(moonX - 598 * zoom, moonY - 176 * zoom);
    g.ScaleTransform(zoom, zoom);
    float passed = view.marker - firstRow;
    passed -= groupGap * (float)scene::clamp((passed - languageRow * rowHeight) / (rowHeight + groupGap));
    scene::moon(g, 1.15 + std::min(age, .7), passed / rowHeight);
    g.Restore(screen);
    GraphicsPath shade;
    shade.AddEllipse(face);
    shade.AddEllipse(moonX - radius * .98f, moonY - radius * .98f, radius * 1.72f, radius * 1.72f);
    SolidBrush dusk(rgba(palette->main, .3));
    g.FillPath(&dusk, &shade);
    Pen rim(rgba(0xffffff), 3);
    g.DrawEllipse(&rim, face);

    screen = g.Save();
    Matrix flatten(1, scene::slope - rise, 0, 1, 0, -(scene::slope - rise) * originX);
    g.MultiplyTransform(&flatten);
    scene::word(g, palette->word, originX + 4, originY + 5, 7.6f, 1.6f, rgba(palette->main), age, 0);
    scene::word(g, palette->word, originX, originY, 7.6f, 1.6f, rgba(0xffffff), age, .05);
    g.Restore(screen);

    screen = g.Save();
    g.MultiplyTransform(&plane);
    shard({{520, 374}, {814 * open, 363}, {811 * open, 480}, {506, 486}}, night);
    SolidBrush line(rgba(palette->light, .4 * open));
    const float divider = rowTop(checkUpdate) - groupGap / 2;
    g.FillRectangle(&line, 0.f, divider, 488 * open, 1.5f);

    const float marker = view.marker, reach = open * rowRight;
    shard({{-38, marker + 9}, {reach + 8, marker + 5}, {reach - 14, marker + 42}, {-30, marker + 37}}, main);
    shard({{rowLeft - 8, marker + 2}, {reach - 18, marker - 4}, {reach + 6, marker + 13}, {reach - 26, marker + 36}, {rowLeft + 4, marker + 33}}, white);

    for (int item = 0; item < checkUpdate; item++) {
        bool covered = coverage(view, item) > .5f, off = item < toggles && !view.on[item];
        float shown = entrance(age, item), step = optionsWidth / optionCount(item);
        float left = optionsLeft + activeOption(view, item) * step - (1 - shown) * 60, top = rowTop(item) + 5;
        SolidBrush active(rgba(off ? covered ? palette->selectedOff : palette->off : covered ? palette->main : palette->accent, shown));
        shard({{left + 2, top}, {left + step + 1, top - 2}, {left + step - 2, top + 25}, {left - 1, top + 23}}, active);
    }
    if (!view.status.empty()) {
        shard({{512, 490}, {816, 484}, {808, 556}, {520, 552}}, main);
        shard({{506, 484}, {810, 478}, {802, 548}, {514, 546}}, white);
    }
    g.Restore(screen);

    if (view.closeHovered) {
        shard({{closeX - 20, closeY - 15}, {closeX + 23, closeY - 19}, {closeX + 18, closeY + 16}, {closeX - 24, closeY + 18}}, white);
    }
    Pen cross(rgba(view.closeHovered ? palette->night : 0xffffff, scene::span(age, .3, .5)), 4);
    g.DrawLine(&cross, closeX - 8, closeY - 8, closeX + 8, closeY + 8);
    g.DrawLine(&cross, closeX + 8, closeY - 8, closeX - 8, closeY + 8);
}

inline void write(TextWriter &text, const View &view, double age) {
    const TextWriter::Style heading = {62, 62, true, false, false, true}, small = {14, 19, false, false, false}, hint = {15, 21, false, true, false},
                            strong = {15, 20, true, true, false}, option = {15, 21, true, false, true, true};
    const bool russian = offer::russian();
    const float shown = entrance(age, 0);
    text.place({1, -rise, -lean, 1, originX, originY});
    text.write(russian ? L"МЕНЮ" : L"MENU", heading, 160 - (1 - shown) * 60, -5, 300, 62, palette->accent, shown);
    text.write(view.versions, small, 2, 57, 420, 19, palette->light, shown);

    for (int item = 0; item < count; item++) {
        const float top = rowTop(item), cover = coverage(view, item), alpha = entrance(age, item), slide = (1 - alpha) * -60;
        const bool covered = cover > .5f, dim = item == switchBuild && view.other.empty();
        const TextWriter::Style row = {20 + 4 * cover, 28, true, false, false, true};
        UINT32 color = covered ? dim ? palette->selectedOffText : palette->night : dim ? palette->offText : 0xffffff;
        text.write(russian ? items[item].russian : items[item].english, row, slide + 8 * cover, top + 3, item < checkUpdate ? 360 : 480, 28, color, alpha);
        if (item >= checkUpdate) {
            continue;
        }
        const int options = optionCount(item), active = activeOption(view, item);
        const float step = optionsWidth / options;
        for (int index = 0; index < options; index++) {
            std::wstring name = index ? russian ? L"ВЫКЛ" : L"OFF" : russian ? L"ВКЛ" : L"ON";
            if (item == paletteRow) {
                name.assign(palettes[index].word, palettes[index].word + strlen(palettes[index].word));
            } else if (item == languageRow) {
                name = index ? L"РУС" : L"ENG";
            }
            bool off = item < toggles && !view.on[item];
            UINT32 chosen = covered || off ? 0xffffff : palette->night;
            text.write(name, option, optionsLeft + index * step + slide, top + 6, step, 21, index == active ? chosen : covered ? palette->selectedOffText : palette->offText, alpha);
        }
    }

    const Item &item = items[view.selected];
    std::wstring about = russian ? item.russianHint : item.englishHint;
    if (view.selected == switchBuild) {
        about = view.other.empty() ? (russian ? L"Здесь появится прошлая сборка, когда Discord обновится." : L"The previous build appears here after an update of Discord.")
                                   : (russian ? L"Перезапустит Discord в сборке " : L"Restarts Discord with build ") + view.other +
                                         (russian ? L". Пригодится, если новая работает плохо." : L". Useful when the new one misbehaves.");
    }
    text.write(about, hint, 534, 384, 264, 86, 0xffffff, shown);
    text.write(view.status, strong, 530, 486, 264, 60, palette->night, shown);
}
} // namespace menu
