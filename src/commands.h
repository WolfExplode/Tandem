// Opening things, file actions, menus and settings: what the commands by name do. Included by main.cpp.
#pragma once

bool Handled(const wchar_t* ev, const J& a, const J& b) {  // an addon may answer true to take over
    if (js) for (int c : vector<int>(events[ev])) if (js->Call(c, J::Array().push(a).push(b)).b()) return true;
    return false;
}
void OpenFolder(Pane& p, const wstring& path, bool tab, bool other) {
    if (tab) NewTab(p, path, false);
    else if (other && dual) Go(P[&p == &P[0]], path);
    else Go(p, path);
}
void OpenItem(Pane& p, int v, bool tab, bool other) {
    Tab& t = p.t();
    if (v < 0 || v >= (int)t.vis.size()) return;
    Entry& e = t.items[t.vis[v]];
    wstring full = Full(t, e);
    if (t.bin) { Toast(L"Restore it to open it: right-click, then Restore"); return; }
    J how;
    if (!events[L"open"].empty() && Handled(L"open", ItemJ(t, e), how.set(L"ctrl", J(other)).set(L"tab", J(tab)))) return;
    if (full.rfind(L"::", 0) == 0) { if (!OpenOutside(L"open", L"shell:" + full)) Toast(L"Windows couldn't open " + e.shown()); return; }
    if (e.isDir()) {
        OpenFolder(p, full, tab, other);
        return;
    }
    if (wstring to = LinkedFolder(full); !to.empty()) { OpenFolder(p, to, tab, other); return; }
    wstring dir = Parent(full);
    if (OpenInConsole(full, {}, dir)) return;
    if (!OpenOutside(nullptr, full, L"", dir)) Toast(L"Couldn't open " + e.name);
}
Com<IContextMenu> shellMenu;
constexpr UINT SHELL_FIRST = 10000;  // above the numbers the sorting entries use
// Windows' own entries and those of installed programs, for the selected items or for the folder itself.
// The flags say which of the two it is. Without them some programs take the menu for a drag and drop and offer "Drop here".
void AddShellMenu(const Tab& t, const vector<wstring>& sel, HMENU m) {
    shellMenu.Reset();
    Com<IShellItem> it;
    Com<IShellFolder> sf;
    if (!sel.empty()) { if (auto a = ItemArray(sel)) a->BindToHandler(nullptr, BHID_SFUIObject, IID_PPV_ARGS(&shellMenu)); }
    else if (!t.path.empty() && t.results.empty() && SUCCEEDED(SHCreateItemFromParsingName(t.path.c_str(), nullptr, IID_PPV_ARGS(&it))) && SUCCEEDED(it->BindToHandler(nullptr, BHID_SFObject, IID_PPV_ARGS(&sf)))) sf->CreateViewObject(wnd, IID_PPV_ARGS(&shellMenu));
    const int from = GetMenuItemCount(m);
    if (shellMenu) shellMenu->QueryContextMenu(m, from, SHELL_FIRST, MENU_BASE - 1, (sel.empty() ? CMF_NODEFAULT : CMF_ITEMMENU) | (GetKeyState(VK_SHIFT) < 0 ? CMF_EXTENDEDVERBS : 0));
    auto hide = setJ[L"hideEntries"].list();  // the ones the user doesn't want, by the name shown
    if (hide.empty()) return;
    auto line = [&](int i) { return i < 0 || i >= GetMenuItemCount(m) || (GetMenuState(m, i, MF_BYPOSITION) & (MF_SEPARATOR | MF_POPUP)) == MF_SEPARATOR; };
    for (int i = GetMenuItemCount(m) - 1; i >= from; i--) {
        wchar_t b[300]{};
        GetMenuStringW(m, i, b, 300, MF_BYPOSITION);
        wstring s = b;
        s = s.substr(0, s.find(L'\t'));
        std::erase(s, L'&');
        if (s.empty() || std::none_of(hide.begin(), hide.end(), [&](auto& h) { return SameText(h.c_str(), s.c_str()); })) continue;
        DeleteMenu(m, i, MF_BYPOSITION);
        if (i < GetMenuItemCount(m) && line(i) && line(i - 1)) DeleteMenu(m, i, MF_BYPOSITION);  // two lines in a row
    }
}
// What an addon's entry is called for these items, or nothing if it isn't offered. One without a name of its own gets it from "when".
wstring Offered(const MenuItem& x, const J& items) {
    if (!x.when) return x.label;
    J r = js->Call(x.when, J::Array().push(items));
    if (!x.label.empty()) return r.b() ? x.label : L"";
    wstring s;
    for (wchar_t c : r.str().substr(0, 120)) s += c < 32 ? L' ' : c;
    return s;
}
void ItemMenu(Pane& p, POINT at) {
    Tab& t = p.t();
    if (t.bin) { BinMenu(p, at); return; }
    auto sel = Selected(p);
    HMENU m = CreatePopupMenu();
    Menu k(m);
    int n = 0;
    J items = SelectedJ(t);
    auto tiles = std::count_if(t.vis.begin(), t.vis.end(), [&](int v) { return t.items[v].sel; });
    vector<int> cb;
    std::map<wstring, HMENU> groups;
    if (js) for (auto x : vector<MenuItem>(menus)) {
        wstring name = Offered(x, items);
        if (name.empty()) continue;
        if (x.label.empty()) for (size_t i = 0; (i = name.find(L'&', i)) != wstring::npos; i += 2) name.insert(i, 1, L'&');
        cb.push_back(x.cb);
        if (!x.group.empty() && !groups.count(x.group)) { groups[x.group] = CreatePopupMenu(); AppendMenuW(m, MF_POPUP, (UINT_PTR)groups[x.group], x.group.c_str()); }
        AppendMenuW(x.group.empty() ? m : groups[x.group], 0, ++n, name.c_str());
    }
    if (n) AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    if (t.visits) {
        if (!sel.empty()) { AppendMenuW(m, 0, 904, L"Remove from the history\tDelete"); AppendMenuW(m, 0, 906, L"Open in a new tab"); }
        AppendMenuW(m, 0, 905, L"Clear the whole history\u2026");
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    }
    if (sel.empty()) {
        if (!t.path.empty() && t.results.empty()) { AppendMenuW(m, 0, 900, L"New folder\tCtrl+Shift+N"); AppendMenuW(m, 0, 901, L"Paste\tCtrl+V"); }
        AppendMenuW(m, 0, 902, L"Refresh\tF5");
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        AddSortMenus(m, t);
        k.add(L"Select all\tCtrl+A", [] { Do(L"all"); }, !t.vis.empty());
        if (IsDrives(t)) { k.sep(); NetworkEntries(k); } else if (!t.path.empty() && t.results.empty()) ShellEntries(k, t.path, L" here");
        k.sep();
    } else {
        if (tiles == 1 && !t.results.empty() && !Parent(sel[0]).empty()) k.add(L"Show in its folder", [&p, f = sel[0]] { NewTab(p, Parent(f)); p.t().wantFocus = Leaf(f); });
        AppendMenuW(m, 0, 903, L"Rename\tF2");
    }
    AddShellMenu(t, sel, m);
    k.tidy();
    DecorateByName(m);
    int c = ShowMenu(m, at);
    if (c > 0 && c <= n) js->Call(cb[c - 1], J::Array().push(items));
    else if (c == 900) Do(L"newfolder");
    else if (c == 901) Do(L"paste");
    else if (c == 902) Do(L"refresh");
    else if (c == 903) Do(L"rename");
    else if (c == 904) Forget(p, false);
    else if (c == 905) { if (MessageBoxW(wnd, L"Forget every folder you have opened?", L"Tandem", MB_OKCANCEL | MB_ICONQUESTION) == IDOK) Forget(p, true); }
    else if (c == 906) { for (auto& s : sel) NewTab(p, s, false); }
    else if (k.act(c)) {}
    else if (sel.empty() && ColumnCommand(p, c)) {}
    else if (c >= (int)SHELL_FIRST && shellMenu) {
        wchar_t verb[64]{};
        shellMenu->GetCommandString(c - SHELL_FIRST, GCS_VERBW, nullptr, (LPSTR)verb, 63);
        static const std::map<wstring, const wchar_t*> ours{ { L"delete", L"trash" }, { L"cut", L"cut" }, { L"copy", L"copy" }, { L"paste", L"paste" } };  // Tandem's versions can be undone
        auto own = ours.find(Lower(verb));
        if (wstring to = Lower(verb) == L"opencontaining" && sel.size() == 1 ? LinkTarget(sel[0]) : L""; !to.empty() && Exists(to)) {
            shellMenu.Reset(); DestroyMenu(m);
            Go(p, Parent(to)); p.t().wantFocus = Parent(to).empty() ? to : Leaf(to);
            return;
        }
        vector<wstring> dirs;  // folders open here, not in a window of Windows' own
        for (auto& s : sel) if (wstring d = IsDir(s) ? s : LinkedFolder(s); !d.empty()) dirs.push_back(d);
        if (wstring v = Lower(verb); !dirs.empty() && dirs.size() == sel.size() && (v == L"open" || v == L"explore" || v == L"opennewwindow" || v == L"opennewtab" || v == L"opennewprocess")) {
            shellMenu.Reset(); DestroyMenu(m);
            if (dirs.size() == 1 && (v == L"open" || v == L"explore")) Go(p, dirs[0]); else for (auto& d : dirs) NewTab(p, d, false);
            return;
        }
        if (own != ours.end() && !(own->first == L"paste" && !sel.empty())) { shellMenu.Reset(); DestroyMenu(m); Do(own->first == L"delete" && GetKeyState(VK_SHIFT) < 0 ? L"erase" : own->second); return; }
        if (Elevated() && Lower(verb) == L"open" && !sel.empty()) { shellMenu.Reset(); DestroyMenu(m); for (auto& s : sel) OpenOutside(L"open", s, L"", Parent(s)); return; }  // without Tandem's rights
        CMINVOKECOMMANDINFOEX ci{ sizeof ci, CMIC_MASK_UNICODE | CMIC_MASK_PTINVOKE, wnd };
        ci.lpVerb = MAKEINTRESOURCEA(c - SHELL_FIRST);
        ci.lpVerbW = MAKEINTRESOURCEW(c - SHELL_FIRST);
        ci.nShow = SW_SHOWNORMAL;
        ci.ptInvoke = at;
        shellMenu->InvokeCommand((CMINVOKECOMMANDINFO*)&ci);
    }
    shellMenu.Reset();
    DestroyMenu(m);
}
void LoadAddons();
vector<wstring> AddonNames() {
    vector<Entry> v;
    vector<wstring> r;
    DWORD e;
    ListFolder(addonDir, false, v, e);
    SortByName(v);
    for (auto& x : v) if (!x.isDir() && Ext(x.name) == L".js") r.push_back(x.name.substr(0, x.name.size() - 3));
    return r;
}
bool IsOff(const wstring& n) { auto l = offJ.list(); return std::find(l.begin(), l.end(), n) != l.end(); }
void OpenFile(const wstring& p) {
    wchar_t ed[MAX_PATH];
    DWORD n = MAX_PATH;  // asked first, because Explorer doesn't say whether it worked
    if (FAILED(AssocQueryStringW(ASSOCF_NONE, ASSOCSTR_EXECUTABLE, Ext(p).c_str(), L"edit", ed, &n)) || !OpenOutside(L"edit", p)) OpenOutside(L"open", L"notepad.exe", QuoteArg(p));
}
// Sorting, grouping and column menus, shared by the header and the View menu.
void AddSortMenus(HMENU m, const Tab& t) {
    HMENU so = CreatePopupMenu(), gr = CreatePopupMenu();
    if (IsDrives(t)) {
        for (auto& c : cols) if (c.id == C_NAME || DriveCol(c.id)) AppendMenuW(so, t.sort == c.id ? MF_CHECKED : 0, 4000 + c.id, c.title.c_str());
        AppendMenuW(so, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(so, t.desc ? 0 : MF_CHECKED, 3990, L"Ascending");
        AppendMenuW(so, t.desc ? MF_CHECKED : 0, 3991, L"Descending");
        AppendMenuW(gr, setJ[L"plainDrives"].b() ? MF_CHECKED : 0, 5999, L"No groups");
        AppendMenuW(gr, setJ[L"plainDrives"].b() ? 0 : MF_CHECKED, 6000 + C_DTYPE, L"Type");
        AppendMenuW(m, MF_POPUP, (UINT_PTR)so, L"Sort by");
        AppendMenuW(m, MF_POPUP, (UINT_PTR)gr, L"Group by");
        return;
    }
    AppendMenuW(gr, t.groupBy < 0 ? MF_CHECKED : 0, 5999, L"No groups");
    AppendMenuW(gr, MF_SEPARATOR, 0, nullptr);
    std::set<int> shownIds;
    for (int i : ShownCols(t)) shownIds.insert(cols[i].id);
    for (int id : { C_NAME, C_DATE, C_TYPE, C_SIZE, C_CREATED }) shownIds.insert(id);
    for (auto& c : cols) if (shownIds.count(c.id)) { AppendMenuW(so, t.sort == c.id ? MF_CHECKED : 0, 4000 + c.id, c.title.c_str()); AppendMenuW(gr, t.groupBy == c.id ? MF_CHECKED : 0, 6000 + c.id, c.title.c_str()); }
    AppendMenuW(so, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(so, t.desc ? 0 : MF_CHECKED, 3990, L"Ascending");
    AppendMenuW(so, t.desc ? MF_CHECKED : 0, 3991, L"Descending");
    AppendMenuW(m, MF_POPUP, (UINT_PTR)so, L"Sort by");
    AppendMenuW(m, MF_POPUP, (UINT_PTR)gr, L"Group by");
}
void SetSort(Pane& p, int id, bool desc) {
    Tab& t = p.t();
    t.sort = id;
    t.desc = desc;
    t.fixed = false;
    t.then.clear();
    if (id >= C_FOLDERSIZE && id < C_PROP) { J ask = J::Array(); for (auto& e : t.items) CellText(t, e, Full(t, e), id, &ask); AskAddons(ask); }
    SaveView(t);
    Load(p, t);
}
void SetGroup(Pane& p, int id) {
    Tab& t = p.t();
    if (IsDrives(t)) { setJ.set(L"plainDrives", J(id < 0)); Load(p, t); return; }
    t.groupBy = id;
    t.scroll = 0;
    t.fixed = false;
    if (id == C_DATE || id == C_CREATED) { t.sort = id; t.desc = true; }
    if (t.flat == Flat::Grouped) t.flat = Flat::Mixed;
    SaveView(t);
    Load(p, t);
}
void FitColumn(Pane& p, int idx) {
    Tab& t = p.t();
    HDC dc = GetDC(p.list);
    Column& c = cols[idx];
    int w = TextW(dc, c.title, fUi) + S(20);
    for (size_t i = 0; i < t.vis.size() && i < 3000; i++) { Entry& e = t.items[t.vis[i]]; w = std::max(w, TextW(dc, CellText(t, e, Full(t, e), c.id), fUi) + (c.id == 0 ? S(44) + e.depth * S(16) : 0)); }
    ReleaseDC(p.list, dc);
    c.w = std::clamp(MulDiv(w + S(14), 96, dpi), 40, 900);
    widths[c.key] = c.w;
    for (auto& x : P) InvalidateRect(x.list, nullptr, FALSE);
}
bool ColumnCommand(Pane& p, int c) {
    Tab& t = p.t();
    if (c == 3990 || c == 3991) SetSort(p, t.sort, c == 3991);
    else if (c == 5999) SetGroup(p, -1);
    else if (c >= 6000 && c < 8000) SetGroup(p, c - 6000);
    else if (c >= 4000 && c < 5999) SetSort(p, c - 4000, c - 4000 == C_DATE || c - 4000 == C_SIZE || c - 4000 == C_CREATED);
    else if (c == 1990) { t.show.clear(); SaveView(t); Redraw(); }
    else if (c == 1991) for (int i : ShownCols(t)) FitColumn(p, i);
    else if (c >= 2000 && c < 3990) {
        vector<wstring> keys;
        for (int i : ShownCols(t)) keys.push_back(cols[i].key);
        for (auto& k : cols) if (k.id == c - 2000) { auto it = std::find(keys.begin(), keys.end(), k.key); if (it != keys.end()) keys.erase(it); else keys.push_back(k.key); }
        t.show = keys;
        SaveView(t);
        Redraw();
    } else return false;
    return true;
}
void HeaderMenu(Pane& p, POINT at, int over = -1) {  // over: the column under the mouse
    Tab& t = p.t();
    HMENU m = CreatePopupMenu();
    Menu k(m);
    auto column = [&] {
        if (over < 0) return;
        Column c = cols[over];
        k.add(L"Sort by " + c.title + L", ascending", [&p, id = c.id] { SetSort(p, id, false); }, true, t.sort == c.id && !t.desc);
        k.add(L"Sort by " + c.title + L", descending", [&p, id = c.id] { SetSort(p, id, true); }, true, t.sort == c.id && t.desc);
        k.add(L"Fit this column", [&p, over] { FitColumn(p, over); });
        if (c.id != C_NAME && !IsDrives(t)) k.add(L"Hide this column", [&p, id = c.id] { ColumnCommand(p, 2000 + id); }, c.id != C_FOLDER && c.id != C_FOLDERSIZE);
        k.sep();
    };
    column();
    std::set<int> on;
    for (int i : ShownCols(t)) on.insert(cols[i].id);
    AppendMenuW(m, MF_CHECKED | MF_GRAYED, 0, L"Name");
    std::map<wstring, HMENU> subs;
    vector<wstring> order;
    for (auto& c : cols) {
        if (c.id == C_NAME || c.id == C_FOLDER || c.id == C_FOLDERSIZE || DriveCol(c.id)) continue;
        if (c.id < C_PROP) { AppendMenuW(m, on.count(c.id) ? MF_CHECKED : 0, 2000 + c.id, c.title.c_str()); continue; }
        wstring cat = kProps[c.id - C_PROP].cat;
        if (!subs.count(cat)) { subs[cat] = CreatePopupMenu(); order.push_back(cat); }
        AppendMenuW(subs[cat], on.count(c.id) ? MF_CHECKED : 0, 2000 + c.id, c.title.c_str());
    }
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    for (auto& c : order) AppendMenuW(m, MF_POPUP, (UINT_PTR)subs[c], c.c_str());
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AddSortMenus(m, t);
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, 0, 1991, L"Fit columns to contents");
    AppendMenuW(m, 0, 1990, L"Reset columns");
    if (IsDrives(t)) { DestroyMenu(m); m = k.m = CreatePopupMenu(); column(); AddSortMenus(m, t); AppendMenuW(m, 0, 1991, L"Fit columns to contents"); }
    DecorateByName(m);
    int c = ShowMenu(m, at);
    DestroyMenu(m);
    if (!k.act(c)) ColumnCommand(p, c);
}
constexpr int kSizes[] = { 50, 75, 100, 150, 200 };  // percent
constexpr const wchar_t* kSizeNames[] = { L"Tiny", L"Small", L"Medium", L"Large", L"Huge" };
void Popup(const wchar_t* which, POINT at) {
    if (!wcscmp(which, L"places")) { PlacesMenu(A(), at); return; }
    HMENU m = CreatePopupMenu(), sub = nullptr;
    Tab& t = A().t();
    vector<wstring> names;
    auto add = [&](int id, const wchar_t* s, bool on = false) { AppendMenuW(m, on ? MF_CHECKED : 0, id, s); };
    auto sep = [&] { AppendMenuW(m, MF_SEPARATOR, 0, nullptr); };
    wstring w = which;
    if (w == L"view") {
        add(1, L"Details\tCtrl+1", !Grid(t) && !t.pics); add(3, L"Details with pictures\tCtrl+3", !Grid(t) && t.pics); add(9, L"List\tCtrl+4", t.compact); add(2, L"Thumbnails\tCtrl+2", t.thumbs);
        sub = CreatePopupMenu();
        for (int i = 0; i < 5; i++) AppendMenuW(sub, ZoomPercent(A().thumbPx) == kSizes[i] ? MF_CHECKED : 0, 60 + i, kSizeNames[i]);
        AppendMenuW(m, MF_POPUP, (UINT_PTR)sub, L"Thumbnail size"); sep();
        AddSortMenus(m, t); sep(); add(4, L"Show hidden files\tCtrl+H", hidden); add(11, L"Checkboxes", checks); add(12, L"Grid lines", gridLines); sep();
        add(13, L"Use this view for new folders"); add(14, L"Reset this folder's view"); sep();
        add(5, L"Two panes\tF3", dual); add(6, L"Folder tree", showTree); add(7, L"Details pane", showDetail); add(53, L"Bottom panel\tCtrl+J", DockUp()); add(8, L"Console\tCtrl+`", ConsoleUp()); sep();
        sub = CreatePopupMenu();
        ToolbarsSubmenu(sub);
        AppendMenuW(m, MF_POPUP, (UINT_PTR)sub, L"Toolbars");
        add(47, L"Customize the toolbars\u2026");
    } else if (w == L"flat") {
        add(20, L"Grouped by folder", t.flat == Flat::Grouped); add(22, L"Files in one list", t.flat == Flat::Files); add(21, L"Files and folders in one list", t.flat == Flat::Mixed); sep(); add(23, L"Off\tCtrl+B", t.flat == Flat::Off);
    } else if (w == L"tools") {
        add(30, L"New folder\tCtrl+Shift+N"); add(31, L"Rename\tF2"); add(32, L"Copy to other pane\tF7"); add(33, L"Move to other pane\tF8"); add(34, (steps.empty() ? L"Nothing to undo\tCtrl+Z" : L"Undo: " + steps.back().label + L"\tCtrl+Z").c_str()); if (steps.size() > 1) add(45, L"Undo several\u2026\tCtrl+Shift+Z"); sep();
        std::map<wstring, HMENU> groups;
        for (bool loose : { false, true }) for (size_t i = 0; i < commands.size(); i++) {  // groups first
            auto& g = commands[i].group;
            if (g.empty() != loose) continue;
            if (!g.empty() && !groups.count(g)) { groups[g] = CreatePopupMenu(); AppendMenuW(m, MF_POPUP, (UINT_PTR)groups[g], g.c_str()); }
            AppendMenuW(g.empty() ? m : groups[g], 0, 500 + i, commands[i].title.c_str());
        }
        if (!commands.empty()) sep();
        sub = CreatePopupMenu();
        names = AddonNames();
        for (size_t i = 0; i < names.size(); i++) AppendMenuW(sub, IsOff(names[i]) ? 0 : MF_CHECKED, 200 + i, names[i].c_str());
        AppendMenuW(m, MF_POPUP, (UINT_PTR)sub, L"Addons");
        sub = CreatePopupMenu();
        for (size_t i = 0; i < names.size(); i++) AppendMenuW(sub, 0, 20000 + i, names[i].c_str());
        AppendMenuW(m, MF_POPUP, (UINT_PTR)sub, L"Edit an addon");
        add(35, L"New addon\u2026"); add(36, L"Open addons folder"); add(37, L"Reload addons\tCtrl+Shift+R");
    } else if (w == L"more") {
        add(30, L"New folder\tCtrl+Shift+N"); add(40, L"Select all\tCtrl+A"); add(41, L"Invert selection"); add(42, L"Properties\tAlt+Enter"); sep(); add(43, L"New tab\tCtrl+T"); add(44, L"Reopen closed tab\tCtrl+Shift+T"); add(46, L"History\tCtrl+Shift+H");
    } else if (w == L"undo") {
        for (size_t i = 0; i < steps.size() && i < 30; i++) add(100 + (int)i, steps[steps.size() - 1 - i].label.c_str());
        if (steps.empty()) add(0, L"Nothing to undo");
    } else { add(50, L"Keyboard shortcuts"); add(51, L"How to write an addon"); sep(); add(52, updateReady ? L"Update and restart" : L"Restart Tandem"); add(54, L"Quit Tandem"); }
    int c = ShowMenu(m, at);
    DestroyMenu(m);
    if (w == L"undo") { if (c >= 100) UndoSteps(c - 99); }
    else if (w == L"view" && c == 30) NewBar();
    else if (w == L"view" && c == 31) ResetBars();
    else if (w == L"view" && c >= 200 && c - 200 < (int)barsJ.a.size()) { J was = barsJ; auto& b = barsJ.a[c - 200]; b.set(L"off", J(!b[L"off"].b())); BarsChanged(was); }
    else if (c >= 60 && c <= 64) { Do(L"thumbs-on"); SetZoom(A(), ZoomPx(kSizes[c - 60])); }
    else if (c >= 20000 && c - 20000 < (int)names.size()) EditAt(AddonSpot(names[c - 20000], 0));
    else if (c >= 3990) ColumnCommand(A(), c);
    else if (c >= 20 && c <= 23) SetFlat(A(), c == 20 ? Flat::Grouped : c == 21 ? Flat::Mixed : c == 22 ? Flat::Files : Flat::Off);
    else if (c >= 500 && c - 500 < (int)commands.size()) js->Call(commands[c - 500].cb, J::Array());
    else if (c >= 200 && c - 200 < (int)names.size()) {
        wstring n = names[c - 200];
        J k = J::Array();
        for (auto& x : offJ.list()) if (x != n) k.push(x);
        if (!IsOff(n)) k.push(n);
        offJ = k;
        LoadAddons();
    } else if (kMenuActs.count(c)) Do(kMenuActs.at(c));
}
// Makes a folder and any missing ones above it; undo removes just the new ones.
DWORD MakeFolders(const vector<wstring>& paths) {
    vector<wstring> made;  // deepest first, the order they can be removed in
    DWORD err = 0;
    for (auto& path : paths) {
        vector<wstring> fresh;
        for (wstring d = path; !d.empty() && !Exists(d); d = Parent(d)) fresh.push_back(d);
        for (auto d = fresh.rbegin(); d != fresh.rend() && !err; ++d) if (CreateDirectoryW(LongPath(*d).c_str(), nullptr)) made.insert(made.begin(), *d); else err = GetLastError();
        if (err) break;
    }
    Remember(L"New folder", {}, made);
    return err;
}
// "/downloads" goes to a standard folder or one the user named.
wstring Alias(const wstring& path) {
    if (path.size() < 2 || path[0] != L'/') return path;
    size_t end = path.find_first_of(L"/\\", 1);
    wstring name = Lower(path.substr(1, end == wstring::npos ? end : end - 1)), rest = end == wstring::npos ? L"" : path.substr(end + 1), to = setJ[L"aliases"][name.c_str()].str();
    static const std::map<wstring, const KNOWNFOLDERID*> known{ { L"desktop", &FOLDERID_Desktop }, { L"documents", &FOLDERID_Documents }, { L"downloads", &FOLDERID_Downloads }, { L"pictures", &FOLDERID_Pictures }, { L"videos", &FOLDERID_Videos }, { L"music", &FOLDERID_Music }, { L"home", &FOLDERID_Profile }, { L"appdata", &FOLDERID_RoamingAppData }, { L"localappdata", &FOLDERID_LocalAppData }, { L"startup", &FOLDERID_Startup }, { L"programfiles", &FOLDERID_ProgramFiles } };
    if (to.empty()) if (auto k = known.find(name); k != known.end()) { LPWSTR s = nullptr; if (SUCCEEDED(SHGetKnownFolderPath(*k->second, 0, nullptr, &s))) to = s; CoTaskMemFree(s); }
    if (to.empty() && name == L"addons") to = addonDir;
    return to.empty() ? path : rest.empty() ? to : Join(to, rest);
}
void HistoryMenu(Pane& p, bool fwd, POINT q) {
    Tab& t = p.t();
    auto &from = fwd ? t.fwd : t.back, &to = fwd ? t.back : t.fwd;
    HMENU m = CreatePopupMenu();
    int n = std::min(25, (int)from.size());
    std::map<UINT, wstring> places;
    for (int i = 0; i < n; i++) { auto& d = from[from.size() - 1 - i]; PlaceItem(m, i + 1, d, d.empty() ? L"This PC" : d); places[i + 1] = d; }
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, 0, 46, L"Show the whole history\tCtrl+Shift+H");
    int c = ShowMenu(m, q, false, &places);
    DestroyMenu(m);
    if (c == 46) { ShowHistory(p); return; }
    if (c < 1) return;
    wstring here = t.path;
    for (int i = 0; i < c; i++) { to.push_back(here); here = from.back(); from.pop_back(); }
    Go(p, here, false);
}
void FolderMenu(Pane& p, const wstring& dir, POINT q) {
    vector<Entry> v;
    DWORD e = 0;
    if (dir.empty()) v = DriveItems(false); else { ListFolder(dir, hidden, v, e); SortByName(v); }
    std::erase_if(v, [](const Entry& x) { return !x.isDir(); });
    HMENU m = CreatePopupMenu();
    wstring here = p.t().path;
    for (size_t i = 0; i < v.size() && i < 400; i++) {
        wstring full = Join(dir, v[i].name), label = v[i].shown();
        bool on = SameText(full, here) || (here.size() > full.size() && SameText(here.substr(0, full.size()), full) && (full.back() == L'\\' || here[full.size()] == L'\\'));
        PictureItem(m, (UINT)i + 1, label, IconBitmap(PathIcon(full, v.size() < 60)), on ? MFS_CHECKED : 0);
    }
    if (v.empty()) AppendMenuW(m, MF_GRAYED, 0, L"No folders inside");
    std::map<UINT, wstring> places;
    for (size_t i = 0; i < v.size() && i < 400; i++) places[(UINT)i + 1] = Join(dir, v[i].name);
    int c = TrackPlaces(m, q, places);
    DestroyMenu(m);
    if (c > 0) Go(p, Join(dir, v[c - 1].name));
}
// Pastes files so that it can be undone; a copied picture or text becomes a new file.
bool Paste(const wstring& dest) {
    if (!OpenClipboard(wnd)) return false;
    vector<wstring> files;
    wstring text;
    HBITMAP bmp = nullptr;
    bool cut = false;
    if (auto h = (HDROP)GetClipboardData(CF_HDROP)) {
        for (UINT i = 0, n = DragQueryFileW(h, ~0u, nullptr, 0); i < n; i++) { wstring s(DragQueryFileW(h, i, nullptr, 0), 0); DragQueryFileW(h, i, s.data(), (UINT)s.size() + 1); files.push_back(s); }
        if (HANDLE e = GetClipboardData(RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT))) if (auto* d = (DWORD*)GlobalLock(e)) { cut = (*d & DROPEFFECT_MOVE) && !(*d & DROPEFFECT_COPY); GlobalUnlock(e); }
    } else if (!IsClipboardFormatAvailable(RegisterClipboardFormatW(CFSTR_FILEDESCRIPTORW)) && !IsClipboardFormatAvailable(RegisterClipboardFormatW(CFSTR_SHELLIDLIST))) {
        if (HANDLE b = GetClipboardData(CF_BITMAP)) bmp = (HBITMAP)CopyImage(b, IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION);
        else text = ClipText();
    }
    if (cut) EmptyClipboard();
    CloseClipboard();
    if (!files.empty()) { Transfer(cut ? Op::Move : Op::Copy, files, dest); return true; }
    if (!bmp && text.empty()) return PasteInto(wnd, dest);
    wstring base = bmp ? L"Pasted picture" : L"Pasted text", x = bmp ? L".png" : L".txt", to = Join(dest, base + x);
    for (int i = 2; Exists(to); i++) to = Join(dest, base + L" " + std::to_wstring(i) + x);
    bool ok = bmp ? SavePng(bmp, to) : WriteAll(to, U8(text));
    if (bmp) DeleteObject(bmp);
    if (ok) { Remember(L"Paste " + Leaf(to), {}, { to }); A().t().wantFocus = Leaf(to); Refresh(); }
    return ok;
}
COLORREF Readable(COLORREF c) { return light && Brightness(c) > .35 ? Mix(c, RGB(0, 0, 0), (Brightness(c) - .35) * 1.05) : c; }  // colors chosen for dark themes
// Theme, accent color and switches. Addons change these through app.settings.
void ApplySettings() {
    ReadIconSet();
    ReadBars();
    wstring th = setJ[L"theme"].str(L"dark");
    light = th == L"light";
    const Look& k = light ? kLight : th == L"black" ? kBlack : kDark;
    C::bg = k.bg; C::bar = k.bar; C::line = k.line; C::text = k.text; C::dim = k.dim; C::hot = k.hot; C::stripe = k.stripe; C::thumb = k.thumb; C::warn = k.warn; C::field = k.field;
    COLORREF a = ParseColor(setJ[L"accent"].str(), RGB(77, 184, 168));
    double lum = Brightness(a);
    C::accent = light ? Readable(a) : !light && lum < .35 ? Mix(a, RGB(255, 255, 255), .4) : a;
    C::sel = Mix(C::bg, C::accent, light ? .22 : .28);
    C::hotText = Mix(C::accent, C::text, .4);
    gridLines = setJ[L"gridLines"].b(); checks = setJ[L"checkboxes"].b(); g_friendlyDates = setJ[L"friendlyDates"].b(true);
    if (setAppMode) setAppMode(light ? 3 : 2);
    if (flushMenus) flushMenus();
    DarkFrame(wnd);
    for (HWND h : { P[0].list, P[1].list, tree, con, tipWnd }) Themed(h);
    for (auto& r : runs) if (r->cv.h) Themed(r->cv.h);
    for (HWND f : frames) DarkFrame(f);
    for (auto& t : tools) ThemePanel(*t);
    TreeView_SetBkColor(tree, C::bg);
    TreeView_SetTextColor(tree, C::text);
    for (auto& p : P) if (!p.tabs.empty()) Arrange(p);
    Layout();
    CustomRedraw();
    RedrawWindow(wnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_FRAME);
    for (HWND f : frames) RedrawWindow(f, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_FRAME);
}
void Do(const wstring& c) {
    Pane& p = A();
    Tab& t = p.t();
    if (t.bin) {
        static const std::set<wstring> not_here{ L"cut", L"copy", L"copy-other", L"move-other", L"rename", L"edit-details" };
        if (c == L"trash" || c == L"erase") { EraseBin(p); return; }
        if (not_here.count(c) || c.rfind(L"rate", 0) == 0) { if (!Selected(p).empty()) Toast(L"Restore it first: right-click, then Restore"); return; }
    }
    auto view = [&] { SaveView(t); Arrange(p); if (t.focus >= 0) Reveal(p, t.focus); Redraw(); };
    if (c == L"thumbs") { t.thumbs = !t.thumbs; t.compact = false; view(); }
    else if (c == L"thumbs-on" || c == L"details" || c == L"list" || c == L"pics") { t.thumbs = c == L"thumbs-on"; t.compact = c == L"list"; t.pics = c == L"pics"; view(); }
    else if (c == L"checks" || c == L"grid") { setJ.set(c == L"grid" ? L"gridLines" : L"checkboxes", J(!(c == L"grid" ? gridLines : checks))); ApplySettings(); }
    else if (c == L"view-default") { setJ.set(L"view", ViewJ(t)); Toast(L"Folders without a view of their own will look like this"); }
    else if (c == L"view-reset") { std::erase_if(viewsJ.o, [&](auto& x) { return x.first == Lower(t.path); }); ApplyView(t); Load(p, t); }
    else if (c == L"undo-list") { POINT q{ p.pathR.left + S(40), p.pathR.bottom }; ClientToScreen(wnd, &q); Popup(L"undo", q); }
    else if (c == L"hidden") { hidden = !hidden; Refresh(); }
    else if (c == L"dual") { dual = !dual; Layout(); if (dual) Load(P[1 - act], P[1 - act].t()); SetFocus(A().list); }
    else if (c == L"tree") { showTree = !showTree; Layout(); TreeSync(); }
    else if (c == L"detail") { EndInfo(true); showDetail = !showDetail; Layout(); InfoSync(); }
    else if (c == L"edit-details") EditDetails();
    else if (c == L"palette") OpenPalette();
    else if (c.rfind(L"rate", 0) == 0 && c.size() == 5) RateSelection(c[4] - L'0');
    else if (c == L"output") { if (ConsoleUp()) HideDock(); else { ShowDock(nullptr); if (shown) ConFit(*shown); } }
    else if (c == L"bottom") { if (DockUp()) HideDock(); else { ShowDock(front); FocusTool(); } }
    else if (c == L"shell") OpenShell();
    else if (c == L"refresh") { g_cells.clear(); for (auto& q : P) { q.disk.at = 0; q.facts.path = L"?"; } Refresh(); InfoSync(true); }
    else if (c == L"up") { if (!t.path.empty()) Go(p, Parent(t.path)); }
    else if (c == L"back") Back(p);
    else if (c == L"forward") Back(p, true);
    else if (c == L"path") { RECT r = p.pathR; r.left += S(142); r.right -= S(118); StartEdit(Ed::Path, act, r, t.path); }
    else if (c == L"search") {
        if (searchCb && !searchR.right) { wstring s = searchText; if (Ask(L"Search", s) && !Trim(s).empty() && js) { searchText = s; js->Call(searchCb, J::Array().push(s)); } }  // no search box on the toolbars
        else if (searchCb) { RECT r = searchR; r.left += S(searchMenu ? SEARCH_MENU_W : 28); r.right -= S(6); StartEdit(Ed::Search, act, r, searchText); } }
    else if (c == L"rename") BeginRename(p);
    else if (c == L"newtab") {  // at the end and in no group, as in a browser
        auto n = std::make_unique<Tab>();
        n->path = n->deep = t.path;
        ApplyView(*n);
        p.tabs.push_back(std::move(n));
        SetTab(p, (int)p.tabs.size() - 1);
        SaveSoon();
    }
    else if (c == L"flat") SetFlat(p, t.flat != Flat::Off ? Flat::Off : (Flat)std::clamp(setJ[L"flatMode"].i((int)Flat::Grouped), 1, 3));
    else if (c == L"history") { if (t.visits) Back(p); else ShowHistory(p); }
    else if (c == L"bin") { if (t.bin) Back(p); else ShowBin(p); }
    else if (c == L"bin-restore") { if (t.bin) RestoreBin(p); }
    else if (c == L"pc") Go(p, L"");
    else if (c == L"customize") Customize(!customizing);
    else if (c == L"grouptab") { wstring n; if (Ask(L"Name for the new group (may stay empty)", n)) NewGroup(p, Picked(p, p.cur), Trim(n)); }
    else if (c == L"swap") { EndEdit(false); std::swap(P[0].tabs, P[1].tabs); std::swap(P[0].cur, P[1].cur); std::swap(P[0].closedTabs, P[1].closedTabs); act = 1 - act; for (auto& q : P) Arrange(q); Watch(0); Watch(1); Redraw(); SaveSoon(); }
    else if (c == L"closetab") CloseTab(p, p.cur);
    else if (c == L"reopen") { if (!p.closedTabs.empty()) { auto n = TabFrom(p.closedTabs.back()); p.closedTabs.pop_back(); p.tabs.insert(p.tabs.begin() + p.cur + 1, std::move(n)); int k = p.cur + 1; Tab* it = p.tabs[k].get(); TidyGroups(); for (int i = 0; i < (int)p.tabs.size(); i++) if (p.tabs[i].get() == it) k = i; SetTab(p, k); } }
    else if (c == L"all" || c == L"invert") { for (int v : t.vis) t.items[v].sel = c == L"all" || !t.items[v].sel; SelChanged(p); }
    else if (c == L"copy" || (c == L"cut" && !t.visits)) { auto s = Selected(p); if (!s.empty() && CopyToClipboard(s, c == L"cut")) Toast((c == L"cut" ? L"Cut " : L"Copied ") + std::to_wstring(s.size()) + (s.size() == 1 ? L" item" : L" items")); }
    else if (c == L"paste") { if (!t.path.empty() && t.results.empty()) { if (!Paste(t.path)) Toast(L"Nothing to paste here"); } }
    else if ((c == L"trash" || c == L"erase" || c == L"cut") && t.visits) Forget(p, false);  // never the folders themselves
    else if (c == L"trash" || c == L"erase") { auto s = Selected(p); if (!s.empty()) FileOp(wnd, c == L"erase" ? Op::Erase : Op::Trash, s, L"", Ran(L"Delete " + Count(s.size()))); }
    else if (c == L"copy-other" || c == L"move-other") {
        Tab& o = P[1 - act].t();
        auto s = Selected(p);
        if (!dual || o.path.empty() || !o.results.empty()) Toast(L"Open a folder in the other pane first");
        else if (!s.empty()) Transfer(c == L"move-other" ? Op::Move : Op::Copy, s, o.path);
    } else if (c == L"newfolder") {
        if (t.path.empty() || !t.results.empty()) { Toast(L"Open a folder first"); return; }
        wstring n = L"New folder";
        for (int i = 2; Exists(Join(t.path, n)); i++) n = L"New folder " + std::to_wstring(i);
        if (Ask(L"New folder", n) && !Trim(n).empty()) {
            n = Trim(n);
            for (auto& c : n) if (c == L'/') c = L'\\';  // a\b\c makes folders inside each other
            if (n.find_first_of(L":*?\"<>|") != wstring::npos || n[0] == L'\\') Toast(L"A name can't contain : * ? \" < > |");
            else if (Exists(Join(t.path, n))) Toast(L"\"" + n + L"\" already exists");
            else if (DWORD e = MakeFolders({ Join(t.path, n) })) Toast(WinError(e));
            else { t.wantFocus = n.substr(0, n.find(L'\\')); Load(p, t); }
        }
    } else if (c == L"undo") {
        UndoSteps(1);
    } else if (c == L"properties") {
        auto s = Selected(p);
        SHELLEXECUTEINFOW x{ sizeof x, SEE_MASK_INVOKEIDLIST, wnd, L"properties" };
        wstring f = s.empty() ? t.path : s[0];
        x.lpFile = f.c_str();
        ShellExecuteExW(&x);
    } else if (c == L"addons") NewTab(p, addonDir);
    else if (c == L"restart") Restart();
    else if (c == L"quit") Quit();
    else if (c == L"reload") { LoadAddons(); Toast(L"Addons reloaded"); }
    else if (c == L"new-addon") {
        wstring n = L"my-addon";
        if (!Ask(L"Name for the new addon", n)) return;
        n = Trim(n);
        wstring f = Join(addonDir, n + L".js");
        if (n.empty() || n.find_first_of(L"\\/:*?\"<>|") != wstring::npos || Exists(f)) { Toast(L"Pick a different name"); return; }
        WriteAll(f, "// " + U8(n) + ": saved changes load straight away.\napp.button({\n  label: '" + U8(n.find(L'\'') == wstring::npos ? n : L"addon") + "', icon: '\\uE768',\n  run: async () => {\n    const files = app.pane.paths;\n    app.toast(files.length + ' selected in ' + app.pane.path);\n    // const r = await app.run(['python', 'C:/tools/thing.py', ...files]);\n  }\n});\n");
        EditAt({ f, 0 });
    } else if (c == L"guide") OpenFile(Join(Parent(addonDir), L"ADDONS.md"));
    else if (c == L"keys") MessageBoxW(wnd, L"Ctrl+K\tFind any command, tab or folder by name\nJust type\tFilter this folder; ~ inverts, Esc clears\nF3\tSearch\nCtrl+F\tFind files\nAlt+D\tType a path\n\nEnter\tOpen\nBackspace\tUp one folder\nTab\tSwitch pane\nMiddle-click\tOpen in a new tab\nDouble-click a blank spot\tUp one folder\nCtrl+B\tFlat view: everything in the subfolders too\nCtrl+Shift+H\tHistory\nCtrl+double-click\tOpen in the other pane\n\nCtrl+E\tEdit details; Tab for the next field, Ctrl+Down for the next file\nAlt+1 to Alt+5\tRate; Alt+0 clears\n\nF2\tRename (Tab or arrows for the next file)\nF5\tRefresh\nF7 / F8\tCopy / move to the other pane\nDelete\tRecycle Bin\nShift+Delete\tDelete permanently\nCtrl+Z\tUndo the last change\nCtrl+Shift+Z\tUndo several changes\n\nCtrl+T / Ctrl+W\tNew / close tab\nCtrl+Tab\tNext tab\nCtrl+click a tab\tPick several, to group, move or close them together\nCtrl+click a heading\tSort by that as well\nCtrl+1 to Ctrl+4\tDetails / thumbnails / with pictures / list\nCtrl+wheel\tThumbnail size in the pane under the mouse\nCtrl+J / Ctrl+`\tShow or hide the bottom panel / its console\nCtrl+click PowerShell or Command Prompt\tRun it as administrator\nCtrl+Shift+R\tReload addons", L"Tandem shortcuts", MB_OK);
}
