// Writes text with DirectWrite, because GDI+ cannot draw emoji.
#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <string>

class TextWriter {
  public:
    struct Style {
        float size, lineHeight;
        bool bold, wrap, centered, heavy = false;
    };

    TextWriter() {
        D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory), nullptr, (void **)&drawing);
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown **)&writing);
        if (!drawing || !writing) {
            return;
        }
        D2D1_RENDER_TARGET_PROPERTIES properties = {};
        properties.type = D2D1_RENDER_TARGET_TYPE_SOFTWARE;
        properties.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED};
        properties.dpiX = properties.dpiY = 96;
        drawing->CreateDCRenderTarget(&properties, &target);
    }
    TextWriter(const TextWriter &) = delete;
    ~TextWriter() {
        release(target);
        release(writing);
        release(drawing);
    }

    float measure(const std::wstring &text, const Style &style) {
        IDWriteTextLayout *layout = create(text, style, 10000, 100);
        DWRITE_TEXT_METRICS metrics = {};
        if (layout) {
            layout->GetMetrics(&metrics);
        }
        release(layout);
        return metrics.widthIncludingTrailingWhitespace;
    }

    /** `write` is called with this writer once its text can go to `canvas`. */
    template <class Write> void draw(HDC canvas, SIZE size, float scale, Write write) {
        RECT area = {0, 0, size.cx, size.cy};
        if (!target || FAILED(target->BindDC(canvas, &area))) {
            return;
        }
        target->BeginDraw();
        this->scale = scale;
        place({1, 0, 0, 1, 0, 0});
        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        write(*this);
        target->EndDraw();
    }

    /** Puts the following text onto a leaning plane. */
    void place(const float (&plane)[6]) {
        D2D1_MATRIX_3X2_F transform = {};
        transform._11 = plane[0] * scale;
        transform._12 = plane[1] * scale;
        transform._21 = plane[2] * scale;
        transform._22 = plane[3] * scale;
        transform._31 = plane[4] * scale;
        transform._32 = plane[5] * scale;
        target->SetTransform(&transform);
    }

    void write(const std::wstring &text, const Style &style, float x, float y, float width, float height, UINT32 color, float alpha = 1) {
        IDWriteTextLayout *layout = create(text, style, width, height);
        ID2D1SolidColorBrush *brush = nullptr;
        D2D1_COLOR_F paint = {(color >> 16 & 255) / 255.f, (color >> 8 & 255) / 255.f, (color & 255) / 255.f, alpha};
        if (layout && SUCCEEDED(target->CreateSolidColorBrush(&paint, nullptr, &brush))) {
            const int clipped = 2, colorFonts = 4;
            target->DrawTextLayout({x, y}, layout, brush, (D2D1_DRAW_TEXT_OPTIONS)(clipped | colorFonts));
        }
        release(brush);
        release(layout);
    }

  private:
    ID2D1Factory *drawing = nullptr;
    IDWriteFactory *writing = nullptr;
    ID2D1DCRenderTarget *target = nullptr;
    float scale = 1;

    IDWriteTextLayout *create(const std::wstring &text, const Style &style, float width, float height) {
        IDWriteTextFormat *format = nullptr;
        IDWriteInlineObject *ellipsis = nullptr;
        IDWriteTextLayout *layout = nullptr;
        if (writing && SUCCEEDED(writing->CreateTextFormat(L"Segoe UI", nullptr, style.heavy ? DWRITE_FONT_WEIGHT_BLACK : style.bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                                                           DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, style.size, L"", &format))) {
            format->SetWordWrapping(style.wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
            // Emoji come from another font, which must not move the lines.
            format->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, style.lineHeight, style.lineHeight * .8f);
            if (style.centered) {
                format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            }
            writing->CreateEllipsisTrimmingSign(format, &ellipsis);
            DWRITE_TRIMMING trimming = {DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
            format->SetTrimming(&trimming, ellipsis);
            writing->CreateTextLayout(text.c_str(), (UINT32)text.size(), format, width, height, &layout);
        }
        release(ellipsis);
        release(format);
        return layout;
    }

    static void release(IUnknown *object) {
        if (object) {
            object->Release();
        }
    }
};
