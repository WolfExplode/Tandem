// Rows of small controls that an addon lays out inside its panel, such as the rules in Find files. Included by dock.h.
#pragma once
void Themed(HWND h, const wchar_t* dark);

struct RowCell { wstring key, type; HWND h = nullptr; int row = 0, w = 0; RECT box{}; bool focus = false, faint = false, quiet = false, hover = false; };
struct PanelRows { HWND h = nullptr, tips = nullptr; vector<RowCell> c; vector<int> indent; int scroll = 0, tall = 0, hot = -1; bool busy = false; std::list<wstring> tipText; } RW;

J CellValue(const RowCell& c) {
    if (c.type == L"check") return J(SendMessageW(c.h, BM_GETCHECK, 0, 0) == BST_CHECKED);
    if (c.type == L"button" || c.type == L"label") return J();
    wstring s = WinText(c.h);
    std::erase(s, L'\r');
    return s;
}
void TellCell(const RowCell& c) { PostUI([k = c.key, v = CellValue(c), tp = TP.id] { if (js && tp == TP.id && TP.cell) js->Call(TP.cell, J::Array().push(k).push(v)); }); }
bool SetCell(const wstring& key, const J& v) {  // as if it were typed or picked
    for (auto& c : RW.c) if (c.key == key && !key.empty()) {
        RW.busy = true;
        if (c.type == L"check") SendMessageW(c.h, BM_SETCHECK, v.b() ? BST_CHECKED : BST_UNCHECKED, 0);
        else if (c.type == L"choice") SendMessageW(c.h, CB_SETCURSEL, SendMessageW(c.h, CB_FINDSTRINGEXACT, -1, (LPARAM)v.str().c_str()), 0);
        else if (c.type != L"button") SetWindowTextW(c.h, Crlf(v.str()).c_str());
        RW.busy = false;
        TellCell(c);
        return true;
    }
    return false;
}
void PlaceRows() {
    if (!RW.h) return;
    RECT r;
    GetClientRect(RW.h, &r);
    bool area = !RW.c.empty() && RW.c.back().type == L"area";
    int full = area ? r.bottom : (int)RW.indent.size() * S(PANEL_ROW);
    RW.tall = full;
    SCROLLINFO si{ sizeof si, SIF_RANGE | SIF_PAGE | SIF_POS, 0, std::max(0, full - 1), (UINT)std::max(1, (int)r.bottom), 0 };
    RW.scroll = si.nPos = std::clamp(RW.scroll, 0, std::max(0, full - (int)r.bottom));
    static bool again = false;
    if (!again) { again = true; SetScrollInfo(RW.h, SB_VERT, &si, TRUE); again = false; }  // showing the bar resizes the window
    GetClientRect(RW.h, &r);
    HDWP d = BeginDeferWindowPos((int)RW.c.size());
    for (size_t i = 0; i < RW.c.size();) {
        size_t e = i;
        int used = 0, open = 0, need = 0, gap = S(6), left = RW.indent[RW.c[i].row] * S(22) + S(2);
        for (; e < RW.c.size() && RW.c[e].row == RW.c[i].row; e++) { if (RW.c[e].w) used += S(RW.c[e].w); else { open++; if (RW.c[e].type != L"label") need += S(110); } used += gap; }
        int spare = r.right - left - used - S(4), y = RW.c[i].row * S(PANEL_ROW) - RW.scroll;
        // On a narrow window everything shrinks alike.
        double k = spare < need ? std::max(.4, (double)(used + spare - need) / std::max(1, used)) : 1;
        if (k < 1) spare = need;
        for (int x = left; i < e; i++) {
            auto& c = RW.c[i];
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
    if (area) FitBar(RW.c.back().h);
    InvalidateRect(RW.h, nullptr, TRUE);
}
void ScrollRows(int to) { int was = RW.scroll; RW.scroll = to; RECT r; GetClientRect(RW.h, &r); RW.scroll = std::clamp(to, 0, std::max(0, RW.tall - (int)r.bottom)); if (RW.scroll != was) { PlaceRows(); UpdateWindow(RW.h); } }
void ShowCell(HWND h) {
    RECT r;
    GetClientRect(RW.h, &r);
    for (auto& c : RW.c) if (c.h == h && c.type != L"area") { int y = c.row * S(PANEL_ROW); if (y < RW.scroll) ScrollRows(y); else if (y + S(PANEL_ROW) > RW.scroll + r.bottom) ScrollRows(y + S(PANEL_ROW) - r.bottom); }
}
void ThemeRows() { if (!RW.h) return; Themed(RW.h, L"DarkMode_Explorer"); if (RW.tips) Themed(RW.tips, L"DarkMode_Explorer"); for (auto& c : RW.c) Themed(c.h, c.type == L"choice" ? L"DarkMode_CFD" : L"DarkMode_Explorer"); }
// Cells marked "hover" are drawn only in the row that is pointed at or being typed in.
bool RowLit(int row) { HWND f = GetFocus(); return row == RW.hot || std::any_of(RW.c.begin(), RW.c.end(), [&](auto& c) { return c.row == row && c.h == f; }); }
void RedrawHover() { for (auto& c : RW.c) if (c.hover) InvalidateRect(c.h, nullptr, FALSE); }
void PointAt() {
    POINT q;
    RECT r;
    GetCursorPos(&q);
    HWND over = WindowFromPoint(q);
    GetClientRect(RW.h, &r);
    ScreenToClient(RW.h, &q);
    int row = (over == RW.h || IsChild(RW.h, over)) && PtInRect(&r, q) ? (q.y + RW.scroll) / S(PANEL_ROW) : -1;
    if (row != RW.hot) { RW.hot = row; RedrawHover(); }
    if (row >= 0) SetTimer(RW.h, 1, 120, nullptr); else KillTimer(RW.h, 1);
}
LRESULT CALLBACK RowsProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PRINTCLIENT: case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = m == WM_PAINT ? BeginPaint(h, &ps) : (HDC)w;
        Buffered(h, dc, [](HDC d, RECT r) {
            Fill(d, r, C::bar);
            for (int i = 0; i < (int)RW.indent.size(); i++) for (int k = 1; k <= RW.indent[i]; k++) { int x = k * S(22) - S(11), y = i * S(PANEL_ROW) - RW.scroll; Fill(d, { x, y, x + S(1), y + S(PANEL_ROW) }, C::line); }
            for (auto& c : RW.c) if (c.box.right) Round(d, c.box, S(6), C::field, GetFocus() == c.h ? C::accent : C::line);
        });
        if (m == WM_PAINT) EndPaint(h, &ps);
        return 0;
    }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: {
        LRESULT r = SendMessageW(pnl, m, w, l);
        for (auto& c : RW.c) if (c.h == (HWND)l && (c.faint || c.type == L"label")) SetTextColor((HDC)w, C::dim);
        return r;
    }
    case WM_NOTIFY:
        if (auto* n = (NMHDR*)l; n->code == NM_CUSTOMDRAW) for (auto& c : RW.c) if (c.h == n->hwndFrom) return DrawSoft(*(NMCUSTOMDRAW*)l, false, c.quiet, c.hover && !RowLit(c.row));
        return 0;
    case WM_SETCURSOR: PointAt(); break;
    case WM_TIMER: PointAt(); return 0;
    case WM_COMMAND: {
        int code = HIWORD(w);
        for (size_t i = 0; i < RW.c.size(); i++) if (RW.c[i].h == (HWND)l) {
            auto& c = RW.c[i];
            bool edit = c.type == L"text" || c.type == L"area", choice = c.type == L"choice", got = code == (edit ? EN_SETFOCUS : choice ? CBN_SETFOCUS : BN_SETFOCUS);
            bool lost = code == (edit ? EN_KILLFOCUS : choice ? CBN_KILLFOCUS : BN_KILLFOCUS);
            if (got || lost) RedrawHover();
            if (got || (edit && lost)) { InvalidateRect(h, nullptr, FALSE); if (got && !RW.busy) ShowCell((HWND)l); }
            else if (!RW.busy && code == (edit ? EN_CHANGE : choice ? CBN_SELCHANGE : BN_CLICKED)) { if (c.type == L"area") FitBar(c.h); TellCell(c); }
            return 0;
        }
        return 0;
    }
    case WM_MOUSEWHEEL: ScrollRows(RW.scroll - GET_WHEEL_DELTA_WPARAM(w) * S(PANEL_ROW) / WHEEL_DELTA); return 0;
    case WM_VSCROLL: {
        SCROLLINFO si{ sizeof si, SIF_ALL };
        GetScrollInfo(h, SB_VERT, &si);
        int c = LOWORD(w), row = S(PANEL_ROW);
        ScrollRows(c == SB_LINEUP ? RW.scroll - row : c == SB_LINEDOWN ? RW.scroll + row : c == SB_PAGEUP ? RW.scroll - (int)si.nPage : c == SB_PAGEDOWN ? RW.scroll + (int)si.nPage : c == SB_THUMBTRACK || c == SB_THUMBPOSITION ? si.nTrackPos : RW.scroll);
        return 0;
    }
    }
    return DefWindowProcW(h, m, w, l);
}
// "rows" is a list of { indent, faint, cells: [{ key, type, w, value, options, hint, tip, focus, quiet, hover }] }. A cell without "w" takes the space that is left.
void SetRows(const J& rows) {
    wstring had;
    DWORD from = 0, to = 0;
    HWND f = GetFocus();
    for (auto& c : RW.c) if (c.h == f) { had = c.key; if (c.type == L"text") SendMessageW(f, EM_GETSEL, (WPARAM)&from, (LPARAM)&to); }
    if (!RW.h) RW.h = CreateWindowExW(WS_EX_CONTROLPARENT, L"TandemRows", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_VSCROLL, 0, 0, 10, 10, pnl, nullptr, hInst, nullptr);
    RW.busy = true;
    SendMessageW(RW.h, WM_SETREDRAW, FALSE, 0);
    if (!had.empty()) SetFocus(RW.h);
    for (auto& c : RW.c) DestroyWindow(c.h);
    if (RW.tips) DestroyWindow(RW.tips);
    RW.c.clear(); RW.indent.clear(); RW.tipText.clear();
    RW.tips = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, 0, 0, 0, 0, RW.h, nullptr, hInst, nullptr);
    int id = 400;
    for (auto& row : rows.a) {
        for (auto& x : row[L"cells"].a) {
            RowCell c{ x[L"key"].str(), x[L"type"].str(L"text") };
            c.row = (int)RW.indent.size(); c.w = x[L"w"].i(); c.focus = x[L"focus"].b(); c.faint = row[L"faint"].b(); c.quiet = x[L"quiet"].b(); c.hover = x[L"hover"].b();
            bool area = c.type == L"area", text = c.type == L"text", choice = c.type == L"choice", check = c.type == L"check", label = c.type == L"label";
            wstring v = x[L"value"].str();
            DWORD st = WS_CHILD | WS_VISIBLE | (label ? SS_LEFTNOWORDWRAP | SS_NOPREFIX : WS_TABSTOP);
            st |= text ? ES_AUTOHSCROLL : area ? ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL | WS_VSCROLL : choice ? CBS_DROPDOWNLIST | WS_VSCROLL : check ? BS_AUTOCHECKBOX | BS_NOTIFY : label ? 0 : BS_NOTIFY;
            c.h = CreateWindowExW(0, text || area ? L"EDIT" : choice ? L"COMBOBOX" : label ? L"STATIC" : L"BUTTON", check || choice ? L"" : area ? Crlf(v).c_str() : v.c_str(), st, 0, 0, 10, 10, RW.h, (HMENU)(INT_PTR)id++, hInst, nullptr);
            SendMessageW(c.h, WM_SETFONT, (WPARAM)(area ? fMono : fUi), 0);
            if (check) SendMessageW(c.h, BM_SETCHECK, x[L"value"].b() ? BST_CHECKED : BST_UNCHECKED, 0);
            if (text) SendMessageW(c.h, EM_SETCUEBANNER, TRUE, (LPARAM)x[L"hint"].str().c_str());
            if (choice) {
                for (auto& s : x[L"options"].list()) SendMessageW(c.h, CB_ADDSTRING, 0, (LPARAM)s.c_str());
                SendMessageW(c.h, CB_SETCURSEL, std::max(0, (int)SendMessageW(c.h, CB_FINDSTRINGEXACT, -1, (LPARAM)v.c_str())), 0);
                Soften(c.h, c.faint);
            }
            if (wstring t = x[L"tip"].str(); !t.empty()) {
                RW.tipText.push_back(t);
                TOOLINFOW ti{ sizeof ti, TTF_IDISHWND | TTF_SUBCLASS, RW.h, (UINT_PTR)c.h };
                ti.lpszText = RW.tipText.back().data();
                SendMessageW(RW.tips, TTM_ADDTOOLW, 0, (LPARAM)&ti);
            }
            RW.c.push_back(c);
        }
        RW.indent.push_back(row[L"indent"].i());
    }
    ThemeRows();
    RW.busy = false;
    SendMessageW(RW.h, WM_SETREDRAW, TRUE, 0);
    bool asked = std::any_of(RW.c.begin(), RW.c.end(), [](auto& c) { return c.focus; });
    if (!asked) for (auto& c : RW.c) if (c.key == had && !had.empty()) { SetFocus(c.h); if (c.type == L"text") SendMessageW(c.h, EM_SETSEL, from, to); }
}
bool FocusRow() {
    for (auto& c : RW.c) if (c.focus) { c.focus = false; SetFocus(c.h); ShowCell(c.h); if (c.type == L"text") SendMessageW(c.h, EM_SETSEL, 0, -1); return true; }
    return false;
}
