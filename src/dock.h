// The preview pane, and the tool panel that addons fill with fields. Included by main.cpp.
#pragma once
#include <mfplay.h>

wstring WinText(HWND h) { if (!h) return L""; int n = GetWindowTextLengthW(h); wstring s(n, 0); GetWindowTextW(h, s.data(), n + 1); return s; }
// Shows an edit box's scroll bar only when there is something to scroll.
void FitBar(HWND h) {
    RECT r;
    GetClientRect(h, &r);
    TEXTMETRICW tm{};
    HDC dc = GetDC(h);
    SelectObject(dc, (HFONT)SendMessageW(h, WM_GETFONT, 0, 0));
    GetTextMetricsW(dc, &tm);
    ReleaseDC(h, dc);
    ShowScrollBar(h, SB_VERT, tm.tmHeight && SendMessageW(h, EM_GETLINECOUNT, 0, 0) * tm.tmHeight > r.bottom);
}
wstring Crlf(const wstring& s) { wstring r; for (wchar_t c : s) { if (c == L'\r') continue; if (c == L'\n') r += L'\r'; r += c; } return r; }

// ---------- preview pane ----------
enum { PV_NONE, PV_PICTURE, PV_TEXT, PV_HANDLER, PV_MEDIA };
HWND pvText, pvHost;
wstring pvPath, pvNote;
Entry pvEntry;
int pvKind = PV_NONE, pvGen = 0;
Com<IPreviewHandler> pvH;
IMFPMediaPlayer* pvPlay = nullptr;

RECT PvBody() { return { previewR.left, previewR.top + S(28), previewR.right, previewR.bottom }; }
bool IsMedia(const wstring& x) { static const std::set<wstring> s{ L".mp4", L".m4v", L".mov", L".avi", L".wmv", L".mkv", L".webm", L".mp3", L".m4a", L".aac", L".wav", L".flac", L".wma" }; return s.count(x) > 0; }
bool IsPicture(const wstring& x) { static const std::set<wstring> s{ L".png", L".jpg", L".jpeg", L".jfif", L".gif", L".bmp", L".webp", L".tif", L".tiff", L".ico", L".heic", L".avif", L".psd" }; return s.count(x) > 0; }
void PlacePreview() {
    if (!pvHost) return;
    RECT r = PvBody();
    bool on = showPreview && Height(r) > 0;
    if (on) {
        SetWindowPos(pvText, nullptr, r.left + S(6), r.top, Width(r) - S(6), Height(r), SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(pvHost, nullptr, r.left, r.top, Width(r), Height(r), SWP_NOZORDER | SWP_NOACTIVATE);
        RECT c{ 0, 0, Width(r), Height(r) };
        if (pvH) pvH->SetRect(&c);
        if (pvPlay) pvPlay->UpdateVideo();
    }
    ShowWindow(pvText, on && pvKind == PV_TEXT ? SW_SHOWNA : SW_HIDE);
    ShowWindow(pvHost, on && (pvKind == PV_HANDLER || pvKind == PV_MEDIA) ? SW_SHOWNA : SW_HIDE);
}
void StopPreview() {
    pvGen++;
    if (pvH) { pvH->Unload(); pvH.Reset(); }
    if (pvPlay) { pvPlay->Shutdown(); pvPlay->Release(); pvPlay = nullptr; }
    pvKind = PV_NONE;
    pvPath.clear();
    pvNote.clear();
    PlacePreview();
}
// Uses whatever previewer is installed for the type, such as a PDF reader or Office.
bool OpenHandler(const wstring& path) {
    wchar_t id[80];
    DWORD n = 80;
    CLSID c;
    if (Ext(path).empty() || FAILED(AssocQueryStringW(ASSOCF_INIT_DEFAULTTOSTAR, ASSOCSTR_SHELLEXTENSION, Ext(path).c_str(), L"{8895b1c6-b41f-4c1c-a562-0d564250836f}", id, &n)) || FAILED(CLSIDFromString(id, &c)) ||
        FAILED(CoCreateInstance(c, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&pvH)))) { pvH.Reset(); return false; }
    Com<IInitializeWithStream> st; Com<IInitializeWithFile> fi; Com<IInitializeWithItem> it; Com<IStream> s; Com<IShellItem> si;
    HRESULT hr = E_FAIL;
    if (SUCCEEDED(pvH.As(&st)) && SUCCEEDED(SHCreateStreamOnFileEx(path.c_str(), STGM_READ | STGM_SHARE_DENY_NONE, 0, FALSE, nullptr, &s))) hr = st->Initialize(s.Get(), STGM_READ);
    if (FAILED(hr) && SUCCEEDED(pvH.As(&fi))) hr = fi->Initialize(path.c_str(), STGM_READ);
    if (FAILED(hr) && SUCCEEDED(pvH.As(&it)) && SUCCEEDED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&si)))) hr = it->Initialize(si.Get(), STGM_READ);
    RECT r;
    GetClientRect(pvHost, &r);
    if (SUCCEEDED(hr)) hr = pvH->SetWindow(pvHost, &r);
    if (SUCCEEDED(hr)) hr = pvH->DoPreview();
    if (FAILED(hr)) { pvH->Unload(); pvH.Reset(); return false; }
    return true;
}
bool LooksLikeText(const string& s) {
    if (s.size() >= 2 && s[0] == '\xFF' && s[1] == '\xFE') return true;
    size_t odd = 0;
    for (unsigned char c : s) { if (!c) return false; if (c < 32 && c != '\n' && c != '\r' && c != '\t' && c != 12 && c != 27) odd++; }
    return odd * 200 <= s.size();
}
void SetPreview() {
    if (!showPreview) return;
    Tab& t = A().t();
    int one = -1, n = 0;
    for (int i : t.vis) if (t.items[i].sel && ++n) one = i;
    wstring want = n == 1 ? Full(t, t.items[one]) : L"";
    if (want == pvPath && (want.empty() || (t.items[one].size == pvEntry.size && !CompareFileTime(&t.items[one].mt, &pvEntry.mt)))) { InvalidateRect(wnd, &previewR, FALSE); return; }
    StopPreview();
    pvPath = want;
    if (!want.empty()) pvEntry = t.items[one];
    InvalidateRect(wnd, &previewR, FALSE);
    if (want.empty()) return;
    wstring x = Ext(want);
    pvKind = PV_PICTURE;
    if (pvEntry.isDir() || IsPicture(x) || IsMedia(x) || (pvEntry.attr & (FILE_ATTRIBUTE_OFFLINE | 0x400000))) return;  // never download cloud files just to look
    factPool.add([want, x, gen = pvGen] {
        string s;
        HANDLE h = CreateFileW(LongPath(want).c_str(), GENERIC_READ, 7, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h != INVALID_HANDLE_VALUE) { s.resize(256 << 10); DWORD got = 0; if (!ReadFile(h, s.data(), (DWORD)s.size(), &got, nullptr)) got = 0; s.resize(got); CloseHandle(h); }
        bool text = !s.empty() && x != L".pdf" && x != L".rtf" && LooksLikeText(s), more = s.size() == 256 << 10;
        wstring w;
        if (text) {
            if (s[0] == '\xFF' && s.size() > 1 && s[1] == '\xFE') w.assign((const wchar_t*)(s.data() + 2), (s.size() - 2) / 2);
            else {
                for (int cut = 0; more && cut < 3 && !s.empty() && (s.back() & 0x80); cut++) s.pop_back();  // don't split a character
                w = W(s, MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(), nullptr, 0) ? CP_UTF8 : CP_ACP);
            }
            w = Crlf(w);
        }
        PostUI([=] {
            if (gen != pvGen) return;
            if (text) { pvKind = PV_TEXT; if (more) pvNote = L"first 256 KB"; SetWindowTextW(pvText, w.c_str()); FitBar(pvText); }
            else { ShowWindow(pvHost, SW_SHOWNA); if (OpenHandler(want)) pvKind = PV_HANDLER; }
            PlacePreview();
            InvalidateRect(wnd, &previewR, FALSE);
        });
    });
}
void PlayPreview() {
    if (pvPlay) { MFP_MEDIAPLAYER_STATE s; pvPlay->GetState(&s); if (s == MFP_MEDIAPLAYER_STATE_PLAYING) pvPlay->Pause(); else pvPlay->Play(); return; }
    using F = HRESULT(WINAPI*)(LPCWSTR, BOOL, MFP_CREATION_OPTIONS, IMFPMediaPlayerCallback*, HWND, IMFPMediaPlayer**);
    static auto make = [] { HMODULE m = LoadLibraryExW(L"mfplay.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); return m ? (F)GetProcAddress(m, "MFPCreateMediaPlayer") : nullptr; }();
    if (!make || FAILED(make(pvPath.c_str(), TRUE, 0, nullptr, pvHost, &pvPlay))) { pvPlay = nullptr; Toast(L"Windows can't play this file"); return; }
    static const std::set<wstring> sound{ L".mp3", L".m4a", L".aac", L".wav", L".flac", L".wma" };
    if (!sound.count(Ext(pvPath))) pvKind = PV_MEDIA;  // sound keeps its cover picture
    PlacePreview();
}
void PaintPreview(HDC dc) {
    int save = SaveDC(dc);
    IntersectClipRect(dc, previewR.left, previewR.top, previewR.right, previewR.bottom);
    RECT b = PvBody();
    Fill(dc, { previewR.left, previewR.top, previewR.right, b.top }, C::bar);
    if (showDetail) Fill(dc, { previewR.left, previewR.top, previewR.right, previewR.top + 1 }, C::line);
    Fill(dc, b, C::field);
    int r = previewR.right - S(8);
    if (!pvPath.empty() && IsMedia(Ext(pvPath))) {
        RECT q{ r - S(26), previewR.top + S(2), r, b.top - S(2) };
        Round(dc, q, S(4), C::hot);
        Text(dc, L"\uE768", q, fGlyph, C::accent, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddZone(q, L"Play or pause", [](bool) { PlayPreview(); });
        r = q.left - S(6);
    }
    Text(dc, pvPath.empty() ? L"Preview" : Leaf(pvPath) + (pvNote.empty() ? L"" : L"  (" + pvNote + L")"), { previewR.left + S(10), previewR.top, r, b.top }, fSmall, C::dim);
    if (pvPath.empty()) Text(dc, L"Select one file to see it here", { b.left + S(8), b.top + S(24), b.right - S(8), b.top + S(60) }, fUi, C::dim, DT_CENTER | DT_WORDBREAK);
    else if (pvKind == PV_PICTURE) {
        int px = std::min(Width(b), Height(b)) - S(16) & ~15;
        if (px >= 32) if (Thumb* th = GetThumb(pvPath, pvEntry, px)) DrawBmp(dc, *th, b.left + (Width(b) - th->w) / 2, b.top + (Height(b) - th->h) / 2);
    }
    RestoreDC(dc, save);
}

// ---------- tool panel ----------
struct PanelField { wstring key, type; HWND h = nullptr, label = nullptr, more = nullptr; RECT box{}; };
struct ToolPanel { wstring title, status; vector<PanelField> f; vector<HWND> btns; HWND pre = nullptr, shut = nullptr; int press = 0, change = 0, closed = 0, id = 0; bool busy = false, wide = false; } TP;
HWND pnl;
constexpr int PANEL_TOP = 36, PANEL_ROW = 30;

J PanelValues() {
    J r = J::Object();
    for (auto& f : TP.f) {
        if (f.type == L"check") r.set(f.key.c_str(), J(SendMessageW(f.h, BM_GETCHECK, 0, 0) == BST_CHECKED));
        else if (f.type == L"number") { wstring s = Trim(WinText(f.h)); wchar_t* e; double d = wcstod(s.c_str(), &e); r.set(f.key.c_str(), s.empty() || *e ? J() : J(d)); }
        else { wstring s = WinText(f.h); std::erase(s, L'\r'); r.set(f.key.c_str(), f.type == L"folder" ? Trim(s) : s); }
    }
    return r;
}
void PanelSet(const wstring& key, const J& v) {
    TP.busy = true;
    for (auto& f : TP.f) if (f.key == key) {
        if (f.type == L"check") SendMessageW(f.h, BM_SETCHECK, v.b() ? BST_CHECKED : BST_UNCHECKED, 0);
        else if (f.type == L"choice") { int i = v.t == J::Num ? v.i() : (int)SendMessageW(f.h, CB_FINDSTRINGEXACT, -1, (LPARAM)v.str().c_str()); SendMessageW(f.h, CB_SETCURSEL, std::max(0, i), 0); }
        else { wchar_t b[40]; swprintf_s(b, L"%.15g", v.num()); SetWindowTextW(f.h, v.t == J::Num ? b : Crlf(v.str()).c_str()); }
    }
    TP.busy = false;
}
void ClosePanel() {
    if (!pnl || !TP.id) return;
    int cb = TP.closed;
    bool focus = IsChild(pnl, GetFocus());
    KillTimer(pnl, 1);
    while (HWND c = GetWindow(pnl, GW_CHILD)) DestroyWindow(c);
    TP = ToolPanel{};
    showPanel = false;
    *jobStop = true;
    jobStop = std::make_shared<std::atomic<bool>>(false);
    if (!P[0].tabs.empty()) Layout();
    if (focus) SetFocus(A().list);
    if (js && cb) js->Call(cb, J::Array());
}
void PlacePanel() {
    RECT r;
    GetClientRect(pnl, &r);
    if (r.right < 10 || !TP.id) return;
    auto at = [](HWND h, int x, int y, int w, int hh) { if (h) SetWindowPos(h, nullptr, x, y, std::max(1, w), std::max(1, hh), SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS); };
    HDC dc = GetDC(pnl);
    int x = r.right - S(34);
    at(TP.shut, x, S(5), S(28), S(26));
    for (auto b = TP.btns.rbegin(); b != TP.btns.rend(); ++b) { int w = std::max(S(76), TextW(dc, WinText(*b), fUi) + S(26)); x -= w + S(6); at(*b, x, S(5), w, S(26)); }
    ReleaseDC(pnl, dc);
    int rows = std::max(1, (int)(r.bottom - S(PANEL_TOP + 4)) / S(PANEL_ROW)), col = 0, row = 0;
    int cw = std::min(S(350), (int)r.right / 2), lw = S(104);
    for (auto& f : TP.f) {
        int span = f.type == L"area" ? 3 : 1;
        if (row && row + span > rows) { row = 0; col++; }
        int l = col * cw + S(12), y = S(PANEL_TOP) + row * S(PANEL_ROW), w = cw - S(24) - lw;
        if (f.type == L"check") { at(f.h, l + lw, y + S(5), S(16), S(16)); at(f.label, l + lw + S(22), y + S(4), w - S(22), S(20)); }
        else {
            at(f.label, l, y + S(4), lw - S(8), S(20));
            int more = f.more ? S(30) : 0;
            if (f.type == L"choice") at(f.h, l + lw, y, w, S(240));
            else {
                f.box = { l + lw, y, l + lw + w - more, y + span * S(PANEL_ROW) - S(6) };
                int in = span > 1 ? S(5) : (Height(f.box) - S(17)) / 2;
                at(f.h, f.box.left + S(7), y + in, Width(f.box) - S(9), Height(f.box) - 2 * in);
            }
            at(f.more, l + lw + w - S(26), y, S(26), S(24));
        }
        row += span;
    }
    int l = (TP.f.empty() ? 0 : (col + 1) * cw) + S(8);
    at(TP.pre, l, S(PANEL_TOP), r.right - l - S(8), r.bottom - S(PANEL_TOP + 6));
    TP.wide = r.right - l > S(120);
    ShowWindow(TP.pre, TP.wide && GetWindowTextLengthW(TP.pre) ? SW_SHOWNA : SW_HIDE);
    FitBar(TP.pre);
    InvalidateRect(pnl, nullptr, TRUE);
}
void ThemePanel() {
    if (!pnl) return;
    for (auto& f : TP.f) { Themed(f.h, f.type == L"choice" ? L"DarkMode_CFD" : L"DarkMode_Explorer"); if (f.more) Themed(f.more); }
    for (HWND h : TP.btns) Themed(h);
    if (TP.pre) { Themed(TP.pre); Themed(TP.shut); }
    InvalidateRect(pnl, nullptr, TRUE);
}
bool PickFolder(wstring& path) {
    Com<IFileOpenDialog> d; Com<IShellItem> it;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&d)))) return false;
    d->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    if (!path.empty() && SUCCEEDED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&it)))) d->SetFolder(it.Get());
    it.Reset();
    if (FAILED(d->Show(wnd)) || FAILED(d->GetResult(&it))) return false;
    path = OpSink::Path(it.Get());
    return !path.empty();
}
LRESULT CALLBACK PanelProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    static bool size = false;
    POINT q{ GET_X_LPARAM(l), GET_Y_LPARAM(l) };
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        Buffered(h, dc, [](HDC d, RECT r) {
            Fill(d, r, C::bar);
            Fill(d, { 0, 0, r.right, S(2) }, C::line);
            int x = S(12) + TextW(d, TP.title, fBold), e = r.right;
            for (HWND b : TP.btns) { RECT q; GetWindowRect(b, &q); MapWindowPoints(nullptr, pnl, (POINT*)&q, 2); e = std::min(e, (int)q.left); }
            for (auto& f : TP.f) if (f.box.right) Round(d, f.box, S(4), C::field, GetFocus() == f.h ? C::accent : C::line);
            Text(d, TP.title, { S(12), 0, x + S(4), S(PANEL_TOP) }, fBold, C::text);
            Text(d, TP.status, { x + S(18), S(1), e - S(12), S(PANEL_TOP) }, fUi, C::accent);
        });
        EndPaint(h, &ps);
        return 0;
    }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: {
        COLORREF bg = C::bar;
        if (m == WM_CTLCOLOREDIT || m == WM_CTLCOLORLISTBOX || (HWND)l == TP.pre) bg = C::field;
        SetTextColor((HDC)w, C::text); SetBkColor((HDC)w, bg); SetDCBrushColor((HDC)w, bg);
        return (LRESULT)GetStockObject(DC_BRUSH);
    }
    case WM_COMMAND: {
        int id = LOWORD(w), code = HIWORD(w);
        if (id == IDCANCEL || (HWND)l == TP.shut) { PostUI([] { ClosePanel(); }); return 0; }
        if (id == IDOK) id = 100;  // Enter presses the first button
        if (id >= 100 && id < 200 && code == 0) { if (js && id - 100 < (int)TP.btns.size()) PostUI([i = id - 100, tp = TP.id] { if (js && tp == TP.id) js->Call(TP.press, J::Array().push(i).push(PanelValues())); }); return 0; }
        if (code == EN_SETFOCUS || code == EN_KILLFOCUS) InvalidateRect(h, nullptr, FALSE);
        for (auto& f : TP.f) {
            if (f.more && (HWND)l == f.more) { wstring s = Trim(WinText(f.h)); if (PickFolder(s)) SetWindowTextW(f.h, s.c_str()); return 0; }
            if (f.type == L"check" && (HWND)l == f.label) { SendMessageW(f.h, BM_CLICK, 0, 0); return 0; }
        }
        if (!TP.busy && l && (code == EN_CHANGE || code == CBN_SELCHANGE || (code == BN_CLICKED && id >= 300))) SetTimer(h, 1, 180, nullptr);
        return 0;
    }
    case WM_TIMER: KillTimer(h, 1); if (js && TP.change) js->Call(TP.change, J::Array().push(PanelValues())); return 0;
    case WM_SETCURSOR: { POINT c; GetCursorPos(&c); ScreenToClient(h, &c); if ((HWND)w == h && c.y < S(5)) { SetCursor(LoadCursor(nullptr, IDC_SIZENS)); return TRUE; } break; }
    case WM_LBUTTONDOWN: if (q.y < S(5)) { size = true; SetCapture(h); } return 0;
    case WM_MOUSEMOVE: if (size) { MapWindowPoints(h, wnd, &q, 1); panelH = std::clamp(MulDiv(panelR.bottom - q.y, 96, dpi), 150, 900); Layout(); } return 0;
    case WM_LBUTTONUP: if (size) { size = false; ReleaseCapture(); } return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
J PanelOp(const wstring& op, const J& a) {
    static int next = 1;
    if (op == L"panel.open") {
        ClosePanel();
        const J& o = a.at(0);
        TP.id = next++;
        TP.title = o[L"title"].str(L"Tool");
        TP.press = a.at(1).i(); TP.change = a.at(2).i(); TP.closed = a.at(3).i();
        TP.busy = true;
        auto mk = [](const wchar_t* cls, const wstring& text, DWORD st, int id, DWORD ex = 0) { HWND h = CreateWindowExW(ex, cls, text.c_str(), WS_CHILD | WS_VISIBLE | st, 0, 0, 10, 10, pnl, (HMENU)(INT_PTR)id, hInst, nullptr); SendMessageW(h, WM_SETFONT, (WPARAM)fUi, 0); return h; };
        int id = 300;
        for (auto& f : o[L"fields"].a) {
            PanelField p{ f[L"key"].str(), f[L"type"].str(L"text") };
            bool chk = p.type == L"check", area = p.type == L"area";
            p.label = mk(L"STATIC", f[L"label"].str(p.key), SS_LEFTNOWORDWRAP | SS_NOPREFIX | (chk ? SS_NOTIFY : 0), 250);
            if (chk) p.h = mk(L"BUTTON", L"", BS_AUTOCHECKBOX | WS_TABSTOP, id++);
            else if (p.type == L"choice") { p.h = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, id++); for (auto& s : f[L"options"].list()) SendMessageW(p.h, CB_ADDSTRING, 0, (LPARAM)s.c_str()); }
            else p.h = mk(L"EDIT", L"", WS_TABSTOP | (area ? ES_MULTILINE | ES_WANTRETURN | WS_VSCROLL | ES_AUTOVSCROLL : ES_AUTOHSCROLL), id++);
            if (p.type == L"folder") p.more = mk(L"BUTTON", L"\u2026", WS_TABSTOP, id++);
            if (!chk && p.type != L"choice" && !area) SendMessageW(p.h, EM_SETCUEBANNER, TRUE, (LPARAM)f[L"hint"].str().c_str());
            TP.f.push_back(p);
            PanelSet(p.key, f[L"value"]);
            TP.busy = true;
        }
        TP.pre = mk(L"EDIT", L"", ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL, 251);
        SendMessageW(TP.pre, WM_SETFONT, (WPARAM)fMono, 0);
        SendMessageW(TP.pre, EM_SETLIMITTEXT, 0, 0);
        SendMessageW(TP.pre, EM_SETMARGINS, EC_LEFTMARGIN, S(8));
        int b = 100;
        for (auto& s : o[L"buttons"].list()) TP.btns.push_back(mk(L"BUTTON", s, WS_TABSTOP | (b == 100 ? BS_DEFPUSHBUTTON : 0), b)), b++;
        TP.shut = mk(L"BUTTON", L"\u2715", 0, 200);
        ThemePanel();
        TP.busy = false;
        showPanel = true;
        if (o[L"height"].t == J::Num) panelH = std::max(panelH, o[L"height"].i());
        Layout();
        for (auto& f : TP.f) if (f.type != L"check" && (f.type != L"folder" || TP.f.size() < 2)) { SetFocus(f.h); SendMessageW(f.h, EM_SETSEL, 0, -1); break; }
        return TP.id;
    }
    if (a.at(0).i() != TP.id) return J();  // this panel has been closed
    if (op == L"panel.values") return PanelValues();
    if (op == L"panel.set") PanelSet(a.at(1).str(), a.at(2));
    if (op == L"panel.preview") {
        wstring s = Crlf(a.at(1).str());
        SetWindowTextW(TP.pre, s.c_str());
        ShowWindow(TP.pre, TP.wide && !s.empty() ? SW_SHOWNA : SW_HIDE);
        FitBar(TP.pre);
    }
    if (op == L"panel.status") { TP.status = a.at(1).str(); RECT r{ 0, 0, 9999, S(PANEL_TOP) }; InvalidateRect(pnl, &r, FALSE); }
    if (op == L"panel.close") ClosePanel();
    return J();
}
void MakeDock() {
    WNDCLASSEXW wc{ sizeof wc, CS_HREDRAW | CS_VREDRAW, PanelProc, 0, 0, hInst, nullptr, LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr, L"TandemPanel" };
    RegisterClassExW(&wc);
    wc.lpfnWndProc = DefWindowProcW; wc.lpszClassName = L"TandemPreview"; wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassExW(&wc);
    pnl = CreateWindowExW(WS_EX_CONTROLPARENT, L"TandemPanel", L"", WS_CHILD | WS_CLIPCHILDREN, 0, 0, 10, 10, wnd, nullptr, hInst, nullptr);
    pvHost = CreateWindowExW(0, L"TandemPreview", L"", WS_CHILD | WS_CLIPCHILDREN, 0, 0, 10, 10, wnd, nullptr, hInst, nullptr);
    pvText = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, 0, 0, 10, 10, wnd, nullptr, hInst, nullptr);
    SendMessageW(pvText, EM_SETLIMITTEXT, 0, 0);
}
