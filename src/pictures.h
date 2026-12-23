// Pictures as button and menu icons: from any picture, icon or program file, or from an icon set.
// An icon set is a folder with an icons.json: { "sheets": [{ "file", "size" }], "icons": { name: [column, row] or "file" }, "dark": the same for dark themes }.
// Names are those of commands and menus (src/acts.h) or what a menu entry says.
#pragma once
J iconSet;
wstring iconSetDir;
std::map<wstring, Thumb> pictures;                              // by what they are, their size and the theme
std::map<wstring, std::unique_ptr<Gdiplus::Bitmap>> iconSheets;  // open only while icons are being cut from them
wstring IconSetHome(const wstring& name) { return name.find(L'\\') != wstring::npos ? Expand(name) : Join(Join(dataDir, L"icons"), name); }
bool IsPictureRef(const wstring& s) { return s.rfind(L"set:", 0) == 0 || (s.size() > 3 && s.find(L'\\') != wstring::npos); }

// Part of a picture, scaled down to px unless it is almost that size already.
Thumb CutPicture(Gdiplus::Bitmap& from, int x, int y, int w, int h, int px) {
    using namespace Gdiplus;
    if (w <= 0 || h <= 0 || from.GetLastStatus() != Ok) return {};
    double k = std::min(1.0, (double)px / std::max(w, h));
    if (std::max(w, h) >= px && std::max(w, h) <= px + px / 8) k = 1;
    Thumb t{ nullptr, std::max(1, (int)std::lround(w * k)), std::max(1, (int)std::lround(h * k)) };
    uint32_t* bits = nullptr;
    t.bmp = Canvas(t.w, t.h, &bits);
    if (!t.bmp) return {};
    Bitmap to(t.w, t.h, t.w * 4, PixelFormat32bppPARGB, (BYTE*)bits);
    Graphics g(&to);
    g.SetInterpolationMode(k == 1 ? InterpolationModeNearestNeighbor : InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    ImageAttributes edge;
    edge.SetWrapMode(WrapModeTileFlipXY);  // keeps the rim from fading out
    g.DrawImage(&from, Rect(0, 0, t.w, t.h), x, y, w, h, UnitPixel, &edge);
    return t;
}
Thumb IconFilePicture(const wstring& file, int index, int px) {  // .ico, .exe and .dll
    constexpr int big = 128;
    HICON h = nullptr;
    UINT id;
    if (PrivateExtractIconsW(file.c_str(), index, big, big, &h, &id, 1, 0) != 1 || !h) return {};
    uint32_t* bits = nullptr;
    HBITMAP b = Canvas(big, big, &bits);
    HDC dc = CreateCompatibleDC(nullptr);
    auto o = SelectObject(dc, b);
    DrawIconEx(dc, 0, 0, h, big, big, 0, nullptr, DI_NORMAL);
    GdiFlush();
    if (std::none_of(bits, bits + big * big, [](uint32_t p) { return p >> 24; })) {  // an old icon with a mask instead of transparency
        vector<uint32_t> color(bits, bits + big * big);
        DrawIconEx(dc, 0, 0, h, big, big, 0, nullptr, DI_MASK);
        GdiFlush();
        for (int i = 0; i < big * big; i++) bits[i] = bits[i] & 0xFFFFFF ? 0 : color[i] | 0xFF000000;
    }
    Gdiplus::Bitmap from(big, big, big * 4, PixelFormat32bppPARGB, (BYTE*)bits);
    Thumb t = CutPicture(from, 0, 0, big, big, px);
    SelectObject(dc, o);
    DeleteDC(dc);
    DeleteObject(b);
    DestroyIcon(h);
    return t;
}
Thumb FilePicture(wstring file, int px) {  // a number after a comma picks one of a program's icons
    int index = 0;
    if (size_t k = file.rfind(L','); k != wstring::npos && k + 1 < file.size() && file.find_first_not_of(L"-0123456789", k + 1) == wstring::npos) { index = _wtoi(file.c_str() + k + 1); file.resize(k); }
    wstring x = Ext(file);
    if (x == L".ico" || x == L".exe" || x == L".dll" || x == L".icl") return IconFilePicture(file, index, px);
    Gdiplus::Bitmap b(file.c_str());
    return CutPicture(b, 0, 0, (int)b.GetWidth(), (int)b.GetHeight(), px);
}
const J& InIconSet(const wstring& name) { const J& d = light ? iconSet[L"icons"] : iconSet[L"dark"][name.c_str()].t == J::Null ? iconSet[L"icons"] : iconSet[L"dark"]; return d[name.c_str()]; }
Thumb SetPicture(const J& at, int px) {
    if (at.t == J::Str) return FilePicture(Join(iconSetDir, at.str()), px);
    const J* best = nullptr;  // the smallest sheet that is large enough, or else the largest
    for (auto& s : iconSet[L"sheets"].a) { int z = s[L"size"].i(), b = best ? (*best)[L"size"].i() : 0; if (z > 0 && (!best || (b < px ? z > b : z >= px && z < b))) best = &s; }
    if (!best || at.a.size() < 2) return {};
    wstring file = Join(iconSetDir, (*best)[L"file"].str());
    auto& sheet = iconSheets[file];
    if (!sheet) { sheet = std::make_unique<Gdiplus::Bitmap>(file.c_str()); PostUI([] { iconSheets.clear(); }); }
    int z = (*best)[L"size"].i(), x = (at.a[0].i() - 1) * z, y = (at.a[1].i() - 1) * z;
    if (x < 0 || y < 0 || x + z > (int)sheet->GetWidth() || y + z > (int)sheet->GetHeight()) return {};
    return CutPicture(*sheet, x, y, z, z, px);
}
// The picture for "set:name" or a file, or an empty one. A file on a slow drive comes in a moment later.
Thumb PictureFor(const wstring& ref, int px) {
    wstring key = ref + (light ? L"|l" : L"|d") + std::to_wstring(px);
    if (auto it = pictures.find(key); it != pictures.end()) return it->second;
    if (ref.rfind(L"set:", 0) == 0) { const J& at = InIconSet(ref.substr(4)); return pictures[key] = at.t == J::Null ? Thumb{} : SetPicture(at, px); }
    wstring file = Expand(ref);
    if (file.size() > 1 && file[1] == L':' && GetDriveTypeW(file.substr(0, 2).append(L"\\").c_str()) == DRIVE_FIXED) return pictures[key] = FilePicture(file, px);
    pictures[key] = {};
    propPool.add([=] { Thumb t = FilePicture(file, px); if (t.bmp) PostUI([=] { pictures[key] = t; InvalidateRect(wnd, nullptr, FALSE); }); });
    return {};
}
void ReadIconSet() {
    static wstring now;
    wstring want = setJ[L"iconSet"].str();
    if (want == now) return;
    now = want;
    for (auto& p : pictures) if (p.second.bmp) DeleteObject(p.second.bmp);
    pictures.clear(); iconSheets.clear();
    iconSet = J(); iconSetDir.clear();
    string raw;
    if (want.empty()) return;
    iconSetDir = IconSetHome(want);
    if (ReadAll(Join(iconSetDir, L"icons.json"), raw)) iconSet = Parse(W(raw));
}
HBITMAP MenuPicture(const wstring& name) { return iconSet.t == J::Obj ? PictureFor(L"set:" + name, S(18)).bmp : nullptr; }

