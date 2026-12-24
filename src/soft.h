// How buttons, tick boxes and lists look in the panels. Windows still runs them; only the drawing is ours. Included by panel.h.
#pragma once
bool Hovered(HWND h) { POINT p; GetCursorPos(&p); return WindowFromPoint(p) == h; }
// Answers NM_CUSTOMDRAW for a button. "main" is the one Enter presses; "quiet" has no box until pointed at, and "away" leaves its place empty.
LRESULT DrawSoft(const NMCUSTOMDRAW& n, bool main, bool quiet, bool away = false, bool on = false, bool plain = false) {
    if (n.dwDrawStage != CDDS_PREPAINT) return CDRF_DODEFAULT;
    HWND h = n.hdr.hwndFrom;
    RECT r;
    GetClientRect(h, &r);
    bool hot = n.uItemState & CDIS_HOT, down = n.uItemState & CDIS_SELECTED, focus = GetFocus() == h, off = !IsWindowEnabled(h);
    LONG kind = GetWindowLongW(h, GWL_STYLE) & BS_TYPEMASK;
    Fill(n.hdc, r, C::bar);
    if (away && !hot) return CDRF_SKIPDEFAULT;
    if (kind == BS_AUTOCHECKBOX) {
        bool on = SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED;
        Round(n.hdc, r, S(4), on ? hot ? C::hotText : C::accent : hot ? C::hot : C::field, focus ? C::hotText : on ? C::accent : hot ? C::dim : C::thumb);
        if (on) Text(n.hdc, L"\uE73E", r, fGlyph, light ? RGB(255, 255, 255) : RGB(8, 10, 12), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return CDRF_SKIPDEFAULT;
    }
    wstring s = WinText(h);
    bool glyph = s.size() == 1 && s[0] >= 0xE700 && s[0] < 0xF900;
    quiet |= glyph;
    COLORREF body = main ? down ? Mix(C::accent, C::bar, .25) : hot ? C::hotText : C::accent : down ? C::line : hot ? Mix(C::hot, C::line, .6) : on ? C::sel : quiet ? CLR_INVALID : C::hot;
    Round(n.hdc, r, S(6), body, focus ? main ? C::text : C::accent : CLR_INVALID);
    COLORREF ink = off ? C::dim : main ? light ? RGB(255, 255, 255) : C::field : on ? C::hotText : quiet && !hot ? glyph || plain ? C::dim : C::accent : C::text;
    // A symbol at either end of the text comes from another font.
    auto sym = [&](size_t i) { return s.size() > 1 && s[i] >= 0xE700 && s[i] < 0xF900; };
    if (s.size() > 1 && (sym(0) || sym(s.size() - 1))) {
        bool a = sym(0), b = sym(s.size() - 1);
        wstring mid = Trim(s.substr(a, s.size() - a - b));
        int w = TextW(n.hdc, mid, fUi), all = w + (a + b) * S(18), x = std::max<int>(r.left + S(6), (r.left + r.right - all) / 2);
        if (a) { Text(n.hdc, s.substr(0, 1), { x, r.top, x + S(14), r.bottom }, fGlyph, ink, DT_CENTER | DT_VCENTER | DT_SINGLELINE); x += S(18); }
        Text(n.hdc, mid, { x, r.top, std::min<int>(x + w + 1, r.right - (b ? S(20) : S(4))), r.bottom }, fUi, ink);
        if (b) Text(n.hdc, s.substr(s.size() - 1), { std::min<int>(x + w + S(4), r.right - S(18)), r.top, std::min<int>(x + w + S(18), r.right - S(4)), r.bottom }, fTiny, ink, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return CDRF_SKIPDEFAULT;
    }
    Text(n.hdc, s, r, glyph ? fGlyph : fUi, ink, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    return CDRF_SKIPDEFAULT;
}
LRESULT CALLBACK SoftList(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR faint) {
    auto draw = [&](HDC dc) {
        Buffered(h, dc, [&](HDC d, RECT r) {
            bool open = SendMessageW(h, CB_GETDROPPEDSTATE, 0, 0), hot = Hovered(h) || open;
            Fill(d, r, C::bar);
            Round(d, r, S(6), hot ? Mix(C::hot, C::line, .6) : C::hot, GetFocus() == h || open ? C::accent : CLR_INVALID);
            int i = (int)SendMessageW(h, CB_GETCURSEL, 0, 0), n = i < 0 ? 0 : (int)SendMessageW(h, CB_GETLBTEXTLEN, i, 0);
            wstring s(std::max(n, 0) + 1, 0);
            if (i >= 0) SendMessageW(h, CB_GETLBTEXT, i, (LPARAM)s.data());
            s.pop_back();
            Text(d, s, { r.left + S(9), r.top, r.right - S(22), r.bottom }, fUi, faint ? C::dim : C::text);
            Text(d, L"\uE70D", { r.right - S(22), r.top + S(1), r.right - S(6), r.bottom }, fTiny, C::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        });
    };
    if (m == WM_PAINT) { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); draw(dc); EndPaint(h, &ps); return 0; }
    if (m == WM_PRINTCLIENT) { draw((HDC)w); return 0; }
    if (m == WM_ERASEBKGND) return 1;
    // Turning the wheel over a closed list scrolls the panel instead of changing the choice.
    if (m == WM_MOUSEWHEEL && !SendMessageW(h, CB_GETDROPPEDSTATE, 0, 0)) return SendMessageW(GetParent(h), m, w, l);
    LRESULT r = DefSubclassProc(h, m, w, l);
    if (m == WM_SETFOCUS || m == WM_KILLFOCUS || m == WM_COMMAND || m == WM_KEYDOWN || m == WM_CHAR || m == WM_LBUTTONDOWN || m == WM_LBUTTONUP || m == WM_MOUSELEAVE || m == WM_CAPTURECHANGED || m == CB_SETCURSEL || m == CB_SHOWDROPDOWN || m == WM_ENABLE) InvalidateRect(h, nullptr, FALSE);
    return r;
}
void Soften(HWND list, bool faint = false) {  // after its lines are in
    SendMessageW(list, CB_SETITEMHEIGHT, (WPARAM)-1, S(18));
    SendMessageW(list, CB_SETITEMHEIGHT, 0, S(21));
    SendMessageW(list, CB_SETMINVISIBLE, 20, 0);
    HDC dc = GetDC(list);
    int wide = 0;
    for (int i = (int)SendMessageW(list, CB_GETCOUNT, 0, 0) - 1; i >= 0; i--) { wstring s(SendMessageW(list, CB_GETLBTEXTLEN, i, 0) + 1, 0); SendMessageW(list, CB_GETLBTEXT, i, (LPARAM)s.data()); s.pop_back(); wide = std::max(wide, TextW(dc, s, fUi)); }
    ReleaseDC(list, dc);
    SendMessageW(list, CB_SETDROPPEDWIDTH, wide + S(34), 0);
    SetWindowSubclass(list, SoftList, 1, faint);
}
