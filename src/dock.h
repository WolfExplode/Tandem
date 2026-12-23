// The tools in the bottom panel, which addons fill with fields. Included by main.cpp.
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
constexpr int PANEL_TOP = 36, PANEL_ROW = 30;
#include "soft.h"
#include "rows.h"

J PanelValues(const ToolPanel& tp) {
    J r = J::Object();
    for (auto& f : tp.f) {
        if (f.type == L"button") continue;
        if (f.type == L"check") r.set(f.key.c_str(), J(SendMessageW(f.h, BM_GETCHECK, 0, 0) == BST_CHECKED));
        else if (f.type == L"number") { wstring s = Trim(WinText(f.h)); wchar_t* e; double d = wcstod(s.c_str(), &e); r.set(f.key.c_str(), s.empty() || *e ? J() : J(d)); }
        else { wstring s = WinText(f.h); std::erase(s, L'\r'); r.set(f.key.c_str(), f.type == L"folder" ? Trim(s) : s); }
    }
    return r;
}
void PanelSet(ToolPanel& tp, const wstring& key, const J& v) {
    tp.busy = true;
    SetCell(tp, key, v);
    for (auto& f : tp.f) if (f.key == key) {
        if (f.type == L"check") SendMessageW(f.h, BM_SETCHECK, v.b() ? BST_CHECKED : BST_UNCHECKED, 0);
        else if (f.type == L"choice") { int i = v.t == J::Num ? v.i() : (int)SendMessageW(f.h, CB_FINDSTRINGEXACT, -1, (LPARAM)v.str().c_str()); SendMessageW(f.h, CB_SETCURSEL, std::max(0, i), 0); }
        else { wchar_t b[40]; swprintf_s(b, L"%.15g", v.num()); SetWindowTextW(f.h, v.t == J::Num ? b : Crlf(v.str()).c_str()); }
    }
    tp.busy = false;
}
void StopJobs(const wstring& owner) { if (auto i = jobStops.find(owner); i != jobStops.end()) { *i->second = true; jobStops.erase(i); } }
void CloseTool(int id, bool replaced) {
    auto at = std::find_if(tools.begin(), tools.end(), [&](auto& t) { return t->id == id; });
    if (at == tools.end()) return;
    ToolPanel* t = at->get();
    if (t == front) {
        LeaveDock();
        front = tools.size() < 2 || replaced ? nullptr : at + 1 != tools.end() ? at[1].get() : at[-1].get();
        if (!front && !conOpen && !replaced) dockOn = dockShut = false;
    }
    int cb = t->closed;
    wstring owner = t->owner;
    HWND tips = t->rw.tips;
    DestroyWindow(t->h);
    if (tips) DestroyWindow(tips);
    tools.erase(at);
    StopJobs(owner);
    if (!replaced && !P[0].tabs.empty()) Layout();
    if (js && cb) js->Call(cb, J::Array());
}
// The height that shows all the fields under each other, for panels where rows need the space beside them.
int PanelNeeds(const ToolPanel& tp) { int n = 0; for (auto& f : tp.f) n += !f.away; return tp.rw.h ? PANEL_TOP + n * PANEL_ROW + 8 : 0; }
void PlacePanel(ToolPanel& tp) {
    RECT r;
    GetClientRect(tp.h, &r);
    if (r.right < 10) return;
    auto at = [](HWND h, int x, int y, int w, int hh) { if (h) SetWindowPos(h, nullptr, x, y, std::max(1, w), std::max(1, hh), SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS); };
    HDC dc = GetDC(tp.h);
    int x = r.right;
    for (auto b = tp.btns.rbegin(); b != tp.btns.rend(); ++b) if (GetWindowLongW(*b, GWL_STYLE) & WS_VISIBLE) { wstring s = WinText(*b); int w = s.size() == 1 ? S(28) : std::max(S(76), TextW(dc, s, fUi) + S(26)); x -= w + S(6); at(*b, x, S(5), w, S(26)); }
    ReleaseDC(tp.h, dc);
    int rows = std::max(1, (int)(r.bottom - S(PANEL_TOP + 4)) / S(PANEL_ROW)), col = 0, row = 0;
    int cw = std::min(S(350), (int)r.right / 2), lw = S(104);
    for (auto& f : tp.f) {
        for (HWND h : { f.h, f.label, f.more }) if (h) ShowWindow(h, f.away ? SW_HIDE : SW_SHOWNA);
        if (f.away) { f.box = {}; continue; }
        int span = f.type == L"area" ? 3 : 1;
        if (row && row + span > rows) { row = 0; col++; }
        int l = col * cw + S(12), y = S(PANEL_TOP) + row * S(PANEL_ROW), w = cw - S(24) - lw;
        if (f.type == L"button") { HDC d = GetDC(tp.h); int t = TextW(d, WinText(f.h), fUi); ReleaseDC(tp.h, d); at(f.h, l - S(10), y, t + S(20), S(24)); }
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
    int l = (tp.f.empty() ? 0 : (col + 1) * cw) + S(8);
    at(tp.pre, l, S(PANEL_TOP), r.right - l - S(8), r.bottom - S(PANEL_TOP + 6));
    tp.wide = r.right - l > S(120) && !tp.rw.h;
    if (tp.rw.h) { at(tp.rw.h, l + S(4), S(PANEL_TOP), r.right - l - S(10), r.bottom - S(PANEL_TOP + 6)); PlaceRows(tp); }
    ShowWindow(tp.pre, tp.wide && GetWindowTextLengthW(tp.pre) ? SW_SHOWNA : SW_HIDE);
    FitBar(tp.pre);
    InvalidateRect(tp.h, nullptr, TRUE);
}
void ThemePanel(ToolPanel& tp) {
    for (auto& f : tp.f) { Themed(f.h, f.type == L"choice" ? L"DarkMode_CFD" : L"DarkMode_Explorer"); if (f.more) Themed(f.more); }
    for (HWND h : tp.btns) Themed(h);
    ThemeRows(tp);
    if (tp.pre) Themed(tp.pre);
    InvalidateRect(tp.h, nullptr, TRUE);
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
    ToolPanel* self = ToolAt(h);
    if (!self) return DefWindowProcW(h, m, w, l);
    ToolPanel& tp = *self;
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_RBUTTONUP: { POINT q{ GET_X_LPARAM(l), GET_Y_LPARAM(l) }; ClientToScreen(h, &q); ToolMenu(tp.id, q); return 0; }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        Buffered(h, dc, [&](HDC d, RECT r) {
            Fill(d, r, C::bar);
            int e = r.right;
            for (HWND b : tp.btns) if (GetWindowLongW(b, GWL_STYLE) & WS_VISIBLE) { RECT q; GetWindowRect(b, &q); MapWindowPoints(nullptr, tp.h, (POINT*)&q, 2); e = std::min(e, (int)q.left); }
            for (auto& f : tp.f) if (f.box.right) Round(d, f.box, S(6), C::field, GetFocus() == f.h ? C::accent : C::line);
            Text(d, tp.status, { S(12), 0, e - S(12), S(PANEL_TOP) }, fUi, C::accent);
        });
        EndPaint(h, &ps);
        return 0;
    }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: {
        COLORREF bg = C::bar;
        if (m == WM_CTLCOLOREDIT || m == WM_CTLCOLORLISTBOX || (HWND)l == tp.pre) bg = C::field;
        SetTextColor((HDC)w, C::text); SetBkColor((HDC)w, bg); SetDCBrushColor((HDC)w, bg);
        return (LRESULT)GetStockObject(DC_BRUSH);
    }
    case WM_COMMAND: {
        int id = LOWORD(w), code = HIWORD(w);
        if (id == IDCANCEL) { PostUI([id = tp.id] { CloseTool(id); }); return 0; }
        if (id == IDOK) id = 100;  // Enter presses the first button
        if (id >= 100 && id < 200 && code == 0) { if (js && id - 100 < (int)tp.btns.size()) PostUI([i = id - 100, id = tp.id] { auto* t = ToolById(id); if (js && t) js->Call(t->press, J::Array().push(i).push(PanelValues(*t))); }); return 0; }
        if (code == EN_SETFOCUS || code == EN_KILLFOCUS) InvalidateRect(h, nullptr, FALSE);
        for (auto& f : tp.f) {
            if (f.type == L"button" && (HWND)l == f.h && code == BN_CLICKED) { PostUI([k = f.key, id = tp.id] { auto* t = ToolById(id); if (js && t) js->Call(t->cell, J::Array().push(k).push(J())); }); return 0; }
            if (f.more && (HWND)l == f.more) { wstring s = Trim(WinText(f.h)); if (PickFolder(s)) SetWindowTextW(f.h, s.c_str()); return 0; }
            if (f.type == L"check" && (HWND)l == f.label) { SendMessageW(f.h, BM_CLICK, 0, 0); return 0; }
        }
        if (!tp.busy && l && (code == EN_CHANGE || code == CBN_SELCHANGE || (code == BN_CLICKED && id >= 300))) SetTimer(h, 1, 180, nullptr);
        return 0;
    }
    case WM_NOTIFY: if (((NMHDR*)l)->code == NM_CUSTOMDRAW) return DrawSoft(*(NMCUSTOMDRAW*)l, !tp.btns.empty() && ((NMHDR*)l)->hwndFrom == tp.btns[0], std::any_of(tp.f.begin(), tp.f.end(), [&](auto& f) { return f.type == L"button" && f.h == ((NMHDR*)l)->hwndFrom; })); return 0;
    case WM_TIMER: KillTimer(h, 1); if (js && tp.change) js->Call(tp.change, J::Array().push(PanelValues(tp))); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
J PanelOp(const wstring& op, const J& a) {
    static int next = 1;
    if (op == L"panel.open") {
        const J& o = a.at(0);
        auto made = std::make_unique<ToolPanel>();
        ToolPanel& tp = *made;
        tp.id = next++;
        tp.title = o[L"title"].str(L"Tool");
        tp.owner = a.at(6).str();
        tp.tall = o[L"height"].i();
        // Opening a tool again starts it afresh in the tab it had.
        size_t slot = tools.size();
        for (size_t i = 0; i < tools.size(); i++) if (tools[i]->title == tp.title && tools[i]->owner == tp.owner) { slot = i; CloseTool(tools[i]->id, true); break; }
        tools.insert(tools.begin() + std::min(slot, tools.size()), std::move(made));
        tp.h = CreateWindowExW(WS_EX_CONTROLPARENT, L"TandemPanel", L"", WS_CHILD | WS_CLIPCHILDREN, 0, 0, 10, 10, wnd, nullptr, hInst, nullptr);
        tp.press = a.at(1).i(); tp.change = a.at(2).i(); tp.closed = a.at(3).i(); tp.cell = a.at(4).i();
        tp.busy = true;
        auto mk = [&](const wchar_t* cls, const wstring& text, DWORD st, int id, DWORD ex = 0) { HWND h = CreateWindowExW(ex, cls, text.c_str(), WS_CHILD | WS_VISIBLE | st, 0, 0, 10, 10, tp.h, (HMENU)(INT_PTR)id, hInst, nullptr); SendMessageW(h, WM_SETFONT, (WPARAM)fUi, 0); return h; };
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
            tp.f.push_back(p);
            PanelSet(tp, p.key, f[L"value"]);
            tp.busy = true;
        }
        tp.pre = mk(L"EDIT", L"", ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL, 251);
        SendMessageW(tp.pre, WM_SETFONT, (WPARAM)fMono, 0);
        SendMessageW(tp.pre, EM_SETLIMITTEXT, 0, 0);
        SendMessageW(tp.pre, EM_SETMARGINS, EC_LEFTMARGIN, S(8));
        int b = 100;
        for (auto& s : o[L"buttons"].list()) tp.btns.push_back(mk(L"BUTTON", s, WS_TABSTOP, b)), b++;
        ThemePanel(tp);
        tp.busy = false;
        if (a.at(5).t == J::Arr) SetRows(tp, a.at(5));
        ShowDock(&tp);
        if (!FocusRow(tp)) for (auto& f : tp.f) if (f.type != L"check" && (f.type != L"folder" || tp.f.size() < 2)) { SetFocus(f.h); SendMessageW(f.h, EM_SETSEL, 0, -1); break; }
        return tp.id;
    }
    ToolPanel* t = ToolById(a.at(0).i());
    if (!t) return J();  // it has been closed
    ToolPanel& tp = *t;
    bool seen = t == front && DockUp();
    if (op == L"panel.values") return PanelValues(tp);
    if (op == L"panel.set") PanelSet(tp, a.at(1).str(), a.at(2));
    if (op == L"panel.rows") { SetRows(tp, a.at(1)); PlacePanel(tp); FocusRow(tp); }
    if (op == L"panel.show") {
        auto keys = a.at(1).list();
        for (auto& f : tp.f) if (std::find(keys.begin(), keys.end(), f.key) != keys.end()) f.away = !a.at(2).b(true);
        tp.fit = true;
        if (seen) Layout();
    }
    if (op == L"panel.button") {
        int i = a.at(1).i();
        if (i < 0 || i >= (int)tp.btns.size()) return J();
        HWND b = tp.btns[i];
        if (a.at(2)[L"label"].t == J::Str) SetWindowTextW(b, a.at(2)[L"label"].s.c_str());
        if (a.at(2)[L"hidden"].t == J::Bool) ShowWindow(b, a.at(2)[L"hidden"].b() ? SW_HIDE : SW_SHOWNA);
        PlacePanel(tp);
    }
    if (op == L"panel.preview") {
        wstring s = Crlf(a.at(1).str());
        SetWindowTextW(tp.pre, s.c_str());
        ShowWindow(tp.pre, tp.wide && !s.empty() ? SW_SHOWNA : SW_HIDE);
        FitBar(tp.pre);
    }
    if (op == L"panel.status") { tp.status = a.at(1).str(); RECT r{ 0, 0, 9999, S(PANEL_TOP) }; InvalidateRect(tp.h, &r, FALSE); }
    if (op == L"panel.close") CloseTool(tp.id);
    return J();
}
void MakeDock() {
    WNDCLASSEXW rc{ sizeof rc, CS_HREDRAW | CS_VREDRAW, RowsProc, 0, 0, hInst, nullptr, LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr, L"TandemRows" };
    RegisterClassExW(&rc);
    WNDCLASSEXW wc{ sizeof wc, CS_HREDRAW | CS_VREDRAW, PanelProc, 0, 0, hInst, nullptr, LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr, L"TandemPanel" };
    RegisterClassExW(&wc);
}
