// A view in an addon's panel that shows what another program draws, such as a 3D model. The program is separate, so one that hangs or
// crashes takes nothing with it. It writes its pictures to shared memory and tells of each one; how to talk to it is in ADDONS.md. Included by panel.h.
#pragma once
constexpr int LIVE_W = 3840, LIVE_H = 2160;
struct LiveView {
    int no = 0, w = 0, h = 0, button = -1;  // no: tells this run of the program from one before it
    HANDLE in = nullptr, process = nullptr, map = nullptr;
    const uint32_t* px = nullptr;
    vector<uint32_t> pic;
    POINT last{};
    ~LiveView() { if (in) CloseHandle(in); if (px) UnmapViewOfFile(px); if (map) CloseHandle(map); if (process) CloseHandle(process); }  // the program ends when it has nobody to listen to
};
PanelView* ViewByKey(ToolPanel& tp, const wstring& key);
void TellView(ToolPanel& tp, const PanelView& v, const wchar_t* what, const vector<wstring>& ids, const J& more = J());
void LiveTell(PanelView& v, const wstring& line) {
    if (!v.live || !v.live->in) return;
    string s = U8(line) + "\n";
    DWORD n;
    if (!WriteFile(v.live->in, s.data(), (DWORD)s.size(), &n, nullptr)) { CloseHandle(v.live->in); v.live->in = nullptr; }
}
void LiveSize(PanelView& v) {
    RECT r;
    GetClientRect(v.h, &r);
    if (r.right > 15 && r.bottom > 15) LiveTell(v, L"size\t" + std::to_wstring(std::min((int)r.right, LIVE_W)) + L"\t" + std::to_wstring(std::min((int)r.bottom, LIVE_H)));
}
void LiveColors(PanelView& v) { LiveTell(v, L"background\t" + std::to_wstring(GetRValue(C::bg)) + L"\t" + std::to_wstring(GetGValue(C::bg)) + L"\t" + std::to_wstring(GetBValue(C::bg))); }
wstring StartLive(ToolPanel& tp, PanelView& v, vector<wstring> args, const J& env) {
    static int runs = 0;
    v.live = nullptr;
    auto l = std::make_shared<LiveView>();
    l->no = ++runs;
    wstring name = L"tandem-live-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(l->no);
    l->map = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, LIVE_W * LIVE_H * 4, name.c_str());
    if (l->map) l->px = (const uint32_t*)MapViewOfFile(l->map, FILE_MAP_READ, 0, 0, 0);
    if (!l->px) return WinError(GetLastError());
    args.push_back(name);
    Piped p;
    if (wstring err = StartPiped(args, L"", env, L"", p); !err.empty()) return err;
    CloseHandle(p.er);
    l->in = p.in; l->process = p.process;
    v.live = l;
    std::thread([out = p.out, id = tp.id, key = v.key, no = l->no] {
        auto tell = [&](const string& line, bool end) {
            PostUI([=, s = W(line)] {
                auto* t = ToolById(id);
                PanelView* v = t ? ViewByKey(*t, key) : nullptr;
                if (!v || !v->live || v->live->no != no) return;
                LiveView& l = *v->live;
                if (end) { if (l.in) CloseHandle(std::exchange(l.in, nullptr)); TellView(*t, *v, L"ended", {}, J()); return; }
                if (s.rfind(L"frame\t", 0)) { TellView(*t, *v, L"heard", {}, J(s)); return; }
                wchar_t* e;
                int w = wcstol(s.c_str() + 6, &e, 10), h = wcstol(e, nullptr, 10);
                if (w > 0 && h > 0 && w <= LIVE_W && h <= LIVE_H) { l.w = w; l.h = h; l.pic.assign(l.px, l.px + (size_t)w * h); InvalidateRect(v->h, nullptr, FALSE); UpdateWindow(v->h); }
                LiveTell(*v, L"next");
            });
        };
        string rest;
        char b[4096];
        for (DWORD n; ReadFile(out, b, sizeof b, &n, nullptr) && n;) {
            rest.append(b, n);
            for (size_t at; (at = rest.find('\n')) != string::npos; rest.erase(0, at + 1)) { string s = rest.substr(0, at); if (!s.empty() && s.back() == '\r') s.pop_back(); tell(s, false); }
        }
        CloseHandle(out);
        tell("", true);
    }).detach();
    LiveColors(v);
    LiveSize(v);
    return L"";
}
void PaintLive(PanelView& v, HDC d, RECT r) {
    Fill(d, r, C::bg);
    if (!v.live || v.live->pic.empty()) { Text(d, v.empty, { S(16), r.bottom / 2 - S(12), r.right - S(16), r.bottom }, fUi, C::dim, DT_CENTER | DT_WORDBREAK); return; }
    LiveView& l = *v.live;
    BITMAPINFO bi{};
    bi.bmiHeader = { sizeof(BITMAPINFOHEADER), l.w, -l.h, 1, 32, BI_RGB };
    SetStretchBltMode(d, HALFTONE);
    // While the window is being resized the last picture is shown at its own shape, until there is a new one.
    double k = l.w == r.right && l.h == r.bottom ? 1 : std::min((double)r.right / l.w, (double)r.bottom / l.h);
    int w = (int)(l.w * k), h = (int)(l.h * k);
    StretchDIBits(d, (r.right - w) / 2, (r.bottom - h) / 2, w, h, 0, 0, l.w, l.h, l.pic.data(), &bi, DIB_RGB_COLORS, SRCCOPY);
}
void ClosePeek(ToolPanel& tp) { PostUI([id = tp.id] { CloseTool(id); }); }
LRESULT LiveProc(ToolPanel& tp, PanelView& v, UINT m, WPARAM w, LPARAM l) {
    HWND h = v.h;
    POINT q{ GET_X_LPARAM(l), GET_Y_LPARAM(l) };
    auto down = [&](int b) { SetFocus(h); if (v.live) { v.live->button = b; v.live->last = q; } SetCapture(h); return 0; };
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PRINTCLIENT: case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = m == WM_PAINT ? BeginPaint(h, &ps) : (HDC)w;
        Buffered(h, dc, [&](HDC d, RECT r) { PaintLive(v, d, r); });
        if (m == WM_PAINT) EndPaint(h, &ps);
        return 0;
    }
    case WM_SIZE: LiveSize(v); InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_GETDLGCODE: return DLGC_WANTARROWS | DLGC_WANTCHARS;
    case WM_LBUTTONDOWN: return down(w & MK_SHIFT ? 2 : 0);
    case WM_MBUTTONDOWN: case WM_RBUTTONDOWN: return down(w & MK_SHIFT ? 2 : 1);
    case WM_MOUSEMOVE:
        if (v.live && v.live->button >= 0 && GetCapture() == h && (q.x != v.live->last.x || q.y != v.live->last.y)) {
            LiveTell(v, L"drag\t" + std::to_wstring(v.live->button) + L"\t" + std::to_wstring(q.x - v.live->last.x) + L"\t" + std::to_wstring(q.y - v.live->last.y));
            v.live->last = q;
        }
        return 0;
    case WM_LBUTTONUP: case WM_MBUTTONUP: case WM_RBUTTONUP: case WM_CAPTURECHANGED: if (v.live) v.live->button = -1; if (GetCapture() == h && m != WM_CAPTURECHANGED) ReleaseCapture(); return 0;
    case WM_LBUTTONDBLCLK: LiveTell(v, w & MK_SHIFT ? L"reset\tlight" : L"reset"); return 0;
    case WM_MOUSEWHEEL: LiveTell(v, L"wheel\t" + std::to_wstring(GET_WHEEL_DELTA_WPARAM(w) / (double)WHEEL_DELTA)); return 0;
    case WM_KEYDOWN:
        if (tp.peek && tp.frame) {
            if (w == VK_SPACE || w == VK_ESCAPE) { if (!(l & (1 << 30))) ClosePeek(tp); return 0; }
            if (w >= VK_PRIOR && w <= VK_DOWN) return SendMessageW(A().list, m, w, l);  // on to the next file, as the list would
        }
        if ((w >= 'A' && w <= 'Z') || (w >= '0' && w <= '9')) if (!(l & (1 << 30))) TellView(tp, v, L"key", {}, J((GetKeyState(VK_CONTROL) < 0 ? L"Ctrl+" : L"") + wstring(1, (wchar_t)w)));
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
