// The tool panel that addons fill with fields. Included by main.cpp.
#pragma once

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

bool IsPicture(const wstring& x) { static const std::set<wstring> s{ L".png", L".jpg", L".jpeg", L".jfif", L".gif", L".bmp", L".webp", L".tif", L".tiff", L".ico", L".heic", L".avif", L".psd" }; return s.count(x) > 0; }

// ---------- tool panel ----------
struct PanelField { wstring key, type; HWND h = nullptr, label = nullptr, more = nullptr; RECT box{}; bool away = false; };
struct ToolPanel { wstring title, status; vector<PanelField> f; vector<HWND> btns; HWND pre = nullptr, shut = nullptr; int press = 0, change = 0, closed = 0, cell = 0, id = 0; bool busy = false, wide = false; } TP;
HWND pnl;
constexpr int PANEL_TOP = 36, PANEL_ROW = 30;
#include "soft.h"
#include "rows.h"

J PanelValues() {
    J r = J::Object();
    for (auto& f : TP.f) {
        if (f.type == L"button") continue;
        if (f.type == L"check") r.set(f.key.c_str(), J(SendMessageW(f.h, BM_GETCHECK, 0, 0) == BST_CHECKED));
        else if (f.type == L"number") { wstring s = Trim(WinText(f.h)); wchar_t* e; double d = wcstod(s.c_str(), &e); r.set(f.key.c_str(), s.empty() || *e ? J() : J(d)); }
        else { wstring s = WinText(f.h); std::erase(s, L'\r'); r.set(f.key.c_str(), f.type == L"folder" ? Trim(s) : s); }
    }
    return r;
}
void PanelSet(const wstring& key, const J& v) {
    TP.busy = true;
    SetCell(key, v);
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
    RW = PanelRows{};
    showPanel = false;
    *jobStop = true;
    jobStop = std::make_shared<std::atomic<bool>>(false);
    if (!P[0].tabs.empty()) Layout();
    if (focus) SetFocus(A().list);
    if (js && cb) js->Call(cb, J::Array());
}
// The height that shows all the fields under each other, for panels where rows need the space beside them.
int PanelNeeds() { int n = 0; for (auto& f : TP.f) n += !f.away; return RW.h ? PANEL_TOP + n * PANEL_ROW + 8 : 0; }
void PlacePanel() {
    RECT r;
    GetClientRect(pnl, &r);
    if (r.right < 10 || !TP.id) return;
    auto at = [](HWND h, int x, int y, int w, int hh) { if (h) SetWindowPos(h, nullptr, x, y, std::max(1, w), std::max(1, hh), SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS); };
    HDC dc = GetDC(pnl);
    int x = r.right - S(34);
    at(TP.shut, x, S(5), S(28), S(26));
    for (auto b = TP.btns.rbegin(); b != TP.btns.rend(); ++b) if (GetWindowLongW(*b, GWL_STYLE) & WS_VISIBLE) { wstring s = WinText(*b); int w = s.size() == 1 ? S(28) : std::max(S(76), TextW(dc, s, fUi) + S(26)); x -= w + S(6); at(*b, x, S(5), w, S(26)); }
    ReleaseDC(pnl, dc);
    int rows = std::max(1, (int)(r.bottom - S(PANEL_TOP + 4)) / S(PANEL_ROW)), col = 0, row = 0;
    int cw = std::min(S(350), (int)r.right / 2), lw = S(104);
    for (auto& f : TP.f) {
        for (HWND h : { f.h, f.label, f.more }) if (h) ShowWindow(h, f.away ? SW_HIDE : SW_SHOWNA);
        if (f.away) { f.box = {}; continue; }
        int span = f.type == L"area" ? 3 : 1;
        if (row && row + span > rows) { row = 0; col++; }
        int l = col * cw + S(12), y = S(PANEL_TOP) + row * S(PANEL_ROW), w = cw - S(24) - lw;
        if (f.type == L"button") { HDC d = GetDC(pnl); int t = TextW(d, WinText(f.h), fUi); ReleaseDC(pnl, d); at(f.h, l - S(10), y, t + S(20), S(24)); }
        else if (f.type == L"check") { at(f.h, l + lw, y + S(5), S(16), S(16)); at(f.label, l + lw + S(22), y + S(4), w - S(22), S(20)); }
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
    TP.wide = r.right - l > S(120) && !RW.h;
    if (RW.h) { at(RW.h, l + S(4), S(PANEL_TOP), r.right - l - S(10), r.bottom - S(PANEL_TOP + 6)); PlaceRows(); }
    ShowWindow(TP.pre, TP.wide && GetWindowTextLengthW(TP.pre) ? SW_SHOWNA : SW_HIDE);
    FitBar(TP.pre);
    InvalidateRect(pnl, nullptr, TRUE);
}
void ThemePanel() {
    if (!pnl) return;
    for (auto& f : TP.f) { Themed(f.h, f.type == L"choice" ? L"DarkMode_CFD" : L"DarkMode_Explorer"); if (f.more) Themed(f.more); }
    for (HWND h : TP.btns) Themed(h);
    ThemeRows();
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
            for (HWND b : TP.btns) if (GetWindowLongW(b, GWL_STYLE) & WS_VISIBLE) { RECT q; GetWindowRect(b, &q); MapWindowPoints(nullptr, pnl, (POINT*)&q, 2); e = std::min(e, (int)q.left); }
            for (auto& f : TP.f) if (f.box.right) Round(d, f.box, S(6), C::field, GetFocus() == f.h ? C::accent : C::line);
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
            if (f.type == L"button" && (HWND)l == f.h && code == BN_CLICKED) { PostUI([k = f.key, tp = TP.id] { if (js && tp == TP.id) js->Call(TP.cell, J::Array().push(k).push(J())); }); return 0; }
            if (f.more && (HWND)l == f.more) { wstring s = Trim(WinText(f.h)); if (PickFolder(s)) SetWindowTextW(f.h, s.c_str()); return 0; }
            if (f.type == L"check" && (HWND)l == f.label) { SendMessageW(f.h, BM_CLICK, 0, 0); return 0; }
        }
        if (!TP.busy && l && (code == EN_CHANGE || code == CBN_SELCHANGE || (code == BN_CLICKED && id >= 300))) SetTimer(h, 1, 180, nullptr);
        return 0;
    }
    case WM_NOTIFY: if (((NMHDR*)l)->code == NM_CUSTOMDRAW) return DrawSoft(*(NMCUSTOMDRAW*)l, !TP.btns.empty() && ((NMHDR*)l)->hwndFrom == TP.btns[0], std::any_of(TP.f.begin(), TP.f.end(), [&](auto& f) { return f.type == L"button" && f.h == ((NMHDR*)l)->hwndFrom; })); return 0;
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
        TP.press = a.at(1).i(); TP.change = a.at(2).i(); TP.closed = a.at(3).i(); TP.cell = a.at(4).i();
        TP.busy = true;
        auto mk = [](const wchar_t* cls, const wstring& text, DWORD st, int id, DWORD ex = 0) { HWND h = CreateWindowExW(ex, cls, text.c_str(), WS_CHILD | WS_VISIBLE | st, 0, 0, 10, 10, pnl, (HMENU)(INT_PTR)id, hInst, nullptr); SendMessageW(h, WM_SETFONT, (WPARAM)fUi, 0); return h; };
        int id = 300;
        for (auto& f : o[L"fields"].a) {
            PanelField p{ f[L"key"].str(), f[L"type"].str(L"text") };
            bool chk = p.type == L"check", area = p.type == L"area";
            p.away = f[L"hidden"].b();
            p.label = mk(L"STATIC", p.type == L"button" ? L"" : f[L"label"].str(p.key), SS_LEFTNOWORDWRAP | SS_NOPREFIX | (chk ? SS_NOTIFY : 0), 250);
            if (chk) p.h = mk(L"BUTTON", L"", BS_AUTOCHECKBOX | WS_TABSTOP, id++);
            else if (p.type == L"button") p.h = mk(L"BUTTON", L"", WS_TABSTOP, id++);
            else if (p.type == L"choice") { p.h = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, id++); for (auto& s : f[L"options"].list()) SendMessageW(p.h, CB_ADDSTRING, 0, (LPARAM)s.c_str()); Soften(p.h); }
            else p.h = mk(L"EDIT", L"", WS_TABSTOP | (area ? ES_MULTILINE | ES_WANTRETURN | WS_VSCROLL | ES_AUTOVSCROLL : ES_AUTOHSCROLL), id++);
            if (p.type == L"folder") p.more = mk(L"BUTTON", L"\u2026", WS_TABSTOP, id++);
            if (!chk && p.type != L"choice" && p.type != L"button" && !area) SendMessageW(p.h, EM_SETCUEBANNER, TRUE, (LPARAM)f[L"hint"].str().c_str());
            TP.f.push_back(p);
            PanelSet(p.key, f[L"value"]);
            TP.busy = true;
        }
        TP.pre = mk(L"EDIT", L"", ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL, 251);
        SendMessageW(TP.pre, WM_SETFONT, (WPARAM)fMono, 0);
        SendMessageW(TP.pre, EM_SETLIMITTEXT, 0, 0);
        SendMessageW(TP.pre, EM_SETMARGINS, EC_LEFTMARGIN, S(8));
        int b = 100;
        for (auto& s : o[L"buttons"].list()) TP.btns.push_back(mk(L"BUTTON", s, WS_TABSTOP, b)), b++;
        TP.shut = mk(L"BUTTON", L"\uE711", 0, 200);
        ThemePanel();
        TP.busy = false;
        if (a.at(5).t == J::Arr) SetRows(a.at(5));
        showPanel = true;
        if (o[L"height"].t == J::Num) panelH = std::max(panelH, o[L"height"].i());
        Layout();
        if (!FocusRow()) for (auto& f : TP.f) if (f.type != L"check" && (f.type != L"folder" || TP.f.size() < 2)) { SetFocus(f.h); SendMessageW(f.h, EM_SETSEL, 0, -1); break; }
        return TP.id;
    }
    if (a.at(0).i() != TP.id) return J();  // this panel has been closed
    if (op == L"panel.values") return PanelValues();
    if (op == L"panel.set") PanelSet(a.at(1).str(), a.at(2));
    if (op == L"panel.rows") { SetRows(a.at(1)); PlacePanel(); FocusRow(); }
    if (op == L"panel.show") {
        auto keys = a.at(1).list();
        for (auto& f : TP.f) if (std::find(keys.begin(), keys.end(), f.key) != keys.end()) f.away = !a.at(2).b(true);
        Layout();
    }
    if (op == L"panel.button") {
        int i = a.at(1).i();
        if (i < 0 || i >= (int)TP.btns.size()) return J();
        HWND b = TP.btns[i];
        if (a.at(2)[L"label"].t == J::Str) SetWindowTextW(b, a.at(2)[L"label"].s.c_str());
        if (a.at(2)[L"hidden"].t == J::Bool) ShowWindow(b, a.at(2)[L"hidden"].b() ? SW_HIDE : SW_SHOWNA);
        PlacePanel();
    }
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
    WNDCLASSEXW rc{ sizeof rc, CS_HREDRAW | CS_VREDRAW, RowsProc, 0, 0, hInst, nullptr, LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr, L"TandemRows" };
    RegisterClassExW(&rc);
    WNDCLASSEXW wc{ sizeof wc, CS_HREDRAW | CS_VREDRAW, PanelProc, 0, 0, hInst, nullptr, LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr, L"TandemPanel" };
    RegisterClassExW(&wc);
    pnl = CreateWindowExW(WS_EX_CONTROLPARENT, L"TandemPanel", L"", WS_CHILD | WS_CLIPCHILDREN, 0, 0, 10, 10, wnd, nullptr, hInst, nullptr);
}
