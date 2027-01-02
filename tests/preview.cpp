// Usage: preview.exe CARDS.png RUSSIAN_MENU.png ENGLISH_MENU.png [PALETTE]
// Checks the shader of the transition and draws example notifications, the opening animation and the menu, to look at them without Discord.
#include "../splash/menu.h"
#include "../splash/notices.h"
#include "../splash/recolor.h"
#include "../splash/transition.h"

const float scale = 2;

/** Stands for the colors in Discord's memory. */
UINT32 colorTable[700] = {1};

/** Changes the table from each palette to each other one. */
bool canRecolor() {
    const int length = ARRAYSIZE(colorTable);
    std::string tables;
    for (UINT32 index = 0; index < length * paletteCount; index++) {
        UINT32 color = index * 2654435761u;
        tables.append((const char *)&color, 4);
    }
    auto holds = [&](int index) { return !memcmp(colorTable, tables.data() + index * sizeof(colorTable), sizeof(colorTable)); };
    if (recolor::apply(GetCurrentProcess(), tables, 1)) {
        return false;
    }
    memcpy(colorTable, tables.data(), sizeof(colorTable));
    for (int wanted : {1, 2, 2, 0}) {
        if (!recolor::apply(GetCurrentProcess(), tables, wanted) || !holds(wanted)) {
            return false;
        }
    }
    return true;
}

/** Draws onto `sheet` in the same way as a window of the mod. */
template <class Draw, class Write> void paint(Gdiplus::Graphics &sheet, TextWriter &writer, int top, SIZE area, Draw draw, Write write) {
    HDC canvas = CreateCompatibleDC(nullptr);
    BITMAPINFO info = {};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), area.cx, -area.cy, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void *pixels;
    HBITMAP bitmap = CreateDIBSection(canvas, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    HGDIOBJ previous = SelectObject(canvas, bitmap);
    {
        Gdiplus::Bitmap picture(area.cx, area.cy, area.cx * 4, PixelFormat32bppPARGB, (BYTE *)pixels);
        {
            Gdiplus::Graphics graphics(&picture);
            graphics.ScaleTransform(scale, scale);
            draw(graphics);
        }
        writer.draw(canvas, area, scale, write);
        GdiFlush();
        sheet.DrawImage(&picture, 0, top, area.cx, area.cy);
    }
    SelectObject(canvas, previous);
    DeleteObject(bitmap);
    DeleteDC(canvas);
}

bool save(Gdiplus::Bitmap &page, const wchar_t *path) {
    const CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
    return page.Save(path, &png, nullptr) == Gdiplus::Ok;
}

int wmain(int count, wchar_t **arguments) {
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token;
    if (count < 4 || Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) {
        return 2;
    }
    if (count > 4) {
        choosePalette(arguments[4]);
    }
    // Nothing else notices a broken shader, because Discord then works without transitions.
    const std::string shader = shaderWithPalette();
    Com<ID3DBlob> code;
    if (FAILED(D3DCompile(shader.data(), shader.size(), nullptr, nullptr, nullptr, "pixel", "ps_4_0", 0, 0, code.put(), nullptr))) {
        return 3;
    }
    const wchar_t *examples[] = {
        L"<toast><text>Fumika</text><text>\U0001F648\u2764\uFE0F &#x1F44D;\U0001F3FD</text><action content='Пометить как прочитанное' arguments='a'/><action content='\U0001F44D' arguments='b'/></toast>",
        L"<toast><text>Очень длинное имя с эмодзи \U0001F389 (#общий-канал, Сервер)</text><text>Длинное сообщение \U0001F602, которое не помещается в две строки карточки, поэтому его конец должен "
        L"замениться многоточием, а не вылезти</text><action content='Принять' arguments='a'/><action content='Отклонить' arguments='b'/></toast>",
        L"<toast><text>Fuuka</text><text>One line\nand another \U0001F468\u200D\U0001F469\u200D\U0001F467</text></toast>",
        L"<toast scenario='incomingCall'><text>Fumika</text><text>Входящий звонок...</text><action content='Присоединиться к звонку' arguments='a'/><action content='Отклонить' arguments='b'/></toast>",
        L"<toast><text>Mitsuru</text><text>Two long buttons</text><action content='Mark this one as read' arguments='a'/><action content='Reply with a long text' arguments='b'/></toast>",
    };
    Toast message = parseToast(L"<toast><text>Fumika</text><text>Fumika начинает звонок.</text></toast>"), chat = parseToast(L"<toast><text>Fumika</text><text>Привет</text></toast>");
    if (Toast call = parseToast(examples[3]); !notice::repeats(message, call) || notice::repeats(chat, call) || notice::repeats(call, message)) {
        return 4;
    }
    if (!canRecolor()) {
        return 5;
    }
    TextWriter writer;
    Gdiplus::Bitmap page((INT)(notice::width * scale), (INT)((5 * 152 + scene::height / 2) * scale), PixelFormat32bppPARGB);
    Gdiplus::Graphics sheet(&page);
    sheet.Clear(Gdiplus::Color(32, 32, 32));
    int top = 0;
    for (const wchar_t *example : examples) {
        Toast toast = parseToast(example);
        notice::Buttons buttons = notice::arrange(toast, writer);
        SIZE area = {(LONG)(notice::width * scale), (LONG)(notice::cardHeight(toast) * scale)};
        paint(sheet, writer, top, area, [&](Gdiplus::Graphics &g) { notice::draw(g, toast, buttons, nullptr, notice::nowhere, 2); },
              [&](TextWriter &text) { notice::write(text, toast, buttons); });
        top += area.cy;
    }

    SIZE half = {(LONG)(scene::width / 2 * scale), (LONG)(scene::height / 2 * scale)};
    paint(sheet, writer, top, half,
          [&](Gdiplus::Graphics &g) {
              g.ScaleTransform(.5f, .5f);
              scene::draw(g, 2, 0);
          },
          [](TextWriter &) {});

    if (!save(page, arguments[1])) {
        return 1;
    }
    for (int index : {2, 3}) {
        offer::language = MAKELANGID(index == 2 ? LANG_RUSSIAN : LANG_ENGLISH, SUBLANG_DEFAULT);
        menu::View view;
        view.selected = menu::switchBuild;
        view.marker = menu::rowTop(view.selected);
        view.on[0] = view.on[2] = view.on[4] = true;
        view.versions = L"P3R 1.6.0   Discord 1.0.9999";
        view.other = L"1.0.9998";
        view.status = offer::russian() ? L"Discord закроется, звонок прервётся. Нажмите ещё раз." : L"This closes Discord and ends a call. Press again.";
        SIZE area = {(LONG)(menu::width * scale), (LONG)(menu::height * scale)};
        Gdiplus::Bitmap menuPage(area.cx, area.cy, PixelFormat32bppPARGB);
        Gdiplus::Graphics menuSheet(&menuPage);
        menuSheet.Clear(Gdiplus::Color(32, 32, 32));
        paint(menuSheet, writer, 0, area, [&](Gdiplus::Graphics &g) { menu::draw(g, view, 2); }, [&](TextWriter &text) { menu::write(text, view, 2); });
        if (!save(menuPage, arguments[index])) {
            return 1;
        }
    }
    return 0;
}
