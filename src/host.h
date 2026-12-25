// What addons can call, and loading them. The calls that start with "test." only work under --test. Included by main.cpp.
#pragma once

void PaintInfoNow() { HDC s = GetDC(nullptr), d = CreateCompatibleDC(s); RECT c; GetClientRect(I.h, &c); HBITMAP b = CreateCompatibleBitmap(s, std::max<int>(1, c.right), std::max<int>(1, c.bottom)); auto o = SelectObject(d, b); PaintInfo(d, c); SelectObject(d, o); DeleteObject(b); DeleteDC(d); ReleaseDC(nullptr, s); }
J Fail(const wstring& s) { J j; j.set(L"__error", s); return j; }
wstring JsLogPath() { return Join(dataDir, L"addon-log.txt"); }
void LogLine(const string& s) {
    string old;
    ReadAll(JsLogPath(), old);
    if (old.size() > 200000) old.erase(0, 100000);
    WriteAll(JsLogPath(), old + s + "\r\n");
}
void AddonError(const wstring& e) {
    Toast(L"Addon problem: " + e.substr(0, e.find(L'\n')));
    toastAt = ErrorSpot(e);
    SYSTEMTIME s;
    GetLocalTime(&s);
    char b[40];
    sprintf_s(b, "%02d:%02d:%02d  ", s.wHour, s.wMinute, s.wSecond);
    LogLine(b + U8(e));
}
bool Snapshot(const wstring& file);
void SaveSession();
void PaintMainNow() { HDC s = GetDC(nullptr), d = CreateCompatibleDC(s); PaintMain(d, {}); DeleteDC(d); ReleaseDC(nullptr, s); }  // so that what is where is up to date
bool SavePng(HBITMAP b, const wstring& file);
J TabJ(const Tab& t) {
    J j, g;
    if (t.isApp()) j.set(L"app", t.app);
    j.set(L"path", t.path).set(L"name", t.name).set(L"lock", J(t.lock)).set(L"color", ColorText(t.color));
    if (t.flat != Flat::Off) j.set(L"flat", (int)t.flat);
    if (t.bin) j.set(L"bin", J(true));
    if (!t.owner.empty()) j.set(L"list", t.owner).set(L"title", t.results);
    if (auto x = GroupBy(t.group)) j.set(L"group", g.set(L"id", x->id).set(L"name", x->name).set(L"color", ColorText(x->color)).set(L"shut", J(x->shut)));
    return j;
}
std::unique_ptr<Tab> TabFrom(const J& j) {  // older sessions stored just the path
    auto t = std::make_unique<Tab>();
    t->app = j[L"app"].str();
    if (t->app == L"|details") t->in = &I; else if (t->app == L"|tree") t->in = &treeTab;
    t->path = t->deep = j.t == J::Str ? j.s : j[L"path"].str();
    t->name = j[L"name"].str(); t->lock = j[L"lock"].b(); t->color = ParseColor(j[L"color"].str());
    t->flat = t->path.empty() ? Flat::Off : (Flat)std::clamp(j[L"flat"].i(), 0, 3);
    t->fresh = true;
    if (t->owner = j[L"list"].str(); !t->owner.empty()) { t->results = j[L"title"].str(L"List"); t->path.clear(); t->flat = Flat::Off; }
    if (const J& g = j[L"group"]; g.t == J::Obj) {  // joins the group if it is still there, else brings it back
        int id = g[L"id"].i();
        COLORREF c = ParseColor(g[L"color"].str(), kColors[0].second);
        wstring name = g[L"name"].str();
        for (auto& x : tabGroups) if ((x.id == id || x.was == id) && x.name == name && x.color == c) t->group = x.id;
        if (!t->group) { TabGroup x{ id > 0 && !GroupBy(id) ? id : FreeGroupId(), name, c, g[L"shut"].b(), id }; tabGroups.push_back(x); t->group = x.id; }
    }
    ApplyView(*t);
    if (j[L"bin"].b()) SetupBin(*t);
    return t;
}
// Sends text to a program listening on a named pipe. False when none is. The sending is done in the background, in order.
wstring TestPipe() { return testMode ? L"tandem-test." + std::to_wstring(GetCurrentProcessId()) + L"." : L""; }  // tests must not reach real programs, or each other
bool SendPipe(wstring name, const string& text) {
    static Pool pool(1, true);
    static const wstring sid = UserSid();
    if (size_t at = name.find(L"{user}"); at != wstring::npos) name.replace(at, 6, sid);
    name = L"\\\\.\\pipe\\" + TestPipe() + name;
    if (!WaitNamedPipeW(name.c_str(), 1) && GetLastError() == ERROR_FILE_NOT_FOUND) return false;
    pool.add([name, text] {
        for (int i = 0; i < 20; i++) {
            HANDLE h = CreateFileW(name.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
            if (h != INVALID_HANDLE_VALUE) { DWORD put; WriteFile(h, text.data(), (DWORD)text.size(), &put, nullptr); CloseHandle(h); return; }
            if (GetLastError() != ERROR_PIPE_BUSY) return;
            if (!WaitNamedPipeW(name.c_str(), 100)) Sleep(5);
        }
    });
    return true;
}
// Where app.listFile puts its files. A program may still be reading one after Tandem has closed, so they are cleared away a day later.
wstring ListDir() {
    wchar_t t[MAX_PATH]{};
    GetTempPathW(MAX_PATH, t);
    wstring dir = Join(t, L"tandem-lists");
    CreateDirectoryW(dir.c_str(), nullptr);
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    auto ticks = [](const FILETIME& f) { return (uint64_t)f.dwHighDateTime << 32 | f.dwLowDateTime; };
    vector<Entry> v;
    DWORD err = 0;
    ListFolder(dir, true, v, err);
    for (auto& e : v) if (!e.isDir() && ticks(e.mt) + 864000000000ull < ticks(now)) DeleteFileW(Join(dir, e.name).c_str());
    return dir;
}
bool addonsLeaving = false;  // they are being loaded again
// The items an addon gives for a list. Each is a path, what app.find gave for it, or { label, files, note, kind, picture } for one tile.
vector<Entry> ReadItems(const J& items, const J& names, vector<wstring>& groups) {
    vector<Entry> v;
    size_t at = 0;
    // A path, or what app.find gave for it, which saves asking the disk again
    auto file = [](const J& x, Entry& e) {
        wstring f = x.t == J::Obj ? x[L"path"].str() : x.str();
        if (x.t == J::Obj && x[L"modified"].t == J::Num && x[L"size"].t == J::Num) {
            uint64_t ms = (uint64_t)((x[L"modified"].num() + 11644473600000.0) * 10000);
            e.name = Leaf(f); e.size = (uint64_t)x[L"size"].num(); e.attr = x[L"isDir"].b() ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
            e.mt = e.ct = { (DWORD)ms, (DWORD)(ms >> 32) };
        } else if (!EntryAt(f, e)) return false;
        e.dir = Parent(f);
        return true;
    };
    for (auto& f : items.a) {
        wstring g = names.at(at++).str();
        Entry e;
        if (f.t == J::Obj && f[L"files"].t == J::Arr) {
            auto set = std::make_shared<Bundle>();
            uint64_t size = 0;
            for (auto& x : f[L"files"].a) if (Entry k; file(x, k)) { size += k.size; set->files.push_back(std::move(k)); }
            if (set->files.empty()) continue;
            set->note = f[L"note"].str(); set->kind = f[L"kind"].str(); set->picture = f[L"picture"].str();
            if (const J& b = f[L"ball"]; b.t == J::Obj) {  // which of the files are its maps
                int i = 0;
                for (auto k : { L"color", L"normal", L"rough", L"metal", L"dark" }) set->ball[i++] = b[k].i(-1);
                i = 0;
                for (auto k : { L"roughAt", L"metalAt", L"darkAt" }) set->ballAt[i++] = std::clamp(b[k].i(), 0, 2);
                set->gloss = b[L"gloss"].b(); set->directX = b[L"directX"].b();
            }
            e = set->files[0];
            e.size = size;
            e.label = f[L"label"].str(e.name);
            e.set = set;
        } else if (!file(f, e)) continue;
        if (!names.a.empty()) { if (groups.empty() || groups.back() != g) groups.push_back(g); e.group = (int)groups.size() - 1; }
        v.push_back(std::move(e));
    }
    return v;
}
struct PressCtrl {  // for the tests: as if Ctrl were down
    BYTE was[256]{};
    bool on;
    explicit PressCtrl(bool b) : on(b) { if (on) { GetKeyboardState(was); BYTE k[256]; memcpy(k, was, 256); k[VK_CONTROL] = 0x80; SetKeyboardState(k); } }
    ~PressCtrl() { if (on) SetKeyboardState(was); }
};
J ItemsJ(const Tab& t, int which) {  // everything shown, the files selected, or (2) the items selected
    if (which && which != 2) return SelectedJ(t);
    J r = J::Array();
    for (int v : t.vis) if (!which || t.items[v].sel) r.push(ItemJ(t, t.items[v]));
    return r;
}
J ListOp(const wstring& op, const J& a) {
    wstring key = a.at(0).str();
    if (op == L"list.reg") {
        if (auto* l = ListOf(key)) { l->fill = a.at(3).i(); return J(); }
        ownLists.push_back({ key, a.at(1).str(), a.at(2).str(), a.at(3).i() });
        if (Place w = ListPlace(key); w && P[w.dock].tabs[w.tab]->fresh) AskFill(key, false);
        return J();
    }
    if (op == L"list.open") { if (wstring d = a.at(2).str(); !d.empty() && DockNamed(d) < 0) return Fail(L"There is no dock called \"" + d + L"\""); OpenList(key, a.at(1).str(L"List"), a.at(2).str(), a.at(3).b()); return J(); }
    if (op == L"list.close") { if (!addonsLeaving) CloseList(key); return J(); }  // it is there for the addon when it is back
    Place w = ListPlace(key);
    if (op == L"list.state") { J r; return r.set(L"open", J((bool)w)).set(L"seen", J(w && Browsing(w.dock) && P[w.dock].cur == w.tab)).set(L"active", J(w && w.dock == act && P[act].cur == w.tab)); }
    if (!w) return op == L"list.items" ? J::Array() : J();
    Tab& t = *P[w.dock].tabs[w.tab];
    bool shown = &t == &P[w.dock].t();
    if (op == L"list.items") return ItemsJ(t, a.at(1).i());
    if (op == L"list.fill") { vector<wstring> groups; auto v = ReadItems(a.at(1), a.at(2), groups); FillList(key, std::move(v), std::move(groups), a.at(3).b()); return J(); }
    if (op == L"list.sift") {
        Sift s;
        wstring word;
        for (wchar_t c : Lower(a.at(1)[L"text"].str()) + L" ") if (c != L' ') word += c; else if (!word.empty()) s.words.push_back(std::exchange(word, L""));
        for (auto& k : a.at(1)[L"kinds"].list()) s.kinds.insert(k);
        s.under = a.at(1)[L"under"].str();
        if (s.words != t.sift.words || s.kinds != t.sift.kinds || !SameText(s.under, t.sift.under)) { t.sift = s; t.scroll = 0; t.focus = t.anchor = -1; }
        if (shown) { Arrange(P[w.dock]); UpdateFacts(P[w.dock]); SetTimer(wnd, 7, 120, nullptr); Redraw(); }
        return (double)std::count_if(t.items.begin(), t.items.end(), [&](const Entry& e) { return Passes(t.sift, e); });
    }
    return J();
}
J Host(const wstring& op, const J& a) {
    auto S0 = [&](int i) { return a.at(i).str(); };
    ToolPanel* front = testMode ? FrontTool() : nullptr;
    if (testMode) for (auto& t : tools) if (t->peek && t->frame) front = t.get();
    auto cbk = [](int id, J v, const wstring& err = L"") { if (js) js->Call(id, J::Array().push(v).push(err)); };
    if (op.rfind(L"list.", 0) == 0) return ListOp(op, a);
    if (op.rfind(L"pane.", 0) == 0) {
        int i = a.at(0).i() ? Other() : act;
        Pane& p = P[i];
        Tab& t = p.t();
        if (op == L"pane.path") return t.path;
        if (op == L"pane.shown") return J(i == act || Browsing(i));
        if (op == L"pane.title") return t.results;
        if (op == L"pane.list") return t.owner;
        if (op == L"pane.items") return ItemsJ(t, a.at(1).b() ? std::max(1, a.at(1).i()) : 0);
        if (op == L"pane.focused") {  // the selected item the keyboard is on, or the first selected one
            if (t.focus >= 0 && t.focus < (int)t.vis.size() && t.items[t.vis[t.focus]].sel) return ItemJ(t, t.items[t.vis[t.focus]]);
            for (int v : t.vis) if (t.items[v].sel) return ItemJ(t, t.items[v]);
            return t.focus >= 0 && t.focus < (int)t.vis.size() ? ItemJ(t, t.items[t.vis[t.focus]]) : J();
        }
        if (op == L"pane.go") { if (a.at(2).b()) NewTab(p, S0(1)); else Go(p, S0(1)); }
        if (op == L"pane.select") { std::set<wstring> n; for (auto& s : a.at(1).list()) n.insert(Lower(s));  // names or full paths
             int f = -1; for (int v = 0; v < (int)t.vis.size(); v++) { Entry& e = t.items[t.vis[v]]; e.sel = n.count(Lower(e.name)) || n.count(Lower(Full(t, e))) || (e.set && std::any_of(e.set->files.begin(), e.set->files.end(), [&](const Entry& f) { return n.count(Lower(Full(t, f))) > 0; })); if (e.sel && f < 0) f = v; } if (f >= 0) { t.focus = t.anchor = f; Reveal(p, f); } UpdateFacts(p); SetTimer(wnd, 7, 120, nullptr); InvalidateRect(p.list, nullptr, FALSE); InvalidateRect(wnd, nullptr, FALSE); PostUI([s = t.path] { Fire(L"select", s); }); }
        if (op == L"pane.refresh") Load(p, t);
        if (op == L"pane.filter") { t.filter = S0(1); Arrange(p); Redraw(); }
        if (op == L"pane.view") {
            wstring v = S0(1);
            if (v == L"thumbs" || v == L"details" || v == L"list" || v == L"pictures") { t.thumbs = v == L"thumbs"; t.compact = v == L"list"; t.pics = v == L"pictures"; Arrange(p); }
            else if (v == L"flat") SetFlat(p, Flat::Mixed); else if (v == L"flat-grouped") SetFlat(p, Flat::Grouped); else if (v == L"flat-files") SetFlat(p, Flat::Files); else if (v == L"flat-off") SetFlat(p, Flat::Off);
            else if (v == L"dates") SetGroup(p, C_DATE);
            else if (v.rfind(L"sort:", 0) == 0 || v.rfind(L"group:", 0) == 0 || v.rfind(L"column:", 0) == 0) {
                size_t c = v.find(L':');
                wstring name = v.substr(c + 1);
                bool desc = !name.empty() && name[0] == L'-', found = false;
                if (desc) name.erase(0, 1);
                if (v[0] == L'g' && name == L"none") { SetGroup(p, -1); return J(); }
                for (auto& k : cols) if (SameText(k.title, name) && (k.id == C_NAME || IsDrives(t) == DriveCol(k.id))) { found = true; if (v[0] == L's') SetSort(p, k.id, desc); else if (v[0] == L'g') SetGroup(p, k.id); else ColumnCommand(p, 2000 + k.id); break; }
                if (!found) return Fail(L"No column called " + name);
            }
            else return Fail(L"Unknown view: " + v);
            Redraw();
        }
        if (op == L"pane.tabs") {
            J r = J::Array();
            for (int k = 0; k < (int)p.tabs.size(); k++) { if (Tab& x = *p.tabs[k]; x.plain()) r.push(TabJ(x).set(L"current", J(&x == &t))); }  // addons only see the folders
            return r;
        }
        if (op == L"pane.tab") { int n = a.at(1).i(); Use(i); for (int k = 0; k < (int)p.tabs.size(); k++) if (p.tabs[k]->plain() && !n--) { SetTab(p, k); break; } SetFocus(p.list); }
        if (op == L"pane.settabs") {
            if (a.at(1).a.empty()) return Fail(L"There must be at least one tab");
            EndEdit(false);
            for (auto& x : p.tabs) if (x->plain()) *x->stop = true;
            std::erase_if(p.tabs, [](auto& x) { return x->plain(); });
            int at = 0;
            p.cur = 0;
            for (auto& x : a.at(1).a) { if (x[L"current"].b()) p.cur = at; J y = x; std::erase_if(y.o, [](auto& v) { return v.first == L"app" || v.first == L"list"; }); p.tabs.insert(p.tabs.begin() + at++, TabFrom(y)); }
            TidyGroups();
            SetTab(p, p.cur);
        }
        if (op == L"pane.show") {
            vector<wstring> groups;
            auto v = ReadItems(a.at(2), a.at(3), groups);
            if (!dual && i <= MID2 && !DockUp(i)) Do(L"dual");  // it can't be seen otherwise
            ShowFolder(p);
            ShowResults(p, S0(1), std::move(v), groups, a.at(4).b());
        }
        return J();
    }
    if (op == L"reg.button") buttons.push_back({ S0(1), S0(2), S0(3), a.at(4).i(), a.at(5).i(), AddonSpot(S0(0), a.at(6).i()), S0(7) });
    else if (op == L"reg.command") { int k = S0(2).empty() ? 0 : ParseKey(S0(2)); if (!S0(2).empty() && !k) return Fail(L"Can't read the shortcut \"" + S0(2) + L"\""); commands.push_back({ S0(1) + (S0(2).empty() ? L"" : L"\t" + S0(2)), k, a.at(3).i(), S0(4), S0(0), AddonSpot(S0(0), a.at(5).i()), S0(6) }); }
    else if (op == L"reg.menu") menus.push_back({ S0(1), a.at(2).i(), a.at(3).i(), S0(4) });
    else if (op == L"reg.search") { searchHint = S0(1); searchCb = a.at(2).i(); searchMenu = a.at(3).i(); }
    else if (op == L"search.hint") { searchHint = S0(0); InvalidateRect(wnd, nullptr, FALSE); }
    else if (op == L"reg.status") statusCbs.push_back({ a.at(1).i(), a.at(2).i() });
    else if (op == L"status.now") { for (auto& c : statusCache) c.second.at = 0; InvalidateRect(wnd, nullptr, FALSE); }
    else if (op == L"pictures.reg") { for (auto& x : a.at(0).list()) pictureMakers[Lower(x)] = a.at(1).i(); for (auto& p : P) InvalidateRect(p.list, nullptr, FALSE); }
    else if (op == L"pictures.made") { pictureAsked.erase(S0(1)); DropThumbs({ S0(0) }); for (auto& p : P) InvalidateRect(p.list, nullptr, FALSE); InfoRedraw(); }
    else if (op == L"pickfolder") { wstring s = S0(0); if (testMode) return testAnswer; return PickFolder(s) ? J(s) : J(L""); }
    else if (op == L"watch") WatchFolders(S0(0), a.at(1).list(), a.at(2).i());
    else if (op == L"showing") return J(testMode || (IsWindowVisible(wnd) && !IsIconic(wnd)) || FramesUp());
    else if (op == L"marks") {
        auto& set = markSets[S0(0)];
        set.clear();
        for (auto& x : a.at(1).o) set[Lower(x.first)] = { ParseColor(x.second[L"color"].str()), x.second[L"icon"].str() };
        for (auto& p : P) InvalidateRect(p.list, nullptr, FALSE);
    } else if (op == L"exec") {
        const J& o = a.at(2);
        std::thread([cb = a.at(0).i(), args = a.at(1).list(), cwd = o[L"cwd"].str(A().t().path), env = o[L"env"], input = o[L"input"].str(), bytes = o[L"bytes"].b(), save = o[L"saveTo"].str(), cbk] {
            QuietRun q = RunQuiet(args, cwd, env, input, bytes, save);
            PostUI([=] { J v; cbk(cb, v.set(L"code", (double)q.code).set(L"output", q.text).set(L"error", q.errText).set(L"cut", J(q.cut)), q.err); });
        }).detach();
    }
    else if (op == L"reg.detail") details.push_back({ S0(1), a.at(2).i() });
    else if (op == L"reg.section") {
        if (S0(1).empty()) return Fail(L"A section needs a title");
        sections.push_back({ S0(1), a.at(2).i(), a.at(3).i(), a.at(4).b() });
        return (int)sections.size() - 1;
    } else if (op == L"section.rows") {
        size_t i = (size_t)a.at(0).i();
        if (i >= sections.size() || sections[i].token != a.at(1).i()) return J();  // the selection has changed since
        Section& x = sections[i];
        x.loading = false; x.error = S0(3); x.have.clear();
        for (auto& r : a.at(2).a) x.have.push_back(r.list());
        InfoRedraw();
    }
    else if (op == L"reg.quick") {
        if (S0(1).size() != 1 || iswalnum(S0(1)[0]) || S0(1)[0] == L'*') return Fail(L"A quick key is one symbol, not a letter, number or *");
        quicks.push_back({ S0(1)[0], S0(2), a.at(3).i() });
    } else if (op == L"markrule") markRules.push_back({ S0(0), { ParseColor(S0(1)), S0(2) } });
    else if (op == L"reg.on") events[S0(1)].push_back(a.at(2).i());
    else if (op == L"reg.column") {
        // An addon may fill the Size column for folders instead of adding its own.
        if (S0(1) == L"Size") { cols.push_back({ C_FOLDERSIZE, L"", L"", 0, true, a.at(4).i() }); return C_FOLDERSIZE; }
        wstring key = L"addon:" + S0(1);
        cols.push_back({ nextCol, key, S0(1), widths.count(key) ? widths[key] : a.at(2).i(90), a.at(3).b(), a.at(4).i() });
        return nextCol++;
    } else if (op == L"cell") {
        int id = a.at(0).i();
        Cell c;
        c.text = S0(3);
        c.has = a.at(4).t == J::Num;
        c.num = a.at(4).num();
        g_cells.put(CellCache::Key(id, S0(1), S0(2)), c);
        for (int i = 0; i < DOCKS; i++) {
            Tab& t = P[i].t();
            InvalidateRect(P[i].list, nullptr, FALSE);
            if (t.sort == id || t.groupBy == id || (id == C_FOLDERSIZE && t.sort == C_SIZE)) SetTimer(wnd, 20 + i, 400, nullptr);  // re-sort once values settle
        }
    } else if (op == L"run") {
        int cb = a.at(0).i();
        RunOpts o;
        o.args = a.at(1).list();
        o.cwd = S0(2);
        o.title = S0(3);
        wstring show = S0(4), err;
        o.how = show == L"detach" ? How::Detached : show == L"window" ? How::Window : show == L"app" ? How::App : show == L"console" || show == L"panel" ? How::Terminal : How::Hidden;
        auto r = Launch(o, err, [cb, cbk](std::shared_ptr<Run> r) {
            J v;
            v.set(L"code", (double)r->code).set(L"stopped", J(r->stopped)).set(L"output", r->term ? r->term->all() : r->log);
            cbk(cb, v);
        });
        if (int hear = a.at(5).i(); r && hear) r->listen = [hear](const wstring& t) { return !js || js->Call(hear, J::Array().push(t)).b(); };
        if (!r) PostUI([=] { cbk(cb, J(), err); });
        else if (r->done) PostUI([=] { J v; cbk(cb, v.set(L"code", 0)); });
    } else if (op == L"open") {
        wstring args = a.at(1)[L"args"].str(), verb = a.at(1)[L"verb"].str(), dir = a.at(1)[L"cwd"].str();
        if (verb.empty() && args.empty()) {  // folders open here
            if (wstring d = ShellName(S0(0)) || IsDir(S0(0)) ? S0(0) : LinkedFolder(S0(0)); !d.empty()) { NewTab(A(), d); return J(); }
        }
        if (testMode && S0(0).rfind(L"http", 0) == 0) { Toast(L"Web page: " + S0(0)); return J(); }
        if (verb.empty() && args.empty() && OpenInConsole(S0(0), {}, dir.empty() ? Parent(S0(0)) : dir)) return J();
        if (!OpenOutside(verb.c_str(), S0(0), args, dir)) return Fail(L"Couldn't open " + S0(0));
    }
    else if (op == L"toast") Toast(S0(0));
    else if (op == L"error") AddonError(S0(0));
    else if (op == L"log") LogLine(U8(S0(0) + L": " + S0(1)));
    else if (op == L"ask") { wstring s = S0(1); if (testMode) return testAnswer.empty() ? s : std::exchange(testAnswer, L""); return Ask(S0(0), s) ? J(s) : J(); }
    else if (op == L"confirm") { if (testMode) return true; Modal hold; return MessageBoxW(hold.own, S0(0).c_str(), L"Tandem", MB_OKCANCEL | MB_ICONQUESTION) == IDOK; }
    else if (op == L"act") Do(S0(0));
    else if (op == L"buttons") { J r = J::Array(); for (auto& b : buttons) r.push(b.label); return r; }
    else if (op == L"datadir") return dataDir;
    else if (op == L"usualbars") return DefaultBars();
    else if (op == L"clip.get") {
        wstring s;
        if (OpenClipboard(wnd)) { s = ClipText(); CloseClipboard(); }
        return s;
    } else if (op == L"clip.set") SetClip(S0(0));
    else if (op == L"listfile") {
        wchar_t f[MAX_PATH];
        if (!GetTempFileNameW(ListDir().c_str(), L"tdm", 0, f)) return Fail(L"Couldn't create a temporary file");
        string s;
        for (auto& x : a.at(0).list()) s += U8(x) + "\r\n";
        if (!WriteAll(f, s)) return Fail(L"Couldn't write " + wstring(f));
        return f;
    } else if (op == L"read") { string s; if (!ReadAll(S0(0), s)) return Fail(L"Couldn't read " + S0(0)); return W(s); }
    else if (op == L"write") { if (!WriteAll(S0(0), U8(S0(1)))) return Fail(L"Couldn't write " + S0(0)); }
    else if (op == L"exists") return Exists(S0(0));
    else if (op == L"list") { Tab t; t.path = CleanPath(S0(0)); DWORD e = 0; if (!ListFolder(t.path, true, t.items, e)) return Fail(WinError(e)); SortByName(t.items); J r = J::Array(); for (auto& x : t.items) r.push(ItemJ(t, x)); return r; }
    else if (op == L"rename") { wstring to = S0(1).find(L'\\') == wstring::npos ? Join(Parent(S0(0)), S0(1)) : S0(1); wstring e = RenamePath(S0(0), to); if (!e.empty()) return Fail(e); if (S0(0) != to) Remember(L"Rename " + Leaf(S0(0)), { { S0(0), to } }); Refresh(); }
    else if (op == L"mkdir") { vector<wstring> ds; for (auto& d : a.at(0).t == J::Arr ? a.at(0).list() : vector<wstring>{ S0(0) }) ds.push_back(CleanPath(d)); if (DWORD e = MakeFolders(ds)) return Fail(WinError(e)); }
    else if (op == L"fileop") { int cb = a.at(0).i(); wstring k = S0(1); FileOp(testMode ? nullptr : wnd, k == L"copy" ? Op::Copy : k == L"move" ? Op::Move : Op::Trash, a.at(2).list(), CleanPath(S0(3)), Ran((k == L"copy" ? L"Copy " : k == L"move" ? L"Move " : L"Delete ") + Count(a.at(2).a.size()), [=](bool ok) { cbk(cb, J(ok)); })); }
    else if (op == L"pipe") return J(SendPipe(S0(0), U8(S0(1))));
    else if (op == L"env") { wstring s = Expand(L"%" + S0(0) + L"%"); return s == L"%" + S0(0) + L"%" ? L"" : s; }
    else if (op == L"fmtsize") return FmtSize((uint64_t)a.at(0).num());
    else if (op == L"foldersize") {
        int cb = a.at(0).i();
        wstring d = S0(1);
        auto stop = A().t().stop;
        for (auto& p : P) if (p.last() >= 0 && p.t().path == Parent(d)) stop = p.t().stop;
        sizePool.add([=] { uint64_t n = FolderSize(d, *stop); bool cut = *stop; PostUI([=] { cbk(cb, cut ? J() : J((double)n)); }); });
    } else if (op == L"disk") { ULARGE_INTEGER f{}, t{}; GetDiskFreeSpaceExW(S0(0).c_str(), &f, &t, nullptr); J r; return r.set(L"free", (double)f.QuadPart).set(L"total", (double)t.QuadPart); }
    else if (op == L"everything") {
        auto ask = [a, cbk] {
            int id = ++evId, cb = a.at(0).i();
            evWait[id] = cb;
            if (EverythingQuery(wnd, a.at(1).str(), a.at(2).i(5000), id, a.at(3).i())) return;
            evWait.erase(id);
            bool there = FindWindowW(L"EVERYTHING_TASKBAR_NOTIFICATION", nullptr);
            PostUI([=] { cbk(cb, J(), there ? L"Everything is busy" : L"Everything isn't running"); });
        };
        if (EverythingReady() || !StartEverything()) ask();
        else std::thread([ask] { for (int i = 0; i < 200 && !EverythingReady(); i++) Sleep(200); PostUI(ask); }).detach();
    }
    else if (op == L"sleep") { int cb = a.at(0).i(), ms = a.at(1).i(); std::thread([=] { Sleep(ms); PostUI([=] { cbk(cb, J()); }); }).detach(); }
    else if (op == L"store.get") return storeJ[S0(0).c_str()][S0(1).c_str()];
    else if (op == L"store.set") { if (string raw; ReadAll(Join(dataDir, L"addon-data.json"), raw)) if (J now = Parse(W(raw)); now.t == J::Obj) storeJ = now;  /* another window may have saved */ J s = storeJ[S0(0).c_str()]; s.set(S0(1).c_str(), a.at(2)); storeJ.set(S0(0).c_str(), s); WriteAll(Join(dataDir, L"addon-data.json"), U8(Dump(storeJ, true))); }
    else if (op.rfind(L"panel.", 0) == 0) return PanelOp(op, a);
    else if (op == L"mark") {
        Mark k{ ParseColor(S0(1)), S0(2) };
        wstring f = Lower(S0(0));
        if (k.color == CLR_INVALID && k.icon.empty()) marks.erase(f); else marks[f] = k;
        for (auto& p : P) InvalidateRect(p.list, nullptr, FALSE);
    } else if (op == L"choose") {
        if (testMode && !testPickName.empty()) {
            wstring want = std::exchange(testPickName, L"");
            for (size_t i = 0; i < a.at(0).a.size(); i++) { const J& x = a.at(0).a[i]; if ((x.t == J::Obj ? x[L"label"].str() : x.str()) == want && !x[L"off"].b()) return (int)i; }
            return -1;
        }
        if (testMode && !testMenus) return testPick;
        HMENU m = CreatePopupMenu();
        for (size_t i = 0; i < a.at(0).a.size(); i++) {
            const J& x = a.at(0).a[i];  // text, or { label, on, dot, off }
            auto s = x.t == J::Obj ? x[L"label"].str() : x.str();
            if (s.empty()) { AppendMenuW(m, MF_SEPARATOR, 0, nullptr); continue; }
            AppendMenuW(m, (x[L"on"].b() || x[L"dot"].b() ? MF_CHECKED : 0) | (x[L"off"].b() ? MF_GRAYED : 0), i + 1, s.c_str());
            if (x[L"dot"].b()) CheckMenuRadioItem(m, (UINT)i + 1, (UINT)i + 1, (UINT)i + 1, MF_BYCOMMAND);
        }
        POINT q;
        GetCursorPos(&q);
        if (S0(1) == L"search") { q = { searchR.left, searchR.bottom + S(2) }; ClientToScreen(wnd, &q); }
        if (S0(1) == L"button" && GetFocus()) { RECT b; GetWindowRect(GetFocus(), &b); q = { b.left, b.bottom + S(2) }; }
        int c = Track(m, q);
        DestroyMenu(m);
        return c - 1;
    } else if (op == L"settings.get") return setJ;
    else if (op == L"settings.set") { setJ.set(S0(0).c_str(), a.at(1)); ApplySettings(); }
    else if (op == L"startup") {
        if (a.at(0).t == J::Bool) if (HRESULT e = SetStartup(a.at(0).b(), AdminOn()); FAILED(e)) Toast(L"Couldn't change how Tandem starts with Windows: " + WinError(e));
        return J(Startup());
    } else if (op == L"folders") {
        if (a.at(0).t == J::Bool) if (HRESULT e = SetOpensFolders(a.at(0).b()); FAILED(e)) Toast(L"Couldn't change what opens folders: " + WinError(e));
        return J(OpensFolders());
    } else if (op == L"admin") { if (a.at(0).t == J::Bool) SetAdmin(a.at(0).b()); return J(AdminOn()); }
    else if (op == L"stop") StopJobs(S0(0));
    else if (op == L"find" || op == L"hash" || op == L"image" || op == L"join" || op == L"split" || op == L"getprop") {
        std::unordered_map<wstring, wstring> labels;  // for rules about labels: "#rrggbb" and the icon
        if (op == L"find") for (auto& m : marks) { wchar_t c[10] = L""; if (m.second.color != CLR_INVALID) swprintf_s(c, L"#%02x%02x%02x", GetRValue(m.second.color), GetGValue(m.second.color), GetBValue(m.second.color)); labels[m.first] = c + m.second.icon; }
        auto& mine = jobStops[a.a.back().str()];
        if (!mine) mine = std::make_shared<std::atomic<bool>>(false);
        std::thread([=, cb = a.at(0).i(), stop = mine] {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            J r;
            wstring e;
            const wstring x = a.at(1).str();
            if (op == L"find") r = FindFiles(a.at(1), stop, labels, [cbk, n = a.at(1)[L"progress"].i()](const FindNews& f) { if (n) PostUI([=] { J x; x.set(L"looked", f.looked).set(L"found", f.found).set(L"unread", f.unread); if (js) js->Call(n, J::Array().push(x)); }); }, e);
            else if (op == L"hash") { r = HashFile(x, a.at(2).str() == L"md5" ? BCRYPT_MD5_ALGORITHM : BCRYPT_SHA256_ALGORITHM, *stop); if (r.s.empty()) e = L"Couldn't read " + Leaf(x); }
            else if (op == L"getprop") r = ReadProp(x, a.at(2).str().c_str(), *stop).text;
            else if (op == L"image") e = ConvertImage(x, a.at(2).str(), a.at(3));
            else if (op == L"join") e = JoinFiles(a.at(1).list(), a.at(2).str(), stop);
            else e = SplitFile(x, (uint64_t)a.at(2).num(), a.at(3).str(), stop);
            if (*stop && !(op == L"find" && a.at(1)[L"partial"].b())) e = L"Stopped";
            CoUninitialize();
            PostUI([=] { cbk(cb, r, e); });
        }).detach();
    } else if (op == L"meta") {
        factPool.add([p = S0(1), cb = a.at(0).i(), cbk] {
            Meta m = ReadMeta(p);
            bool there = Exists(p);
            PostUI([=] {
                J r = J::Object();
                for (auto& x : m.v) { const MetaField* f = FieldFor(x.first); r.set(x.first.c_str(), f->type == L'g' ? ToJ(SplitList(x.second)) : f->type == L's' ? J(_wtoi(x.second.c_str())) : J(x.second)); }
                J can = J::Array();
                for (auto& k : m.can) can.push(k);
                r.set(L"cover", J(m.cover)).set(L"editable", can);
                cbk(cb, there ? r : J(), there ? L"" : L"Can't find " + p);
            });
        });
    } else if (op == L"setmeta") {
        vector<Edit> es;
        wstring bad;
        for (auto& x : a.at(1).a) {
            Edit e{ x[L"path"].str() };
            for (auto& kv : x.o) {
                if (kv.first == L"path") continue;
                Change c{ kv.first };
                if (kv.first == L"cover") { if (!kv.second.str().empty()) { c.raw = CoverBytes(kv.second.str(), bad); if (c.raw.empty() && bad.empty()) bad = L"The cover is empty"; } }
                else if (!FieldFor(kv.first)) return Fail(L"There is no detail called \"" + kv.first + L"\"");
                else { const J& v = kv.second; c.text = v.t == J::Arr ? JoinList(v.list()) : v.t == J::Num ? (v.n ? std::to_wstring((long long)v.n) : L"") : v.t == J::Bool ? (v.n ? L"Yes" : L"") : Trim(v.str()); }
                e.set.push_back(c);
            }
            if (!bad.empty()) return Fail(bad);
            if (!e.set.empty()) es.push_back(e);
        }
        SaveEdits(S0(2).empty() ? L"Change details of " + Count(es.size()) : S0(2), es, [cb = a.at(0).i(), cbk](const vector<wstring>& b) { cbk(cb, ToJ(b)); });
    } else if (op == L"pairs") {
        Pairs ps;
        for (auto& x : a.at(2).a) ps.push_back({ x.at(0).str(), CleanPath(x.at(1).str()) });
        int cb = a.at(0).i();
        bool mv = S0(1) == L"move";
        if (ps.empty()) PostUI([=] { cbk(cb, J(true)); });
        else FileOp(testMode ? nullptr : wnd, mv ? Op::MoveAs : Op::CopyAs, {}, L"", Ran((mv ? L"Move " : L"Copy ") + Count(ps.size()), [=](bool ok) { cbk(cb, J(ok)); }), ps);
    } else if (op == L"renameall") {
        Pairs ps;
        wstring e;
        for (auto& x : a.at(0).a) ps.push_back({ x.at(0).str(), x.at(1).str() });
        auto done = RenameAll(ps, e);
        Remember(L"Rename " + Count(done.size()), done);
        Refresh();
        J r;
        return r.set(L"done", (int)done.size()).set(L"problem", e);
    } else if (op == L"attributes" || op == L"setprop" || op == L"link") {
        wstring e = op == L"attributes" ? SetAttributes(S0(0), a.at(1)) : op == L"setprop" ? SetProperty(S0(0), S0(1), S0(2)) : MakeLink(S0(0), S0(1), S0(2));
        if (!e.empty()) return Fail(e);
        if (op == L"link") Remember(L"Create " + Leaf(S0(1)), {}, { S0(1) });
    } else if (op == L"made") Remember(S0(0), {}, a.at(1).list());
    else if (op == L"wallpaper") { if (!SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, (void*)S0(0).c_str(), SPIF_UPDATEINIFILE | SPIF_SENDCHANGE)) return Fail(L"Windows didn't accept that picture"); }
    else if (testMode && op == L"test.snap") return Snapshot(S0(0));
    // A real window (tests/hidden.py keeps it off the visible desktop), so painting and resizing are tested as they happen on screen.
    else if (testMode && op == L"test.show") SetWindowPos(wnd, nullptr, 0, 0, a.at(0).i(1500), a.at(1).i(900), SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    else if (testMode && op == L"test.drag") {
        POINT c{ (splitR.left + splitR.right) / 2, S(200) };
        SendMessageW(wnd, WM_LBUTTONDOWN, 0, MAKELPARAM(c.x, c.y));
        for (int i = 1; i <= 20; i++) SendMessageW(wnd, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(c.x + a.at(0).i() * i / 20, c.y));
        if (!a.at(1).b()) SendMessageW(wnd, WM_LBUTTONUP, 0, MAKELPARAM(c.x + a.at(0).i(), c.y));
    } else if (testMode && op == L"test.grab") {
        RECT r;
        GetClientRect(wnd, &r);
        HDC s = GetDC(nullptr), m = CreateCompatibleDC(s);
        HBITMAP b = CreateCompatibleBitmap(s, r.right, r.bottom);
        auto o = SelectObject(m, b);
        DwmFlush();
        if (a.at(1).b()) { HDC d = GetDC(wnd); BitBlt(m, 0, 0, r.right, r.bottom, d, 0, 0, SRCCOPY); ReleaseDC(wnd, d); } else PrintWindow(wnd, m, PW_CLIENTONLY | 2);
        SelectObject(m, o);
        bool ok = SavePng(b, S0(0));
        DeleteObject(b); DeleteDC(m); ReleaseDC(nullptr, s);
        return ok;
    }
    else if (testMode && op == L"test.shellmenu") {  // what Windows and other programs add to the menu
        HMENU m = CreatePopupMenu();
        AddShellMenu(A().t(), Selected(A()), m);
        J r = J::Array();
        for (int i = 0; i < GetMenuItemCount(m); i++) { wchar_t s[200]{}; if (GetMenuStringW(m, i, s, 200, MF_BYPOSITION)) r.push(s); }
        DestroyMenu(m);
        shellMenu.Reset();
        return r;
    }
    else if (testMode && op == L"test.menu") {  // opens a menu, photographs it, closes it
        std::thread([file = S0(1), desk = GetThreadDesktop(GetCurrentThreadId())] {
            SetThreadDesktop(desk);
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            Sleep(500);
            if (HWND m = FindWindowW(L"#32768", nullptr)) {
                RECT r;
                GetWindowRect(m, &r);
                HDC s = GetDC(nullptr), d = CreateCompatibleDC(s);
                HBITMAP b = CreateCompatibleBitmap(s, Width(r), Height(r));
                auto o = SelectObject(d, b);
                PrintWindow(m, d, 0);
                SelectObject(d, o);
                SavePng(b, file);
                DeleteObject(b); DeleteDC(d); ReleaseDC(nullptr, s);
            }
            PostMessageW(wnd, WM_CANCELMODE, 0, 0);
        }).detach();
        if (S0(0) == L"header") HeaderMenu(A(), { 300, 200 }); else if (S0(0) == L"item") ItemMenu(A(), { 100, 50 }); else if (S0(0) == L"tab") TabMenu(act, A().cur, { 100, 50 }); else if (S0(0) == L"group") GroupLabelMenu(act, A().t().group, { 100, 50 }); else if (S0(0) == L"bar") BarMenu(1, a.at(2).i(), { 100, 50 }); else if (S0(0) == L"crumb") PlaceMenu(act, A().t().path, { 100, 50 }); else if (S0(0) == L"place") PlaceMenu(act, S0(2), { 100, 50 }); else if (S0(0) == L"strip") StripMenu(act, { 100, 50 }); else if (S0(0) == L"status") StatusMenu(act, L"x", { 100, 50 }); else if (S0(0) == L"path") PathMenu(act, { 100, 50 }); else if (S0(0) == L"history") HistoryMenu(A(), false, { 100, 50 }); else if (S0(0) == L"search") { testMenus = true; OpenSearchMenu(); testMenus = false; } else Popup(S0(0).c_str(), { 100, 100 });
    }
    else if (testMode && op == L"test.right") {  // right-clicks: [x, y] in the window, ["list", x, y], ["info", start of a tip], ["tip", start of a tip], ["exact", tip], ["place", path], ["tree"], ["inside", folder] for the first entry of the open list of its folders, or ["zones"]; then the entry to choose, if any, and whether Ctrl is held. Returns what the menu offered
        const J& w = a.at(0);
        wstring kind = w.at(0).t == J::Str ? w.at(0).s : L"";
        auto starts = [&](const wstring& s) { return s.rfind(w.at(1).str(), 0) == 0; };
        if (kind == L"zones") { J r = J::Array(); for (auto& z : zones) if (!z.menu) r.push(z.tip); return r; }  // those with nothing to offer
        testAsk = true; testWant = S0(1); testLabels = J::Array(); testCtrl = a.at(2).b();
        if (kind.empty()) SendMessageW(wnd, WM_RBUTTONUP, 0, MAKELPARAM(w.at(0).i(), w.at(1).i()));
        else if (kind == L"list") SendMessageW(A().list, WM_RBUTTONUP, 0, MAKELPARAM(w.at(1).i(), w.at(2).i()));
        else if (kind == L"tip") { for (auto& z : zones) if (z.menu && starts(z.tip)) { auto f = z.menu; f({ 100, 100 }); break; } }
        else if (kind == L"exact") { for (auto& z : zones) if (z.menu && z.tip == w.at(1).str()) { auto f = z.menu; f({ 100, 100 }); break; } }
        else if (kind == L"inside") {
            testAsk = false;
            std::thread([desk = GetThreadDesktop(GetCurrentThreadId()), ui = GetCurrentThreadId()] {
                SetThreadDesktop(desk);
                Sleep(400);
                HWND m = nullptr;
                EnumThreadWindows(ui, [](HWND h, LPARAM l) { wchar_t c[20]{}; GetClassNameW(h, c, 20); if (IsWindowVisible(h) && !wcscmp(c, L"#32768")) *(HWND*)l = h; return TRUE; }, (LPARAM)&m);
                if (HMENU list = m ? (HMENU)SendMessageW(m, MN_GETHMENU, 0, 0) : nullptr) { testAsk = true; SendMessageW(wnd, WM_MENURBUTTONUP, 0, (LPARAM)list); }
                else PostMessageW(wnd, WM_CANCELMODE, 0, 0);
            }).detach();
            FolderMenu(A(), w.at(1).str(), { 100, 100 });
        }
        else if (kind == L"info") { for (auto& z : I.z) if (z.menu && starts(z.tip)) { auto f = z.menu; f({ 100, 100 }); break; } }
        else if (kind == L"place") PlaceMenu(act, w.at(1).str(), { 100, 100 });
        else if (kind == L"tree") TreeMenu();
        else if (kind == L"popup") Popup(w.at(1).str().c_str(), { 100, 100 });
        testAsk = testCtrl = false;
        return testLabels;
    }
    else if (testMode && op == L"test.search") {  // picks a line of the search menu if given, then searches
        if (a.at(1).t == J::Num) { testPick = a.at(1).i(); OpenSearchMenu(); testPick = 0; }
        if (js && !S0(0).empty()) js->Call(searchCb, J::Array().push(S0(0)));
        return searchHint;
    }
    else if (testMode && op == L"test.console") {
        auto shown = LastRun();
        Pane& low = P[BOTTOM];
         // ("type", text), ("key", code), ("stop"), ("height", pixels), ("drag", to this height, by the status bar's edge), ("all"), ("copied"); then what is there
        wstring k = S0(0);
        if (k == L"type") for (wchar_t c : S0(1)) SendMessageW(ConWnd(), WM_CHAR, c, 0);
        if (k == L"key") SendMessageW(ConWnd(), WM_KEYDOWN, a.at(1).i(), 0);
        if (k == L"stop") StopRun(shown);
        if (k == L"close" && shown) CloseRun(shown);
        if (k == L"finished") CloseFinished();
        // ("undock"), ("dock", title), ("x", title) closes its window, ("size", title, width, height)
        if (k == L"undock" && shown) Undock({ nullptr, shown });
        for (auto& r : vector<std::shared_ptr<Run>>(runs)) if (r->cv.frame && r->title == S0(1)) {
            if (k == L"dock") Redock({ nullptr, r });
            if (k == L"x") SendMessageW(r->cv.frame, WM_CLOSE, 0, 0);
            if (k == L"size") SetWindowPos(r->cv.frame, nullptr, 0, 0, a.at(2).i(), a.at(3).i(), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            if (k == L"send") for (wchar_t c : S0(2)) SendMessageW(r->cv.h, WM_CHAR, c, 0);
            if (k == L"snapout") return SnapWindow(r->cv.frame, S0(2));
        }
        if (k == L"height") { low.size = a.at(1).i(); Layout(); }
        if (k == L"drag") {
            RECT c;
            GetClientRect(wnd, &c);
            int lift = a.at(2).b() ? low.rc.top - A().statR.top : 0, from = low.rc.top + 1 - lift, to = c.bottom - S(a.at(1).i()) - lift;
            SendMessageW(wnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(400, from));
            for (int i = 1; i <= 20; i++) SendMessageW(wnd, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(400, from + (to - from) * i / 20));
            SendMessageW(wnd, WM_LBUTTONUP, 0, MAKELPARAM(400, to));
        }
        if (k == L"all") { if (!shown) return L""; ConAll(*shown); return shown->term->text(ConFrom(*shown), ConTo(*shown)); }
        shown = LastRun();
        J v, rs = J::Array();
        for (auto& r : runs) { J x; rs.push(x.set(L"title", r->title).set(L"done", J(r->done)).set(L"code", (double)r->code).set(L"how", (int)r->how).set(L"command", r->command).set(L"out", J(r->cv.frame != nullptr)).set(L"cols", r->term ? r->term->cols : 0).set(L"rows", r->term ? r->term->rows : 0).set(L"text", r->term && r->cv.frame ? r->term->all() : L"").set(L"caption", WinText(r->cv.frame))); }
        return v.set(L"open", J(DockUp(BOTTOM) && IsConsole(AppIn(BOTTOM)))).set(L"shut", J(low.shut)).set(L"height", low.size).set(L"runs", rs).set(L"title", shown ? shown->title : L"").set(L"live", J(shown && ConLive(*shown))).set(L"text", shown && shown->term ? shown->term->all() : L"").set(L"cols", shown && shown->term ? shown->term->cols : 0).set(L"rows", shown && shown->term ? shown->term->rows : 0).set(L"styles", shown && shown->term ? (int)shown->term->styles.size() : 0);
    }
    else if (testMode && op == L"test.docks") {  // ("move", dock, tab, dock), ("pick", dock, tab), ("shut" or "toggle" or "usual", dock), ("group", dock, [tabs], name), ("close", dock, tab), ("drag", dock, tab, x, y), ("edge", dock, x, y); then every dock
        wstring k = S0(0);
        int i = std::max(0, DockNamed(S0(1))), n = a.at(2).i();
        if (k == L"move") MoveTabs(i, { n }, DockNamed(S0(3)));
        if (k == L"pick") PickOne(i, n);
        if (k == L"shut") ShutDock(i, !P[i].shut);
        if (k == L"toggle") ToggleDock(i);
        if (k == L"usual") UsualSize(i);
        if (k == L"close") CloseTab(P[i], n);
        if (k == L"group") { vector<int> v; for (auto& x : a.at(2).a) v.push_back(x.i()); NewGroup(P[i], v, S0(3)); }
        PaintMainNow();
        auto drag = [&](POINT from, POINT to) {
            SendMessageW(wnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(from.x, from.y));
            for (int s = 1; s <= 10; s++) SendMessageW(wnd, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(from.x + (to.x - from.x) * s / 10, from.y + (to.y - from.y) * s / 10));
            SendMessageW(wnd, WM_LBUTTONUP, 0, MAKELPARAM(to.x, to.y));
        };
        if (k == L"drag") { RECT z = P[i].tabRects[n]; drag({ (z.left + z.right) / 2, (z.top + z.bottom) / 2 }, { a.at(3).i(), a.at(4).i() }); }
        if (k == L"edge") { RECT z = P[i].edgeR; drag({ (z.left + z.right) / 2, z.top + 200 }, { a.at(2).i(), z.top + 200 }); }
        J r = J::Object();
        for (int d = 0; d < DOCKS; d++) {
            J x, ts = J::Array();
            const RECT& c = P[d].rc;
            for (auto& t : P[d].tabs) ts.push(Title(*t));
            r.set(kDockIds[d], x.set(L"up", J(DockUp(d))).set(L"open", J(DockOpen(d))).set(L"tabs", ts).set(L"cur", P[d].cur).set(L"size", P[d].size).set(L"r", J::Array().push((int)c.left).push((int)c.top).push((int)c.right).push((int)c.bottom)));
        }
        return r.set(L"act", kDockIds[act]).set(L"other", kDockIds[Other()]);
    }
    else if (testMode && op == L"test.session") {  // what would be saved now
        SaveSession();
        string raw;
        ReadAll(Join(dataDir, L"session.json"), raw);
        return Parse(W(raw));
    }
    else if (testMode && op == L"test.quit") Quit();
    else if (testMode && op == L"test.tray") {  // ("close") as the window's button does, ("show") as clicking the icon does, ("max"), ("task") has Windows check the task without adding it, ("explorer") whether Explorer can be asked to open things; then how the window is
        HRESULT e = S_OK;
        if (S0(0) == L"close") SendMessageW(wnd, WM_CLOSE, 0, 0); else if (S0(0) == L"show") ShowMain(); else if (S0(0) == L"max") ShowWindow(wnd, SW_SHOWMAXIMIZED); else if (S0(0) == L"task") e = CreateTask(TASK_VALIDATE_ONLY); else if (S0(0) == L"explorer") e = ExplorerShell() ? S_OK : E_FAIL;
        J r;
        return r.set(L"visible", J(IsWindowVisible(wnd) != 0)).set(L"max", J(IsZoomed(wnd) != 0)).set(L"error", (double)(DWORD)e);
    }
    else if (testMode && op == L"test.type") {  // opens the quick field, types, optionally presses keys
        StartQuick(act, S0(0));
        for (auto& k : a.at(1).a) SendMessageW(edit, WM_KEYDOWN, k.i(), 0);
        return edMode == Ed::Quick ? QuickTitle() : L"";
    } else if (testMode && op == L"test.edit") {  // renames the focused item with these keys, or text of more than one letter
        BeginRename(A());
        for (auto& k : a.at(0).a) if (k.t == J::Str && k.s.size() > 1) SetWindowTextW(edit, k.s.c_str()); else if (k.t == J::Str) RecaseName(k.s[0]); else SendMessageW(edit, WM_KEYDOWN, k.i(), 0);
        DWORD x = 0, y = 0;
        SendMessageW(edit, EM_GETSEL, (WPARAM)&x, (LPARAM)&y);
        return EditText().substr(x, y - x);
    }
    else if (testMode && op == L"test.info") {  // what the details pane shows; ("type", field, text), ("tag", text, on), ("key", key code), ("view", more, scroll)
        wstring k = S0(0);
        PaintInfoNow();
        if (k == L"type") { StartInfo(S0(1)); if (I.key != S0(1)) return Fail(L"No field " + S0(1)); SetWindowTextW(I.edit, S0(2).c_str()); if (!a.at(3).b()) EndInfo(true); }
        if (k == L"key") SendMessageW(I.edit, WM_KEYDOWN, a.at(1).i(), 0);
        if (k == L"tag") SetTag(S0(1), a.at(2).b(true));
        if (k == L"toggle") SetField(S0(1), a.at(2).b() ? L"Yes" : L"");
        if (k == L"cover") { if (S0(1).empty()) SetCover(""); else CoverFrom(S0(1)); }
        if (k == L"section") ToggleSection(a.at(1).i());
        if (k == L"filter") { sections[a.at(1).i()].filter = S0(2); InfoRedraw(); }
        if (k == L"place") RemovePlace();
        if (k == L"copy") CopyDetails();
        if (k == L"paste") PasteDetails();
        if (k == L"number") NumberTracks();
        if (k == L"view") { I.more = a.at(1).b(); PaintInfoNow(); I.scroll = a.at(2).i(); }
        PaintInfoNow();
        if (k == L"view") InfoRedraw();
        J r, v = J::Object(), o = J::Array();
        for (auto& f : kFields) { Shared s = Share(f.key); if (s.have || s.can) v.set(f.key, s.same ? s.text : L"*"); }
        for (auto& x : I.order) o.push(x);
        return r.set(L"loaded", J(I.loaded && !metaBusy)).set(L"files", (int)I.files.size()).set(L"names", [] { J n = J::Array(); for (auto& m : I.files) n.push(Leaf(m.path)); return n; }()).set(L"values", v).set(L"order", o).set(L"typing", I.key).set(L"height", I.height).set(L"cover", J(!I.files.empty() && I.files[0].cover)).set(L"sections", [] { J k = J::Array(); for (auto& x : sections) { J r = J::Array(), o; for (auto& y : x.have) r.push(ToJ(y)); k.push(o.set(L"title", x.title).set(L"shown", J(x.shown)).set(L"loading", J(x.loading)).set(L"error", x.error).set(L"rows", r)); } return k; }()).set(L"place", J(!I.files.empty() && I.files[0].place)).set(L"problem", I.files.empty() ? L"" : I.files[0].problem);
    } else if (testMode && op == L"test.palette") {
        OpenPalette(S0(0));
        J r = J::Array();
        for (auto& x : pal.show) r.push(x.title);
        if (a.at(1).b()) PalRun(0); else if (!a.at(2).b()) ClosePalette();
        return r;
    }
    else if (testMode && op == L"test.command") { for (auto& c : vector<Command>(commands)) if (c.title.substr(0, c.title.find(L'\t')) == S0(0)) { js->Call(c.cb, J::Array()); return true; } return false; }
    else if (testMode && op == L"test.item") {
        J it = SelectedJ(A().t());
        for (auto& x : vector<MenuItem>(menus)) if (Offered(x, it) == S0(0)) { js->Call(x.cb, J::Array().push(it)); return true; }
        return false;
    } else if (testMode && op == L"test.fill") { if (!front) return false; for (auto& x : a.at(0).o) PanelSet(*front, x.first, x.second); if (js && front->change) js->Call(front->change, J::Array().push(PanelValues(*front))); }
    else if (testMode && op == L"test.view") {  // (key) reads a view; (key, "pick" or "tick" or "open" or "menu" or "more", rows, on) acts on it as the mouse would
        PanelView* v = front ? ViewByKey(*front, S0(0)) : nullptr;
        if (!v) return J();
        if (v->isLive) {  // (key) what the program drew; (key, "drag" or with Shift "light", x, y), (key, "level") for a double-click with Shift and (key, "wheel", n) as the mouse, (key, "press", key code, with Ctrl)
            if (S0(1) == L"drag" || S0(1) == L"light") { SendMessageW(v->h, WM_LBUTTONDOWN, MK_LBUTTON | (S0(1) == L"light" ? MK_SHIFT : 0), MAKELPARAM(100, 100)); SendMessageW(v->h, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(100 + a.at(2).i(), 100 + a.at(3).i())); SendMessageW(v->h, WM_LBUTTONUP, 0, 0); }
            if (S0(1) == L"level") SendMessageW(v->h, WM_LBUTTONDBLCLK, MK_LBUTTON | MK_SHIFT, 0);
            if (S0(1) == L"wheel") SendMessageW(v->h, WM_MOUSEWHEEL, MAKEWPARAM(0, a.at(2).i() * WHEEL_DELTA), 0);
            if (S0(1) == L"press") { PressCtrl c(a.at(3).b()); SendMessageW(v->h, WM_KEYDOWN, a.at(2).i(), 0); return J(); }
            J r, m = J::Array();
            if (!v->live || v->live->pic.empty()) return r.set(L"w", 0);
            auto& l = *v->live;
            uint32_t c = l.pic[(size_t)(l.h / 2) * l.w + l.w / 2], sum = 0;
            for (auto x : l.pic) sum = sum * 31 + x;
            m.push((int)(c >> 16 & 255)).push((int)(c >> 8 & 255)).push((int)(c & 255));
            RECT q;
            GetClientRect(v->h, &q);
            return r.set(L"w", l.w).set(L"h", l.h).set(L"fits", J(q.right == l.w && q.bottom == l.h)).set(L"middle", m).set(L"sum", (double)sum);
        }
        auto ids = a.at(2).list();
        auto mine = [&](const wstring& id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); };
        if (S0(1) == L"pick") { for (auto& x : v->r) x.sel = mine(x.id); TellView(*front, *v, L"pick", ids, ids.empty() ? J() : J(ids.back())); }
        else if (S0(1) == L"tick") { vector<int> n; for (int i = 0; i < (int)v->r.size(); i++) if (mine(v->r[i].id)) n.push_back(i); TellTicks(*front, *v, n, a.at(3).b()); }
        else if (!S0(1).empty()) TellView(*front, *v, S0(1).c_str(), ids, ids.empty() ? J() : J(ids[0]));
        J rows = J::Array();
        for (auto& x : v->r) { J o; rows.push(o.set(L"id", x.id).set(L"text", x.text).set(L"side", x.side).set(L"kind", x.kind).set(L"tick", x.tick).set(L"indent", x.indent).set(L"fold", x.fold).set(L"sel", J(x.sel)).set(L"tags", ToJ(x.tags)).set(L"cells", [&] { J c = J::Array(); for (auto& y : x.cells) c.push(y.first); return c; }())); }
        J r;
        return r.set(L"rows", rows).set(L"away", J(v->away)).set(L"empty", v->empty).set(L"pictures", (int)v->pics.size());
    }
    else if (testMode && op == L"test.field") { if (front) for (auto& f : front->f) if (f.key == S0(0)) { J r; return r.set(L"text", WinText(f.h)).set(L"away", J(f.away)).set(L"on", J(f.on)).set(L"off", J(!IsWindowEnabled(f.h))); } }
    else if (testMode && op == L"test.thumb") {  // the picture of an item by its position, once it is there: its size, and the colors of its middle and its corner
        Tab& t = A().t();
        int v = a.at(0).i(), px = a.at(1).i(128);
        if (v < 0 || v >= (int)t.vis.size()) return J();
        Entry& e = t.items[t.vis[v]];
        Thumb* th = ItemThumb(Full(t, e), e, px);
        if (!th) return J();
        vector<uint32_t> p((size_t)th->w * th->h);
        BITMAPINFO bi{};
        bi.bmiHeader = { sizeof(BITMAPINFOHEADER), th->w, -th->h, 1, 32, BI_RGB };
        HDC dc = CreateCompatibleDC(nullptr);
        GetDIBits(dc, th->bmp, 0, th->h, p.data(), &bi, DIB_RGB_COLORS);
        DeleteDC(dc);
        auto four = [&](uint32_t c) { return J::Array().push((int)(c >> 16 & 255)).push((int)(c >> 8 & 255)).push((int)(c & 255)).push((int)(c >> 24)); };
        J r;
        return r.set(L"w", th->w).set(L"h", th->h).set(L"middle", four(p[(size_t)(th->h / 2) * th->w + th->w / 2])).set(L"corner", four(p[0]));
    }
    else if (testMode && op == L"test.marks") { J r = J::Object(); for (auto& s : markSets) for (auto& x : s.second) { J o; r.set(x.first.c_str(), o.set(L"color", ColorText(x.second.color)).set(L"icon", x.second.icon)); } return r; }
    else if (testMode && op == L"test.status") { J r = J::Array(); for (auto& c : vector<StatusCb>(statusCbs)) { J x = js->Call(c.text, J::Array().push(A().t().path)); r.push(x.t == J::Obj ? x[L"text"].str() : x.str()); } return r; }
    else if (testMode && op == L"test.menuitem") {  // what an addon's right-click entry would do with the selection; without one, the entries on offer
        vector<J> it;
        J all = SelectedJ(A().t()), on = J::Array();
        for (auto& m : vector<MenuItem>(menus)) if (wstring name = Offered(m, all); !name.empty()) { on.push(name); if (name == S0(0)) js->Call(m.cb, J::Array().push(all)); }
        return on;
    }
    else if (testMode && op == L"test.pick") { if (a.at(0).t == J::Str) testPickName = S0(0); else testPick = a.at(0).i(); }
    else if (testMode && op == L"test.answer") testAnswer = S0(0);  // what the next question is answered with
    else if (testMode && op == L"test.enter") { if (front) for (auto& f : front->f) if (f.key == S0(0)) { SetFocus(f.h); SendMessageW(front->h, WM_COMMAND, IDOK, 0); } }  // Enter in a box
    else if (testMode && op == L"test.cell") { if (js && front) js->Call(front->cell, J::Array().push(a.at(0)).push(J())); }
    else if (testMode && op == L"test.panelvalue") { if (front) for (auto& c : front->rw.c) if (c.key == S0(0)) return CellValue(c); }
    else if (testMode && op == L"test.press") { if (js && front) js->Call(front->press, J::Array().push(a.at(0).i()).push(PanelValues(*front))); }
    else if (testMode && op == L"test.tools") {  // ("show", "close", "undock", "dock", "drag", "carry", "x", "move" or "snap", title), ("esc"); then what the bottom panel holds
        for (size_t i = 0; i < tools.size(); i++) if (tools[i]->title == S0(1)) { int id = tools[i]->id; if (S0(0) == L"show") ShowApp(tools[i].get()); if (S0(0) == L"close") CloseTool(id); if (S0(0) == L"undock") Undock({ tools[i].get() }); else if (S0(0) == L"dock") Redock({ tools[i].get() }, DockNamed(S0(2))); else if (S0(0) == L"x") SendMessageW(tools[i]->frame, WM_CLOSE, 0, 0); else if (S0(0) == L"move") SetWindowPos(tools[i]->frame, nullptr, a.at(2).i(), a.at(3).i(), a.at(4).i(), a.at(5).i(), SWP_NOZORDER | SWP_NOACTIVATE); else if (S0(0) == L"snap") return SnapWindow(tools[i]->frame, S0(2)); else if (S0(0) == L"carry") {  // drags its window by the title to a point of the main window and, with a last true, lets go there
            HWND f = tools[i]->frame;
            RECT q;
            GetWindowRect(f, &q);
            testMouse = { a.at(2).i(), a.at(3).i() };
            ClientToScreen(wnd, &testMouse);
            SendMessageW(f, WM_ENTERSIZEMOVE, 0, 0);
            OffsetRect(&q, testMouse.x - q.left - 60, testMouse.y - q.top - 10);
            SetWindowPos(f, nullptr, q.left, q.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            SendMessageW(f, WM_MOVING, 0, (LPARAM)&q);
            bool lit = IsWindowVisible(veil);
            SendMessageW(f, WM_EXITSIZEMOVE, 0, 0);
            return J(lit);
        } else if (S0(0) == L"drag") {
            Place w = PlaceOf(tools[i].get());  // to a point of the main window; without one, up and out of it
            if (!w) return false;
            PaintMainNow();
            RECT z = P[w.dock].tabRects[w.tab];
            int x = (z.left + z.right) / 2, y = (z.top + z.bottom) / 2, tx = a.at(2).i(x), ty = a.at(3).i(-60);
            SendMessageW(wnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
            SendMessageW(wnd, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x, y - 5));
            SendMessageW(wnd, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(tx, ty));
            SendMessageW(wnd, WM_LBUTTONUP, 0, MAKELPARAM(tx, ty));
        } break; }
        if (S0(0) == L"esc" && front) CloseTool(front->id);
        front = FrontTool();
        J r, ts = J::Array(), out = J::Array();
        for (auto& p : P) for (auto& t : p.tabs) if (auto* x = HeldIn(t->in).t) ts.push(x->title);
        for (auto& t : tools) if (t->frame) { J o; RECT q; GetWindowRect(t->frame, &q); out.push(o.set(L"title", t->title).set(L"at", J::Array().push((int)q.left).push((int)q.top).push((int)q.right - (int)q.left).push((int)q.bottom - (int)q.top)).set(L"shown", J(IsWindowVisible(t->frame) != 0)).set(L"inside", J(GetParent(t->h) == t->frame))); }
        return r.set(L"tabs", ts).set(L"out", out).set(L"front", front ? front->title : L"").set(L"up", J(DockOpen(BOTTOM))).set(L"shut", J(P[BOTTOM].shut)).set(L"tall", DockUp(BOTTOM) ? MulDiv([] { RECT c; GetClientRect(wnd, &c); return (int)c.bottom; }() - P[BOTTOM].rc.top, 96, dpi) : 0);
    }
    else if (testMode && op == L"test.mouse") {  // press, move and release on the main window or, with a third point flag, the list
        HWND h = a.at(4).b() ? A().list : wnd;
        LPARAM from = MAKELPARAM(a.at(0).i(), a.at(1).i()), to = MAKELPARAM(a.at(2).i(), a.at(3).i());
        SendMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, from);
        SendMessageW(h, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM((a.at(0).i() + a.at(2).i()) / 2, (a.at(1).i() + a.at(3).i()) / 2));
        SendMessageW(h, WM_MOUSEMOVE, MK_LBUTTON, to);
        if (!a.at(5).b()) SendMessageW(h, WM_LBUTTONUP, a.at(6).i(), to);  // a sixth value keeps holding; a seventh is the keys held (4 Shift, 8 Ctrl)
    } else if (testMode && op == L"test.where") {
        J r;
        auto rc = [](RECT q) { return J::Array().push((int)q.left).push((int)q.top).push((int)q.right).push((int)q.bottom); };
        J ts = J::Array(), hs = J::Array();
        for (auto& p : P) { J x = J::Array(); for (auto& q : p.tabRects) x.push(rc(q)); ts.push(x); }
        J ss = J::Array(), bs = J::Array();
        for (auto& p : P) { J x = J::Array(); for (auto& q : p.strip) { J y; x.push(y.set(L"r", rc(q.r)).set(L"tab", q.tab).set(L"group", q.group).set(L"picked", J(q.tab >= 0 && q.tab < (int)p.tabs.size() && p.tabs[q.tab]->picked))); } ss.push(x); }
        for (auto& b : barSlots) { J y; bs.push(y.set(L"r", rc(b.r)).set(L"bar", b.bar).set(L"item", b.item).set(L"label", FaceOf(barsJ.a[b.bar][L"items"].at(b.item)).label)); }
        J zs = J::Array();
        for (auto& z : zones) if (!z.drop.empty()) { J y; zs.push(y.set(L"r", rc(z.r)).set(L"path", z.drop)); }
        J as = J::Array();
        { Tab& t = A().t(); if (Expands(t)) for (int v = 0; v < (int)t.vis.size(); v++) if (t.items[t.vis[v]].isDir()) { RECT q = ArrowRect(t, v); OffsetRect(&q, 0, HeadH() - t.scroll); J y; as.push(y.set(L"r", rc(q)).set(L"name", t.items[t.vis[v]].name)); } }
        RECT wr; GetClientRect(wnd, &wr);
        r.set(L"update", rc(updateR)).set(L"width", (int)wr.right).set(L"arrows", as).set(L"crumbs", zs).set(L"strip", ss).set(L"buttons", bs).set(L"search", rc(searchR)).set(L"path", rc(A().pathR));
        for (auto& c : ColLayout(A().t())) hs.push(J::Array().push(cols[c.idx].title).push(c.x).push(c.w));
        return r.set(L"tabs", ts).set(L"heads", hs);
    }
    else if (testMode && op == L"test.group") {  // ("new", [tabs], name), ("add", [tabs], id), ("leave", [tabs]), ("fold", id, shut), ("close", id), ("move", id, to); then every group
        wstring k = S0(0);
        vector<int> n;
        for (auto& x : a.at(1).a) n.push_back(x.i());
        if (k == L"new") NewGroup(A(), n, S0(2)); if (k == L"add") AddToGroup(A(), n, a.at(2).i()); if (k == L"leave") LeaveGroup(A(), n);
        if (k == L"fold") FoldGroup(act, a.at(1).i(), a.at(2).b()); if (k == L"close") CloseTabs(A(), [&](int j) { return A().tabs[j]->group == a.at(1).i(); });
        if (k == L"move") MoveGroup(act, a.at(1).i(), a.at(3).t == J::Str ? DockNamed(S0(3)) : Other(), a.at(2).i()); if (k == L"next") NextTab(A(), 1);
        J r = J::Array();
        for (auto& g : tabGroups) { J x; r.push(x.set(L"id", g.id).set(L"name", g.name).set(L"shut", J(g.shut)).set(L"here", GroupSize(A(), g.id)).set(L"other", GroupSize(P[Other()], g.id))); }
        return r;
    } else if (testMode && op == L"test.bars") {  // ("drop", [paths], x, y) as if files were let go there, ("press", bar, item), ("custom", open)
        wstring k = S0(0);
        if (k == L"drop") { BarAimed b = AimBar({ a.at(2).i(), a.at(3).i() }, true); if (a.at(4).b()) { barDrop.on = true; barDrop.aim = b; barDrop.text = L"Add to " + barsJ.a[std::max(0, b.bar)][L"name"].str(); InvalidateRect(wnd, nullptr, FALSE); } else { barDrop.on = false; DropMarks(a.at(1).list(), b); } }
        if (k == L"ole") {  // the same through Windows' own drag and drop calls; the last value holds Ctrl
            auto d = DataObject(a.at(1).list());
            POINT q{ a.at(2).i(), a.at(3).i() };
            ClientToScreen(wnd, &q);
            auto* t = new DropTarget(-1);
            DWORD fx = 7, keys = MK_LBUTTON | (a.at(4).b() ? MK_CONTROL : 0);
            t->DragEnter(d.Get(), keys, { q.x, q.y }, &fx);
            fx = 7; t->DragOver(keys, { q.x, q.y }, &fx);
            wstring says = tabDrop.on ? tabDrop.text : barDrop.text;
            if (!S0(5).empty()) Snapshot(S0(5));
            fx = 7; t->Drop(d.Get(), keys & ~MK_LBUTTON, { q.x, q.y }, &fx);
            t->Release();
            return says;
        }
        if (k == L"press") Press(barsJ.a[a.at(1).i()][L"items"].at(a.at(2).i()), {}, a.at(3).b());
        if (k == L"custom") { Customize(a.at(1).b()); if (a.at(2).t == J::Num) { selBar = a.at(2).i(); selItem = a.at(3).i(); CustomRedraw(); Redraw(); } }
        if (k == L"shot") { RECT r; GetClientRect(CW.h, &r); HDC s = GetDC(nullptr), m = CreateCompatibleDC(s); HBITMAP b = CreateCompatibleBitmap(s, r.right, r.bottom); auto o = SelectObject(m, b); PrintWindow(CW.h, m, PW_CLIENTONLY | 2); SelectObject(m, o); SavePng(b, S0(1)); DeleteObject(b); DeleteDC(m); ReleaseDC(nullptr, s); }
        if (k == L"command") { vector<wstring> args; wstring e = BarCommand(barsJ.a[a.at(1).i()][L"items"].at(a.at(2).i()), args); return e.empty() ? ToJ(args) : J(e); }
        if (k == L"icon") {  // the size and middle color of a picture icon
            Thumb t = PictureFor(S0(1), a.at(2).i(20));
            if (!t.bmp) return J();
            DIBSECTION d{};
            GetObjectW(t.bmp, sizeof d, &d);
            wchar_t c[16];
            swprintf_s(c, L"%08X", ((uint32_t*)d.dsBm.bmBits)[t.h / 2 * t.w + t.w / 2]);
            return J::Array().push(t.w).push(t.h).push(c);
        }
        if (k == L"undo" && !barsUndo.empty()) { barsJ = barsUndo.back(); barsUndo.pop_back(); setJ.set(L"bars", barsJ); Layout(); }
        return barsJ;
    } else if (testMode && op == L"test.history") {
        if (S0(0) == L"forget") Forget(A(), a.at(1).b());
        J r = J::Array();
        for (auto& v : visited) r.push(v.path);
        return r;
    }
    else if (testMode && op == L"test.pipe") return TestPipe();
    else if (testMode && op == L"test.key") { PressCtrl c(a.at(1).b()); MSG m{ A().list, WM_KEYDOWN, (WPARAM)a.at(0).i() }; if (!HandleKey(m)) SendMessageW(m.hwnd, m.message, m.wParam, 0); }
    else if (testMode && op == L"test.hover") {  // ("on", name) moves the mouse over an item, ("snap", file) photographs the box; then what it says
        Tab& t = A().t();
        if (S0(0) == L"on") for (int v = 0; v < (int)t.vis.size(); v++) if (t.items[t.vis[v]].shown() == S0(1)) SendMessageW(A().list, WM_MOUSEMOVE, 0, MAKELPARAM(t.pos[v].x + S(20), t.pos[v].y + HeadH() - t.scroll + S(10)));
        if (S0(0) == L"snap") return SnapWindow(H.h, S0(1));
        J r, rows;
        rows = J::Object();
        for (auto& x : HoverAll()) rows.set(x.first.c_str(), x.second);
        return r.set(L"on", J(H.on)).set(L"ready", J(H.ready)).set(L"name", H.name).set(L"rows", rows);
    }
    else if (testMode && op == L"test.zoom") {  // turns the wheel with Ctrl held over a pane (0 this one, 1 the other), then reports both sizes
        if (int z = a.at(1).i()) SendMessageW(P[a.at(0).i() ? Other() : act].list, WM_MOUSEWHEEL, MAKEWPARAM(MK_CONTROL, z * WHEEL_DELTA), 0);
        J r;
        return r.set(L"here", A().thumbPx).set(L"other", P[Other()].thumbPx).set(L"hud", A().hud).set(L"otherHud", P[Other()].hud);
    }
    else if (testMode && op == L"test.click") { SendMessageW(A().list, WM_LBUTTONDOWN, 0, MAKELPARAM(a.at(0).i(), a.at(1).i())); SendMessageW(A().list, WM_LBUTTONUP, 0, MAKELPARAM(a.at(0).i(), a.at(1).i())); }
    else if (testMode && op == L"test.state") {
        Tab& t = A().t();
        J r, h = J::Array(), c = J::Array();
        for (auto& g : t.heads) h.push(t.groupNames[g.group] + L"=" + std::to_wstring(g.count));
        for (int v : t.vis) { Cell x; if (g_cells.get(CellCache::Key(a.at(0).i(C_FOLDERSIZE), Full(t, t.items[v]), CellCache::Stamp(t.items[v])), x, false)) c.push(t.items[v].name + L"=" + x.text); }
        return r.set(L"loading", J(t.loading)).set(L"flat", (int)t.flat).set(L"deep", t.deep).set(L"scroll", t.scroll).set(L"focus", t.focus >= 0 && t.focus < (int)t.vis.size() ? t.items[t.vis[t.focus]].name : L"").set(L"dual", J(dual)).set(L"tabs", (int)A().tabs.size()).set(L"heads", h).set(L"cells", c).set(L"buttons", (int)buttons.size()).set(L"toast", toastText).set(L"error", t.error).set(L"act", act).set(L"title", Title(t)).set(L"facts", A().facts.brief).set(L"disk", (double)A().disk.total).set(L"undo", (int)steps.size()).set(L"tree", TreePath(TreeView_GetSelection(tree))).set(L"hidden", t.filtered).set(L"thumbs", J(t.thumbs)).set(L"marks", [] { J k = J::Array(); for (auto& x : marks) k.push(Leaf(x.first)); return k; }()).set(L"status", front ? front->status : L"").set(L"panel", front ? front->title : L"").set(L"text", front ? WinText(front->pre) : L"").set(L"shownCols", [&] { J k = J::Array(); for (int i : ShownCols(t)) k.push(cols[i].title); return k; }());
    } else return Fail(L"Unknown call: " + op);
    return J();
}
void LoadAddons() {
    if (js && js->busy()) { reloadWanted = true; PostUI([] { if (reloadWanted) { reloadWanted = false; LoadAddons(); } }); return; }
    addonsLeaving = true;
    while (!tools.empty()) CloseTool(tools.back()->id);
    addonsLeaving = false;
    ownLists.clear(); pictureMakers.clear(); pictureAsked.clear();
    marks.clear(); markRules.clear(); markSets.clear(); quicks.clear();
    for (auto& w : watches) w->gone = true;
    watches.clear();
    if (js) js->Stop();
    js = std::make_unique<Script>();
    buttons.clear(); commands.clear(); menus.clear(); details.clear(); sections.clear(); statusCbs.clear(); events.clear(); evWait.clear(); statusCache.clear();
    searchCb = searchMenu = 0; nextCol = 100;
    cols.clear();
    auto col = [](int id, const wchar_t* key, const wchar_t* title, int w, bool right) { cols.push_back({ id, key, title, widths.count(key) ? widths[key] : w, right, 0 }); };
    col(C_NAME, L"name", L"Name", 270, false); col(C_DATE, L"modified", L"Modified", 140, true); col(C_TYPE, L"type", L"Type", 110, false); col(C_SIZE, L"size", L"Size", 80, true);
    col(C_DTOTAL, L"drive.size", L"Size", 68, true); col(C_DTYPE, L"drive.type", L"Type", 118, false); col(C_DFREE, L"drive.free", L"Free space", 76, true); col(C_DFULL, L"drive.full", L"Percent full", 122, false); col(C_DFS, L"drive.fs", L"File system", 76, false);
    col(C_FOLDER, L"folder", L"Location", 220, false); col(C_ATTR, L"attr", L"Attributes", 70, false); col(C_CREATED, L"created", L"Created", 140, true);
    for (int i = 0; i < (int)std::size(kProps); i++) col(C_PROP + i, kProps[i].prop, kProps[i].title, kProps[i].w, kProps[i].right);
    g_cells.clear();
    js->host = Host;
    js->onError = AddonError;
    if (!js->Start()) { Toast(L"The Windows script engine didn't start, so addons are off"); js.reset(); return; }
    for (auto& n : AddonNames()) {
        if (IsOff(n)) continue;
        string code;
        wstring err;
        if (!ReadAll(Join(addonDir, n + L".js"), code)) continue;
        if (!js->Eval(L"(function (app) {" + W(code) + L"\n})(__make(" + Dump(J(n)) + L"));", n + L".js", err)) AddonError(n + L".js: " + err);
    }
    // The lists of addons that are gone or turned off go with them.
    vector<wstring> gone, on = AddonNames();
    for (auto& p : P) for (auto& t : p.tabs) if (wstring n = t->owner.substr(0, t->owner.find(L'|')); !n.empty() && !ListOf(t->owner) && n != L"test" && (IsOff(n) || std::find(on.begin(), on.end(), n) == on.end())) gone.push_back(t->owner);
    for (auto& k : gone) CloseList(k);
    Redraw();
    SyncSections();
    Fire(L"start");
}
void CALLBACK OnAddonChange(void*, BOOLEAN) { PostMessageW(wnd, WM_APP + 3, 0, 0); }
