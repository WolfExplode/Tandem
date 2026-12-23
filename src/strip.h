// The tab strip: tabs, and groups of them that work as they do in a browser.
#pragma once
constexpr std::pair<const wchar_t*, COLORREF> kColors[] = { { L"Blue", RGB(88, 146, 222) }, { L"Red", RGB(222, 98, 96) }, { L"Yellow", RGB(222, 190, 84) }, { L"Green", RGB(104, 184, 110) }, { L"Pink", RGB(226, 120, 178) }, { L"Purple", RGB(166, 130, 226) }, { L"Cyan", RGB(84, 184, 200) }, { L"Orange", RGB(230, 150, 76) }, { L"Grey", RGB(150, 158, 170) } };

TabGroup* GroupBy(int id) { for (auto& g : tabGroups) if (id && g.id == id) return &g; return nullptr; }
bool TabHidden(const Tab& t) { auto g = GroupBy(t.group); return g && g->shut; }
int GroupSize(const Pane& p, int id) { return (int)std::count_if(p.tabs.begin(), p.tabs.end(), [&](auto& t) { return t->group == id; }); }
int GroupStart(const Pane& p, int id) { for (int i = 0; i < (int)p.tabs.size(); i++) if (p.tabs[i]->group == id) return i; return -1; }
int FreeGroupId() { int n = 1; for (auto& g : tabGroups) n = std::max(n, g.id + 1); return n; }
COLORREF FreeColor() { for (auto& c : kColors) if (std::none_of(tabGroups.begin(), tabGroups.end(), [&](auto& g) { return g.color == c.second; })) return c.second; return kColors[tabGroups.size() % std::size(kColors)].second; }
// Runs something that moves tabs about, keeping the same one on show.
template <class F> void Reorder(Pane& p, F f) {
    Tab* now = p.tabs.empty() ? nullptr : p.tabs[std::clamp(p.cur, 0, (int)p.tabs.size() - 1)].get();
    f();
    for (int i = 0; i < (int)p.tabs.size(); i++) if (p.tabs[i].get() == now) p.cur = i;
}
// Keeps the rules: a group lives in one pane, its tabs side by side, and goes when its last tab does.
void TidyGroups() {
    for (auto& t : P[1].tabs) if (t->group && GroupStart(P[0], t->group) >= 0 && GroupBy(t->group)) {
        TabGroup g = *GroupBy(t->group);
        int old = g.id;
        g.id = FreeGroupId();
        tabGroups.push_back(g);
        for (auto& x : P[1].tabs) if (x->group == old) x->group = g.id;
    }
    for (auto& p : P) Reorder(p, [&] {
        for (int i = 0; i < (int)p.tabs.size(); i++) {
            int g = p.tabs[i]->group;
            if (!g) continue;
            if (!GroupBy(g)) { p.tabs[i]->group = 0; continue; }
            int at = i + 1;
            for (int j = i + 1; j < (int)p.tabs.size(); j++) if (p.tabs[j]->group == g) { std::rotate(p.tabs.begin() + at, p.tabs.begin() + j, p.tabs.begin() + j + 1); at++; }
            i = at - 1;
        }
    });
    std::erase_if(tabGroups, [](const TabGroup& g) { return !GroupSize(P[0], g.id) && !GroupSize(P[1], g.id); });
    for (auto& p : P) if (!p.tabs.empty() && p.cur < (int)p.tabs.size()) if (auto g = GroupBy(p.t().group)) g->shut = false;
}
// The nearest tab that isn't folded away, looking right first.
int NearestTab(const Pane& p, int i, int notIn = 0) {
    int n = (int)p.tabs.size();
    auto ok = [&](int k) { return !TabHidden(*p.tabs[k]) && (!notIn || p.tabs[k]->group != notIn); };
    for (int k = i; k < n; k++) if (ok(k)) return k;
    for (int k = std::min(i, n) - 1; k >= 0; k--) if (ok(k)) return k;
    return -1;
}
void NextTab(Pane& p, int by) { int n = (int)p.tabs.size(), i = p.cur; do i = (i + by + n) % n; while (i != p.cur && TabHidden(*p.tabs[i])); SetTab(p, i); }
void FoldGroup(int pi, int id, bool shut) {
    Pane& p = P[pi];
    if (!GroupBy(id)) return;
    if (shut && p.t().group == id) {  // the tab on show can't be folded away, so another one takes over
        int k = NearestTab(p, p.cur, id);
        if (k >= 0) SetTab(p, k);
        else { auto t = std::make_unique<Tab>(); t->path = t->deep = p.t().path; ApplyView(*t); p.tabs.push_back(std::move(t)); SetTab(p, (int)p.tabs.size() - 1); }
    }
    GroupBy(id)->shut = shut;
    Redraw();
    SaveSoon();
}
vector<int> Picked(Pane& p, int k) {  // the tabs a command on tab k is about
    vector<int> r;
    if (p.tabs[k]->picked) for (int i = 0; i < (int)p.tabs.size(); i++) if (p.tabs[i]->picked) r.push_back(i);
    if (r.empty()) r.push_back(k);
    return r;
}
void Unpick() { for (auto& p : P) for (auto& t : p.tabs) t->picked = t->pickFrom = false; }
void PickTab(Pane& p, int k) {  // Ctrl+click: adds or takes away one tab
    if (std::none_of(p.tabs.begin(), p.tabs.end(), [](auto& t) { return t->picked; })) p.t().picked = true;
    p.tabs[k]->picked = !p.tabs[k]->picked;
    for (auto& t : p.tabs) t->pickFrom = false;
    p.tabs[k]->pickFrom = true;
    Redraw();
}
void PickTabsTo(Pane& p, int k) {  // Shift+click: every tab from where the selection starts to this one, except those folded away
    int from = p.cur;
    for (int i = 0; i < (int)p.tabs.size(); i++) if (p.tabs[i]->pickFrom) from = i;
    Unpick();
    p.tabs[from]->pickFrom = true;
    for (int i = std::min(from, k); i <= std::max(from, k); i++) p.tabs[i]->picked = !TabHidden(*p.tabs[i]);
    Redraw();
}
void AddToGroup(Pane& p, const vector<int>& tabs, int id) {
    Reorder(p, [&] {
        vector<std::unique_ptr<Tab>> take;
        for (int i = (int)tabs.size() - 1; i >= 0; i--) if (p.tabs[tabs[i]]->group != id) { take.insert(take.begin(), std::move(p.tabs[tabs[i]])); p.tabs.erase(p.tabs.begin() + tabs[i]); }
        int at = GroupStart(p, id);
        at = at < 0 ? std::min(tabs[0], (int)p.tabs.size()) : at + GroupSize(p, id);
        while (GroupStart(p, id) < 0 && at > 0 && at < (int)p.tabs.size() && p.tabs[at]->group && p.tabs[at]->group == p.tabs[at - 1]->group) at++;  // never inside another group
        for (auto& t : take) { t->group = id; p.tabs.insert(p.tabs.begin() + at++, std::move(t)); }
    });
    Unpick();
    TidyGroups();
    Redraw();
    SaveSoon();
}
int NewGroup(Pane& p, const vector<int>& tabs, const wstring& name, COLORREF color = CLR_INVALID) {
    int id = FreeGroupId();
    tabGroups.push_back({ id, name, color == CLR_INVALID ? FreeColor() : color });
    AddToGroup(p, tabs, id);
    return id;
}
void LeaveGroup(Pane& p, const vector<int>& tabs) {
    Reorder(p, [&] {
        for (int i = (int)tabs.size() - 1; i >= 0; i--) {
            int k = tabs[i], g = p.tabs[k]->group;
            if (!g) continue;
            int end = GroupStart(p, g) + GroupSize(p, g);
            p.tabs[k]->group = 0;
            std::rotate(p.tabs.begin() + k, p.tabs.begin() + k + 1, p.tabs.begin() + end);
        }
    });
    Unpick();
    TidyGroups();
    Redraw();
    SaveSoon();
}
void CloseTabs(Pane& p, const std::function<bool(int)>& which) {
    if (std::none_of(p.tabs.begin(), p.tabs.end(), [&](auto& t) { return !which((int)(&t - &p.tabs[0])) || t->lock; })) {  // something has to stay open
        auto t = std::make_unique<Tab>();
        t->path = t->deep = p.t().path;
        ApplyView(*t);
        p.tabs.push_back(std::move(t));
    }
    int cur = p.cur, n = (int)p.tabs.size();
    vector<int> gone;
    for (int j = 0; j < n; j++) if (which(j) && !p.tabs[j]->lock) gone.push_back(j);
    for (int i = (int)gone.size() - 1; i >= 0; i--) {
        int j = gone[i];
        *p.tabs[j]->stop = true;
        p.closedTabs.push_back(TabJ(*p.tabs[j]));
        p.tabs.erase(p.tabs.begin() + j);
        if (cur > j) cur--;
    }
    TidyGroups();
    int k = NearestTab(p, std::min(cur, (int)p.tabs.size() - 1));
    SetTab(p, std::max(0, k));
    SaveSoon();
}
void MoveGroup(int from, int id, int dest, int to) {
    Pane &a = P[from], &b = P[dest];
    EndEdit(true);
    int s = GroupStart(a, id), n = GroupSize(a, id);
    if (s < 0) return;
    if (from == dest) { Reorder(a, [&] { if (to < s) std::rotate(a.tabs.begin() + to, a.tabs.begin() + s, a.tabs.begin() + s + n); else if (to > s + n) std::rotate(a.tabs.begin() + s, a.tabs.begin() + s + n, a.tabs.begin() + to); }); Redraw(); return; }
    bool had = a.t().group == id;
    int cur = had ? a.cur - s : 0;
    vector<std::unique_ptr<Tab>> take(std::make_move_iterator(a.tabs.begin() + s), std::make_move_iterator(a.tabs.begin() + s + n));
    a.tabs.erase(a.tabs.begin() + s, a.tabs.begin() + s + n);
    if (a.tabs.empty()) { auto t = std::make_unique<Tab>(); t->path = t->deep = take[0]->path; ApplyView(*t); a.tabs.push_back(std::move(t)); }
    a.cur = std::clamp(had ? s : a.cur > s ? a.cur - n : a.cur, 0, (int)a.tabs.size() - 1);
    to = std::clamp(to, 0, (int)b.tabs.size());
    b.tabs.insert(b.tabs.begin() + to, std::make_move_iterator(take.begin()), std::make_move_iterator(take.end()));
    if (int k = NearestTab(a, a.cur); k >= 0) a.cur = k;
    SetTab(a, a.cur);
    act = dest;
    SetTab(b, to + cur);
    SaveSoon();
}

// ---------- where things are ----------
// "skip" leaves out one tab (its group keeps its label) and "skipGroup" a whole group, to see where a drag would land.
vector<Slot> StripSlots(HDC dc, const Pane& p, int skip = -1, int skipGroup = 0) {
    vector<Slot> r;
    int n = 0, chips = 0, last = 0;
    auto chipW = [&](const TabGroup& g) { return g.name.empty() ? S(18) : std::min(TextW(dc, g.name, fSmall) + S(16), S(150)); };
    for (auto& t : p.tabs) { if (t->group != last && t->group) if (auto g = GroupBy(t->group)) chips += chipW(*g) + S(8); last = t->group; n += !TabHidden(*t); }
    int avail = Width(p.tabsR) - S(56) - chips, x = p.tabsR.left, top = p.tabsR.top, bottom = p.tabsR.bottom;
    last = 0;
    for (int k = 0; k < (int)p.tabs.size(); k++) {
        const Tab& t = *p.tabs[k];
        if (skipGroup && t.group == skipGroup) continue;
        auto g = GroupBy(t.group);
        if (g && t.group != last) { int w = chipW(*g); r.push_back({ { x + S(4), top + S(7), x + S(4) + w, bottom - S(6) }, -1, g->id }); x += w + S(8); }
        last = t.group;
        if ((g && g->shut) || k == skip) continue;
        int w = std::max(S(26), std::min(std::min(TextW(dc, Title(t), fUi) + S(56), S(200)), avail / std::max(1, n)));
        r.push_back({ { x, top + S(2), x + w, bottom }, k, t.group });
        x += w;
    }
    return r;
}
struct Landing { int to = 0, group = 0, x = 0; };
// Where a dragged tab lands when its middle is at x.
Landing AimTab(const Pane& p, const vector<Slot>& s, int x) {
    size_t k = 0;
    while (k < s.size() && (s[k].r.left + s[k].r.right) / 2 < x) k++;
    Landing r;
    const Slot *a = k ? &s[k - 1] : nullptr, *b = k < s.size() ? &s[k] : nullptr;
    r.to = !b ? (int)p.tabs.size() : b->tab >= 0 ? b->tab : GroupStart(p, b->group);
    r.x = a ? a->r.right : p.tabsR.left;
    if (a && a->group) {
        auto g = GroupBy(a->group);
        int end = GroupStart(p, a->group) + GroupSize(p, a->group);
        if (a->tab < 0) { if (g->shut) r.to = end; else { r.group = a->group; r.to = GroupStart(p, a->group); } }
        else if (b && b->tab >= 0 && b->group == a->group) r.group = a->group;
        else if (x < a->r.right) r.group = a->group;  // just past the last tab's middle still counts as inside
    }
    return r;
}
int AimGroup(const Pane& p, const vector<Slot>& s, int x) {
    size_t k = 0;
    while (k < s.size() && (s[k].r.left + s[k].r.right) / 2 < x) k++;
    while (k && k < s.size() && s[k].tab >= 0 && s[k].group && s[k].group == s[k - 1].group) k++;  // not into the middle of another group
    return k >= s.size() ? (int)p.tabs.size() : s[k].tab >= 0 ? s[k].tab : GroupStart(p, s[k].group);
}
struct TabDrag { int pane = 0, tab = -1, group = 0, grab = 0, from = 0, x = 0, width = 0; bool on = false, away = false; Landing land; int over = 0; } TD;
template <class F> auto Measured(F f) { HDC dc = GetDC(wnd); auto r = f(dc); ReleaseDC(wnd, dc); return r; }
bool StripDown(POINT q) {
    TD = {};
    for (int i = 0; i < 2; i++) if (dual || i == act) for (auto& s : P[i].strip) if (PtInRect(&s.r, q)) { TD.pane = i; TD.tab = s.tab; TD.group = s.tab < 0 ? s.group : 0; TD.grab = q.x - s.r.left; TD.from = TD.x = q.x; TD.width = Width(s.r); }
    return TD.tab >= 0 || TD.group;
}
bool StripMove(POINT q, bool ctrl) {
    if ((TD.tab < 0 && !TD.group) || (!TD.on && abs(q.x - TD.from) <= S(8))) return false;
    Pane& p = P[TD.pane];
    if (!TD.on) { TD.on = true; EndEdit(true); if (TD.tab >= 0) { act = TD.pane; if (p.cur != TD.tab) SetTab(p, TD.tab); } }
    TD.x = q.x;
    TD.over = -1;
    for (int i = 0; i < 2; i++) if ((dual || i == act) && q.x >= P[i].tabsR.left && q.x < P[i].tabsR.right && abs(q.y - P[i].tabsR.top) < S(70)) TD.over = i;
    int mid = q.x - TD.grab + TD.width / 2;
    TD.away = TD.over != TD.pane || ctrl;
    if (TD.over < 0) {}
    else if (TD.group) {
        int to = Measured([&](HDC dc) { return AimGroup(P[TD.over], StripSlots(dc, P[TD.over], -1, TD.over == TD.pane ? TD.group : 0), mid); });
        TD.land = { to, 0, 0 };
        if (!TD.away) MoveGroup(TD.pane, TD.group, TD.pane, to);
    } else {
        TD.land = Measured([&](HDC dc) { return AimTab(P[TD.over], StripSlots(dc, P[TD.over], TD.away ? -1 : TD.tab), mid); });
        if (!TD.away) {
            int from = TD.tab, to = TD.land.to > from ? TD.land.to - 1 : TD.land.to;
            if (to != from) Reorder(p, [&] { if (to > from) std::rotate(p.tabs.begin() + from, p.tabs.begin() + from + 1, p.tabs.begin() + to + 1); else std::rotate(p.tabs.begin() + to, p.tabs.begin() + from, p.tabs.begin() + from + 1); });
            TD.tab = to;
            p.tabs[to]->group = TD.land.group;
        }
    }
    InvalidateRect(wnd, nullptr, FALSE);
    return true;
}
bool StripUp(bool ctrl) {
    TabDrag d = TD;
    TD = {};
    if (!d.on) return false;
    if (d.over >= 0 && d.away) {
        if (d.group) { if (d.over != d.pane) MoveGroup(d.pane, d.group, d.over, d.land.to); }
        else if (ctrl) { auto c = TabFrom(TabJ(*P[d.pane].tabs[d.tab])); c->group = d.land.group; P[d.over].tabs.insert(P[d.over].tabs.begin() + d.land.to, std::move(c)); act = d.over; SetTab(P[d.over], d.land.to); }
        else if (P[d.pane].tabs.size() > 1) { P[d.pane].tabs[d.tab]->group = d.land.group; MoveTab(d.pane, d.tab, d.over, d.land.to); }
    }
    TidyGroups();
    Layout();
    SaveSoon();
    return true;
}

// ---------- menus ----------
void ColorItems(HMENU m, int first, COLORREF now) { for (int i = 0; i < (int)std::size(kColors); i++) PictureItem(m, first + i, kColors[i].first, GlyphBitmap(0xEA3B, fGlyph, S(18), kColors[i].second), now == kColors[i].second ? MFS_DEFAULT : 0); }
void SaveGroupMark(Pane& p, const TabGroup& g);
void GroupLabelMenu(int pi, int id, POINT q) {
    Pane& p = P[pi];
    auto g = GroupBy(id);
    if (!g) return;
    HMENU m = CreatePopupMenu(), c = CreatePopupMenu();
    auto add = [&](int i, const wchar_t* s) { AppendMenuW(m, 0, i, s); };
    add(1, L"Name this group\u2026");
    ColorItems(c, 20, g->color);
    AppendMenuW(m, MF_POPUP, (UINT_PTR)c, L"Color");
    add(2, g->shut ? L"Expand" : L"Collapse"); add(3, L"New tab in the group");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    add(4, L"Move the group to the other pane"); add(5, L"Save the group to the bookmarks bar");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    add(6, L"Ungroup"); add(7, L"Close the group");
    int r = ShowMenu(m, q, true);
    DestroyMenu(m);
    g = GroupBy(id);
    if (!g || !r) return;
    if (r == 1) { wstring n = g->name; if (Ask(L"Name for this group of tabs", n)) if ((g = GroupBy(id))) g->name = Trim(n); }
    else if (r >= 20) g->color = kColors[r - 20].second;
    else if (r == 2) { FoldGroup(pi, id, !g->shut); return; }
    else if (r == 3) { g->shut = false; act = pi; auto t = std::make_unique<Tab>(); t->path = t->deep = p.tabs[GroupStart(p, id)]->path; t->group = id; ApplyView(*t); int at = GroupStart(p, id) + GroupSize(p, id); p.tabs.insert(p.tabs.begin() + at, std::move(t)); SetTab(p, at); }
    else if (r == 4) { if (!dual) Do(L"dual"); MoveGroup(pi, id, 1 - pi, (int)P[1 - pi].tabs.size()); }
    else if (r == 5) SaveGroupMark(p, *g);
    else if (r == 6) { for (auto& t : p.tabs) if (t->group == id) t->group = 0; TidyGroups(); }
    else if (r == 7) CloseTabs(p, [&](int j) { return p.tabs[j]->group == id; });
    Redraw();
    SaveSoon();
}
// Moves tabs to a Tandem window of their own.
void TabsToWindow(int pi, const vector<int>& on) {
    Pane& p = P[pi];
    if (p.tabs.size() <= on.size()) return;
    J ts = J::Array();
    for (int i : on) { J x = TabJ(*p.tabs[i]); std::erase_if(x.o, [](auto& k) { return k.first == L"group"; }); ts.push(x); }
    if (!OpenWindow(ts)) { Toast(L"Couldn't open another window"); return; }
    size_t kept = p.closedTabs.size();
    for (int i : on) p.tabs[i]->lock = false;
    CloseTabs(p, [&](int j) { return std::find(on.begin(), on.end(), j) != on.end(); });
    p.closedTabs.resize(kept);  // they moved, so there is nothing to reopen
}
// Moves tabs to the other pane, opening it first if there is only one. The last tab stays, so a copy goes.
void TabsAcross(int pi, const vector<int>& on) {
    Pane &p = P[pi], &o = P[1 - pi];
    if (!dual) Do(L"dual");
    if (p.tabs.size() <= on.size()) {
        for (int i : on) { auto c = TabFrom(TabJ(*p.tabs[i])); c->group = 0; o.tabs.push_back(std::move(c)); }
        act = 1 - pi;
        SetTab(o, (int)o.tabs.size() - 1);
    } else for (int i = (int)on.size() - 1; i >= 0; i--) { p.tabs[on[i]]->group = 0; MoveTab(pi, on[i], 1 - pi, (int)o.tabs.size() - ((int)on.size() - 1 - i)); }
    Unpick();
    TidyGroups();
}
// "Name", or what is in a group without one.
wstring GroupLabel(const Pane& p, const TabGroup& g) {
    if (!g.name.empty()) return g.name;
    wstring s = Title(*p.tabs[GroupStart(p, g.id)]);
    if (s.size() > 30) s = s.substr(0, 14) + L"\u2026" + s.substr(s.size() - 14);
    int more = GroupSize(p, g.id) - 1;
    return L"\"" + s + L"\"" + (more ? L" and " + std::to_wstring(more) + (more == 1 ? L" other tab" : L" other tabs") : L"");
}
void TabMenu(int pi, int k, POINT q) {
    Pane& p = P[pi];
    if (!p.tabs[k]->picked) Unpick();
    auto on = Picked(p, k);
    Tab& t = *p.tabs[k];
    bool many = on.size() > 1, grouped = std::any_of(on.begin(), on.end(), [&](int i) { return p.tabs[i]->group; });
    wstring those = many ? std::to_wstring(on.size()) + L" tabs" : L"tab";
    HMENU m = CreatePopupMenu(), c = CreatePopupMenu(), g = CreatePopupMenu();
    auto add = [&](int id, const wstring& s, UINT fl = 0) { AppendMenuW(m, fl, id, s.c_str()); };
    auto sep = [&] { AppendMenuW(m, MF_SEPARATOR, 0, nullptr); };
    add(1, L"New tab to the right"); add(8, L"Open the folder above in a new tab", t.path.empty() ? MF_GRAYED : 0);
    sep();
    vector<int> ids;
    for (auto& x : p.tabs) if (x->group && x->group != t.group && std::find(ids.begin(), ids.end(), x->group) == ids.end()) ids.push_back(x->group);
    AppendMenuW(g, 0, 13, L"New group");
    if (!ids.empty()) AppendMenuW(g, MF_SEPARATOR, 0, nullptr);
    for (size_t i = 0; i < ids.size(); i++) { auto x = GroupBy(ids[i]); PictureItem(g, 100 + (int)i, GroupLabel(p, *x), GlyphBitmap(0xEA3B, fGlyph, S(18), x->color)); }
    AppendMenuW(m, MF_POPUP, (UINT_PTR)g, (L"Add " + those + L" to group").c_str());
    add(7, L"Move " + those + L" to new window", p.tabs.size() <= on.size() ? MF_GRAYED : 0);
    if (dual) add(6, L"Move " + those + L" to the other pane", p.tabs.size() <= on.size() ? MF_GRAYED : 0); else add(6, L"Add " + those + L" to new split view");
    if (grouped) add(14, L"Remove from group");
    add(15, L"Bookmark this folder");
    sep();
    add(9, L"Lock", t.lock ? MF_CHECKED : 0); add(10, L"Name this tab\u2026");
    AppendMenuW(c, t.color == CLR_INVALID ? MF_CHECKED : 0, 20, L"None");
    ColorItems(c, 21, t.color);
    AppendMenuW(m, MF_POPUP, (UINT_PTR)c, L"Color");
    sep();
    if (!many) add(2, L"Close tab\tCtrl+W", p.tabs.size() < 2 ? MF_GRAYED : 0);
    add(3, L"Close other tabs"); add(11, L"Close tabs to the left"); add(12, L"Close tabs to the right"); add(4, L"Reopen closed tab\tCtrl+Shift+T", p.closedTabs.empty() ? MF_GRAYED : 0);
    int r = ShowMenu(m, q, true);
    DestroyMenu(m);
    wstring path = t.path;
    if (r == 1) { act = pi; p.cur = k; NewTab(p, path); }
    else if (r == 6) TabsAcross(pi, on);
    else if (r == 7) TabsToWindow(pi, on);
    else if (r == 8) { act = pi; p.cur = k; NewTab(p, Parent(path)); }
    else if (r == 9) t.lock = !t.lock;
    else if (r == 10) { wstring n = t.name.empty() ? Title(t) : t.name; if (Ask(L"Tab name (empty for the folder's name)", n)) t.name = Trim(n); }
    else if (r == 13) { wstring n; if (Ask(L"Name for the new group (may stay empty)", n)) NewGroup(p, on, Trim(n)); }
    else if (r == 14) LeaveGroup(p, on);
    else if (r == 15) AddMark(PlaceOf(t));
    else if (r >= 100 && r - 100 < (int)ids.size()) AddToGroup(p, on, ids[r - 100]);
    else if (r >= 20 && r < 100) { for (int i : on) p.tabs[i]->color = r == 20 ? CLR_INVALID : kColors[r - 21].second; }
    else if (r == 2) CloseTab(p, k);
    else if (r == 3) { p.cur = k; CloseTabs(p, [&](int j) { return std::find(on.begin(), on.end(), j) == on.end(); }); }
    else if (r == 11 || r == 12) { p.cur = k; CloseTabs(p, [&](int j) { return r == 11 ? j < k : j > k; }); }
    else if (r == 4) { act = pi; Do(L"reopen"); }
    if (r) SaveSoon();
    Redraw();
}
void TabListMenu(int pi, POINT q) {
    Pane& p = P[pi];
    HMENU m = CreatePopupMenu();
    int last = 0;
    for (int i = 0; i < (int)p.tabs.size(); i++) {
        Tab& t = *p.tabs[i];
        auto g = GroupBy(t.group);
        if (t.group != last) { if (i) AppendMenuW(m, MF_SEPARATOR, 0, nullptr); if (g) PictureItem(m, 0, g->name.empty() ? L"Group" : g->name, GlyphBitmap(0xEA3B, fGlyph, S(18), g->color), MFS_DISABLED); }
        last = t.group;
        PlaceItem(m, i + 1, t.path, Title(t) + L"\t" + (t.path.empty() ? L"" : Parent(t.path)), i == p.cur ? MFS_DEFAULT : 0);
    }
    int r = ShowMenu(m, q, true);
    DestroyMenu(m);
    if (r > 0) { act = pi; SetTab(p, r - 1); SetFocus(p.list); }
}

void StripMenu(int pi, POINT q);

// ---------- drawing ----------
void PaintStrip(HDC dc, int pi) {
    Pane& p = P[pi];
    bool on = pi == act;
    Fill(dc, p.tabsR, C::bar);
    p.strip = StripSlots(dc, p);
    p.tabRects.assign(p.tabs.size(), RECT{});
    int end = p.tabsR.left, n = 0;
    bool tight = false, dragging = TD.on && !TD.away && TD.pane == pi;
    for (auto& s : p.strip) { end = s.r.right; n += s.tab >= 0; if (s.tab >= 0) { p.tabRects[s.tab] = s.r; tight = tight || Width(s.r) < S(56); } }
    int from = -1, shift = 0;
    if (dragging) {  // what is being dragged follows the mouse; the others make room
        for (auto& s : p.strip) if (TD.group ? s.group == TD.group : s.tab == TD.tab) { if (from < 0) { from = s.r.left; shift = std::max<int>(TD.x - TD.grab, p.tabsR.left) - from; } OffsetRect(&s.r, shift, 0); if (s.tab >= 0) p.tabRects[s.tab] = s.r; }
        std::stable_partition(p.strip.begin(), p.strip.end(), [](const Slot& s) { return !(TD.group ? s.group == TD.group : s.tab == TD.tab); });
    }
    // the colored line that ties a group together
    for (auto& s : p.strip) if (s.tab < 0) {
        auto g = GroupBy(s.group);
        RECT l{ s.r.left, p.tabsR.bottom - S(2), s.r.right, p.tabsR.bottom };
        if (!g->shut) for (auto& x : p.strip) if (x.tab >= 0 && x.group == s.group) { l.left = std::min(l.left, x.r.left); l.right = std::max(l.right, x.r.right); }
        Round(dc, l, S(1), g->color);
    }
    for (auto& s : p.strip) {
        RECT r = s.r;
        auto g = GroupBy(s.group);
        if (s.tab < 0) {
            Round(dc, r, S(5), Hot(r) ? Mix(g->color, RGB(255, 255, 255), .15) : g->color);
            if (!g->name.empty()) Text(dc, g->name, { r.left + S(4), r.top, r.right - S(4), r.bottom }, fSmall, Brightness(g->color) > .5 ? RGB(20, 22, 26) : RGB(255, 255, 255), DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            wstring tip = (g->name.empty() ? L"" : g->name + L": ") + std::to_wstring(GroupSize(p, g->id)) + (GroupSize(p, g->id) == 1 ? L" tab" : L" tabs") + (g->shut ? L". Click to expand" : L". Click to collapse");
            for (auto& t : p.tabs) if (t->group == g->id) tip += L"\n" + Title(*t);
            AddZone(r, tip, [pi, id = g->id](bool) { if (auto g = GroupBy(id)) FoldGroup(pi, id, !g->shut); }, [pi, id = g->id](POINT q) { GroupLabelMenu(pi, id, q); });
            continue;
        }
        int k = s.tab;
        Tab& tb = *p.tabs[k];
        bool cur = k == p.cur, th = Hot(r), wide = Width(r) > S(60);
        COLORREF line = tb.color != CLR_INVALID ? tb.color : g ? g->color : on ? C::accent : C::dim;
        if (cur || th || tb.picked) Round(dc, { r.left, r.top, r.right, r.bottom + S(8) }, S(6), cur ? C::field : tb.picked ? C::sel : C::hot, cur && g ? g->color : CLR_INVALID);
        if (cur || tb.color != CLR_INVALID) Round(dc, { r.left + S(8), r.top, r.right - S(8), r.top + S(2) }, S(1), line);
        int l = r.left + (Width(r) < S(40) ? (Width(r) - S(16)) / 2 : S(7));
        if (tb.lock) Text(dc, L"\uE72E", { l + S(1), r.top, l + S(19), r.bottom }, fGlyph, C::accent);
        else if (!tb.results.empty()) Text(dc, tb.visits ? L"\uE81C" : tb.bin ? L"\uE74D" : L"\uE721", { l + S(1), r.top, l + S(19), r.bottom }, fGlyph, C::accent);
        else ImageList_Draw(SmallIcons(), PathIcon(tb.path), dc, l, r.top + (Height(r) - S(16)) / 2, ILD_TRANSPARENT);
        bool shut = n > 1 && !tb.lock && (cur || (th && wide)) && Width(r) > S(44);
        Text(dc, Title(tb), { l + S(21), r.top, r.right - (shut ? S(24) : S(4)), r.bottom }, fUi, cur ? C::text : C::dim);
        if (!cur && !th && !g && k + 1 != p.cur) Fill(dc, { r.right - 1, r.top + S(8), r.right, r.bottom - S(7) }, C::line);
        wstring tip = tb.path.empty() ? L"This PC" : tb.path;
        if (g && !g->name.empty()) tip += L"\nGroup: " + g->name;
        AddZone(r, tip, [pi, k](bool ctrl) {
            act = pi;
            if (clickShift) { PickTabsTo(P[pi], k); return; }
            if (ctrl) { PickTab(P[pi], k); return; }
            Unpick(); SetTab(P[pi], k); SetFocus(P[pi].list);
        }, [pi, k](POINT q) { TabMenu(pi, k, q); }, [pi, k] { CloseTab(P[pi], k); });
        if (shut) {
            RECT xr{ r.right - S(23), r.top + S(6), r.right - S(5), r.top + S(24) };
            if (Hot(xr)) Round(dc, xr, S(4), C::line);
            Text(dc, L"\uE8BB", xr, fTiny, Hot(xr) ? C::text : C::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            AddZone(xr, L"Close tab (Ctrl+W)", [pi, k](bool) { CloseTab(P[pi], k); }, [pi, k](POINT q) { TabMenu(pi, k, q); }, [pi, k] { CloseTab(P[pi], k); });
        }
    }
    if (TD.on && TD.away && TD.over == pi) {
        int at = p.tabsR.left + S(1);
        for (auto& s : p.strip) if (s.tab >= 0 && s.tab < TD.land.to) at = std::max<int>(at, s.r.right); else if (s.tab < 0 && GroupStart(p, s.group) < TD.land.to) at = std::max<int>(at, s.r.right);
        Fill(dc, { at - S(1), p.tabsR.top + S(3), at + S(1), p.tabsR.bottom }, C::accent);
    }
    auto button = [&](int x, const wchar_t* glyph, HFONT f) { RECT b{ x, p.tabsR.top + S(4), x + S(24), p.tabsR.bottom - S(2) }; if (Hot(b)) Round(dc, b, S(4), C::hot); Text(dc, glyph, b, f, C::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE); return b; };
    AddZone(button(std::min<int>(end + S(3), p.tabsR.right - S(52)), L"\uE710", fGlyph), L"New tab (Ctrl+T)", [pi](bool) { act = pi; Do(L"newtab"); }, [pi](POINT q) { StripMenu(pi, q); });
    if (tight || p.tabs.size() > 5) { RECT b = button(p.tabsR.right - S(27), L"\uE70D", fTiny); AddZone(b, L"All tabs", [pi, b](bool) { POINT q{ b.left, b.bottom }; ClientToScreen(wnd, &q); TabListMenu(pi, q); }, [pi](POINT q) { StripMenu(pi, q); }); }
}
