// Reading folders into the lists, and moving between them. Included by main.cpp.
#pragma once

void Load(Pane& p, Tab& t, bool keep = true);
void CALLBACK OnFolderChange(void* ctx, BOOLEAN) { PostMessageW(wnd, WM_APP + 2, (WPARAM)ctx, 0); }
void Watch(int i) {
    Pane& p = P[i];
    wstring want = p.t().results.empty() ? p.t().path : L"";
    bool deep = p.t().flat != Flat::Off;
    if (want == p.watched && deep == p.watchDeep) return;
    if (p.wait) UnregisterWaitEx(p.wait, INVALID_HANDLE_VALUE);
    if (p.change) FindCloseChangeNotification(p.change);
    p.wait = p.change = nullptr;
    p.watched = want;
    p.watchDeep = deep;
    if (want.empty()) return;
    HANDLE h = FindFirstChangeNotificationW(LongPath(want).c_str(), deep, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE);
    if (h == INVALID_HANDLE_VALUE) return;
    p.change = h;
    RegisterWaitForSingleObject(&p.wait, h, OnFolderChange, (void*)(INT_PTR)i, INFINITE, WT_EXECUTEONLYONCE);
}
bool IsPicture(const wstring& x);
void TreeSync();
wstring Alias(const wstring& path);
vector<Entry> ReadBin();
struct Loaded { vector<Entry> items; vector<wstring> groups; wstring error; bool capped = false, cut = false; int ms = 0; };
void Visited(const wstring& path);
void ReadDrives(bool now = false);
wstring DriveLabel(const wstring& root) { auto it = g_drives.find(root); return root.substr(0, 2) + (it == g_drives.end() || it->second.name.empty() ? L"" : L"  " + it->second.name); }
vector<std::pair<wstring, DriveFacts>> places;  // network places beyond the drive letters
vector<Entry> DriveItems(bool all = true) {
    vector<Entry> r;
    wchar_t b[512];
    GetLogicalDriveStringsW(512, b);
    for (wchar_t* p = b; *p; p += wcslen(p) + 1) { Entry e; e.name = p; e.attr = FILE_ATTRIBUTE_DIRECTORY; e.label = DriveLabel(p); r.push_back(std::move(e)); }
    if (all) for (auto& x : places) { Entry e; e.name = x.first; e.attr = FILE_ATTRIBUTE_DIRECTORY; e.label = x.second.name; r.push_back(std::move(e)); }
    return r;
}
// Puts what was read on show, in whichever tab still wants it.
void Finish(int gen, std::shared_ptr<Loaded> L, bool keep, bool last) {
    for (int i = 0; i < DOCKS; i++) for (auto& tp : P[i].tabs) {
        Tab& t = *tp;
        if (t.gen != gen) continue;
        std::unordered_set<wstring> sel;
        wstring foc;
        if (keep || t.partial) {
            for (auto& e : t.items) if (e.sel) sel.insert(Full(t, e));
            if (t.focus >= 0 && t.focus < (int)t.vis.size()) foc = Full(t, t.items[t.vis[t.focus]]);
        }
        t.partial = !last;
        bool explicitFocus = last && !t.wantFocus.empty();
        if (explicitFocus) { foc = Rooted(t.wantFocus) ? t.wantFocus : Join(t.path, t.wantFocus); sel = { foc }; t.wantFocus.clear(); }
        for (auto& e : L->items) e.sel = !sel.empty() && sel.count(Full(t, e)) > 0;
        t.items = std::move(L->items);
        t.groupNames = std::move(L->groups);
        t.error = L->error;
        t.focus = t.anchor = -1;
        if (last) {
            t.loading = t.fresh = false;
            t.walkMs = L->ms;
            if (L->capped) Toast(L"Showing the first 200,000 items");
            else if (L->cut) Toast(L"Stopped: showing the " + std::to_wstring(t.items.size()) + L" items found so far");
            if (t.autoView && !t.path.empty() && setJ[L"autoThumbs"].b(true)) {  // a folder of pictures opens as thumbnails until told otherwise
                size_t pics = 0, files = 0;
                for (auto& e : t.items) if (!e.isDir()) { files++; pics += IsPicture(Ext(e.name)); }
                if (pics >= 4 && pics * 3 >= files * 2) t.thumbs = true;
            }
            t.autoView = false;
            if (t.wantScroll >= 0) { t.scroll = t.wantScroll; t.wantScroll = -1; }
        }
        if (&t != &P[i].t()) return;
        Arrange(P[i]);
        if (!foc.empty()) for (int v = 0; v < (int)t.vis.size(); v++) if (SameText(Full(t, t.items[t.vis[v]]), foc)) { t.focus = t.anchor = v; if (explicitFocus) Reveal(P[i], v); break; }
        InvalidateRect(wnd, nullptr, FALSE);
        if (!last) return;
        Watch(i);
        UpdateFacts(P[i]);
        SetTimer(wnd, 7, 120, nullptr);
        TreeSync();
        if (!keep) { J x; Fire(L"navigate", t.path, x.set(L"active", J(i == act)).set(L"from", t.from)); }
        return;
    }
}
// Asks an addon for what goes in its list. "again": the user wants it looked up afresh.
void AskFill(const wstring& key, bool again) { if (auto* l = ListOf(key); l && l->fill) PostUI([cb = l->fill, key, again] { if (auto* l = ListOf(key); js && l && l->fill == cb) js->Call(cb, J::Array().push(J(again))); }); }
void Reread(Pane& p) { if (Tab& t = p.t(); t.owner.empty()) Load(p, t); else AskFill(t.owner, true); }
void Load(Pane& p, Tab& t, bool keep) {
    bool prune = std::exchange(t.prune, false);
    if (!t.owner.empty() && (t.fresh || (t.fixed && !prune))) {  // its addon keeps it up to date
        if (t.fresh) { t.loading = true; AskFill(t.owner, false); }
        if (&t == &p.t()) { Watch((int)(&p - P)); UpdateFacts(p); SetTimer(wnd, 7, 120, nullptr); }
        return;
    }
    int gen = t.gen = nextGen++;
    *t.stop = true;
    t.stop = std::make_shared<std::atomic<bool>>(false);
    t.enough = std::make_shared<std::atomic<bool>>(false);
    t.loading = true;
    if (IsDrives(t)) {
        auto L = std::make_shared<Loaded>();
        L->items = DriveItems();
        ArrangeDrives(L->items, t.sort, t.desc, !setJ[L"plainDrives"].b(), L->groups);
        PostUI([=] { Finish(gen, L, keep, true); });
        ReadDrives();
        return;
    }
    auto stop = t.stop, enough = t.enough;
    std::thread([=, path = t.path, open = t.open, res = !t.results.empty(), visits = t.visits, bin = t.bin, have = t.results.empty() ? vector<Entry>() : t.items, sort = t.sort, desc = t.desc, group = t.groupBy, flat = t.flat, fresh = t.fresh, hid = hidden, fixed = t.fixed && !t.results.empty(), names = t.groupNames, then = t.then, ours = !t.owner.empty() && !prune] {
        auto L = std::make_shared<Loaded>();
        DWORD err = 0;
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        vector<wstring> none;
        if (res) {
            L->items = bin ? ReadBin() : have;
            if (!visits && !bin && !ours) std::erase_if(L->items, [&](Entry& e) {  // gone since the search
                if (*stop) return false;
                if (!e.set) return !Exists(At(path, e));
                auto left = std::make_shared<Bundle>(*e.set);
                if (!std::erase_if(left->files, [&](const Entry& f) { return !Exists(At(path, f)); })) return false;
                if (left->files.empty()) return true;
                e.name = left->files[0].name; e.dir = left->files[0].dir; e.size = 0;
                for (auto& f : left->files) e.size += f.size;
                e.set = left;
                return false;
            });
            if (fixed) L->groups = names; else Organize(L->items, path, sort, desc, group, L->groups, *stop, then);
        } else if (flat == Flat::Off) {
            if (!ListFolder(path, hid, L->items, err)) L->error = WinError(err);
            Organize(L->items, path, sort, desc, group, L->groups, *stop, then);
            for (size_t i = 0; i < L->items.size() && !*stop; i++) {  // splice in expanded folders
                if (!L->items[i].isDir()) continue;
                wstring full = At(path, L->items[i]);
                if (!open.count(Lower(full))) continue;
                vector<Entry> kids;
                ListFolder(full, hid, kids, err);
                for (auto& k : kids) { k.dir = full; k.depth = L->items[i].depth + 1; }
                Organize(kids, full, sort, desc, -1, none, *stop, then);
                for (auto& k : kids) k.group = L->items[i].group;  // stays under the heading its folder is under
                L->items[i].open = true;
                L->items.insert(L->items.begin() + i + 1, std::make_move_iterator(kids.begin()), std::make_move_iterator(kids.end()));
            }
        } else {
            // Reads the whole tree in the order it would be browsed: a folder, then what is in it. What has been found so far goes on show now and then.
            struct Dir { wstring path; vector<Entry> v; size_t at = 0; };
            const bool nested = flat == Flat::Grouped;  // keeps that order; the others sort everything together at the end
            vector<Dir> in(1);
            in[0].path = path;
            if (!ListFolder(path, hid, in[0].v, err)) L->error = WinError(err);
            auto tidy = [&](vector<Entry>& v, const wstring& at) { vector<wstring> no; if (nested) Organize(v, at, sort, desc, -1, no, *stop, then); else SortByName(v); };
            tidy(in[0].v, path);
            auto ahead = std::make_unique<ReadAhead>(hid, tidy);
            ahead->Start(path, in[0].v);
            ULONGLONG t0 = GetTickCount64(), next = t0 + 300;
            while (!in.empty() && !*stop && !*enough) {
                Dir& d = in.back();
                if (d.at == d.v.size()) { in.pop_back(); continue; }
                Entry e = std::move(d.v[d.at++]);
                Dir kid;
                bool into = ReadAhead::Into(e);
                if (into) kid.path = Join(d.path, e.name);
                if (flat != Flat::Files || !e.isDir()) { e.dir = d.path; e.depth = nested ? std::min((int)in.size() - 1, 8) : 0; L->items.push_back(std::move(e)); }
                if (L->items.size() >= 200000) { L->capped = true; break; }
                if (!into) continue;
                kid.v = ahead->Take(kid.path);
                in.push_back(std::move(kid));
                if (ULONGLONG now = GetTickCount64(); fresh && now > next && !L->items.empty()) {
                    auto part = std::make_shared<Loaded>(*L);
                    bool slow = sort >= C_PROP || group >= C_PROP;  // needs every file opened; that can wait for the end
                    if (!nested) Organize(part->items, path, slow ? C_NAME : sort, !slow && desc, slow ? -1 : group, part->groups, *stop, slow ? vector<std::pair<int, bool>>() : then);
                    if (!*stop) PostUI([=] { Finish(gen, part, keep, false); });
                    next = GetTickCount64() + std::max<ULONGLONG>(400, (GetTickCount64() - now) * 6);
                }
            }
            ahead.reset();
            L->cut = *enough;
            L->ms = (int)(GetTickCount64() - t0);
            if (!nested) Organize(L->items, path, sort, desc, group, L->groups, *stop, then);
        }
        CoUninitialize();
        if (!*stop) PostUI([=] { Finish(gen, L, keep, true); });
    }).detach();
}
wstring TreePath(HTREEITEM i);
// Fresh facts about one drive arrived: every This PC on show takes them in.
void DrivesChanged() {
    for (auto& p : P) for (auto& tp : p.tabs) if (Tab& t = *tp; !t.isApp() && IsDrives(t) && !t.loading) {
        std::set<wstring> sel;
        wstring foc = t.focus >= 0 && t.focus < (int)t.vis.size() ? t.items[t.vis[t.focus]].name : L"";
        for (auto& e : t.items) if (e.sel) sel.insert(e.name);
        t.items = DriveItems();
        for (auto& e : t.items) e.sel = sel.count(e.name) > 0;
        ArrangeDrives(t.items, t.sort, t.desc, !setJ[L"plainDrives"].b(), t.groupNames);
        if (&t != &p.t()) continue;
        Arrange(p);
        for (int v = 0; v < (int)t.vis.size(); v++) if (t.items[t.vis[v]].name == foc) t.focus = t.anchor = v;
    }
    for (HTREEITEM i = TreeView_GetRoot(tree); i; i = TreeView_GetNextSibling(tree, i)) {
        wstring s = DriveLabel(TreePath(i));
        TVITEMW x{ TVIF_TEXT, i };
        x.pszText = s.data();
        TreeView_SetItem(tree, &x);
    }
    InvalidateRect(wnd, nullptr, FALSE);
}
// Each drive is asked on a thread of its own, so one that sleeps or is unreachable holds up nobody.
void ReadDrives(bool now) {
    static std::set<wstring> busy;
    static ULONGLONG at = 0;
    if (!now && at && GetTickCount64() - at < 3000) return;
    at = GetTickCount64();
    for (auto& e : DriveItems(false)) if (busy.insert(e.name).second) std::thread([root = e.name] {
        DriveFacts f = ReadDrive(root);
        PostUI([=] { busy.erase(root); auto& old = g_drives[root]; if (f.away && !old.name.empty() && f.name.empty()) { wstring n = old.name; old = f; old.name = n; } else old = f; DrivesChanged(); });
    }).detach();
    if (busy.insert(L"").second) std::thread([] {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        auto v = NetworkPlaces();
        CoUninitialize();
        PostUI([v] { busy.erase(L""); places = v; for (auto& x : v) g_drives[x.first] = x.second; DrivesChanged(); });
    }).detach();
}
J ViewJ(const Tab& t) {
    J v, th = J::Array();
    for (auto& x : t.then) th.push(J::Array().push(x.first).push(J(x.second)));
    v.set(L"sort", t.sort).set(L"desc", J(t.desc)).set(L"thumbs", J(t.thumbs)).set(L"compact", J(t.compact)).set(L"pics", J(t.pics)).set(L"groupBy", t.groupBy).set(L"columns", ToJ(t.show)).set(L"then", th);
    return v;
}
wstring ViewKey(const Tab& t) { return t.owner.empty() ? Lower(t.path) : L"|" + t.owner; }
void SaveView(Tab& t) { if ((t.results.empty() || !t.owner.empty()) && !t.visits) viewsJ.set(ViewKey(t).c_str(), ViewJ(t)); }
void ApplyView(Tab& t) {
    const J& own = viewsJ[ViewKey(t).c_str()];
    const J& v = own.t == J::Obj || t.path.empty() ? own : setJ[L"view"];  // This PC has a look of its own
    t.autoView = v.t != J::Obj;
    t.then.clear();
    for (auto& x : v[L"then"].a) if (int id = x.at(0).i(); id < C_FOLDERSIZE || id >= C_PROP) t.then.push_back({ id, x.at(1).b() });
    t.sort = v[L"sort"].i(C_NAME);
    if (t.sort >= C_FOLDERSIZE && t.sort < C_PROP) t.sort = C_NAME;  // addon columns are numbered afresh each run
    t.desc = v[L"desc"].b();
    t.thumbs = v[L"thumbs"].b(); t.compact = v[L"compact"].b(); t.pics = v[L"pics"].b();
    t.groupBy = v[L"groupBy"].i(-1);
    t.show = v[L"columns"].list();
    if (!t.owner.empty() && t.autoView) { t.autoView = false; t.thumbs = true; }
}
void EndEdit(bool commit);
void ShowFolder(Pane& p);
void NewTab(Pane& p, const wstring& path, bool focus = true);
bool ShellName(const wstring& p);
void OpenShellName(Pane& p, const wstring& name, bool tab);
void Go(Pane& p, wstring path, bool push = true) {
    EndEdit(false);
    if (ShellName(Trim(path))) { OpenShellName(p, Trim(path), false); return; }
    wstring focus;
    if (!path.empty()) {
        path = CleanPath(Alias(path));
        if (!IsDir(path)) {
            if (!Exists(path)) { Toast(L"Can't find " + path); return; }
            focus = Leaf(path);
            path = Parent(path);
        }
    }
    ShowFolder(p);
    Tab& t = p.t();
    Visited(path);
    if (!t.owner.empty() || (t.lock && !SameText(t.path, path))) { NewTab(p, path); p.t().wantFocus = focus; return; }  // a locked tab stays where it is, and so does the list of an addon
    if (push && (t.path != path || !t.results.empty())) { t.back.push_back(t.path); t.fwd.clear(); }
    if (focus.empty() && !t.path.empty() && SameText(Parent(t.path), path)) focus = path.empty() ? t.path : Leaf(t.path);
    if (t.results.empty() && !t.loading) t.spots[Lower(t.path)] = { t.flat, t.scroll, t.focus >= 0 && t.focus < (int)t.vis.size() ? t.items[t.vis[t.focus]].name : L"" };
    Spot back;
    if (!push) if (auto s = t.spots.find(Lower(path)); s != t.spots.end()) back = s->second;
    if (focus.empty() && back.flat == Flat::Off) focus = back.focus;
    if (!Under(t.deep, path) && !SameText(t.deep, path)) t.deep = path;
    t.from = t.path;
    t.path = path; t.results.clear(); t.visits = t.bin = false; t.filter.clear(); t.items.clear(); t.open.clear(); t.scroll = 0; t.flat = back.flat; t.fresh = true; t.wantFocus = focus; t.wantScroll = back.scroll ? back.scroll : -1;
    ApplyView(t);
    Arrange(p);
    Load(p, t, false);
    InvalidateRect(wnd, nullptr, FALSE);
}
void Back(Pane& p, bool fwd = false) {
    Tab& t = p.t();
    auto &from = fwd ? t.fwd : t.back, &to = fwd ? t.back : t.fwd;
    if (from.empty()) return;
    wstring d = from.back();
    from.pop_back();
    to.push_back(t.path);
    Go(p, d, false);
}
J TabJ(const Tab& t);
std::unique_ptr<Tab> TabFrom(const J& j);
TabGroup* GroupBy(int id);
void TidyGroups();
void SaveSoon();
int NearestTab(const Pane& p, int i, int notIn);
void Layout();
std::unique_ptr<Tab> TakeTab(int i, int k);
void CloseApp(DockTab* in);
void FixAct();
void SetTab(Pane& p, int i) {
    EndEdit(true);
    if (p.tabs.empty()) { Layout(); return; }
    p.cur = std::clamp(i, 0, (int)p.tabs.size() - 1);
    Tab& t = p.now();
    t.used = ++useCount;
    if (auto g = GroupBy(t.group)) g->shut = false;
    if (p.placed != (t.isApp() ? (const void*)t.in : &p)) Layout();
    if (!t.isApp()) { Arrange(p); Load(p, t); }
    Redraw();
}
// Brings the folder back into view where an app covers it.
void ShowFolder(Pane& p) { if (int i = p.last(); !p.folder() && i >= 0) SetTab(p, i); }
void NewTab(Pane& p, const wstring& path, bool focus) {
    if (ShellName(path)) { OpenShellName(p, path, true); return; }
    auto t = std::make_unique<Tab>();
    t->path = path.empty() ? L"" : CleanPath(path);
    if (!t->path.empty() && !IsDir(t->path) && Exists(t->path)) { t->wantFocus = Leaf(t->path); t->path = Parent(t->path); }  // a file: its folder, with the file selected
    t->deep = t->path;
    ApplyView(*t);
    if (!p.tabs.empty()) t->group = p.now().group;  // opened from a tab in a group, so it joins
    p.tabs.insert(p.tabs.begin() + (p.tabs.empty() ? 0 : p.cur + 1), std::move(t));
    SaveSoon();
    if (focus) SetTab(p, p.tabs.size() == 1 ? 0 : p.cur + 1); else Redraw();
}
void CloseTab(Pane& p, int i) {
    int pi = (int)(&p - P);
    if (p.tabs[i]->lock) { Toast(L"This tab is locked"); return; }
    if (p.tabs[i]->isApp()) { CloseApp(p.tabs[i]->in); return; }
    if (pi <= MID2 && p.tabs[i]->owner.empty() && std::count_if(p.tabs.begin(), p.tabs.end(), [](auto& t) { return !t->isApp(); }) < 2) return;  // the last folder stays
    if (p.tabs[i]->owner.empty()) p.closedTabs.push_back(TabJ(*p.tabs[i]));  // an addon opens its own again
    *p.tabs[i]->stop = true;
    TakeTab(pi, i);
    FixAct();
    SetTab(p, p.cur);
    TidyGroups();
    SaveSoon();
}
// Puts a fresh copy of a list in place of the old one: the selection, the filter and the scrolling stay.
bool Refill(Pane& p, Tab& t, vector<Entry> v, vector<wstring> groups) {
    bool shown = &t == &p.t();
    if (shown && edMode == Ed::Rename && &P[edPane] == &p) return false;  // not while a name is being typed
    std::unordered_set<wstring> sel;
    wstring foc = t.focus >= 0 && t.focus < (int)t.vis.size() ? Full(t, t.items[t.vis[t.focus]]) : L"";
    for (auto& e : t.items) if (e.sel) sel.insert(Full(t, e));
    for (auto& e : v) e.sel = !sel.empty() && sel.count(Full(t, e)) > 0;
    *t.stop = true;
    t.gen = nextGen++;
    t.items = std::move(v); t.fixed = !groups.empty(); t.groupNames = std::move(groups); t.loading = false; t.focus = t.anchor = -1;
    if (!shown) return true;
    Arrange(p);
    for (int i = 0; i < (int)t.vis.size() && t.focus < 0; i++) if (Full(t, t.items[t.vis[i]]) == foc) t.focus = t.anchor = i;
    UpdateFacts(p);
    SetTimer(wnd, 7, 120, nullptr);
    InvalidateRect(wnd, nullptr, FALSE);
    return true;
}
// "keep": when that list is on show already, only what is in it changes.
void ShowResults(Pane& p, const wstring& title, vector<Entry> v, vector<wstring> groups = {}, bool keep = false) {
    if (!p.t().owner.empty()) { NewTab(p, L""); keep = false; }
    Tab& t = p.t();
    if (keep && t.results == title) { Refill(p, t, std::move(v), std::move(groups)); return; }
    if (t.results.empty()) { t.back.push_back(t.path); t.fwd.clear(); }
    t.gen = nextGen++;
    *t.stop = true;
    t.results = title; t.items = std::move(v); t.fixed = !groups.empty(); t.groupNames = std::move(groups); t.filter.clear(); t.error.clear(); t.scroll = 0; t.focus = t.anchor = -1; t.loading = false; t.flat = Flat::Off; t.visits = t.bin = false;
    Arrange(p);
    Watch((int)(&p - P));
    InvalidateRect(wnd, nullptr, FALSE);
}
void Refresh() { for (auto& p : P) if (p.last() >= 0) { p.t().prune = true; Load(p, p.t()); } }
void SetFlat(Pane& p, Flat f) {
    Tab& t = p.t();
    if (t.path.empty() || !t.results.empty()) { Toast(L"Flat view needs a folder"); return; }
    if (f != Flat::Off) { setJ.set(L"flatMode", (int)f); t.fresh = true; }
    t.flat = f;
    t.scroll = 0;
    Load(p, t);
    InvalidateRect(wnd, nullptr, FALSE);
}
