// Pictures of text files: the first lines on a page, with the file's icon in the corner. Windows has no thumbnails for these.
#pragma once
#include "folder.h"

// The start of a file, if it is text. Files that are only in the cloud are left there.
inline bool TextStart(const wstring& path, wstring& text) {
    static const std::set<wstring> links{ L".lnk", L".url", L".website", L".pif", L".scf", L".library-ms", L".search-ms", L".searchconnector-ms", L".appref-ms" };  // better known by their icon
    if (links.count(Ext(path))) return false;
    DWORD a = GetFileAttributesW(LongPath(path).c_str());
    if (a == INVALID_FILE_ATTRIBUTES || a & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_OFFLINE | 0x440000)) return false;
    HANDLE h = CreateFileW(LongPath(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    string s(8192, 0);
    DWORD got = 0;
    BOOL ok = ReadFile(h, s.data(), (DWORD)s.size(), &got, nullptr);
    CloseHandle(h);
    if (!ok) return false;
    bool more = got == s.size();
    s.resize(got);
    if (s.rfind("\xFF\xFE", 0) == 0 || s.rfind("\xFE\xFF", 0) == 0) {
        int hi = s[0] == '\xFF' ? 1 : 0;
        for (size_t i = 2; i + 1 < s.size(); i += 2) text += (wchar_t)((unsigned char)s[i + hi] << 8 | (unsigned char)s[i + 1 - hi]);
    } else {
        if (s.rfind("%PDF", 0) == 0 || s.rfind("{\\rtf", 0) == 0) return false;
        if (s.rfind("\xEF\xBB\xBF", 0) == 0) s.erase(0, 3);
        size_t high = 0;
        for (unsigned char c : s) { if (c < 32 && c != '\t' && c != '\n' && c != '\r' && c != '\f' && c != 27) return false; high += c > 127; }
        string whole = s;
        if (more) {  // the last letter may have been cut in half
            size_t k = whole.size();
            while (k && whole.size() - k < 3 && (whole[k - 1] & 0xC0) == 0x80) k--;
            if (k && (whole[k - 1] & 0xC0) == 0xC0) whole.resize(k - 1);
        }
        bool utf8 = !high || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, whole.data(), (int)whole.size(), nullptr, 0);
        if (!utf8 && high * 3 > s.size()) return false;
        text = utf8 ? W(whole) : W(s, CP_ACP);
    }
    for (auto& c : text) if (c < 32 && c != L'\n' && c != L'\t') c = L' ';
    size_t first = text.find_first_not_of(L" \t\n");
    if (first == wstring::npos) return false;
    size_t line = text.rfind(L'\n', first);
    if (line != wstring::npos) text.erase(0, line + 1);
    return true;
}
inline Thumb DrawTextPage(const wstring& path, const wstring& text, int px, bool light, int most) {  // letters grow with the picture, up to "most"
    using namespace Gdiplus;
    static const std::set<wstring> prose{ L".txt", L".md", L".markdown", L".rst", L".tex" };
    int w = std::max(8, px * 7 / 8), h = px, pad = std::max(2, px / 16), size = std::clamp(px / 12, 4, std::max(4, most));
    COLORREF paper = light ? RGB(255, 255, 255) : RGB(44, 47, 53), ink = light ? RGB(56, 60, 66) : RGB(204, 208, 214);
    uint32_t *from = nullptr, *to = nullptr;
    Thumb t{ Canvas(w, h, &to), w, h };
    HBITMAP page = Canvas(w, h, &from);
    if (!t.bmp || !page) { if (t.bmp) DeleteObject(t.bmp); if (page) DeleteObject(page); return {}; }
    HDC dc = CreateCompatibleDC(nullptr);
    auto o = SelectObject(dc, page);
    HFONT f = CreateFontW(-size, 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Consolas");
    auto of = SelectObject(dc, f);
    RECT all{ 0, 0, w, h }, r{ pad, pad, w - pad, h - pad }, need{ 0, 0, r.right - r.left, 0 };
    SetBkColor(dc, paper);
    ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &all, nullptr, 0, nullptr);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, ink);
    wstring s;
    for (wchar_t c : text) if (c == L'\t') s += L"  "; else s += c;
    bool wrap = prose.count(Ext(path)) || (size_t)std::count(s.begin(), s.end(), L'\n') * 200 < s.size();
    UINT fl = DT_NOPREFIX | (wrap ? DT_WORDBREAK | DT_EDITCONTROL : 0);
    DrawTextW(dc, s.c_str(), (int)s.size(), &need, fl | DT_CALCRECT);
    DrawTextW(dc, s.c_str(), (int)s.size(), &r, fl);
    GdiFlush();
    SelectObject(dc, of);
    DeleteObject(f);
    uint32_t under = GetRValue(paper) << 16 | GetGValue(paper) << 8 | GetBValue(paper);
    int fade = need.bottom > r.bottom - r.top ? h / 4 : 0;  // there is more below
    for (int y = 0; y < h; y++) {
        int k = y < h - pad - fade ? 256 : std::max(0, 256 * (h - pad - y) / std::max(1, fade));
        for (int x = 0; x < w; x++) {
            uint32_t& c = from[y * w + x], v = 0;
            for (int j = 0; j < 24; j += 8) v |= ((c >> j & 255) * k + (under >> j & 255) * (256 - k)) >> 8 << j;
            c = v | 0xFF000000;
        }
    }
    {
        Bitmap in(w, h, w * 4, PixelFormat32bppPARGB, (BYTE*)from), out(w, h, w * 4, PixelFormat32bppPARGB, (BYTE*)to);
        Graphics g(&out);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        float d = std::max(4.f, px / 14.f), x = .5f, y = .5f, r2 = w - .5f - d, b = h - .5f - d;
        GraphicsPath p;
        p.AddArc(x, y, d, d, 180, 90); p.AddArc(r2, y, d, d, 270, 90); p.AddArc(r2, b, d, d, 0, 90); p.AddArc(x, b, d, d, 90, 90);
        p.CloseFigure();
        TextureBrush fill(&in);
        g.FillPath(&fill, &p);
        Pen rim(light ? Color(255, 206, 210, 216) : Color(255, 74, 79, 88));
        g.DrawPath(&rim, &p);
    }
    if (px >= 72) if (Thumb i = LoadThumb(path, std::max(16, px / 5), SIIGBF_ICONONLY); i.bmp) {  // which program it opens in
        HDC a = CreateCompatibleDC(nullptr);
        auto oa = SelectObject(a, i.bmp);
        SelectObject(dc, t.bmp);
        AlphaBlend(dc, w - i.w - pad / 2, h - i.h - pad / 2, i.w, i.h, a, 0, 0, i.w, i.h, { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA });
        GdiFlush();
        SelectObject(a, oa);
        DeleteDC(a);
        DeleteObject(i.bmp);
    }
    SelectObject(dc, o);
    DeleteDC(dc);
    DeleteObject(page);
    return t;
}
// A program's own thumbnails come first, for text files too.
inline Thumb LoadFileThumb(const wstring& path, int px, bool light, int most) {
    wstring text;
    if (!TextStart(path, text)) return LoadThumb(path, px);
    Thumb t = LoadThumb(path, px, SIIGBF_RESIZETOFIT | SIIGBF_THUMBNAILONLY);
    if (!t.bmp) t = DrawTextPage(path, text, px, light, most);
    return t.bmp ? t : LoadThumb(path, px);
}
