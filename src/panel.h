// Tools: panels that addons fill with fields, rows and lists. Included by main.cpp.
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
#include "live.h"
#include "views.h"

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
    if (Place w = PlaceOf(t); w && replaced) { P[w.dock].tabs[w.tab]->in = nullptr; if (P[w.dock].placed == t) P[w.dock].placed = nullptr; }  // its tab waits for the new one
    else DropApp(t);
    int cb = t->closed;
    wstring owner = t->owner;
    HWND tips = t->rw.tips;
    if (tips) DestroyWindow(tips);
    DestroyWindow(t->h);
    DropFrame(*t);
    tools.erase(at);
    StopJobs(owner);
    if (js && cb) js->Call(cb, J::Array());
}
// The height that shows all the fields under each other, for panels where rows need the space beside them.
int PanelNeeds(const ToolPanel& tp) { int n = 0; for (auto& f : tp.f) n += !f.away; return tp.rw.h ? PANEL_TOP + n * PANEL_ROW + 8 : 0; }
void PlacePanel(ToolPanel& tp) {
    RECT r;
    GetClientRect(tp.h, &r);
    if (r.right < 10) return;
    if (!tp.views.empty()) { PlaceViews(tp, r); return; }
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
    for (auto& v : tp.views) { Themed(v->h, L"DarkMode_Explorer"); LiveColors(*v); InvalidateRect(v->h, nullptr, FALSE); }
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
    Modal hold;
    if (FAILED(d->Show(hold.own)) || FAILED(d->GetResult(&it))) return false;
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
            for (size_t i = 0, n = 0; i < tp.views.size(); i++) if (!tp.views[i]->away) { if (n++) Fill(d, { tp.views[i]->box.left - S(VIEW_GAP) / 2 - 1, tp.views[i]->box.top, tp.views[i]->box.left - S(VIEW_GAP) / 2, tp.views[i]->box.bottom }, C::line); }
            if (!tp.views.empty()) Fill(d, { 0, S(PANEL_TOP), r.right, S(PANEL_TOP) + 1 }, C::line);
            Text(d, tp.status, tp.views.empty() ? RECT{ S(12), 0, e - S(12), S(PANEL_TOP) } : tp.say, fUi, C::accent);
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
        if (id == IDCANCEL) for (auto& f : tp.f) if (f.type == L"text" && f.at.rfind(L"over:", 0) == 0 && f.h == GetFocus() && GetWindowTextLengthW(f.h)) { SetWindowTextW(f.h, L""); return 0; }  // Esc empties a search first
        if (id == IDCANCEL) { PostUI([id = tp.id] { CloseTool(id); }); return 0; }
        if (id == IDOK) for (auto& f : tp.f) if (f.enter && f.h == GetFocus()) { PostUI([k = f.key, id = tp.id] { auto* t = ToolById(id); if (js && t) js->Call(t->cell, J::Array().push(k).push(L"enter")); }); return 0; }
        if (id == IDOK) id = 100;  // Enter presses the first button
        if (id >= 100 && id < 200 && code == 0) { if (js && id - 100 < (int)tp.btns.size()) PostUI([i = id - 100, id = tp.id] { auto* t = ToolById(id); if (js && t) js->Call(t->press, J::Array().push(i).push(PanelValues(*t))); }); return 0; }
        if (code == EN_SETFOCUS || code == EN_KILLFOCUS) InvalidateRect(h, nullptr, FALSE);
        for (auto& f : tp.f) {
            if (f.type == L"button" && (HWND)l == f.h && code == BN_CLICKED) { PostUI([k = f.key, id = tp.id] { auto* t = ToolById(id); if (js && t) js->Call(t->cell, J::Array().push(k).push(J())); }); if (!tp.views.empty() && tp.views[0]->isLive) SetFocus(tp.views[0]->h); return 0; }
            if (f.more && (HWND)l == f.more) { wstring s = Trim(WinText(f.h)); if (PickFolder(s)) SetWindowTextW(f.h, s.c_str()); return 0; }
            if (f.type == L"check" && (HWND)l == f.label) { SendMessageW(f.h, BM_CLICK, 0, 0); return 0; }
        }
        if (!tp.busy && l && (code == EN_CHANGE || code == CBN_SELCHANGE || (code == BN_CLICKED && id >= 300))) SetTimer(h, 1, 180, nullptr);
        return 0;
    }
    case WM_SETCURSOR: { POINT q; GetCursorPos(&q); ScreenToClient(h, &q); if ((HWND)w == h && ViewEdge(tp, q) >= 0) { SetCursor(LoadCursor(nullptr, IDC_SIZEWE)); return TRUE; } break; }
    case WM_LBUTTONDOWN: tp.drag = ViewEdge(tp, { GET_X_LPARAM(l), GET_Y_LPARAM(l) }); if (tp.drag >= 0) SetCapture(h); return 0;
    case WM_MOUSEMOVE: if (tp.drag >= 0 && GetCapture() == h) DragViewEdge(tp, tp.drag, GET_X_LPARAM(l)); return 0;
    case WM_LBUTTONUP: if (tp.drag >= 0) {
        J all = J::Object();
        for (auto& v : tp.views) all.set(v->key.c_str(), v->share);
        TellView(tp, *tp.views[tp.drag], L"size", {}, all);
        tp.drag = -1;
        ReleaseCapture();
    } return 0;
    case WM_NOTIFY: if (((NMHDR*)l)->code == NM_CUSTOMDRAW && !tp.views.empty()) for (auto& f : tp.f) if (f.type == L"button" && f.h == ((NMHDR*)l)->hwndFrom) return DrawSoft(*(NMCUSTOMDRAW*)l, f.main, !f.main && f.at.find(L':') == wstring::npos, false, f.on, f.plain);
        if (((NMHDR*)l)->code == NM_CUSTOMDRAW) return DrawSoft(*(NMCUSTOMDRAW*)l, !tp.btns.empty() && ((NMHDR*)l)->hwndFrom == tp.btns[0], std::any_of(tp.f.begin(), tp.f.end(), [&](auto& f) { return f.type == L"button" && f.h == ((NMHDR*)l)->hwndFrom; })); return 0;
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
        tp.dock = o[L"dock"].str();
        tp.icon = o[L"icon"].str();
        if (!tp.dock.empty() && DockNamed(tp.dock) < 0) return Fail(L"There is no dock called \"" + tp.dock + L"\". Use left, middle, middle2, right or bottom");
        tp.tall = o[L"height"].i();
        tp.peek = o[L"peek"].b();
        // Opening a tool again starts it afresh in the tab it had.
        size_t slot = tools.size();
        HWND frame = nullptr;
        for (size_t i = 0; i < tools.size(); i++) if (tools[i]->title == tp.title && tools[i]->owner == tp.owner) { slot = i; frame = std::exchange(tools[i]->frame, nullptr); CloseTool(tools[i]->id, true); break; }
        tools.insert(tools.begin() + std::min(slot, tools.size()), std::move(made));
        tp.h = CreateWindowExW(WS_EX_CONTROLPARENT, L"TandemPanel", L"", WS_CHILD | WS_CLIPCHILDREN, 0, 0, 10, 10, frame ? frame : wnd, nullptr, hInst, nullptr);
        tp.frame = frame;
        tp.press = a.at(1).i(); tp.change = a.at(2).i(); tp.closed = a.at(3).i(); tp.cell = a.at(4).i(); tp.view = a.at(7).i();
        tp.busy = true;
        auto mk = [&](const wchar_t* cls, const wstring& text, DWORD st, int id, DWORD ex = 0) { HWND h = CreateWindowExW(ex, cls, text.c_str(), WS_CHILD | WS_VISIBLE | st, 0, 0, 10, 10, tp.h, (HMENU)(INT_PTR)id, hInst, nullptr); SendMessageW(h, WM_SETFONT, (WPARAM)fUi, 0); return h; };
        int id = 300;
        for (auto& f : o[L"fields"].a) {
            PanelField p{ f[L"key"].str(), f[L"type"].str(L"text") };
            bool chk = p.type == L"check", area = p.type == L"area";
            p.away = f[L"hidden"].b();
            p.at = f[L"at"].str(); p.hint = f[L"hint"].str(); p.main = f[L"main"].b(); p.on = f[L"on"].b(); p.plain = f[L"plain"].b(); p.enter = f[L"enter"].b();
            p.label = mk(L"STATIC", p.type == L"button" ? L"" : f[L"label"].str(p.key), SS_LEFTNOWORDWRAP | SS_NOPREFIX | (chk ? SS_NOTIFY : 0), 250);
            if (chk) p.h = mk(L"BUTTON", L"", BS_AUTOCHECKBOX | WS_TABSTOP, id++);
            else if (p.type == L"button") p.h = mk(L"BUTTON", L"", WS_TABSTOP, id++);
            else if (p.type == L"choice") { p.h = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, id++); for (auto& s : f[L"options"].list()) SendMessageW(p.h, CB_ADDSTRING, 0, (LPARAM)s.c_str()); Soften(p.h); }
            else p.h = mk(L"EDIT", L"", WS_TABSTOP | (area ? ES_MULTILINE | ES_WANTRETURN | WS_VSCROLL | ES_AUTOVSCROLL : ES_AUTOHSCROLL), id++);
            if (p.type == L"folder") p.more = mk(L"BUTTON", L"\u2026", WS_TABSTOP, id++);
            if (!chk && p.type != L"choice" && p.type != L"button" && !area) SendMessageW(p.h, EM_SETCUEBANNER, TRUE, (LPARAM)f[L"hint"].str().c_str());
            if (o[L"views"].t == J::Arr && (p.type == L"text" || area)) SetWindowSubclass(p.h, SoftBox, 2, 0);
            tp.f.push_back(p);
            PanelSet(tp, p.key, f[L"value"]);
            tp.busy = true;
        }
        tp.pre = mk(L"EDIT", L"", ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL, 251);
        SendMessageW(tp.pre, WM_SETFONT, (WPARAM)fMono, 0);
        SendMessageW(tp.pre, EM_SETLIMITTEXT, 0, 0);
        SendMessageW(tp.pre, EM_SETMARGINS, EC_LEFTMARGIN, S(8));
        for (auto& x : o[L"views"].a) {
            auto v = std::make_unique<PanelView>();
            v->key = x[L"key"].str(); v->share = std::max(.05, x[L"share"].num(1)); v->code = x[L"code"].b(); v->many = x[L"many"].b(true); v->paths = x[L"paths"].b(); v->away = x[L"hidden"].b(); v->empty = x[L"empty"].str(); v->isLive = x[L"live"].b();
            v->h = CreateWindowExW(0, L"TandemView", L"", WS_CHILD | WS_TABSTOP | (v->isLive ? 0 : WS_VSCROLL) | (v->code ? WS_HSCROLL : 0) | (v->away ? 0 : WS_VISIBLE), 0, 0, 10, 10, tp.h, nullptr, hInst, nullptr);
            tp.views.push_back(std::move(v));
        }
        int b = 100;
        for (auto& s : o[L"buttons"].list()) tp.btns.push_back(mk(L"BUTTON", s, WS_TABSTOP, b)), b++;
        ThemePanel(tp);
        tp.busy = false;
        if (a.at(5).t == J::Arr) SetRows(tp, a.at(5));
        if (frame) PlaceFrame(frame);
        Held x{ &tp };
        bool waits = std::any_of(std::begin(P), std::end(P), [&](Pane& p) { return std::any_of(p.tabs.begin(), p.tabs.end(), [&](auto& t) { return !t->in && t->app == AppKey(x); }); });
        J out = floatsJ[AppKey(x).c_str()][L"out"];
        if (!frame && !waits && (OpensOut(AppKey(x)) || (tp.peek && out.t != J::Bool))) Undock(x); else { if (!frame) AddApp(x); ShowApp(&tp); }
        if (tp.peek) return tp.id;
        if (!tp.views.empty()) { SetFocus(tp.views[0]->h); return tp.id; }
        if (!FocusRow(tp)) for (auto& f : tp.f) if (f.type != L"check" && (f.type != L"folder" || tp.f.size() < 2)) { SetFocus(f.h); SendMessageW(f.h, EM_SETSEL, 0, -1); break; }
        return tp.id;
    }
    ToolPanel* t = ToolById(a.at(0).i());
    if (!t) return J();  // it has been closed
    ToolPanel& tp = *t;
    bool seen = Seen(tp);
    if (op == L"panel.values") return PanelValues(tp);
    if (op == L"panel.set") PanelSet(tp, a.at(1).str(), a.at(2));
    if (op == L"panel.rows") { SetRows(tp, a.at(1)); PlacePanel(tp); FocusRow(tp); }
    if (op == L"panel.view") {
        auto* v = ViewByKey(tp, a.at(1).str());
        if (!v) return Fail(L"This panel has no view called \"" + a.at(1).str() + L"\"");
        FillView(*v, a.at(2));
    }
    if (op == L"panel.live" || op == L"panel.say") {
        auto* v = ViewByKey(tp, a.at(1).str());
        if (!v || !v->isLive) return Fail(L"This panel has no live view called \"" + a.at(1).str() + L"\"");
        if (op == L"panel.say") { LiveTell(*v, a.at(2).str()); return J(); }
        wstring err = StartLive(tp, *v, a.at(2).list(), a.at(3));
        return err.empty() ? J() : Fail(err);
    }
    if (op == L"panel.picked") { auto* v = ViewByKey(tp, a.at(1).str()); return v ? ToJ(PickedIn(*v)) : J::Array(); }
    if (op == L"panel.look") for (auto& f : tp.f) if (f.key == a.at(1).str()) {
        const J& o = a.at(2);
        if (o[L"main"].t == J::Bool) f.main = o[L"main"].b();
        if (o[L"on"].t == J::Bool) f.on = o[L"on"].b();
        if (o[L"off"].t == J::Bool) EnableWindow(f.h, !o[L"off"].b());
        if (o[L"label"].t == J::Str && WinText(f.h) != o[L"label"].s) { SetWindowTextW(f.h, o[L"label"].s.c_str()); PlacePanel(tp); }
        InvalidateRect(f.h, nullptr, FALSE);
    }
    if (op == L"panel.seen") return J(seen);
    if (op == L"panel.peeking") return J(tp.peek && tp.frame);
    if (op == L"panel.front") { ShowApp(&tp); return J(); }
    if (op == L"panel.folder") {  // the folder used last in the group its tab is in, or else the active one
        if (Place w = PlaceOf(&tp)) if (Pane& p = P[w.dock]; p.tabs[w.tab]->group) {
            Tab* best = nullptr;
            for (auto& x : p.tabs) if (x->plain() && x->group == p.tabs[w.tab]->group && (!best || x->used > best->used)) best = x.get();
            if (best) return best->path;
        }
        return A().t().path;
    }
    if (op == L"panel.focus") {
        if (!seen) return J();
        if (auto* v = ViewByKey(tp, a.at(1).str())) SetFocus(v->h);
        for (auto& f : tp.f) if (f.key == a.at(1).str()) SetFocus(f.h);
    }
    if (op == L"panel.show") {
        auto keys = a.at(1).list();
        for (auto& v : tp.views) if (std::find(keys.begin(), keys.end(), v->key) != keys.end()) v->away = !a.at(2).b(true);
        for (auto& f : tp.f) if (std::find(keys.begin(), keys.end(), f.key) != keys.end()) f.away = !a.at(2).b(true);
        tp.fit = true;
        if (tp.frame) PlacePanel(tp); else if (seen) Layout();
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
// The tools that are open, for the next start, and which of them and of Tandem's own have a window of their own.
J ToolsJ() {
    for (HWND f : frames) KeepPlace(f);
    J r = J::Array();
    for (auto& t : tools) { J x; r.push(x.set(L"key", AppKey({ t.get() })).set(L"fit", J(t->fit))); }
    for (DockTab* o : { InfoTab(), &treeTab }) if (o->frame) { J x; r.push(x.set(L"key", AppKey(HeldIn(o)))); }
    return r;
}
// A tool is opened again by its addon's command of the same name, into the tab that waits for it. Those without one, such as a question halfway through something, stay closed.
void RestoreTools(const J& d) {
    vector<Tab*> was;
    int in = act;
    vector<std::pair<bool, bool>> up;
    for (auto& p : P) { was.push_back(p.tabs.empty() ? nullptr : &p.now()); up.push_back({ p.on, p.shut }); }
    bool two = dual;
    for (auto& x : d.a) {
        wstring key = x[L"key"].str(), addon = key.substr(0, key.find(L'|')), title = key.substr(key.find(L'|') + 1);
        if (key == L"|details") OpenOwn(InfoTab()); else if (key == L"|tree") OpenOwn(&treeTab);
        else for (auto& c : vector<Command>(commands)) if (js && c.owner == addon && c.title.substr(0, c.title.find(L'\t')) == title) { js->Call(c.cb, J::Array()); break; }
        for (auto& t : tools) if (t->owner == addon && t->title == title) t->fit = x[L"fit"].b(true);
    }
    for (int i = 0; i < DOCKS; i++) {  // everything as it was, without the tabs that nothing came for
        Pane& p = P[i];
        for (int k = (int)p.tabs.size() - 1; k >= 0; k--) if (p.tabs[k]->isApp() && !p.tabs[k]->in) { if (was[i] == p.tabs[k].get()) was[i] = nullptr; TakeTab(i, k); }
        for (int k = 0; k < (int)p.tabs.size(); k++) if (p.tabs[k].get() == was[i]) p.cur = k;
        p.on = up[i].first && !p.tabs.empty(); p.shut = up[i].second;
        for (auto& t : p.tabs) t->raised = false;
        if (!p.tabs.empty()) p.now().used = ++useCount;
    }
    dual = two;
    Use(in);
    FixAct();
    TidyGroups();
    Layout();
}
// Sessions from before there were docks: two panes, a tree on the left, details on the right and tools at the bottom.
void OldDocks(J& s) {
    J ps = s[L"panes"];
    if (ps.a.empty() || ps.a.size() > 2) return;
    auto dock = [&](bool on, int size) { J d; return d.set(L"on", J(on)).set(L"size", size).set(L"tabs", J::Array()); };
    auto app = [](const wstring& key) { J t; return t.set(L"app", key); };
    while (ps.a.size() < 2) ps.push(J());
    J left = dock(s[L"tree"].b(), kDockSizes[LEFT]), right = dock(s[L"details"].b(), s[L"sideWidth"].i(kDockSizes[RIGHT])), low = dock(s[L"bottom"][L"on"].b(), s[L"bottomHeight"].i(s[L"consoleHeight"].i(kDockSizes[BOTTOM])));
    if (s[L"tree"].b()) left.set(L"tabs", J::Array().push(app(L"|tree")));
    if (s[L"details"].b()) right.set(L"tabs", J::Array().push(app(L"|details")));
    J ts = J::Array(), all = J::Array();
    for (auto& x : s[L"bottom"][L"tools"].a) {
        wstring key = x[L"addon"].str() + L"|" + x[L"title"].str();
        J t;
        all.push(t.set(L"key", key).set(L"fit", J(x[L"fit"].b(true))));
        if (s[L"floats"][key.c_str()][L"out"].b()) continue;
        if (x[L"front"].b()) low.set(L"cur", (int)ts.a.size());
        ts.push(app(key));
    }
    low.set(L"tabs", ts).set(L"shut", J(s[L"bottom"][L"shut"].b()));
    s.set(L"panes", ps.push(left).push(right).push(low)).set(L"tools", all);
}
void MakeDock() {
    WNDCLASSEXW rc{ sizeof rc, CS_HREDRAW | CS_VREDRAW, RowsProc, 0, 0, hInst, nullptr, LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr, L"TandemRows" };
    RegisterClassExW(&rc);
    WNDCLASSEXW wc{ sizeof wc, CS_HREDRAW | CS_VREDRAW, PanelProc, 0, 0, hInst, nullptr, LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr, L"TandemPanel" };
    RegisterClassExW(&wc);
    WNDCLASSEXW vc{ sizeof vc, CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS, ViewProc, 0, 0, hInst, nullptr, LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr, L"TandemView" };
    RegisterClassExW(&vc);
}
