// The box with details of the file that the mouse rests on. Included by main.cpp.
#pragma once
int HitItem(Pane& p, POINT q);

using HoverRows = vector<std::pair<wstring, wstring>>;
struct HoverBox {
    HWND h = nullptr;
    int pane = -1;
    wstring path, name;     // what the mouse is on; the name is the heading
    bool on = false;        // on the screen
    bool ready = false;     // everything is read
    bool off = false;       // closed by a click or a key, until the mouse is on something else
    HoverRows first, read, last;  // known at once, read in the background, and at the end
    POINT at{}, mouse{};
    ULONGLONG gone = 0;     // when it was last taken away
    std::shared_ptr<std::atomic<bool>> stop = std::make_shared<std::atomic<bool>>(false);
} H;
Pool hoverPool(2);
enum { HT_START = 1, HT_SHOW, HT_CHECK };

// ---------- what it says ----------
// What Windows knows about a file, in the order to show it. What isn't there is left out.
HoverRows HoverRead(const wstring& path, const std::atomic<bool>& stop) {
    static const std::pair<const wchar_t*, const wchar_t*> props[] = {
        { L"System.Link.TargetParsingPath", L"Opens" }, { L"System.Link.TargetUrl", L"Opens" },
        { L"System.Media.Duration", L"Length" }, { L"System.Image.Dimensions", L"Dimensions" }, { L"System.Image.BitDepth", L"Bit depth" }, { L"System.Video.FrameRate", L"Frame rate" },
        { L"System.Video.TotalBitrate", L"Bit rate" }, { L"System.Audio.EncodingBitrate", L"Audio bit rate" }, { L"System.Audio.SampleRate", L"Sample rate" }, { L"System.Audio.ChannelCount", L"Channels" },
        { L"System.Title", L"Title" }, { L"System.Subject", L"Subject" }, { L"System.Music.Artist", L"Artist" }, { L"System.Music.AlbumTitle", L"Album" }, { L"System.Music.TrackNumber", L"Track" }, { L"System.Music.Genre", L"Genre" }, { L"System.Media.Year", L"Year" }, { L"System.Music.BeatsPerMinute", L"BPM" },
        { L"System.Author", L"Author" }, { L"System.Document.PageCount", L"Pages" }, { L"System.Document.SlideCount", L"Slides" }, { L"System.Document.WordCount", L"Words" },
        { L"System.Photo.DateTaken", L"Taken" }, { L"System.Photo.CameraModel", L"Camera" }, { L"System.Photo.FNumber", L"Aperture" }, { L"System.Photo.ExposureTime", L"Exposure" }, { L"System.Photo.ISOSpeed", L"ISO" }, { L"System.Photo.FocalLength", L"Focal length" },
        { L"System.FileDescription", L"Description" }, { L"System.FileVersion", L"Version" }, { L"System.Software.ProductName", L"Product" }, { L"System.Company", L"Company" },
        { L"System.Keywords", L"Tags" }, { L"System.Rating", L"Rating" }, { L"System.Comment", L"Comment" } };
    HoverRows r;
    std::set<wstring> had{ L"System.ItemNameDisplay", L"System.ItemName", L"System.FileName", L"System.ItemType", L"System.ItemTypeText", L"System.Size", L"System.DateModified", L"System.DateCreated", L"System.DateAccessed", L"System.FileAttributes",
        L"System.Video.FrameWidth", L"System.Video.FrameHeight", L"System.Image.HorizontalSize", L"System.Image.VerticalSize", L"System.FileOwner", L"System.ComputerName", L"System.ItemFolderPathDisplay", L"System.ItemPathDisplay", L"System.OfflineAvailability", L"System.OfflineStatus", L"System.SharedWith" };
    int kind = KindOf(path, false);
    Com<IPropertyStore> st;
    SHGetPropertyStoreFromParsingName(path.c_str(), nullptr, GPS_BESTEFFORT, IID_PPV_ARGS(&st));
    auto get = [&](REFPROPERTYKEY k) {
        wstring s;
        PROPVARIANT v;
        PropVariantInit(&v);
        LPWSTR t = nullptr;
        if (st && SUCCEEDED(st->GetValue(k, &v)) && v.vt != VT_EMPTY && SUCCEEDED(PSFormatForDisplayAlloc(k, v, PDFF_DEFAULT, &t)) && t) for (wchar_t* p = t; *p; p++) if (*p != 0x200E && *p != 0x200F && *p != 0x202A && *p != 0x202C) s += *p;
        CoTaskMemFree(t);
        PropVariantClear(&v);
        return Trim(s);
    };
    auto number = [&](const wchar_t* prop) { PROPERTYKEY k; PROPVARIANT v; PropVariantInit(&v); ULONG n = 0; if (st && SUCCEEDED(PSGetPropertyKeyFromName(prop, &k)) && SUCCEEDED(st->GetValue(k, &v)) && v.vt != VT_EMPTY) PropVariantToUInt32(v, &n); PropVariantClear(&v); return n; };
    if (ULONG w = number(L"System.Video.FrameWidth"), h = number(L"System.Video.FrameHeight"); w && h) r.push_back({ L"Dimensions", std::to_wstring(w) + L" x " + std::to_wstring(h) });
    for (auto& p : props) {
        if (stop) return r;
        had.insert(p.first);
        wstring prop = p.first, s, label = p.second;
        PROPERTYKEY k;
        if (prop == L"System.Rating" || prop == L"System.Keywords" || prop == L"System.Comment") s = ReadProp(path, p.first, stop).text;  // may be kept beside the file
        else if (prop == L"System.Audio.ChannelCount") { ULONG n = number(p.first); s = !n ? L"" : n == 1 ? L"Mono" : n == 2 ? L"Stereo" : std::to_wstring(n); }
        else if (SUCCEEDED(PSGetPropertyKeyFromName(p.first, &k))) s = get(k);
        if (label == L"Audio bit rate" && kind != M_VIDEO) label = L"Bit rate";
        if (!s.empty() && std::none_of(r.begin(), r.end(), [&](auto& x) { return x.first == label; })) r.push_back({ label, s });
    }
    // Anything else that the program behind this type wants shown here.
    Com<IShellItem2> it;
    Com<IPropertyDescriptionList> list;
    UINT n = 0;
    if (!stop && SUCCEEDED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&it))) && SUCCEEDED(it->GetPropertyDescriptionList(PKEY_PropList_InfoTip, IID_PPV_ARGS(&list)))) list->GetCount(&n);
    for (UINT i = 0; i < n && !stop && r.size() < 16; i++) {
        Com<IPropertyDescription> d;
        PROPERTYKEY k;
        LPWSTR name = nullptr, title = nullptr;
        if (FAILED(list->GetAt(i, IID_PPV_ARGS(&d))) || FAILED(d->GetPropertyKey(&k)) || FAILED(d->GetCanonicalName(&name))) continue;
        if (had.insert(name).second && SUCCEEDED(d->GetDisplayName(&title)) && title) if (wstring s = get(k); !s.empty()) r.push_back({ title, s });
        CoTaskMemFree(name); CoTaskMemFree(title);
    }
    // Text has no properties of its own, so its lines are counted.
    if (wstring start; !stop && kind == M_OTHER && TextStart(path, start)) {
        HANDLE f = CreateFileW(LongPath(path).c_str(), GENERIC_READ, 7, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        LARGE_INTEGER size{};
        if (f != INVALID_HANDLE_VALUE) {
            if (GetFileSizeEx(f, &size) && size.QuadPart <= 64 << 20) {
                string b(1 << 18, 0);
                uint64_t lines = 0, all = 0;
                char end = '\n';
                bool wide = false;
                for (DWORD got; !stop && ReadFile(f, b.data(), (DWORD)b.size(), &got, nullptr) && got; all += got) {
                    if (!all) wide = got > 1 && ((b[0] == '\xFF' && b[1] == '\xFE') || (b[0] == '\xFE' && b[1] == '\xFF'));
                    lines += std::count(b.begin(), b.begin() + got, '\n');  // in UTF-16 a stray byte can count as one, which hardly matters
                    end = b[got - 1];
                    if (wide && !end && got > 1) end = b[got - 2];
                }
                lines += end != '\n';
                if (!stop) r.push_back({ L"Lines", std::to_wstring(lines) });
            }
            CloseHandle(f);
        }
    }
    return r;
}
// What is directly in a folder.
wstring HoverFolder(const wstring& path) {
    vector<Entry> v;
    DWORD err = 0;
    if (!ListFolder(path, hidden, v, err)) return WinError(err);
    uint64_t dirs = std::count_if(v.begin(), v.end(), [](auto& e) { return e.isDir(); });
    return v.empty() ? L"Nothing" : CountText(v.size() - dirs, dirs);
}

// ---------- the box ----------
HoverRows HoverAll() { HoverRows r = H.first; r.insert(r.end(), H.read.begin(), H.read.end()); r.insert(r.end(), H.last.begin(), H.last.end()); return r; }
// Draws it, or only measures it.
SIZE HoverDraw(HDC dc, bool draw) {
    const int pad = S(10), gap = S(12), most = S(400);
    auto rows = HoverAll();
    int label = 0, value = 0;
    for (auto& x : rows) { label = std::max(label, TextW(dc, x.first, fUi)); value = std::max(value, TextW(dc, x.second, fUi)); }
    int left = label ? label + gap : 0, wide = std::clamp<int>(std::max(left + value, TextW(dc, H.name, fBold)) + 2, S(120), most);
    auto put = [&](const wstring& s, int x, int y, HFONT f, COLORREF c, int lines) {
        RECT m{ 0, 0, wide - x, 0 };
        TEXTMETRICW tm;
        SelectObject(dc, f);
        GetTextMetricsW(dc, &tm);
        DrawTextW(dc, s.c_str(), -1, &m, DT_CALCRECT | DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX);
        int h = std::clamp<int>(m.bottom, tm.tmHeight, tm.tmHeight * lines);
        if (draw) Text(dc, s, { pad + x, y, pad + wide, y + h }, f, c, DT_WORDBREAK | DT_EDITCONTROL | DT_END_ELLIPSIS);
        return h;
    };
    if (draw) { RECT r; GetClientRect(H.h, &r); Fill(dc, r, C::line); InflateRect(&r, -1, -1); Fill(dc, r, C::bar); }
    int y = pad - S(2);
    y += put(H.name, 0, y, fBold, C::text, 5) + S(6);
    for (auto& x : rows) {
        put(x.first, 0, y, fUi, C::dim, 1);
        y += put(x.second, left, y, fUi, C::text, 4) + S(3);
    }
    return { wide + pad * 2, y + pad - S(4) };
}
void HoverPlace() {
    HDC dc = GetDC(H.h);
    SIZE z = HoverDraw(dc, false);
    ReleaseDC(H.h, dc);
    MONITORINFO mi{ sizeof mi };
    GetMonitorInfoW(MonitorFromPoint(H.at, MONITOR_DEFAULTTONEAREST), &mi);
    int x = std::max(mi.rcWork.left, std::min<LONG>(H.at.x + S(10), mi.rcWork.right - z.cx)), y = H.at.y + S(22);
    if (y + z.cy > mi.rcWork.bottom) y = std::max<int>(mi.rcWork.top, H.at.y - S(10) - z.cy);
    SetWindowPos(H.h, HWND_TOPMOST, x, y, z.cx, z.cy, SWP_NOACTIVATE | (H.on ? 0 : SWP_SHOWWINDOW));
    H.on = true;
    InvalidateRect(H.h, nullptr, FALSE);
}
void HoverHide() {
    *H.stop = true;
    for (int i : { HT_START, HT_SHOW, HT_CHECK }) KillTimer(H.h, i);
    if (H.on) { ShowWindow(H.h, SW_HIDE); H.gone = GetTickCount64(); }
    H.on = false;
}
void HoverLeave() { if (!testMode) { HoverHide(); H.path.clear(); } }  // in a test the mouse is never really there
void HoverOff() { HoverHide(); H.off = true; }
// Finds the item again, as the list may have changed since. -1 if the mouse is no longer on it.
int HoverItem() {
    if (H.pane < 0 || H.path.empty() || P[H.pane].tabs.empty() || !IsWindowVisible(wnd)) return -1;
    Pane& p = P[H.pane];
    Tab& t = p.t();
    int v = -1;
    if (testMode) { for (int i = 0; i < (int)t.vis.size(); i++) if (Full(t, t.items[t.vis[i]]) == H.path) v = i; return v; }
    POINT q;
    GetCursorPos(&q);
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    if (pid != GetCurrentProcessId() || WindowFromPoint(q) != p.list) return -1;
    ScreenToClient(p.list, &q);
    v = HitItem(p, q);
    return v >= 0 && v < (int)t.vis.size() && Full(t, t.items[t.vis[v]]) == H.path ? v : -1;
}
void HoverStart() {
    int v = HoverItem();
    if (v < 0 || edMode == Ed::Rename || GetKeyState(VK_LBUTTON) < 0 || GetKeyState(VK_RBUTTON) < 0) return;
    Tab& t = P[H.pane].t();
    const Entry e = t.items[t.vis[v]];
    const wstring path = H.path;
    H.name = e.shown(); H.first.clear(); H.read.clear(); H.last.clear(); H.ready = false;
    if (testMode) { H.at = { t.pos[v].x + S(20), t.pos[v].y + HeadH() - t.scroll + S(10) }; ClientToScreen(P[H.pane].list, &H.at); } else GetCursorPos(&H.at);
    H.stop = std::make_shared<std::atomic<bool>>(false);
    auto add = [](HoverRows& r, const wchar_t* k, const wstring& s) { if (!s.empty()) r.push_back({ k, s }); };
    bool look = false, sum = false;
    if (IsDrives(t)) {
        if (auto i = g_drives.find(path); i != g_drives.end()) {
            const DriveFacts& f = i->second;
            add(H.first, L"Type", f.type); add(H.first, L"File system", f.fs);
            if (f.total) { add(H.last, L"Free", FmtSize(f.free)); add(H.last, L"Size", FmtSize(f.total)); }
        }
    } else {
        add(H.first, L"Type", TypeName(e));
        if (!t.results.empty() || t.flat != Flat::Off || t.bin) add(H.first, t.bin ? L"Was in" : L"Folder", e.dir);
        if (e.set) {
            uint64_t n = 0;
            for (auto& f : e.set->files) n += f.size;
            add(H.first, L"Details", e.set->note);
            add(H.last, L"Files", std::to_wstring(e.count()));
            add(H.last, L"Size", FmtSize(n));
        } else {
            bool away = !e.isDir() && Online(e.attr);
            if (away) add(H.first, L"Status", L"Only online");
            look = !away && !Rooted(e.name);
            add(H.last, t.visits ? L"Visited" : t.bin ? L"Deleted" : L"Modified", FmtDate(e.mt));
            if (!e.isDir()) add(H.last, L"Size", FmtSize(e.size));
            else if (look && !(e.attr & FILE_ATTRIBUTE_REPARSE_POINT) && path[0] != L'\\' && GetDriveTypeW(path.substr(0, 3).c_str()) != DRIVE_REMOTE) { sum = true; add(H.last, L"Size", L"Calculating\u2026"); }  // adding up a folder on the network would take too long
        }
        if (js && !details.empty()) {  // lines of addons
            J item = ItemJ(t, e);
            HoverRows more;
            for (size_t i = 0; i < details.size(); i++) { wstring k = details[i].label; add(more, k.c_str(), js->Call(details[i].cb, J::Array().push(item)).str()); }
            H.first.insert(H.first.end(), more.begin(), more.end());
        }
    }
    SetTimer(H.h, HT_CHECK, 100, nullptr);
    if (!look) { H.ready = true; HoverPlace(); return; }
    SetTimer(H.h, HT_SHOW, 250, nullptr);  // a slow file shows what is known, and the rest when it is there
    hoverPool.add([path, sum, dir = e.isDir(), stop = H.stop] {
        if (*stop) return;
        HoverRows r = dir ? HoverRows{ { L"Contains", HoverFolder(path) } } : HoverRead(path, *stop);
        if (dir) for (auto& x : { std::pair{ L"System.Keywords", L"Tags" }, { L"System.Rating", L"Rating" }, { L"System.Comment", L"Comment" } }) if (wstring s = ReadProp(path, x.first, *stop).text; !s.empty()) r.push_back({ x.second, s });
        PostUI([r, stop, sum] { if (*stop) return; H.read = r; H.ready = !sum; KillTimer(H.h, HT_SHOW); HoverPlace(); });
        if (!sum) return;
        uint64_t n = FolderSize(path, *stop);
        PostUI([n, stop] { if (*stop) return; H.last.back().second = FmtSize(n); H.ready = true; HoverPlace(); });
    });
}
// The mouse moved in a list and is on item "v", or on none.
void HoverMove(Pane& p, int v) {
    Tab& t = p.t();
    int pane = (int)(&p - P);
    POINT q;
    GetCursorPos(&q);
    bool moved = q.x != H.mouse.x || q.y != H.mouse.y || testMode;  // Windows also says so when only a window went away
    H.mouse = q;
    wstring path = v >= 0 && v < (int)t.vis.size() ? Full(t, t.items[t.vis[v]]) : L"";
    if (path == H.path && pane == H.pane) {
        if (moved && !H.on && !H.off && !path.empty()) { HoverHide(); SetTimer(H.h, HT_START, 500, nullptr); }
        return;
    }
    HoverHide();
    H.path = path; H.pane = pane; H.off = false;
    if (path.empty() || !setJ[L"hoverInfo"].b(true)) return;
    SetTimer(H.h, HT_START, GetTickCount64() - H.gone < 300 ? 150 : 500, nullptr);  // going from file to file, the next one comes sooner
}
LRESULT CALLBACK HoverProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); Buffered(h, dc, [](HDC d, RECT) { HoverDraw(d, true); }); EndPaint(h, &ps); return 0; }
    case WM_TIMER:
        if (w != HT_CHECK) KillTimer(h, w);
        if (w == HT_START) HoverStart();
        if (w == HT_SHOW) HoverPlace();
        if (w == HT_CHECK && HoverItem() < 0) { HoverHide(); H.path.clear(); }
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
void MakeHover() {
    WNDCLASSEXW wc{ sizeof wc, CS_DROPSHADOW | CS_HREDRAW | CS_VREDRAW, HoverProc, 0, 0, hInst, nullptr, LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr, L"TandemHover" };
    RegisterClassExW(&wc);
    H.h = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"TandemHover", L"", WS_POPUP, 0, 0, 10, 10, wnd, nullptr, hInst, nullptr);
}
