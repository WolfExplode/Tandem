// Rows of small controls that an addon lays out inside its panel, such as the rules in Find files. Included by dock.h.
#pragma once
void Themed(HWND h, const wchar_t* dark);


J CellValue(const RowCell& c) {
    if (c.type == L"check") return J(SendMessageW(c.h, BM_GETCHECK, 0, 0) == BST_CHECKED);
    if (c.type == L"button" || c.type == L"label") return J();
    wstring s = WinText(c.h);
    std::erase(s, L'\r');
    return s;
}
void TellCell(ToolPanel& tp, const RowCell& c) { PostUI([k = c.key, v = CellValue(c), id = tp.id] { auto* t = ToolById(id); if (js && t && t->cell) js->Call(t->cell, J::Array().push(k).push(v)); }); }
bool SetCell(ToolPanel& tp, const wstring& key, const J& v) {  // as if it were typed or picked
    for (auto& c : tp.rw.c) if (c.key == key && !key.empty()) {
        tp.rw.busy = true;
        if (c.type == L"check") SendMessageW(c.h, BM_SETCHECK, v.b() ? BST_CHECKED : BST_UNCHECKED, 0);
        else if (c.type == L"choice") SendMessageW(c.h, CB_SETCURSEL, SendMessageW(c.h, CB_FINDSTRINGEXACT, -1, (LPARAM)v.str().c_str()), 0);
        else if (c.type != L"button") SetWindowTextW(c.h, Crlf(v.str()).c_str());
        tp.rw.busy = false;
        TellCell(tp, c);
        return true;
    }
    return false;
}
void PlaceRows(ToolPanel& tp) {
    if (!tp.rw.h) return;
    RECT r;
    GetClientRect(tp.rw.h, &r);
    bool area = !tp.rw.c.empty() && tp.rw.c.back().type == L"area";
    int full = area ? r.bottom : (int)tp.rw.indent.size() * S(PANEL_ROW);
    tp.rw.tall = full;
    SCROLLINFO si{ sizeof si, SIF_RANGE | SIF_PAGE | SIF_POS, 0, std::max(0, full - 1), (UINT)std::max(1, (int)r.bottom), 0 };
    tp.rw.scroll = si.nPos = std::clamp(tp.rw.scroll, 0, std::max(0, full - (int)r.bottom));
    static bool again = false;
    if (!again) { again = true; SetScrollInfo(tp.rw.h, SB_VERT, &si, TRUE); again = false; }  // showing the bar resizes the window
    GetClientRect(tp.rw.h, &r);
    HDWP d = BeginDeferWindowPos((int)tp.rw.c.size());
    for (size_t i = 0; i < tp.rw.c.size();) {
        size_t e = i;
        int used = 0, open = 0, need = 0, gap = S(6), left = tp.rw.indent[tp.rw.c[i].row] * S(22) + S(2);
        for (; e < tp.rw.c.size() && tp.rw.c[e].row == tp.rw.c[i].row; e++) { if (tp.rw.c[e].w) used += S(tp.rw.c[e].w); else { open++; if (tp.rw.c[e].type != L"label") need += S(110); } used += gap; }
        int spare = r.right - left - used - S(4), y = tp.rw.c[i].row * S(PANEL_ROW) - tp.rw.scroll;
        // On a narrow window everything shrinks alike.
        double k = spare < need ? std::max(.4, (double)(used + spare - need) / std::max(1, used)) : 1;
        if (k < 1) spare = need;
        for (int x = left; i < e; i++) {
            auto& c = tp.rw.c[i];
            bool fixed = c.type == L"check" || (c.type == L"button" && c.w <= 30);
            int w = c.w ? fixed ? S(c.w) : (int)(S(c.w) * k) : c.type == L"label" ? std::max(0, spare / open) : std::max(S(40), spare / open), h = S(24), top = y + S(1);
            c.box = {};
            RECT q{ x, top, x + w, top + h };
            if (c.type == L"text") { c.box = q; q = { q.left + S(7), top + (h - S(17)) / 2, q.right - S(3), top + (h - S(17)) / 2 + S(17) }; }
            else if (c.type == L"area") { c.box = { x, y, r.right - S(4), r.bottom - S(1) }; q = { x + S(7), y + S(5), c.box.right - S(3), c.box.bottom - S(5) }; }
            else if (c.type == L"choice") q.bottom = top + S(420);
            else if (c.type == L"check") { q.top = top + S(4); q.bottom = q.top + S(16); }
            else if (c.type == L"label") { q.top = top + S(4); q.bottom = top + S(20); }
            if (d) d = DeferWindowPos(d, c.h, nullptr, q.left, q.top, std::max(1, (int)Width(q)), std::max(1, (int)Height(q)), SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
            x += w + gap;
        }
    }
    if (d) EndDeferWindowPos(d);
    if (area) FitBar(tp.rw.c.back().h);
    InvalidateRect(tp.rw.h, nullptr, TRUE);
}
void ScrollRows(ToolPanel& tp, int to) { int was = tp.rw.scroll; tp.rw.scroll = to; RECT r; GetClientRect(tp.rw.h, &r); tp.rw.scroll = std::clamp(to, 0, std::max(0, tp.rw.tall - (int)r.bottom)); if (tp.rw.scroll != was) { PlaceRows(tp); UpdateWindow(tp.rw.h); } }
void ShowCell(ToolPanel& tp, HWND h) {
    RECT r;
    GetClientRect(tp.rw.h, &r);
    for (auto& c : tp.rw.c) if (c.h == h && c.type != L"area") { int y = c.row * S(PANEL_ROW); if (y < tp.rw.scroll) ScrollRows(tp, y); else if (y + S(PANEL_ROW) > tp.rw.scroll + r.bottom) ScrollRows(tp, y + S(PANEL_ROW) - r.bottom); }
}
void ThemeRows(ToolPanel& tp) { if (!tp.rw.h) return; Themed(tp.rw.h, L"DarkMode_Explorer"); if (tp.rw.tips) Themed(tp.rw.tips, L"DarkMode_Explorer"); for (auto& c : tp.rw.c) Themed(c.h, c.type == L"choice" ? L"DarkMode_CFD" : L"DarkMode_Explorer"); }
// Cells marked "hover" are drawn only in the row that is pointed at or being typed in.
bool RowLit(ToolPanel& tp, int row) { HWND f = GetFocus(); return row == tp.rw.hot || std::any_of(tp.rw.c.begin(), tp.rw.c.end(), [&](auto& c) { return c.row == row && c.h == f; }); }
void RedrawHover(ToolPanel& tp) { for (auto& c : tp.rw.c) if (c.hover) InvalidateRect(c.h, nullptr, FALSE); }
void PointAt(ToolPanel& tp) {
    POINT q;
    RECT r;
    GetCursorPos(&q);
    HWND over = WindowFromPoint(q);
    GetClientRect(tp.rw.h, &r);
    ScreenToClient(tp.rw.h, &q);
    int row = (over == tp.rw.h || IsChild(tp.rw.h, over)) && PtInRect(&r, q) ? (q.y + tp.rw.scroll) / S(PANEL_ROW) : -1;
    if (row != tp.rw.hot) { tp.rw.hot = row; RedrawHover(tp); }
    if (row >= 0) SetTimer(tp.rw.h, 1, 120, nullptr); else KillTimer(tp.rw.h, 1);
}
LRESULT CALLBACK RowsProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    ToolPanel* self = ToolAt(h);
    if (!self) return DefWindowProcW(h, m, w, l);
    ToolPanel& tp = *self;
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PRINTCLIENT: case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = m == WM_PAINT ? BeginPaint(h, &ps) : (HDC)w;
        Buffered(h, dc, [&](HDC d, RECT r) {
            Fill(d, r, C::bar);
            for (int i = 0; i < (int)tp.rw.indent.size(); i++) for (int k = 1; k <= tp.rw.indent[i]; k++) { int x = k * S(22) - S(11), y = i * S(PANEL_ROW) - tp.rw.scroll; Fill(d, { x, y, x + S(1), y + S(PANEL_ROW) }, C::line); }
            for (auto& c : tp.rw.c) if (c.box.right) Round(d, c.box, S(6), C::field, GetFocus() == c.h ? C::accent : C::line);
        });
        if (m == WM_PAINT) EndPaint(h, &ps);
        return 0;
    }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: {
        LRESULT r = SendMessageW(tp.h, m, w, l);
        for (auto& c : tp.rw.c) if (c.h == (HWND)l && (c.faint || c.type == L"label")) SetTextColor((HDC)w, C::dim);
        return r;
    }
    case WM_NOTIFY:
        if (auto* n = (NMHDR*)l; n->code == NM_CUSTOMDRAW) for (auto& c : tp.rw.c) if (c.h == n->hwndFrom) return DrawSoft(*(NMCUSTOMDRAW*)l, false, c.quiet, c.hover && !RowLit(tp, c.row));
        return 0;
    case WM_SETCURSOR: PointAt(tp); break;
    case WM_TIMER: PointAt(tp); return 0;
    case WM_COMMAND: {
        int code = HIWORD(w);
        for (size_t i = 0; i < tp.rw.c.size(); i++) if (tp.rw.c[i].h == (HWND)l) {
            auto& c = tp.rw.c[i];
            bool edit = c.type == L"text" || c.type == L"area", choice = c.type == L"choice", got = code == (edit ? EN_SETFOCUS : choice ? CBN_SETFOCUS : BN_SETFOCUS);
            bool lost = code == (edit ? EN_KILLFOCUS : choice ? CBN_KILLFOCUS : BN_KILLFOCUS);
            if (got || lost) RedrawHover(tp);
            if (got || (edit && lost)) { InvalidateRect(h, nullptr, FALSE); if (got && !tp.rw.busy) ShowCell(tp, (HWND)l); }
            else if (!tp.rw.busy && code == (edit ? EN_CHANGE : choice ? CBN_SELCHANGE : BN_CLICKED)) { if (c.type == L"area") FitBar(c.h); TellCell(tp, c); }
            return 0;
        }
        return 0;
    }
    case WM_MOUSEWHEEL: ScrollRows(tp, tp.rw.scroll - GET_WHEEL_DELTA_WPARAM(w) * S(PANEL_ROW) / WHEEL_DELTA); return 0;
    case WM_VSCROLL: {
        SCROLLINFO si{ sizeof si, SIF_ALL };
        GetScrollInfo(h, SB_VERT, &si);
        int c = LOWORD(w), row = S(PANEL_ROW);
        ScrollRows(tp, c == SB_LINEUP ? tp.rw.scroll - row : c == SB_LINEDOWN ? tp.rw.scroll + row : c == SB_PAGEUP ? tp.rw.scroll - (int)si.nPage : c == SB_PAGEDOWN ? tp.rw.scroll + (int)si.nPage : c == SB_THUMBTRACK || c == SB_THUMBPOSITION ? si.nTrackPos : tp.rw.scroll);
        return 0;
    }
    }
    return DefWindowProcW(h, m, w, l);
}
// "rows" is a list of { indent, faint, cells: [{ key, type, w, value, options, hint, tip, focus, quiet, hover }] }. A cell without "w" takes the space that is left.
void SetRows(ToolPanel& tp, const J& rows) {
    wstring had;
    DWORD from = 0, to = 0;
    HWND f = GetFocus();
    for (auto& c : tp.rw.c) if (c.h == f) { had = c.key; if (c.type == L"text") SendMessageW(f, EM_GETSEL, (WPARAM)&from, (LPARAM)&to); }
    if (!tp.rw.h) tp.rw.h = CreateWindowExW(WS_EX_CONTROLPARENT, L"TandemRows", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_VSCROLL, 0, 0, 10, 10, tp.h, nullptr, hInst, nullptr);
    tp.rw.busy = true;
    SendMessageW(tp.rw.h, WM_SETREDRAW, FALSE, 0);
    if (!had.empty()) SetFocus(tp.rw.h);
    for (auto& c : tp.rw.c) DestroyWindow(c.h);
    if (tp.rw.tips) DestroyWindow(tp.rw.tips);
    tp.rw.c.clear(); tp.rw.indent.clear(); tp.rw.tipText.clear();
    tp.rw.tips = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, 0, 0, 0, 0, tp.rw.h, nullptr, hInst, nullptr);
    int id = 400;
    for (auto& row : rows.a) {
        for (auto& x : row[L"cells"].a) {
            RowCell c{ x[L"key"].str(), x[L"type"].str(L"text") };
            c.row = (int)tp.rw.indent.size(); c.w = x[L"w"].i(); c.focus = x[L"focus"].b(); c.faint = row[L"faint"].b(); c.quiet = x[L"quiet"].b(); c.hover = x[L"hover"].b();
            bool area = c.type == L"area", text = c.type == L"text", choice = c.type == L"choice", check = c.type == L"check", label = c.type == L"label";
            wstring v = x[L"value"].str();
            DWORD st = WS_CHILD | WS_VISIBLE | (label ? SS_LEFTNOWORDWRAP | SS_NOPREFIX : WS_TABSTOP);
            st |= text ? ES_AUTOHSCROLL : area ? ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL | WS_VSCROLL : choice ? CBS_DROPDOWNLIST | WS_VSCROLL : check ? BS_AUTOCHECKBOX | BS_NOTIFY : label ? 0 : BS_NOTIFY;
            c.h = CreateWindowExW(0, text || area ? L"EDIT" : choice ? L"COMBOBOX" : label ? L"STATIC" : L"BUTTON", check || choice ? L"" : area ? Crlf(v).c_str() : v.c_str(), st, 0, 0, 10, 10, tp.rw.h, (HMENU)(INT_PTR)id++, hInst, nullptr);
            SendMessageW(c.h, WM_SETFONT, (WPARAM)(area ? fMono : fUi), 0);
            if (check) SendMessageW(c.h, BM_SETCHECK, x[L"value"].b() ? BST_CHECKED : BST_UNCHECKED, 0);
            if (text) SendMessageW(c.h, EM_SETCUEBANNER, TRUE, (LPARAM)x[L"hint"].str().c_str());
            if (choice) {
                for (auto& s : x[L"options"].list()) SendMessageW(c.h, CB_ADDSTRING, 0, (LPARAM)s.c_str());
                SendMessageW(c.h, CB_SETCURSEL, std::max(0, (int)SendMessageW(c.h, CB_FINDSTRINGEXACT, -1, (LPARAM)v.c_str())), 0);
                Soften(c.h, c.faint);
            }
            if (wstring t = x[L"tip"].str(); !t.empty()) {
                tp.rw.tipText.push_back(t);
                TOOLINFOW ti{ sizeof ti, TTF_IDISHWND | TTF_SUBCLASS, tp.rw.h, (UINT_PTR)c.h };
                ti.lpszText = tp.rw.tipText.back().data();
                SendMessageW(tp.rw.tips, TTM_ADDTOOLW, 0, (LPARAM)&ti);
            }
            tp.rw.c.push_back(c);
        }
        tp.rw.indent.push_back(row[L"indent"].i());
    }
    ThemeRows(tp);
    tp.rw.busy = false;
    SendMessageW(tp.rw.h, WM_SETREDRAW, TRUE, 0);
    bool asked = std::any_of(tp.rw.c.begin(), tp.rw.c.end(), [](auto& c) { return c.focus; });
    if (!asked) for (auto& c : tp.rw.c) if (c.key == had && !had.empty()) { SetFocus(c.h); if (c.type == L"text") SendMessageW(c.h, EM_SETSEL, from, to); }
}
bool FocusRow(ToolPanel& tp) {
    if (&tp != front || !DockUp()) { for (auto& c : tp.rw.c) c.focus = false; return false; }  // out of view
    for (auto& c : tp.rw.c) if (c.focus) { c.focus = false; SetFocus(c.h); ShowCell(tp, c.h); if (c.type == L"text") SendMessageW(c.h, EM_SETSEL, 0, -1); return true; }
    return false;
}
