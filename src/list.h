// The window of a file list: the mouse, the keyboard and scrolling. Included by main.cpp.
#pragma once

int HitItem(Pane& p, POINT q) {
    Tab& t = p.t();
    RECT cr;
    GetClientRect(p.list, &cr);
    if (q.y < HeadH() || q.x >= cr.right - BarW()) return -1;
    int y = q.y - HeadH() + t.scroll, h = ItemH(t);
    auto it = std::lower_bound(t.pos.begin(), t.pos.end(), y - h + 1, [](const POINT& a, int v) { return a.y < v; });
    for (; it != t.pos.end() && it->y <= y; ++it) {
        if (!Grid(t)) { auto cl = ColLayout(t); return q.x < cl.back().x + cl.back().w ? (int)(it - t.pos.begin()) : -1; }
        if (q.x >= it->x + S(3) && q.x < it->x + ItemW(t) - S(3)) return (int)(it - t.pos.begin());
    }
    return -1;
}
void MoveFocus(Pane& p, int to, bool shift, bool ctrl) {
    Tab& t = p.t();
    if (t.vis.empty()) return;
    to = std::clamp(to, 0, (int)t.vis.size() - 1);
    if (ctrl && !shift) { t.focus = to; Reveal(p, to); InvalidateRect(p.list, nullptr, FALSE); return; }
    if (!shift || t.anchor < 0) { SelectOnly(p, to); return; }
    if (!ctrl) for (auto& e : t.items) e.sel = false;
    for (int i = std::min(to, t.anchor); i <= std::max(to, t.anchor); i++) t.items[t.vis[i]].sel = true;
    t.focus = to;
    Reveal(p, to);
    SelChanged(p);
}
void SelectGroup(Pane& p, int g, bool add) {
    Tab& t = p.t();
    for (int v : t.vis) { Entry& e = t.items[v]; e.sel = e.group == g || (add && e.sel); }
    SelChanged(p);
}
void GroupMenu(Pane& p, int g, POINT at) {
    Tab& t = p.t();
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, 0, 1, t.closed.count(t.groupNames[g]) ? L"Expand this group" : L"Collapse this group");
    AppendMenuW(m, 0, 2, L"Collapse the other groups"); AppendMenuW(m, 0, 3, L"Collapse all"); AppendMenuW(m, 0, 4, L"Expand all");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AddSortMenus(m, t);
    int c = ShowMenu(m, at, true);
    DestroyMenu(m);
    if (c > 4) { ColumnCommand(p, c); return; }
    wstring n = t.groupNames[g];
    if (c == 1) { if (!t.closed.erase(n)) t.closed.insert(n); }
    if (c == 2 || c == 3) { t.closed.clear(); t.closed.insert(t.groupNames.begin(), t.groupNames.end()); if (c == 2) t.closed.erase(n); }
    if (c == 4) t.closed.clear();
    if (c) { t.focus = t.anchor = -1; Arrange(p); }
}
LRESULT CALLBACK ListProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    int pi = (int)GetWindowLongPtrW(h, GWLP_USERDATA);
    Pane& p = P[pi];
    if (p.tabs.empty()) return DefWindowProcW(h, m, w, l);
    Tab& t = p.t();
    POINT q{ GET_X_LPARAM(l), GET_Y_LPARAM(l) };
    bool ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0;
    auto activate = [&] { if (act != pi) { Use(pi); Redraw(); SetTimer(wnd, 7, 60, nullptr); PostUI([] { Fire(L"active", A().t().path); }); } if (GetFocus() != h) SetFocus(h); };
    auto scrollTo = [&](int y) { if (edMode == Ed::Rename) EndEdit(true); t.scroll = y; Arrange(p); };
    if (m == WM_LBUTTONDOWN || m == WM_RBUTTONDOWN || m == WM_MBUTTONDOWN || m == WM_LBUTTONDBLCLK) HoverOff();
    switch (m) {
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); Buffered(h, dc, [&](HDC d, RECT r) { PaintList(p, d, r); }); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_SETFOCUS: activate(); return 0;
    case WM_TIMER: StepHud(p); return 0;
    case WM_MOUSEWHEEL: {
        HoverHide(); H.path.clear();
        int z = GET_WHEEL_DELTA_WPARAM(w);
        if ((w & MK_CONTROL) && DriveTiles(t)) return 0;
        if ((w & MK_CONTROL) && t.thumbs) SetZoom(p, ZoomStep(p.thumbPx, z > 0));
        else scrollTo(t.scroll - z * (t.thumbs ? ItemH(t) / 2 : t.pics ? ItemH(t) * 2 : RowH() * 3) / 120);
        return 0;
    }
    case WM_SETCURSOR: {
        POINT c;
        GetCursorPos(&c);
        ScreenToClient(h, &c);
        if (c.y >= 0 && c.y < HeadH()) for (auto& k : ColLayout(t)) if (abs(c.x - k.x - k.w) < S(5)) { SetCursor(LoadCursor(nullptr, IDC_SIZEWE)); return TRUE; }
        break;
    }
    case WM_LBUTTONDOWN: {
        EndEdit(true);
        activate();
        RECT th = ScrollThumb(p);
        if (th.right && q.x >= th.left && q.y >= HeadH()) {
            if (q.y < th.top || q.y >= th.bottom) {  // click beside the handle jumps there
                RECT r;
                GetClientRect(h, &r);
                int page = r.bottom - HeadH(), len = Height(th);
                scrollTo((int)((long long)(q.y - HeadH() - len / 2) * (t.height - page) / std::max(1, page - len)));
                th = ScrollThumb(p);
            }
            p.barGrab = q.y - th.top;
            SetCapture(h);
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        if (q.y < HeadH()) {
            auto cl = ColLayout(t);
            for (auto& k : cl) if (abs(q.x - k.x - k.w) < S(5)) { p.colDrag = k.idx; p.colX = q.x - S(cols[k.idx].w); SetCapture(h); return 0; }
            for (auto& k : cl) if (q.x >= k.x && q.x < k.x + k.w) {
                p.head = k.idx; p.headAt = q.x; p.headMove = false;  // a click sorts, a drag moves the column
                SetCapture(h);
                break;
            }
            return 0;
        }
        int cy = q.y - HeadH() + t.scroll;
        for (auto& g : t.heads) if (cy >= g.y && cy < g.y + S(30)) {
            auto& n = t.groupNames[g.group];
            if (q.x < S(24)) { if (!t.closed.erase(n)) t.closed.insert(n); t.focus = t.anchor = -1; Arrange(p); }
            else SelectGroup(p, g.group, ctrl);
            return 0;
        }
        int v = HitItem(p, q);
        p.down = { q.x, cy };
        SetCapture(h);
        if (v < 0) { if (!ctrl) SelectOnly(p, -1); p.bandBase.clear(); for (auto& e : t.items) p.bandBase.push_back(e.sel); p.band = true; p.bandEnd = p.down; return 0; }
        Entry& e = t.items[t.vis[v]];
        if (checks) {
            RECT c = CheckRect(t, v);
            InflateRect(&c, S(4), S(5));
            if (PtInRect(&c, p.down)) { e.sel = !e.sel; t.focus = t.anchor = v; ReleaseCapture(); SelChanged(p); return 0; }
        }
        RECT arrow = ArrowRect(t, v);
        if (e.isDir() && Expands(t) && PtInRect(&arrow, p.down)) {
            wstring k = Lower(Full(t, e));
            if (!t.open.erase(k)) t.open.insert(k);
            ReleaseCapture();
            Load(p, t);
            return 0;
        }
        p.maybeDrag = true;
        if (shift) MoveFocus(p, v, true, ctrl);
        else if (ctrl) { e.sel = !e.sel; t.focus = t.anchor = v; SelChanged(p); }
        else if (e.sel) { p.clearOnUp = true; t.focus = v; InvalidateRect(h, nullptr, FALSE); }
        else SelectOnly(p, v);
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (p.barGrab >= 0) {
            RECT r, th = ScrollThumb(p);
            GetClientRect(h, &r);
            int page = r.bottom - HeadH();
            scrollTo((int)((long long)(q.y - p.barGrab - HeadH()) * (t.height - page) / std::max(1, page - Height(th))));
            UpdateWindow(h);
            return 0;
        }
        if (p.head >= 0) {
            if (p.head && abs(q.x - p.headAt) > S(8)) p.headMove = true;
            if (p.headMove) { p.headX = q.x; InvalidateRect(h, nullptr, FALSE); }
            return 0;
        }
        {
            RECT r;
            GetClientRect(h, &r);
            bool bar = q.x >= r.right - BarW() && q.y >= HeadH();
            int hc = -1;
            if (q.y < HeadH()) for (auto& k : ColLayout(t)) if (q.x >= k.x && q.x < k.x + k.w) hc = k.idx;
            if (bar != p.barHot || hc != p.hotCol) { p.barHot = bar; p.hotCol = hc; InvalidateRect(h, nullptr, FALSE); TRACKMOUSEEVENT te{ sizeof te, TME_LEAVE, h, 0 }; TrackMouseEvent(&te); }
        }
        if (p.colDrag >= 0) { widths[cols[p.colDrag].key] = cols[p.colDrag].w = std::max(40, MulDiv(q.x - p.colX, 96, dpi)); for (auto& x : P) InvalidateRect(x.list, nullptr, FALSE); return 0; }
        int cy = q.y - HeadH() + t.scroll;
        if (p.band) {
            p.bandEnd = { q.x, cy };
            RECT r;
            GetClientRect(h, &r);
            if (q.y > r.bottom) t.scroll += S(20); else if (q.y < HeadH()) t.scroll -= S(20);
            t.scroll = std::clamp(t.scroll, 0, std::max(0, t.height - (int)r.bottom + HeadH()));
            RECT b{ std::min(p.down.x, p.bandEnd.x), std::min(p.down.y, p.bandEnd.y), std::max(p.down.x, p.bandEnd.x) + 1, std::max(p.down.y, p.bandEnd.y) + 1 };
            int cw = Grid(t) ? ItemW(t) : ColLayout(t).back().x + ColLayout(t).back().w, ch = ItemH(t);
            for (size_t i = 0; i < t.vis.size(); i++) { RECT c{ t.pos[i].x, t.pos[i].y, t.pos[i].x + cw, t.pos[i].y + ch }, o; bool in = IntersectRect(&o, &b, &c), base = t.vis[i] < (int)p.bandBase.size() && p.bandBase[t.vis[i]]; t.items[t.vis[i]].sel = in != base; }
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        if (p.maybeDrag && (w & MK_LBUTTON) && (abs(q.x - p.down.x) > S(5) || abs(cy - p.down.y) > S(5))) {
            p.maybeDrag = p.clearOnUp = false;
            ReleaseCapture();
            if (t.bin) return 0;  // these have made-up names until they are restored
            if (auto d = DataObject(Selected(p))) { auto* s = new DropSource; DWORD fx; DoDragDrop(d.Get(), s, DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK, &fx); s->Release(); Refresh(); }
            return 0;
        }
        int v = HitItem(p, q);
        HoverMove(p, v);
        if (v != p.hot) { p.hot = v; InvalidateRect(h, nullptr, FALSE); TRACKMOUSEEVENT te{ sizeof te, TME_LEAVE, h, 0 }; TrackMouseEvent(&te); }
        return 0;
    }
    case WM_MOUSELEAVE: HoverLeave(); p.hot = p.hotCol = -1; p.barHot = false; InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_LBUTTONUP:
        if (GetCapture() == h) ReleaseCapture();
        p.colDrag = p.barGrab = -1;
        if (p.head >= 0) {
            int from = p.head, id = cols[from].id;
            p.head = -1;
            if (!p.headMove && ctrl && id != t.sort && !(id >= C_FOLDERSIZE && id < C_PROP)) {  // sort by this as well
                auto it = std::find_if(t.then.begin(), t.then.end(), [&](auto& x) { return x.first == id; });
                if (it != t.then.end()) it->second = !it->second; else t.then.push_back({ id, id == C_DATE || id == C_SIZE || id == C_CREATED });
                SaveView(t);
                Load(p, t);
            } else if (!p.headMove) SetSort(p, id, shift ? true : t.sort == id ? !t.desc : id == C_DATE || id == C_SIZE || id == C_CREATED);
            else {
                vector<wstring> keys;
                bool in = false;
                for (auto& c : ColLayout(t)) {
                    if (!c.idx) continue;
                    if (!in && q.x < c.x + c.w / 2) { keys.push_back(cols[from].key); in = true; }
                    if (c.idx != from) keys.push_back(cols[c.idx].key);
                }
                if (!in) keys.push_back(cols[from].key);
                for (int i : ShownCols(t)) if (i && std::find(keys.begin(), keys.end(), cols[i].key) == keys.end()) keys.push_back(cols[i].key);  // ones with no room right now
                t.show = keys;
                SaveView(t);
            }
            p.headMove = false;
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        InvalidateRect(h, nullptr, FALSE);
        if (p.band) { p.band = false; SelChanged(p); }
        if (p.clearOnUp) { p.clearOnUp = false; SelectOnly(p, HitItem(p, q)); }
        p.maybeDrag = false;
        return 0;
    case WM_LBUTTONDBLCLK: {
        if (q.y >= HeadH() && q.x < Width(p.rc) - BarW() && HitItem(p, q) < 0 && setJ[L"blankUp"].b(true)) { for (auto& g : t.heads) if (int cy = q.y - HeadH() + t.scroll; cy >= g.y && cy < g.y + S(30)) return 0; if (t.results.empty()) Do(L"up"); return 0; }
        if (q.y < HeadH()) { for (auto& k : ColLayout(t)) if (abs(q.x - k.x - k.w) < S(5)) { FitColumn(p, k.idx); return 0; } return SendMessageW(h, WM_LBUTTONDOWN, w, l); } p.maybeDrag = p.clearOnUp = false; int v = HitItem(p, q); if (v >= 0 && t.items[t.vis[v]].isDir() && Expands(t)) { RECT a = ArrowRect(t, v); if (PtInRect(&a, { q.x, q.y - HeadH() + t.scroll })) return SendMessageW(h, WM_LBUTTONDOWN, w, l); } if (v >= 0) OpenItem(p, v, GetKeyState(VK_MENU) < 0, ctrl); return 0; }
    case WM_MBUTTONDOWN: { activate(); int v = HitItem(p, q); if (v >= 0 && (t.items[t.vis[v]].isDir() || Ext(t.items[t.vis[v]].name) == L".lnk")) OpenItem(p, v, true); return 0; }
    case WM_XBUTTONUP: activate(); Back(p, GET_XBUTTON_WPARAM(w) == XBUTTON2); return TRUE;
    case WM_RBUTTONUP: {
        activate();
        if (q.y < HeadH()) { int over = -1; for (auto& k : ColLayout(t)) if (q.x >= k.x && q.x < k.x + k.w) over = k.idx; ClientToScreen(h, &q); HeaderMenu(p, q, over); return 0; }
        for (auto& g : t.heads) if (int cy = q.y - HeadH() + t.scroll; cy >= g.y && cy < g.y + S(30) && HitItem(p, q) < 0) { SelectGroup(p, g.group, false); ClientToScreen(h, &q); GroupMenu(p, g.group, q); return 0; }
        int v = HitItem(p, q);
        if (v < 0) SelectOnly(p, -1); else if (!t.items[t.vis[v]].sel) SelectOnly(p, v);
        ClientToScreen(h, &q);
        ItemMenu(p, q);
        return 0;
    }
    case WM_GETDLGCODE: return DLGC_WANTALLKEYS;
    case WM_CHAR:
        if (w > 32 && !ctrl) { wstring c(1, (wchar_t)w); if (w == L'/' || QuickFor(c)) OpenPalette(c); else StartQuick(pi, c); }
        return 0;
    case WM_KEYDOWN: {
        RECT r;
        GetClientRect(h, &r);
        int page = std::max(1, ((int)r.bottom - HeadH()) / ItemH(t)) * t.cols, f = t.focus;
        switch (w) {
        case VK_DOWN: MoveFocus(p, f < 0 ? 0 : f + t.cols, shift, ctrl); return 0;
        case VK_UP: MoveFocus(p, f < 0 ? 0 : f - t.cols, shift, ctrl); return 0;
        case VK_LEFT: case VK_RIGHT:
            if (Grid(t)) MoveFocus(p, f < 0 ? 0 : f + (w == VK_LEFT ? -1 : 1), shift, ctrl);
            else if (f >= 0 && f < (int)t.vis.size() && t.items[t.vis[f]].isDir() && t.items[t.vis[f]].open == (w == VK_LEFT) && Expands(t)) { wstring k = Lower(Full(t, t.items[t.vis[f]])); if (w == VK_LEFT) t.open.erase(k); else t.open.insert(k); Load(p, t); }
            return 0;
        case VK_HOME: MoveFocus(p, 0, shift, ctrl); return 0;
        case VK_END: MoveFocus(p, (int)t.vis.size() - 1, shift, ctrl); return 0;
        case VK_NEXT: MoveFocus(p, f + page, shift, ctrl); return 0;
        case VK_PRIOR: MoveFocus(p, f - page, shift, ctrl); return 0;
        case VK_SPACE: if (f >= 0 && f < (int)t.vis.size()) { Entry& e = t.items[t.vis[f]]; e.sel = !e.sel; SelChanged(p); } return 0;
        case VK_INSERT: if (f >= 0 && f < (int)t.vis.size()) { Entry& e = t.items[t.vis[f]]; e.sel = !e.sel; t.focus = t.anchor = std::min(f + 1, (int)t.vis.size() - 1); Reveal(p, t.focus); SelChanged(p); } return 0;
        case VK_RETURN: OpenItem(p, f, false, ctrl); return 0;
        case VK_BACK: Do(L"up"); return 0;
        case VK_TAB: if (int i = Other(); Browsing(i)) { Use(i); SetFocus(A().list); Redraw(); } return 0;
        case VK_ESCAPE: if (t.loading && t.flat != Flat::Off) *t.enough = true; else if (!t.filter.empty()) { t.filter.clear(); Arrange(p); Redraw(); } else if (!t.results.empty()) Back(p); else SelectOnly(p, -1); return 0;
        }
        break;
    }
    }
    return DefWindowProcW(h, m, w, l);
}
