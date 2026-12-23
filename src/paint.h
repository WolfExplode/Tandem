// Drawing helpers: smooth rounded shapes, color emoji and menu icons.
#pragma once
#include "util.h"
#include <objidl.h>
namespace Gdiplus { using std::max; using std::min; }
#include <gdiplus.h>
#include <d2d1.h>
#include <dwrite.h>

inline void Round(HDC dc, const RECT& r, int rad, COLORREF fill, COLORREF border = CLR_INVALID) {
    using namespace Gdiplus;
    if (r.right - r.left < 2 || r.bottom - r.top < 2) return;
    POINT o;
    GetViewportOrgEx(dc, &o);
    SetViewportOrgEx(dc, 0, 0, nullptr);  // GDI+ and GDI disagree about origins, so work in device units
    {
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        float x = (float)(r.left + o.x), y = (float)(r.top + o.y), w = (float)(r.right - r.left), h = (float)(r.bottom - r.top), d = std::min({ (float)rad * 2, w, h });
        if (border != CLR_INVALID) { x += .5f; y += .5f; w -= 1; h -= 1; }
        GraphicsPath p;
        p.AddArc(x, y, d, d, 180, 90); p.AddArc(x + w - d, y, d, d, 270, 90); p.AddArc(x + w - d, y + h - d, d, d, 0, 90); p.AddArc(x, y + h - d, d, d, 90, 90);
        p.CloseFigure();
        if (fill != CLR_INVALID) { SolidBrush b(Color(255, GetRValue(fill), GetGValue(fill), GetBValue(fill))); g.FillPath(&b, &p); }
        if (border != CLR_INVALID) { Pen n(Color(255, GetRValue(border), GetGValue(border), GetBValue(border))); g.DrawPath(&n, &p); }
    }
    SetViewportOrgEx(dc, o.x, o.y, nullptr);
}

inline bool HasEmoji(const wstring& s) {
    for (wchar_t c : s) if ((c >= 0xD83C && c <= 0xD83E) || (c >= 0x2600 && c <= 0x27BF) || c == 0x2B50 || c == 0x2B55 || c == 0x231A || c == 0x23F0) return true;
    return false;
}
// GDI draws emoji in one color, so names containing them go through DirectWrite, which is loaded on first use.
inline bool EmojiText(HDC dc, const wstring& text, RECT r, float px, COLORREF c, UINT fl) {
    wstring s;  // the form selector U+FE0F would make DirectWrite leave the emoji font
    for (wchar_t ch : text) if (ch != 0xFE0F) s += ch;
    static Com<ID2D1Factory> d2;
    static Com<IDWriteFactory> dw;
    static Com<ID2D1DCRenderTarget> rt;
    static bool tried = false;
    if (!tried) {
        tried = true;
        auto a = LoadLibraryExW(L"d2d1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), b = LoadLibraryExW(L"dwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        using A = HRESULT(WINAPI*)(D2D1_FACTORY_TYPE, REFIID, const D2D1_FACTORY_OPTIONS*, void**);
        using B = HRESULT(WINAPI*)(DWRITE_FACTORY_TYPE, REFIID, IUnknown**);
        auto fa = a ? (A)GetProcAddress(a, "D2D1CreateFactory") : nullptr;
        auto fb = b ? (B)GetProcAddress(b, "DWriteCreateFactory") : nullptr;
        if (fa && fb) { fa(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory), nullptr, (void**)d2.GetAddressOf()); fb(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)dw.GetAddressOf()); }
    }
    if (!d2 || !dw) return false;
    if (!rt) {
        D2D1_RENDER_TARGET_PROPERTIES p{ D2D1_RENDER_TARGET_TYPE_SOFTWARE, { DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE }, 96, 96 };
        if (FAILED(d2->CreateDCRenderTarget(&p, &rt))) return false;
    }
    Com<IDWriteTextFormat> f;
    Com<IDWriteInlineObject> dots;
    Com<ID2D1SolidColorBrush> br;
    if (FAILED(dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, px, L"", &f))) return false;
    f->SetTextAlignment(fl & DT_CENTER ? DWRITE_TEXT_ALIGNMENT_CENTER : fl & DT_RIGHT ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING);
    f->SetParagraphAlignment(fl & DT_VCENTER ? DWRITE_PARAGRAPH_ALIGNMENT_CENTER : DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    f->SetWordWrapping(fl & DT_WORDBREAK ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    f->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, px * 1.33f, px * 1.06f);
    DWRITE_TRIMMING tr{ DWRITE_TRIMMING_GRANULARITY_CHARACTER };
    if (SUCCEEDED(dw->CreateEllipsisTrimmingSign(f.Get(), &dots))) f->SetTrimming(&tr, dots.Get());
    POINT o;
    GetViewportOrgEx(dc, &o);
    OffsetRect(&r, o.x, o.y);
    RECT clip;
    GetClipBox(dc, &clip);
    OffsetRect(&clip, o.x, o.y);
    HDC m = dc;
    BITMAP bm{};
    GetObjectW(GetCurrentObject(m, OBJ_BITMAP), sizeof bm, &bm);
    RECT all{ 0, 0, bm.bmWidth, bm.bmHeight };
    SetViewportOrgEx(dc, 0, 0, nullptr);
    bool ok = SUCCEEDED(rt->BindDC(dc, &all));
    if (ok) {
        rt->BeginDraw();
        rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
        rt->PushAxisAlignedClip(D2D1::RectF((float)clip.left, (float)clip.top, (float)clip.right, (float)clip.bottom), D2D1_ANTIALIAS_MODE_ALIASED);
        rt->CreateSolidColorBrush(D2D1::ColorF(GetRValue(c) / 255.f, GetGValue(c) / 255.f, GetBValue(c) / 255.f), &br);
        // Name the emoji font outright; otherwise neighbouring text can pull in a plain one-color symbol.
        Com<IDWriteTextLayout> lay;
        if (SUCCEEDED(dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f.Get(), (float)(r.right - r.left), (float)(r.bottom - r.top), &lay))) {
            for (UINT32 i = 0; i < s.size(); i++) if (HasEmoji(s.substr(i, 1)) || s[i] == 0x200D || (i && s[i] >= 0xDC00 && s[i] <= 0xDFFF && HasEmoji(s.substr(i - 1, 1)))) lay->SetFontFamilyName(L"Segoe UI Emoji", { i, 1 });
            rt->DrawTextLayout({ (float)r.left, (float)r.top }, lay.Get(), br.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP | (D2D1_DRAW_TEXT_OPTIONS)4);
        }
        rt->PopAxisAlignedClip();
        ok = SUCCEEDED(rt->EndDraw());
        if (!ok) rt.Reset();
    }
    SetViewportOrgEx(dc, o.x, o.y, nullptr);
    return ok;
}

// A symbol as a transparent bitmap, for menus.
inline HBITMAP GlyphBitmap(wchar_t g, HFONT f, int n, COLORREF c) {
    static std::map<std::pair<wchar_t, uint64_t>, HBITMAP> made;
    auto& r = made[{ g, (uint64_t)c << 32 | n }];
    if (r) return r;
    BITMAPINFO bi{ { sizeof(BITMAPINFOHEADER), n, -n, 1, 32 } };
    uint32_t* p;
    HDC dc = CreateCompatibleDC(nullptr);
    r = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, (void**)&p, nullptr, 0);
    auto o = SelectObject(dc, r);
    auto of = SelectObject(dc, f);
    SetBkColor(dc, 0);
    SetTextColor(dc, RGB(255, 255, 255));
    RECT q{ 0, 0, n, n };
    DrawTextW(dc, &g, 1, &q, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    GdiFlush();
    for (int i = 0; i < n * n; i++) {
        uint32_t a = ((p[i] & 255) + (p[i] >> 8 & 255) + (p[i] >> 16 & 255)) / 3;
        p[i] = a << 24 | (GetRValue(c) * a / 255) << 16 | (GetGValue(c) * a / 255) << 8 | GetBValue(c) * a / 255;
    }
    SelectObject(dc, of);
    SelectObject(dc, o);
    DeleteDC(dc);
    return r;
}
