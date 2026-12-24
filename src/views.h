// Long lists and colored code inside an addon's panel, such as the changes and the diff of the Git addon. Included by panel.h.
// They are drawn a line at a time, so a list can have many thousands of lines.
#pragma once
J Fail(const wstring& s);
J Host(const wstring& op, const J& a);
constexpr int VIEW_GAP = 7, VIEW_TICK = 24;
struct Tints { COLORREF add, del; };
Tints CodeTints() { return light ? Tints{ RGB(46, 160, 67), RGB(207, 58, 58) } : Tints{ RGB(70, 170, 95), RGB(214, 84, 84) }; }

PanelView* ViewByKey(ToolPanel& tp, const wstring& key) { for (auto& v : tp.views) if (v->key == key) return v.get(); return nullptr; }
PanelView* ViewAt(ToolPanel& tp, HWND h) { for (auto& v : tp.views) if (v->h == h) return v.get(); return nullptr; }
int ViewRowH(const PanelView& v) { return S(v.code ? 18 : 24); }
bool CanPick(const ViewRow& r) { return !r.head; }
vector<wstring> PickedIn(const PanelView& v) { vector<wstring> r; for (auto& x : v.r) if (x.sel) r.push_back(x.id); return r; }
// Tells the addon: what happened, in which view, the picked rows, and the row it happened to.
void TellView(ToolPanel& tp, const PanelView& v, const wchar_t* what, const vector<wstring>& ids, const J& more) {
    PostUI([id = tp.id, what = wstring(what), key = v.key, ids, more] {
        auto* t = ToolById(id);
        if (js && t && t->view) js->Call(t->view, J::Array().push(what).push(key).push(ToJ(ids)).push(more));
    });
}
void ViewBars(PanelView& v) {
    if (v.isLive) return;
    RECT r;
    GetClientRect(v.h, &r);
    int page = std::max(1, (int)r.bottom), all = v.pics.empty() ? (int)v.r.size() * ViewRowH(v) : 0;
    v.top = std::clamp(v.top, 0, std::max(0, all - page));
    SCROLLINFO si{ sizeof si, SIF_RANGE | SIF_PAGE | SIF_POS, 0, std::max(0, all - 1), (UINT)page, v.top };
    SetScrollInfo(v.h, SB_VERT, &si, TRUE);
    if (!v.code) return;
    GetClientRect(v.h, &r);
    int wide = v.pics.empty() ? v.wide : 0;
    v.left = std::clamp(v.left, 0, std::max(0, wide - (int)r.right));
    si = { sizeof si, SIF_RANGE | SIF_PAGE | SIF_POS, 0, std::max(0, wide - 1), (UINT)std::max(1, (int)r.right), v.left };
    SetScrollInfo(v.h, SB_HORZ, &si, TRUE);
}
void ScrollView(PanelView& v, int top) {
    int was = v.top;
    v.top = top;
    ViewBars(v);
    if (v.top != was) InvalidateRect(v.h, nullptr, FALSE);
}
void RevealRow(PanelView& v, int i) {
    RECT r;
    GetClientRect(v.h, &r);
    int h = ViewRowH(v), y = i * h;
    if (y < v.top) ScrollView(v, y); else if (y + h > v.top + r.bottom) ScrollView(v, y + h - r.bottom);
}
bool Ticks(const PanelView& v) { return std::any_of(v.r.begin(), v.r.end(), [](auto& r) { return r.tick >= 0; }); }
int FoldX(const PanelView& v, const ViewRow& r) { return S(8) + (v.ticks ? S(24) : 0) + r.indent * S(14); }  // where the arrow of a row is
int GutterW(const PanelView& v) { return (v.ticks ? S(VIEW_TICK) : 0) + (v.digits ? 2 * (v.digits * v.charW + S(8)) : 0); }

void DrawTick(HDC d, RECT c, int on, bool hot) {
    Round(d, c, S(3), on ? C::accent : C::field, on ? C::accent : hot ? C::text : C::dim);
    COLORREF ink = light ? RGB(255, 255, 255) : RGB(8, 10, 12);
    if (on == 1) Text(d, L"\uE73E", c, fTiny, ink, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (on == 2) Fill(d, { c.left + S(3), (c.top + c.bottom) / 2 - S(1), c.right - S(3), (c.top + c.bottom) / 2 + S(1) }, ink);
}
void PaintPictures(PanelView& v, HDC d, RECT r) {
    int n = (int)v.pics.size(), w = Width(r) / std::max(1, n);
    for (int i = 0; i < n; i++) {
        RECT q{ i * w + S(12), S(8), (i + 1) * w - S(12), S(28) };
        Text(d, v.pics[i].first, q, fUi, C::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        Entry e;
        e.name = Leaf(v.pics[i].second);
        WIN32_FILE_ATTRIBUTE_DATA a{};
        if (!GetFileAttributesExW(LongPath(v.pics[i].second).c_str(), GetFileExInfoStandard, &a)) continue;
        e.mt = a.ftLastWriteTime;
        int px = std::max(S(32), std::min<int>(w - S(24), r.bottom - S(44))) / 32 * 32;
        if (Thumb* t = GetThumb(v.pics[i].second, e, px)) DrawBmp(d, *t, i * w + (w - t->w) / 2, S(34) + (px - t->h) / 2);
    }
}
void PaintView(PanelView& v, HDC d, RECT r) {
    bool focus = GetFocus() == v.h;
    Fill(d, r, v.code ? C::field : C::bg);
    if (!v.pics.empty()) { PaintPictures(v, d, r); return; }
    if (v.r.empty()) { Text(d, v.empty, { S(16), S(14), r.right - S(16), r.bottom }, fUi, C::dim, DT_CENTER | DT_WORDBREAK); return; }
    int h = ViewRowH(v), gut = v.code ? GutterW(v) : 0;
    Tints tint = CodeTints();
    for (int i = v.top / h; i < (int)v.r.size() && i * h - v.top < r.bottom; i++) {
        ViewRow& x = v.r[i];
        RECT q{ 0, i * h - v.top, r.right, i * h - v.top + h };
        int mid = (q.top + q.bottom) / 2;
        if (v.code) {
            bool add = x.kind == L"add", del = x.kind == L"del", hunk = x.kind == L"hunk", note = x.kind == L"note" || x.kind == L"title";
            COLORREF base = add || del ? Mix(C::field, add ? tint.add : tint.del, x.tick == 0 ? .07 : .2) : hunk ? C::bar : C::field;
            if (base != C::field) Fill(d, q, base);
            if (x.sel) Fill(d, { gut, q.top, q.right, q.bottom }, focus ? C::sel : Mix(base, C::sel, .6));
            int tx = (note ? S(12) : gut + S(6)) - v.left;
            IntersectClipRect(d, note ? 0 : gut, q.top, q.right, q.bottom);
            COLORREF ink = hunk || x.kind == L"note" ? C::dim : x.tick == 0 ? C::dim : C::text;
            if (note) Text(d, x.text, { tx, q.top, tx + S(4000), q.bottom }, x.kind == L"title" ? fBold : fUi, x.color != CLR_INVALID ? Readable(x.color) : ink, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            else {
                int sign = v.charW * 2;
                if (add || del) Text(d, add ? L"+" : L"\u2212", { tx, q.top, tx + sign, q.bottom }, fMono, add ? tint.add : tint.del, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                if (x.m1 > x.m0 && x.m1 <= (int)x.text.size() && !x.sel) {  // the part of the line that changed
                    int a = TextW(d, x.text.substr(0, x.m0), fMono), b = TextW(d, x.text.substr(0, x.m1), fMono);
                    Fill(d, { tx + sign + a, q.top + S(1), tx + sign + b, q.bottom - S(1) }, Mix(C::field, add ? tint.add : tint.del, x.tick == 0 ? .18 : .45));
                }
                Text(d, x.text, { tx + sign, q.top, tx + sign + v.wide, q.bottom }, fMono, ink, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            }
            SelectClipRgn(d, nullptr);
            RECT t{ S(6), mid - S(6), S(18), mid + S(6) };  // a box for a whole part; its lines are quieter
            if (x.tick == 1 && !hunk && !(i == v.hot && v.hotTick)) Text(d, L"\uE73E", t, fGlyph, C::accent, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            else if (x.tick >= 0) DrawTick(d, t, x.tick, i == v.hot && v.hotTick);
            int nx = v.ticks ? S(VIEW_TICK) : 0, nw = v.digits * v.charW + S(8);
            if (v.digits && !note) for (int k = 0; k < 2; k++) if (int n = k ? x.b : x.a) Text(d, std::to_wstring(n), { nx + k * nw, q.top, nx + (k + 1) * nw - S(4), q.bottom }, fMono, C::dim, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            if (i == v.focus && focus) Frame(d, { gut, q.top, q.right, q.bottom }, C::accent);
            continue;
        }
        if (x.head) { Text(d, x.text, { S(10), q.top, q.right - S(8), q.bottom }, fSmall, C::accent); continue; }
        RECT box{ S(3), q.top, q.right - S(3), q.bottom };
        if (x.sel || i == v.hot || (focus && i == v.focus)) Round(d, box, S(4), x.sel ? focus ? C::sel : Mix(C::bg, C::sel, .7) : i == v.hot ? C::hot : C::bg, focus && i == v.focus ? C::accent : CLR_INVALID);
        int l = S(10), e = q.right - S(10);
        if (x.tick >= 0) { DrawTick(d, { l, mid - S(7), l + S(14), mid + S(7) }, x.tick, i == v.hot && v.hotTick); l += S(24); } else if (v.ticks) l += S(24);
        l += x.indent * S(14);
        if (x.fold >= 0) { if (x.fold < 2) Text(d, x.fold ? L"\uE70D" : L"\uE76C", { l - S(2), q.top, l + S(12), q.bottom }, fTiny, C::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE); l += S(16); }
        if (!x.icon.empty()) { Text(d, x.icon, { l, q.top, l + S(18), q.bottom }, IsGlyph(x.icon) ? fGlyph : fUi, x.color != CLR_INVALID ? Readable(x.color) : C::accent, DT_CENTER | DT_VCENTER | DT_SINGLELINE); l += S(24); }
        if (!x.side.empty()) {
            int w = std::min(TextW(d, x.side, fSmall), (e - l) / 2);
            Text(d, x.side, { e - w, q.top, e, q.bottom }, fSmall, x.sideColor != CLR_INVALID ? Readable(x.sideColor) : C::dim);
            e -= w + S(10);
        }
        if (!x.cells.empty()) {  // when there is little room the first columns give way, and the text keeps a third
            int gap = S(16), over = -(e - l) * 2 / 3, all = 0;
            vector<int> wide;
            for (int w : v.cols) over += w + gap;
            for (int w : v.cols) {
                int less = std::clamp(over, 0, w + gap);
                if (less && w + gap - less < S(48)) less = w + gap;
                over -= less;
                wide.push_back(w + gap - less);
                all += wide.back();
            }
            e -= all;
            for (size_t k = 0, c = 0; k < x.cells.size(); c += wide[k++])
                if (wide[k]) Text(d, x.cells[k].first, { e + (int)c + gap, q.top, e + (int)c + wide[k], q.bottom }, fSmall, x.cells[k].second != CLR_INVALID ? Readable(x.cells[k].second) : C::dim);
        }
        for (auto& g : x.tags) {  // branch and tag names beside a commit
            int w = std::min(TextW(d, g, fSmall) + S(12), std::max(0, (e - l) / 2));
            if (w < S(24)) break;
            RECT b{ l, mid - S(8), l + w, mid + S(8) };
            Round(d, b, S(8), C::line);
            Text(d, g, { b.left + S(6), b.top, b.right - S(4), b.bottom }, fSmall, C::hotText);
            l += w + S(5);
        }
        // A path keeps its file name in sight: the folder is gray and is the part that is shortened.
        size_t cut = v.paths ? x.text.find_last_of(L'/') : wstring::npos;
        COLORREF ink = x.color != CLR_INVALID && x.icon.empty() ? Readable(x.color) : x.faint ? C::dim : C::text;
        if (cut == wstring::npos) Text(d, x.text, { l, q.top, e, q.bottom }, x.bold ? fBold : fUi, ink);
        else {
            wstring dir = x.text.substr(0, cut + 1), leaf = x.text.substr(cut + 1);
            int lw = std::min(TextW(d, leaf, fUi), e - l), dw = std::min(TextW(d, dir, fUi), std::max(0, e - l - lw));
            Text(d, dir, { l, q.top, l + dw, q.bottom }, fUi, C::dim);
            Text(d, leaf, { l + dw, q.top, e, q.bottom }, fUi, ink);
        }
    }
}
// Picks a row, or the rows up to it, the way lists in Windows do.
void PickRow(ToolPanel& tp, PanelView& v, int i, bool shift, bool ctrl, bool quiet = false) {
    if (i < 0 || i >= (int)v.r.size()) return;
    auto was = PickedIn(v);
    if (!v.many) shift = ctrl = false;
    if (shift && v.anchor >= 0) { for (int k = 0; k < (int)v.r.size(); k++) v.r[k].sel = CanPick(v.r[k]) && k >= std::min(i, v.anchor) && k <= std::max(i, v.anchor); }
    else {
        if (!ctrl) for (auto& x : v.r) x.sel = false;
        if (CanPick(v.r[i])) v.r[i].sel = ctrl ? !v.r[i].sel : true;
        v.anchor = i;
    }
    v.focus = i;
    RevealRow(v, i);
    InvalidateRect(v.h, nullptr, FALSE);
    if (!quiet && PickedIn(v) != was) TellView(tp, v, L"pick", PickedIn(v), v.r[i].id);
}
void TellTicks(ToolPanel& tp, PanelView& v, const vector<int>& rows, bool on) {
    vector<wstring> ids;
    for (int k : rows) if (v.r[k].tick >= 0 && v.r[k].tick != (on ? 1 : 0)) { v.r[k].tick = on; ids.push_back(v.r[k].id); }
    InvalidateRect(v.h, nullptr, FALSE);
    if (!ids.empty()) TellView(tp, v, L"tick", ids, J(on));
}
// Asks the addon to open or close a row; it sends the rows again.
bool FoldRow(ToolPanel& tp, PanelView& v, int i, int open = -1) {
    if (i < 0 || i >= (int)v.r.size() || v.r[i].fold < 0 || v.r[i].fold > 1 || v.r[i].fold == open) return false;
    TellView(tp, v, L"fold", { v.r[i].id }, J(!v.r[i].fold));
    return true;
}
// Clicking a tick changes every picked row when the row is one of them.
void ClickTick(ToolPanel& tp, PanelView& v, int i) {
    if (i < 0 || i >= (int)v.r.size() || v.r[i].tick < 0) return;
    bool on = v.r[i].tick != 1;
    vector<int> rows;
    for (int k = 0; k < (int)v.r.size(); k++) if (k == i || (v.r[i].sel && v.r[k].sel)) rows.push_back(k);
    TellTicks(tp, v, rows, on);
}
wstring CopyRows(const PanelView& v) {
    wstring s;
    for (auto& x : v.r) if (x.sel) s += (s.empty() ? L"" : L"\r\n") + (x.copy.empty() ? x.text : x.copy);
    return s;
}
LRESULT CALLBACK ViewProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    ToolPanel* self = ToolAt(GetParent(h));
    PanelView* at = self ? ViewAt(*self, h) : nullptr;
    if (!at) return DefWindowProcW(h, m, w, l);
    ToolPanel& tp = *self;
    PanelView& v = *at;
    if (v.isLive) return LiveProc(tp, v, m, w, l);
    static int paint = -1;  // dragging down the ticks sets them all this way
    POINT q{ GET_X_LPARAM(l), GET_Y_LPARAM(l) };
    auto rowAt = [&](int y) { int i = (y + v.top) / ViewRowH(v); return y + v.top >= 0 && i < (int)v.r.size() && v.pics.empty() ? i : -1; };
    auto onTick = [&](int i, int x) { return i >= 0 && v.r[i].tick >= 0 && x < (v.code ? std::max(GutterW(v), S(VIEW_TICK)) : S(30)); };
    bool shift = GetKeyState(VK_SHIFT) < 0, ctrl = GetKeyState(VK_CONTROL) < 0;
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PRINTCLIENT: case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = m == WM_PAINT ? BeginPaint(h, &ps) : (HDC)w;
        Buffered(h, dc, [&](HDC d, RECT r) { PaintView(v, d, r); });
        if (m == WM_PAINT) EndPaint(h, &ps);
        return 0;
    }
    case WM_SIZE: ViewBars(v); InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_SETFOCUS: if (v.focus < 0 && !v.r.empty() && !v.code) { v.focus = 0; for (int i = 0; i < (int)v.r.size(); i++) if (v.r[i].sel || (i == 0 && v.r[0].head)) { v.focus = std::min(i + (v.r[i].head ? 1 : 0), (int)v.r.size() - 1); break; } } [[fallthrough]];
    case WM_KILLFOCUS: InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_GETDLGCODE: return DLGC_WANTARROWS | DLGC_WANTCHARS | (l && ((MSG*)l)->wParam == VK_RETURN ? DLGC_WANTMESSAGE : 0);
    case WM_LBUTTONDOWN: {
        SetFocus(h);
        int i = rowAt(q.y);
        if (i < 0) return 0;
        if (v.r[i].fold >= 0 && v.r[i].fold < 2 && q.x >= FoldX(v, v.r[i]) - S(4) && q.x < FoldX(v, v.r[i]) + S(16)) { FoldRow(tp, v, i); return 0; }
        SetCapture(h);
        if (onTick(i, q.x)) { ClickTick(tp, v, i); paint = v.r[i].tick; v.anchor = i; return 0; }
        PickRow(tp, v, i, shift, ctrl);
        return 0;
    }
    case WM_LBUTTONDBLCLK: { int i = rowAt(q.y); if (i >= 0 && !onTick(i, q.x)) TellView(tp, v, L"open", { v.r[i].id }, v.r[i].id); else if (i >= 0) ClickTick(tp, v, i); return 0; }
    case WM_LBUTTONUP: case WM_CAPTURECHANGED: paint = -1; if (GetCapture() == h && m == WM_LBUTTONUP) ReleaseCapture(); return 0;
    case WM_RBUTTONUP: {
        SetFocus(h);
        int i = rowAt(q.y);
        if (i >= 0 && !v.r[i].sel) PickRow(tp, v, i, false, false);
        TellView(tp, v, L"menu", PickedIn(v), i >= 0 ? J(v.r[i].id) : J());
        return 0;
    }
    case WM_MOUSEMOVE: {
        RECT r;
        GetClientRect(h, &r);
        int i = rowAt(q.y);
        bool t = onTick(i, q.x);
        if (GetCapture() == h && (w & MK_LBUTTON)) {
            if (q.y < 0) ScrollView(v, v.top - ViewRowH(v)); else if (q.y > r.bottom) ScrollView(v, v.top + ViewRowH(v));
            i = std::clamp((int)(q.y + v.top) / ViewRowH(v), 0, std::max(0, (int)v.r.size() - 1));
            if (paint >= 0 && i != v.anchor) { vector<int> rows; for (int k = std::min(i, v.anchor); k <= std::max(i, v.anchor); k++) if (!v.r[k].kind.empty() ? v.r[k].kind != L"hunk" : true) rows.push_back(k); TellTicks(tp, v, rows, paint != 0); }
            else if (paint < 0 && v.code && i != v.focus) PickRow(tp, v, i, true, false);
            return 0;
        }
        if (i != v.hot || t != v.hotTick) { v.hot = i; v.hotTick = t; InvalidateRect(h, nullptr, FALSE); }
        TRACKMOUSEEVENT te{ sizeof te, TME_LEAVE, h, 0 };
        TrackMouseEvent(&te);
        return 0;
    }
    case WM_MOUSELEAVE: v.hot = -1; v.hotTick = false; InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_MOUSEWHEEL:
        if (shift && v.code) { v.left -= GET_WHEEL_DELTA_WPARAM(w) * S(60) / WHEEL_DELTA; ViewBars(v); InvalidateRect(h, nullptr, FALSE); return 0; }
        ScrollView(v, v.top - GET_WHEEL_DELTA_WPARAM(w) * ViewRowH(v) * 3 / WHEEL_DELTA);
        [[fallthrough]];
    case WM_APP: {  // near the end: the addon may have more to show
        RECT r;
        GetClientRect(h, &r);
        if (v.more && v.top + r.bottom * 2 > (int)v.r.size() * ViewRowH(v)) { v.more = false; TellView(tp, v, L"more", {}); }
        return 0;
    }
    case WM_MOUSEHWHEEL: v.left += GET_WHEEL_DELTA_WPARAM(w) * S(60) / WHEEL_DELTA; ViewBars(v); InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_VSCROLL: case WM_HSCROLL: {
        int bar = m == WM_VSCROLL ? SB_VERT : SB_HORZ, c = LOWORD(w), step = bar == SB_VERT ? ViewRowH(v) : S(40);
        SCROLLINFO si{ sizeof si, SIF_ALL };
        GetScrollInfo(h, bar, &si);
        int to = c == SB_LINEUP ? si.nPos - step : c == SB_LINEDOWN ? si.nPos + step : c == SB_PAGEUP ? si.nPos - (int)si.nPage : c == SB_PAGEDOWN ? si.nPos + (int)si.nPage : c == SB_TOP ? 0 : c == SB_BOTTOM ? si.nMax : c == SB_THUMBTRACK || c == SB_THUMBPOSITION ? si.nTrackPos : si.nPos;
        if (bar == SB_VERT) { ScrollView(v, to); SendMessageW(h, WM_APP, 0, 0); } else { v.left = to; ViewBars(v); InvalidateRect(h, nullptr, FALSE); }
        return 0;
    }
    case WM_KEYDOWN: {
        RECT r;
        GetClientRect(h, &r);
        int n = (int)v.r.size(), page = std::max(1, (int)r.bottom / ViewRowH(v) - 1), to = v.focus;
        if (!n) return 0;
        switch (w) {
        case VK_UP: to--; break;
        case VK_DOWN: to++; break;
        case VK_PRIOR: to -= page; break;
        case VK_NEXT: to += page; break;
        case VK_HOME: to = 0; break;
        case VK_END: to = n - 1; break;
        case VK_LEFT: case VK_RIGHT: if (v.code) { v.left += w == VK_LEFT ? -S(40) : S(40); ViewBars(v); InvalidateRect(h, nullptr, FALSE); return 0; }
            if (v.focus < 0 || FoldRow(tp, v, v.focus, w == VK_RIGHT) || w == VK_RIGHT) return 0;
            for (int i = v.focus; i-- > 0 && !v.r[i].head;) if (v.r[i].indent < v.r[v.focus].indent) { PickRow(tp, v, i, false, false); break; }  // to the row it is in
            return 0;
        case VK_SPACE: if (v.focus >= 0) ClickTick(tp, v, v.focus); return 0;
        case VK_RETURN: if (v.focus >= 0) TellView(tp, v, L"open", PickedIn(v), v.r[v.focus].id); return 0;
        case VK_DELETE: if (!PickedIn(v).empty()) TellView(tp, v, L"delete", PickedIn(v)); return 0;
        case VK_APPS: case VK_F10: if (w == VK_APPS || shift) TellView(tp, v, L"menu", PickedIn(v), v.focus >= 0 ? J(v.r[v.focus].id) : J()); return 0;
        case 'A': if (ctrl && v.many) { for (auto& x : v.r) x.sel = CanPick(x); InvalidateRect(h, nullptr, FALSE); TellView(tp, v, L"pick", PickedIn(v)); } return 0;
        case 'C': if (ctrl) if (wstring s = CopyRows(v); !s.empty()) { Host(L"clip.set", J::Array().push(s)); Toast(L"Copied"); } return 0;
        default: return 0;
        }
        int way = to >= v.focus ? 1 : -1;
        to = std::clamp(to, 0, n - 1);
        while (v.r[to].head && to + way >= 0 && to + way < n) to += way;
        if (!v.r[to].head) PickRow(tp, v, to, shift, false);
        SendMessageW(h, WM_APP, 0, 0);
        return 0;
    }
    }
    return DefWindowProcW(h, m, w, l);
}
// { rows: [{ id, text, side, sideColor, icon, color, tags, indent, fold (true, false or "none"), cells: [text or [text, color]], tick, head, bold, faint, kind, a, b, mark: [from, to], copy }], pick: [ids], top, empty, pictures: [[label, path]], more }
void FillView(PanelView& v, const J& o) {
    if (o[L"empty"].t == J::Str) v.empty = o[L"empty"].s;
    if (o[L"more"].t != J::Null) v.more = o[L"more"].b();
    v.pics.clear();
    for (auto& x : o[L"pictures"].a) v.pics.push_back({ x.at(0).str(), x.at(1).str() });
    if (o[L"rows"].t == J::Arr) {
        std::unordered_set<wstring> had;
        wstring foc = v.focus >= 0 && v.focus < (int)v.r.size() ? v.r[v.focus].id : L"";
        for (auto& id : PickedIn(v)) had.insert(id);
        v.r.clear();
        v.focus = v.anchor = v.hot = -1;
        v.digits = v.ticks = 0;
        int big = 0;
        size_t longest = 0;
        for (auto& x : o[L"rows"].a) {
            ViewRow r;
            for (auto& p : x.o) {  // one pass: a long diff has many rows
                const wstring& k = p.first;
                const J& q = p.second;
                if (k == L"id") r.id = q.str(); else if (k == L"text") r.text = q.str(); else if (k == L"side") r.side = q.str(); else if (k == L"icon") r.icon = q.str(); else if (k == L"kind") r.kind = q.str(); else if (k == L"copy") r.copy = q.str();
                else if (k == L"color") r.color = ParseColor(q.str()); else if (k == L"sideColor") r.sideColor = ParseColor(q.str());
                else if (k == L"tick") r.tick = q.t == J::Null ? -1 : q.i(); else if (k == L"head") r.head = q.b(); else if (k == L"bold") r.bold = q.b(); else if (k == L"faint") r.faint = q.b();
                else if (k == L"indent") r.indent = std::clamp(q.i(), 0, 30); else if (k == L"fold") r.fold = q.t == J::Bool ? q.b() : q.t == J::Str ? 2 : -1;
                else if (k == L"a") r.a = q.i(); else if (k == L"b") r.b = q.i(); else if (k == L"mark") { r.m0 = q.at(0).i(); r.m1 = q.at(1).i(); } else if (k == L"tags") r.tags = q.list();
                else if (k == L"cells") for (auto& c : q.a) r.cells.push_back({ c.t == J::Arr ? c.at(0).str() : c.str(), c.t == J::Arr ? ParseColor(c.at(1).str()) : CLR_INVALID });
            }
            r.sel = !r.id.empty() && !r.head && had.count(r.id);
            if (!foc.empty() && r.id == foc) v.focus = v.anchor = (int)v.r.size();
            if (r.tick >= 0) v.ticks = 1;
            big = std::max({ big, r.a, r.b });
            longest = std::max(longest, r.text.size());
            v.r.push_back(std::move(r));
        }
        for (int n = big; n; n /= 10) v.digits++;
        v.cols.clear();
        if (std::any_of(v.r.begin(), v.r.end(), [](auto& r) { return !r.cells.empty(); })) {
            HDC dc = GetDC(v.h);
            for (auto& r : v.r) for (size_t k = 0; k < r.cells.size(); k++) { if (k >= v.cols.size()) v.cols.push_back(0); v.cols[k] = std::max(v.cols[k], std::min(TextW(dc, r.cells[k].first, fSmall) + S(2), S(150))); }
            ReleaseDC(v.h, dc);
        }
        if (v.digits) v.digits = std::max(v.digits, 3);
        if (v.code) {
            HDC dc = GetDC(v.h);
            v.charW = TextW(dc, L"0", fMono);
            v.wide = 0;
            for (auto& r : v.r) if (r.text.size() * 2 >= longest) v.wide = std::max(v.wide, TextW(dc, r.text, fMono));  // wide letters make a shorter line the longest
            ReleaseDC(v.h, dc);
            v.wide += GutterW(v) + v.charW * 4;
        }
        if (o[L"top"].b()) v.top = v.left = 0;
    }
    if (o[L"pick"].t == J::Arr) {
        auto want = o[L"pick"].list();
        std::unordered_set<wstring> ids(want.begin(), want.end());
        int first = -1;
        for (int i = 0; i < (int)v.r.size(); i++) { v.r[i].sel = !v.r[i].head && ids.count(v.r[i].id); if (v.r[i].sel && first < 0) first = i; }
        if (first >= 0 && !(v.focus >= 0 && v.focus < (int)v.r.size() && v.r[v.focus].sel)) { v.focus = v.anchor = first; RevealRow(v, first); }
    }
    ViewBars(v);
    InvalidateRect(v.h, nullptr, FALSE);
    if (v.more) PostMessageW(v.h, WM_APP, 0, 0);
}
void ViewsRedraw() { for (auto& t : tools) for (auto& v : t->views) if (!v->pics.empty()) InvalidateRect(v->h, nullptr, FALSE); }

// ---------- placing ----------
// Buttons and fields can sit in the panel's top line, or in a column above or under one of its views.
bool Shown(HWND h) { return GetWindowLongW(h, GWL_STYLE) & WS_VISIBLE; }
int FieldTall(const PanelField& f) { return f.type == L"area" ? 74 : f.type == L"check" ? 24 : 32; }
int GlyphPart(const wstring& s, bool end) { return s.size() > 1 && s[end ? s.size() - 1 : 0] >= 0xE700 && s[end ? s.size() - 1 : 0] < 0xF900 ? 1 : 0; }
void PlaceViews(ToolPanel& tp, RECT r) {
    auto at = [](HWND h, int x, int y, int w, int t) { SetWindowPos(h, nullptr, x, y, std::max(1, w), std::max(1, t), SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS); };
    HDC dc = GetDC(tp.h);
    int x = S(6), right = r.right - S(6);
    for (auto& f : tp.f) { f.box = {}; for (HWND h : { f.h, f.label, f.more }) if (h) ShowWindow(h, f.away || (h == f.label && f.type != L"check") ? SW_HIDE : SW_SHOWNA); }
    for (int pass = 0; pass < 2; pass++) for (size_t n = 0; n < tp.f.size(); n++) {
        auto& f = tp.f[pass ? tp.f.size() - 1 - n : n];
        if (f.away || f.at != (pass ? L"right" : L"left")) continue;
        wstring s = WinText(f.h);
        int w = s.size() == 1 ? S(28) : TextW(dc, s, fUi) + S(22) + (GlyphPart(s, false) + GlyphPart(s, true)) * S(6);
        if (pass) { right -= w; at(f.h, right, S(5), w, S(26)); right -= S(4); } else { at(f.h, x, S(5), w, S(26)); x += w + S(4); }
    }
    ReleaseDC(tp.h, dc);
    tp.say = { x + S(8), 0, right - S(6), S(PANEL_TOP) };
    double all = 0;
    int n = 0;
    for (auto& v : tp.views) if (!v->away) { all += v->share; n++; }
    int room = r.right - (n - 1) * S(VIEW_GAP), left = 0, top = S(PANEL_TOP) + 1, seen = 0;
    double sum = 0;
    for (auto& v : tp.views) {
        ShowWindow(v->h, v->away ? SW_HIDE : SW_SHOWNA);
        if (v->away) { v->box = {}; continue; }
        sum += v->share;
        int end = ++seen == n ? r.right : (int)(room * sum / all) + (seen - 1) * S(VIEW_GAP);
        v->box = { left, top, end, r.bottom };
        int a = top, b = r.bottom;
        auto put = [&](PanelField& f, int y, int h) {
            RECT q{ left + S(8), y + S(3), end - S(8), y + h - S(3) };
            if (f.type == L"check") { int m = (q.top + q.bottom) / 2; at(f.h, q.left, m - S(8), S(16), S(16)); at(f.label, q.left + S(22), m - S(9), Width(q) - S(22), S(20)); }
            else if (f.type == L"button") at(f.h, q.left, q.top, Width(q), Height(q));
            else if (f.type == L"choice") at(f.h, q.left, q.top, Width(q), S(240));
            else { f.box = q; int in = f.type == L"area" ? S(5) : (Height(q) - S(17)) / 2; at(f.h, q.left + S(7), q.top + in, Width(q) - S(9), Height(q) - 2 * in); if (f.type == L"area") FitBar(f.h); }
        };
        int under = 0;
        for (auto& f : tp.f) if (!f.away && f.at == L"under:" + v->key) under += S(FieldTall(f));
        for (auto& f : tp.f) if (!f.away && f.at == L"over:" + v->key) { put(f, a, S(FieldTall(f))); a += S(FieldTall(f)); }
        if (under) under += S(4);
        b = std::max(a + S(24), b - under);
        int y = b + S(3);
        for (auto& f : tp.f) if (!f.away && f.at == L"under:" + v->key) { put(f, y, S(FieldTall(f))); y += S(FieldTall(f)); }
        at(v->h, left, a, end - left, b - a);
        ViewBars(*v);
        left = end + S(VIEW_GAP);
    }
    ShowWindow(tp.pre, SW_HIDE);
    InvalidateRect(tp.h, nullptr, TRUE);
}
// The edge between two views, which can be dragged: the position of the view left of it, or -1.
int ViewEdge(const ToolPanel& tp, POINT q) {
    for (int i = 0; i + 1 < (int)tp.views.size(); i++) { auto& v = *tp.views[i]; if (!v.away && v.box.right > 0 && q.y > v.box.top && q.x >= v.box.right - S(1) && q.x <= v.box.right + S(VIEW_GAP)) for (size_t k = i + 1; k < tp.views.size(); k++) if (!tp.views[k]->away) return i; }
    return -1;
}
void DragViewEdge(ToolPanel& tp, int i, int x) {
    int k = i + 1;
    while (k < (int)tp.views.size() && tp.views[k]->away) k++;
    if (k >= (int)tp.views.size()) return;
    auto &a = *tp.views[i], &b = *tp.views[k];
    double both = a.share + b.share, part = std::clamp((double)(x - a.box.left) / std::max(1L, b.box.right - a.box.left), .12, .88);
    a.share = both * part;
    b.share = both - a.share;
    RECT r;
    GetClientRect(tp.h, &r);
    PlaceViews(tp, r);
}
// Boxes in a panel with views: a hint in the taller ones, which Windows only does for single lines, and Ctrl+Enter.
LRESULT CALLBACK SoftBox(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    ToolPanel* tp = ToolAt(GetParent(h));
    if ((m == WM_KEYDOWN || m == WM_CHAR) && GetKeyState(VK_CONTROL) < 0 && (w == VK_RETURN || w == L'\n')) {
        if (m == WM_KEYDOWN && tp) PostUI([id = tp->id] { auto* t = ToolById(id); if (js && t) js->Call(t->cell, J::Array().push(L"enter").push(J())); });
        return 0;
    }
    if (m == WM_GETDLGCODE && l && ((MSG*)l)->wParam == VK_RETURN && GetKeyState(VK_CONTROL) < 0) return DLGC_WANTMESSAGE | DefSubclassProc(h, m, w, 0);
    LRESULT r = DefSubclassProc(h, m, w, l);
    if ((m == WM_PAINT || m == WM_PRINTCLIENT) && tp && !GetWindowTextLengthW(h)) for (auto& f : tp->f) if (f.h == h && f.type == L"area" && !f.hint.empty()) {
        HDC dc = m == WM_PAINT ? GetDC(h) : (HDC)w;
        RECT q;
        GetClientRect(h, &q);
        Text(dc, f.hint, q, fUi, C::dim, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
        if (m == WM_PAINT) ReleaseDC(h, dc);
    }
    if (m == WM_KEYUP || m == WM_CHAR) if (GetWindowTextLengthW(h) < 2) InvalidateRect(h, nullptr, TRUE);
    return r;
}
