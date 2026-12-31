// Usage: cards.exe OUTPUT.png
// Draws example notifications, to look at them without Discord.
#include "../splash/notices.h"

int wmain(int count, wchar_t **arguments) {
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token;
    if (count < 2 || Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) {
        return 2;
    }
    const wchar_t *examples[] = {
        L"<toast><text>Fumika</text><text>\U0001F648\u2764\uFE0F &#x1F44D;\U0001F3FD</text><action content='Пометить как прочитанное' arguments='a'/><action content='\U0001F44D' arguments='b'/></toast>",
        L"<toast><text>Очень длинное имя с эмодзи \U0001F389 (#общий-канал, Сервер)</text><text>Длинное сообщение \U0001F602, которое не помещается в две строки карточки, поэтому его конец должен "
        L"замениться многоточием, а не вылезти</text><action content='Принять' arguments='a'/><action content='Отклонить' arguments='b'/></toast>",
        L"<toast><text>Fuuka</text><text>One line\nand another \U0001F468\u200D\U0001F469\u200D\U0001F467</text></toast>",
        L"<toast><text>Mitsuru</text><text>Two long buttons</text><action content='Mark this one as read' arguments='a'/><action content='Reply with a long text' arguments='b'/></toast>",
    };
    const float scale = 2;
    TextWriter writer;
    SIZE size = {(LONG)(notice::width * scale), (LONG)(4 * 152 * scale)};
    Gdiplus::Bitmap page(size.cx, size.cy, PixelFormat32bppPARGB);
    Gdiplus::Graphics sheet(&page);
    sheet.Clear(Gdiplus::Color(32, 32, 32));
    HDC canvas = CreateCompatibleDC(nullptr);
    float top = 0;
    for (const wchar_t *example : examples) {
        Toast toast = parseToast(example);
        notice::Buttons buttons = notice::arrange(toast, writer);
        SIZE area = {size.cx, (LONG)(notice::cardHeight(toast) * scale)};
        BITMAPINFO info = {};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), area.cx, -area.cy, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        void *pixels;
        HBITMAP bitmap = CreateDIBSection(canvas, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
        HGDIOBJ previous = SelectObject(canvas, bitmap);
        Gdiplus::Bitmap card(area.cx, area.cy, area.cx * 4, PixelFormat32bppPARGB, (BYTE *)pixels);
        {
            Gdiplus::Graphics graphics(&card);
            graphics.ScaleTransform(scale, scale);
            notice::draw(graphics, toast, buttons, nullptr, notice::nowhere, 2);
        }
        writer.draw(canvas, area, scale, [&](TextWriter &text) { notice::write(text, toast, buttons); });
        GdiFlush();
        sheet.DrawImage(&card, 0, (INT)top, area.cx, area.cy);
        top += area.cy;
        SelectObject(canvas, previous);
        DeleteObject(bitmap);
    }
    DeleteDC(canvas);
    const CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
    return page.Save(arguments[1], &png, nullptr) == Gdiplus::Ok ? 0 : 1;
}
