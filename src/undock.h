// Windows of their own for apps taken out of the docks. Each holds one, above a bar with the way
// back. They are independent of the main window: with a taskbar button, and staying when that is minimized. Included by main.cpp.
#pragma once

Held HeldBy(HWND f) {
    for (auto& t : tools) if (f && t->frame == f) return { t.get() };
    for (auto& r : runs) if (f && r->cv.frame == f) return { nullptr, r };
    for (DockTab* o : { InfoTab(), &treeTab, &conTab }) if (f && o->frame == f) return { nullptr, nullptr, o };
    return {};
}
void KeepPlace(HWND f) {
    Held x = HeldBy(f);
    if (!x.tab()) return;
    WINDOWPLACEMENT wp{ sizeof wp };
    GetWindowPlacement(f, &wp);
    const RECT& r = wp.rcNormalPosition;
    J p = floatsJ[AppKey(x).c_str()], at = J::Array();
    at.push((int)r.left).push((int)r.top).push((int)r.right).push((int)r.bottom);
    bool max = IsWindowVisible(f) ? wp.showCmd == SW_SHOWMAXIMIZED || (wp.showCmd == SW_SHOWMINIMIZED && (wp.flags & WPF_RESTORETOMAXIMIZED)) : floatsJ[AppKey(x).c_str()][L"max"].b();
    floatsJ.set(AppKey(x).c_str(), p.set(L"at", at).set(L"max", J(max)).set(L"out", J(!x.r)));
}
bool OpensOut(const wstring& key) { return floatsJ[key.c_str()][L"out"].b(); }
bool FramesUp() { return std::any_of(frames.begin(), frames.end(), [](HWND f) { return IsWindowVisible(f) && !IsIconic(f); }); }

void PlaceFrame(HWND f) {
    DockTab* t = HeldBy(f).tab();
    if (!t || IsIconic(f)) return;
    RECT r;
    GetClientRect(f, &r);
    SetWindowPos(t->h, nullptr, 0, 0, r.right, std::max(1L, r.bottom - S(DOCK_BAR)), SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    if (auto* p = HeldBy(f).t) PlacePanel(*p);
    InvalidateRect(f, nullptr, FALSE);
}
void RaiseFrame(HWND f) {
    if (IsIconic(f)) ShowWindow(f, SW_RESTORE);
    if (IsWindowVisible(f)) SetForegroundWindow(f);
}
// Those that came back with Tandem wait for its own window, which stays away when it starts in the tray.
void ShowFrames() {
    for (HWND f : vector<HWND>(frames)) if (Held x = HeldBy(f); x.tab() && !IsWindowVisible(f) && !(x.r && x.r->cv.leaving)) ShowWindow(f, floatsJ[AppKey(x).c_str()][L"max"].b() ? SW_SHOWMAXIMIZED : SW_SHOWNOACTIVATE);
}
void DropFrame(DockTab& t) {
    if (!t.frame) return;
    KeepPlace(t.frame);
    HWND f = std::exchange(t.frame, nullptr);
    std::erase(frames, f);
    DestroyWindow(f);
}
// Windows closes a tip together with the window that owns it, so it has to change hands as well.
void HandTips(const Held& x, HWND to) { if (x.t && x.t->rw.tips) SetWindowLongPtrW(x.t->rw.tips, GWLP_HWNDPARENT, (LONG_PTR)to); }

// Moves a tab into a window of its own. With a point on the screen, that is where the mouse is dragging it.
void Undock(Held x, const POINT* at) {
    DockTab& t = *x.tab();
    if (t.frame) { RaiseFrame(t.frame); return; }
    HWND had = GetFocus();
    t.kept = had == t.h || IsChild(t.h, had) ? had : nullptr;
    DropApp(&t);
    J p = floatsJ[AppKey(x).c_str()];
    RECT o, r{ p[L"at"].at(0).i(), p[L"at"].at(1).i(), p[L"at"].at(2).i(), p[L"at"].at(3).i() };
    GetWindowRect(wnd, &o);
    if (Width(r) < S(100) || Height(r) < S(80) || !MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) {
        int w = S(x.t || x.r ? 900 : 360), h = S(x.t ? std::max(480, x.t->tall + 80) : x.r ? 520 : 640), l = (o.left + o.right - w) / 2, top = (o.top + o.bottom - h) / 2;
        r = { l, top, l + w, top + h };
    }
    if (at) OffsetRect(&r, at->x - S(90) - r.left, at->y - S(14) - r.top);
    else for (size_t i = 0; i < frames.size(); i++) for (HWND f : frames) if (RECT q; GetWindowRect(f, &q) && q.left == r.left && q.top == r.top) OffsetRect(&r, S(28), S(28));
    bool max = !at && p[L"max"].b(), peek = x.t && x.t->peek;  // a peek stays over the main window and goes with it
    HWND f = CreateWindowExW(WS_EX_CONTROLPARENT, L"TandemFrame", AppTitle(x).c_str(), WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, r.left, r.top, Width(r), Height(r), peek ? wnd : nullptr, nullptr, hInst, nullptr);
    frames.push_back(f);
    t.frame = f;
    DarkFrame(f);
    SetParent(t.h, f);
    HandTips(x, f);
    PlaceFrame(f);
    Unveil(&t);
    if (IsWindowVisible(wnd) && peek) { SetWindowPos(f, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW); if (at) SetForegroundWindow(f); }
    else if (IsWindowVisible(wnd)) { ShowWindow(f, max ? SW_SHOWMAXIMIZED : SW_SHOW); SetForegroundWindow(f); }
    if (x.r) ConFit(*x.r);
    KeepPlace(f);
    SaveSoon();
    if (at && !testMode && GetKeyState(VK_LBUTTON) < 0) PostMessageW(f, WM_SYSCOMMAND, SC_MOVE | HTCAPTION, 0);  // carry on with the drag
}
// An app has come into view somewhere, so it catches up with what it missed.
void SyncDetails();
void Unveil(const DockTab* in) {
    Held x = HeldIn(in);
    if (!in || !Seen(*in)) return;
    if (x.own == InfoTab()) SyncDetails(); else if (x.own == &treeTab) TreeSync(); else if (x.r) ConFit(*x.r);
}
// Puts an app back in a dock, the one it was in last unless another is given, and in view there.
void Redock(Held x, int dock) {
    DockTab& t = *x.tab();
    if (!t.frame) return;
    HWND had = GetFocus(), f = t.frame;
    bool keys = IsChild(f, had);
    KeepPlace(f);
    J p = floatsJ[AppKey(x).c_str()];
    floatsJ.set(AppKey(x).c_str(), p.set(L"out", J(false)));
    if (dock >= 0 && !x.r) KeepHome(AppKey(x), dock);
    ShowWindow(t.h, SW_HIDE);
    SetParent(t.h, wnd);
    HandTips(x, wnd);
    t.frame = nullptr;
    std::erase(frames, f);
    if (IsWindowVisible(f)) ShowMain();  // before the window goes, or another program could come to the front
    DestroyWindow(f);
    AddApp(x, dock);
    ShowApp(&t);
    if (x.r) ConFit(*x.r);
    if (keys && IsWindow(had)) SetFocus(had); else if (Place w = PlaceOf(&t)) FocusDock(w.dock);
}

// Dropping one of these windows on a dock puts it there. In the middle that takes the row of tabs, as a window may just be passing.
HWND veil = nullptr;  // lights up the place while the mouse is over it
POINT testMouse{};
int OverDock(HWND f, RECT& place) {
    if (!IsWindowVisible(wnd) || IsIconic(wnd)) return -1;
    POINT q = testMouse;
    if (!testMode) GetCursorPos(&q);
    POINT in = q;
    ScreenToClient(wnd, &in);
    int dock = DropSpot(in, place, true);
    if (dock < 0) return -1;
    MapWindowPoints(wnd, nullptr, (POINT*)&place, 2);
    for (HWND h = GetTopWindow(nullptr); h; h = GetWindow(h, GW_HWNDNEXT)) {  // unless something else covers it there
        RECT r;
        DWORD away = 0;
        if (h == f || h == veil || !IsWindowVisible(h) || (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TRANSPARENT) || !GetWindowRect(h, &r) || !PtInRect(&r, q)) continue;
        DwmGetWindowAttribute(h, DWMWA_CLOAKED, &away, sizeof away);
        if (!away) return h == wnd ? dock : -1;
    }
    return -1;
}
void Light(HWND f, const RECT* r) {  // f: the window to stay below
    if (r) SetWindowPos(veil, f ? f : HWND_TOPMOST, r->left, r->top, Width(*r), Height(*r), SWP_NOACTIVATE | SWP_SHOWWINDOW);
    else if (IsWindowVisible(veil)) ShowWindow(veil, SW_HIDE);
}

struct FrameWord { RECT r; wstring s; COLORREF c; std::function<void()> f; };
vector<FrameWord> FrameWords(HWND f, HDC dc) {
    vector<FrameWord> v;
    RECT r;
    GetClientRect(f, &r);
    int x = r.right - S(4);
    auto word = [&](const wstring& s, COLORREF c, std::function<void()> go) { int w = TextW(dc, s, fSmall) + S(18); x -= w; v.push_back({ { x, r.bottom - S(DOCK_BAR) + S(3), x + w, r.bottom - S(2) }, s, c, std::move(go) }); };
    word(L"Move back into Tandem", C::dim, [f] { if (Held x = HeldBy(f); x.tab()) Redock(x); });
    if (auto q = HeldBy(f).r; q && !q->done) word(q->stopped && q->in ? L"Stop now" : L"Stop", C::warn, [q] { StopRun(q); });
    return v;
}
LRESULT CALLBACK FrameProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    static HWND hotFrame = nullptr;
    static int hot = -1, down = -1;
    static RECT from{};      // where a drag began
    static int lit = -1;      // the dock that letting go now puts it in
    auto wordAt = [&] { POINT q{ GET_X_LPARAM(l), GET_Y_LPARAM(l) }; HDC dc = GetDC(h); auto v = FrameWords(h, dc); ReleaseDC(h, dc); for (int i = 0; i < (int)v.size(); i++) if (PtInRect(&v[i].r, q)) return i; return -1; };
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        Buffered(h, dc, [&](HDC d, RECT r) {
            Fill(d, r, C::bar);
            r.top = r.bottom - S(DOCK_BAR);
            Fill(d, { r.left, r.top, r.right, r.top + S(1) }, C::line);
            int end = r.right;
            auto v = FrameWords(h, d);
            for (int i = 0; i < (int)v.size(); i++) {
                if (hotFrame == h && hot == i) Fill(d, v[i].r, C::hot);
                Text(d, v[i].s, v[i].r, fSmall, v[i].c, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                end = v[i].r.left;
            }
            if (auto q = HeldBy(h).r) Text(d, q->command.substr(0, 600), { S(10), r.top, end - S(8), r.bottom }, fSmall, C::dim);
        });
        EndPaint(h, &ps);
        return 0;
    }
    case WM_SIZE: if (w != SIZE_MINIMIZED) PlaceFrame(h); return 0;
    case WM_GETMINMAXINFO: ((MINMAXINFO*)l)->ptMinTrackSize = { S(360), S(180) }; return 0;
    case WM_ENTERSIZEMOVE: KeepPlace(h); GetWindowRect(h, &from); lit = -1; return 0;
    case WM_MOVING: { RECT r; int now = OverDock(h, r); if (now != lit) { lit = now; Light(h, lit >= 0 ? &r : nullptr); } return TRUE; }
    case WM_EXITSIZEMOVE: {
        RECT now;
        GetWindowRect(h, &now);
        Light(h, nullptr);
        if (int dock = std::exchange(lit, -1); dock >= 0 && !EqualRect(&now, &from)) PostUI([h, dock] {  // Esc puts it back where it was
            Held x = HeldBy(h);
            if (!x.tab()) return;
            wstring key = AppKey(x);
            J at = floatsJ[key.c_str()][L"at"];
            Redock(x, dock);
            J p = floatsJ[key.c_str()];
            floatsJ.set(key.c_str(), p.set(L"at", at));  // next time it opens where it was before, not on top of the dock
        });
        SaveSoon();
        return 0;
    }
    case WM_DPICHANGED: return 0;  // everything is drawn at the scale of the main window
    case WM_ACTIVATE:
        if (LOWORD(w) == WA_INACTIVE) { if (auto* t = HeldBy(h).tab()) if (HWND f = GetFocus(); f && IsChild(h, f)) t->kept = f; }
        else if (!l) PostUI([] { Fire(L"focus"); });  // coming from another program
        break;
    case WM_SETFOCUS: {
        Held x = HeldBy(h);
        auto* t = x.tab();
        if (!t) return 0;
        HWND to = t->kept && IsChild(h, t->kept) ? t->kept : x.t && !x.t->views.empty() && x.t->views[0]->isLive ? x.t->views[0]->h : x.t ? GetNextDlgTabItem(t->h, nullptr, FALSE) : t->h;
        if (to) SetFocus(to);
        return 0;
    }
    case WM_LBUTTONDOWN: down = wordAt(); return 0;
    case WM_LBUTTONUP: if (int i = wordAt(); i >= 0 && i == down) { HDC dc = GetDC(h); auto v = FrameWords(h, dc); ReleaseDC(h, dc); if (i < (int)v.size()) PostUI(v[i].f); } down = -1; return 0;
    case WM_MOUSEMOVE: if (int i = wordAt(); i != hot || hotFrame != h) { hot = i; hotFrame = h; InvalidateRect(h, nullptr, FALSE); TRACKMOUSEEVENT te{ sizeof te, TME_LEAVE, h, 0 }; TrackMouseEvent(&te); } return 0;
    case WM_MOUSELEAVE: hot = -1; InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_RBUTTONUP: { POINT q{ GET_X_LPARAM(l), GET_Y_LPARAM(l) }; ClientToScreen(h, &q); Held x = HeldBy(h); if (x.t) ToolMenu(x.t->id, q); else if (x.r) ConMenu(q, x.r); return 0; }
    case WM_NOTIFY: return SendMessageW(wnd, m, w, l);  // from the folder tree
    case WM_CLOSE: {
        Held x = HeldBy(h);
        if (x.t) PostUI([id = x.t->id] { CloseTool(id); });
        else if (x.r) {  // a program gets a moment to finish, out of sight
            if (!x.r->done && x.r->how != How::App) { x.r->cv.leaving = true; ShowWindow(h, SW_HIDE); }
            PostUI([r = x.r] { CloseRun(r); });
        } else if (x.own) PostUI([o = x.own] { CloseApp(o); });
        return 0;
    }
    // The main window draws the pictures in menus and runs those of the shell, whichever window they belong to.
    case WM_INITMENUPOPUP: case WM_DRAWITEM: case WM_MEASUREITEM: case WM_MENUCHAR: case WM_ENTERIDLE: case WM_MENURBUTTONUP: return SendMessageW(wnd, m, w, l);
    }
    return DefWindowProcW(h, m, w, l);
}
void MakeFrames(HICON big, HICON little) {
    WNDCLASSEXW wc{ sizeof wc, CS_HREDRAW | CS_VREDRAW, FrameProc, 0, 0, hInst, big, LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr, L"TandemFrame", little };
    RegisterClassExW(&wc);
    WNDCLASSEXW vc{ sizeof vc, 0, [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT { if (m == WM_ERASEBKGND) { RECT r; GetClientRect(h, &r); Fill((HDC)w, r, C::accent); return 1; } return DefWindowProcW(h, m, w, l); }, 0, 0, hInst, nullptr, LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr, L"TandemVeil" };
    RegisterClassExW(&vc);
    veil = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"TandemVeil", L"", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, hInst, nullptr);
    SetLayeredWindowAttributes(veil, 0, 90, LWA_ALPHA);
}
