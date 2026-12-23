// Folder pictures: a large folder whose front shows the pictures inside it.
#pragma once
#include "files.h"
#include "paint.h"
#include <set>

bool IsPicture(const wstring& x);
inline bool HasCover(const wstring& x) { static const std::set<wstring> s{ L".mp4", L".m4v", L".mov", L".avi", L".wmv", L".mkv", L".webm", L".mp3", L".m4a", L".flac" }; return s.count(x) > 0; }
// The first files that may have a picture, from this folder and then the ones inside it. Looks at a limited number, so huge trees cost no more.
inline vector<wstring> FolderPictures(const wstring& root, size_t most) {
    vector<wstring> r, songs;
    std::deque<wstring> todo{ root };
    size_t seen = 0;
    for (int dirs = 0; !todo.empty() && dirs < 24 && seen < 4000 && r.size() < most; dirs++) {
        wstring d = todo.front();
        todo.pop_front();
        vector<Entry> v;
        DWORD err = 0;
        ListFolder(d, false, v, err);
        SortByName(v);
        seen += v.size();
        for (auto& e : v) {
            if (e.isDir()) { if (!(e.attr & FILE_ATTRIBUTE_REPARSE_POINT) && todo.size() < 40) todo.push_back(Join(d, e.name)); continue; }
            if (e.attr & (FILE_ATTRIBUTE_OFFLINE | 0x400000)) continue;  // looking must not download anything
            wstring x = Ext(e.name);
            if (IsPicture(x)) { if (r.size() < most) r.push_back(Join(d, e.name)); }
            else if (HasCover(x) && songs.size() < most) songs.push_back(Join(d, e.name));
        }
    }
    r.insert(r.end(), songs.begin(), songs.end());
    return r;
}
inline HBITMAP Canvas(int w, int h, uint32_t** bits) {
    BITMAPINFO bi{ { sizeof(BITMAPINFOHEADER), w, -h, 1, 32 } };
    return CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, (void**)bits, nullptr, 0);
}
inline bool OwnIcon(const wstring& path) {  // Downloads, Music and folders someone chose an icon for keep it
    DWORD a = GetFileAttributesW(LongPath(path).c_str());
    if (a == INVALID_FILE_ATTRIBUTES || !(a & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_SYSTEM))) return false;
    wstring ini = Join(path, L"desktop.ini");
    wchar_t b[8];
    for (auto k : { L"IconResource", L"IconFile" }) if (GetPrivateProfileStringW(L".ShellClassInfo", k, L"", b, 8, ini.c_str())) return true;
    return false;
}
inline Thumb LoadFolderThumb(const wstring& path, int px) {
    using namespace Gdiplus;
    if (OwnIcon(path)) return LoadThumb(path, px, SIIGBF_ICONONLY);
    const size_t most = px < 72 ? 1 : 4;
    struct Pic { HBITMAP b; uint32_t* bits; int w, h; };
    vector<Pic> pics;
    std::set<size_t> had;  // an album's songs share one cover
    for (auto& f : FolderPictures(path, most * 3)) {
        if (pics.size() == most) break;
        Thumb t = LoadThumb(f, px, SIIGBF_THUMBNAILONLY);
        if (!t.bmp) continue;
        Pic p{ nullptr, nullptr, t.w, t.h };
        p.b = Canvas(t.w, t.h, &p.bits);
        HDC a = CreateCompatibleDC(nullptr), b = CreateCompatibleDC(nullptr);
        auto oa = SelectObject(a, t.bmp), ob = SelectObject(b, p.b);
        BitBlt(b, 0, 0, t.w, t.h, a, 0, 0, SRCCOPY);
        GdiFlush();
        SelectObject(a, oa); SelectObject(b, ob);
        DeleteDC(a); DeleteDC(b);
        DeleteObject(t.bmp);
        if (had.insert(std::hash<std::string_view>()({ (const char*)p.bits, (size_t)t.w * t.h * 4 })).second) pics.push_back(p); else DeleteObject(p.b);
    }
    Thumb r;
    uint32_t* bits = nullptr;
    r.bmp = Canvas(px, px, &bits);
    r.w = r.h = px;
    {
        Bitmap img(px, px, px * 4, PixelFormat32bppPARGB, (BYTE*)bits);
        Graphics g(&img);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        float s = (float)px, l = s * .01f, rt = s * .99f, top = s * .13f, bot = s * .97f, c = s * .035f;
        auto box = [](GraphicsPath& p, float x, float y, float w, float h, float d) { p.AddArc(x, y, d, d, 180, 90); p.AddArc(x + w - d, y, d, d, 270, 90); p.AddArc(x + w - d, y + h - d, d, d, 0, 90); p.AddArc(x, y + h - d, d, d, 90, 90); p.CloseFigure(); };
        // the tab, sloping down into the back
        GraphicsPath tab;
        float up = s * .04f, end = s * .40f;
        tab.AddArc(l, up, c, c, 180, 90);
        tab.AddLine(l + c, up, end, up);
        tab.AddLine(end, up, end + s * .07f, top + s * .01f);
        tab.AddLine(rt, top + s * .01f, rt, top + s * .2f);
        tab.AddLine(l, top + s * .2f, l, up + c);
        tab.CloseFigure();
        SolidBrush back(Color(255, 236, 168, 28));
        g.FillPath(&back, &tab);
        GraphicsPath front;
        box(front, l, top, rt - l, bot - top, c * 2);
        LinearGradientBrush fill(PointF(l, top), PointF(rt, bot), Color(255, 255, 224, 130), Color(255, 250, 192, 56));
        g.FillPath(&fill, &front);
        if (!pics.empty()) {
            float in = std::max(2.f, s * .035f), gap = std::max(1.f, s * .014f), x = l + in, y = top + in, w = rt - l - in * 2, h = bot - top - in * 2, w2 = (w - gap) / 2, h2 = (h - gap) / 2;
            size_t n = pics.size();
            for (size_t i = 0; i < n; i++) {
                RectF q = n == 1 ? RectF(x, y, w, h) : n == 2 ? RectF(x + i * (w2 + gap), y, w2, h) : n == 3 && !i ? RectF(x, y, w2, h) : n == 3 ? RectF(x + w2 + gap, y + (i - 1) * (h2 + gap), w2, h2) : RectF(x + (i % 2) * (w2 + gap), y + (i / 2) * (h2 + gap), w2, h2);
                auto& p = pics[i];
                Bitmap b(p.w, p.h, p.w * 4, PixelFormat32bppPARGB, (BYTE*)p.bits);
                float k = std::max(q.Width / p.w, q.Height / p.h), sw = q.Width / k, sh = q.Height / k;  // fill the space and trim what sticks out
                SolidBrush under(Color(255, 245, 240, 226));
                g.FillRectangle(&under, q);
                ImageAttributes edge;
                edge.SetWrapMode(WrapModeTileFlipXY);
                g.DrawImage(&b, q, (p.w - sw) / 2, (p.h - sh) / 2, sw, sh, UnitPixel, &edge);
            }
        }
    }
    for (auto& p : pics) DeleteObject(p.b);
    return r;
}
