// Toolbars. Each one is a list of buttons kept in the settings under "bars", so everything on them can be changed:
// by dragging, with the menu under the right mouse button, in the Customize window, or by an addon through app.settings.
#pragma once
J barsJ = J::Array();
vector<J> barsUndo;
struct BarSlot { RECT r; int bar, item; };
vector<BarSlot> barSlots;
vector<RECT> barRows;
int selBar = -1, selItem = -1;  // the button chosen in the Customize window
void Customize(bool open);
void CustomRedraw();
J* Member(J& j, const wchar_t* k) { for (auto& x : j.o) if (x.first == k) return &x.second; return nullptr; }
vector<J>& Items(J& holder) { if (!Member(holder, L"items")) holder.set(L"items", J::Array()); auto* a = Member(holder, L"items"); a->t = J::Arr; return a->a; }
J Btn(const wchar_t* type, const wchar_t* id = nullptr, const wchar_t* show = nullptr) { J j; j.set(L"type", type); if (id) j.set(L"id", id); if (show) j.set(L"show", show); return j; }
J PathBtn(const wstring& path, const wstring& name = L"") { J j; j.set(L"type", L"path").set(L"path", path); if (!name.empty()) j.set(L"name", name); return j; }
J DefaultBars() {
    J m, b, r = J::Array(), i = J::Array(), k = J::Array();
    for (auto& x : { Btn(L"menu", L"view"), Btn(L"act", L"thumbs"), Btn(L"menu", L"tools"), Btn(L"menu", L"more", L"icon"), Btn(L"sep"), Btn(L"act", L"flat", L"icon"), Btn(L"act", L"dual", L"icon"), Btn(L"sep"), Btn(L"menu", L"help"), Btn(L"act", L"detail"), Btn(L"search"), Btn(L"act", L"tree"), Btn(L"addons") }) i.push(x);
    k.push(PathBtn(L""));
    for (auto& x : KnownPlaces()) if (x.first != L"Home folder") k.push(PathBtn(x.second, x.first));
    r.push(m.set(L"name", L"Main").set(L"big", J(true)).set(L"items", i));
    r.push(b.set(L"name", L"Bookmarks").set(L"items", k));
    return r;
}
void ReadBars() {  // from the settings, or the usual ones
    const J& s = setJ[L"bars"];
    barsJ = s.t == J::Arr ? s : DefaultBars();
    for (auto& b : barsJ.a) if (b.t != J::Obj) b = J::Object();
    std::function<void(J&)> prune = [&](J& h) {  // buttons for commands Tandem no longer has
        auto& v = Items(h);
        std::erase_if(v, [](const J& x) { return x[L"type"].str() == L"act" && !ActFor(x[L"id"].str()); });
        for (auto& x : v) if (x[L"type"].str() == L"folder") prune(x);
    };
    for (auto& b : barsJ.a) prune(b);
}
void BarsChanged(const J& before) {
    barsUndo.push_back(before);
    if (barsUndo.size() > 50) barsUndo.erase(barsUndo.begin());
    setJ.set(L"bars", barsJ);
    SaveSoon();
    Layout();
    CustomRedraw();
}
int BarH(const J& b) { return b[L"off"].b() ? 0 : b[L"big"].b() ? S(44) : S(32); }
int BarsH() { int h = 0; for (auto& b : barsJ.a) h += BarH(b); return h; }
bool IsMark(const J& it) { auto t = it[L"type"].str(); return t == L"path" || t == L"tabs" || t == L"folder" || t == L"run"; }
// How a button looks, whatever it does.
struct Face { wstring label, tip, glyph, picture; int pic = -1, icon = -1; COLORREF tint = CLR_INVALID; bool on = false, arrow = false, emoji = false; };
wstring PathName(const wstring& p) { if (p.empty()) return L"This PC"; wstring n = p.size() <= 3 ? p.substr(0, 2) : Leaf(p), x = Ext(n); return (x == L".lnk" || x == L".exe" || x == L".url") && !IsDir(p) ? n.substr(0, n.size() - x.size()) : n; }
Face FaceOf(const J& it) {
    Face f;
    wstring t = it[L"type"].str(), id = it[L"id"].str(), name = it[L"name"].str();
    if (t == L"act") { if (auto a = ActFor(id)) { f.label = a->label; f.tip = wstring(a->title) + (*a->key ? L" (" + wstring(a->key) + L")" : L""); if (a->pic >= 0) f.pic = a->pic; else f.glyph = wstring(1, a->glyph); f.on = ActOn(id); f.arrow = a->menu; } else f.label = id; }
    else if (t == L"menu") { for (auto& m : kBarMenus) if (id == m.id) { f.label = m.label; f.tip = m.tip; f.glyph = wstring(1, m.glyph); } f.arrow = it[L"show"].str() != L"icon"; }
    else if (t == L"path") { wstring p = Expand(it[L"path"].str()); f.label = PathName(p); f.tip = p.empty() ? L"This PC" : p; f.icon = PathIcon(p); }
    else if (t == L"folder") { f.label = L"Folder"; f.glyph = L"\uE8B7"; f.arrow = true; f.tip = std::to_wstring(it[L"items"].a.size()) + L" inside. Drop folders here to add them."; }
    else if (t == L"tabs") { f.label = L"Tabs"; f.glyph = L"\uEA3B"; f.tint = ParseColor(it[L"color"].str(), C::accent); f.tip = L"Opens this group of tabs:"; for (auto& x : it[L"tabs"].a) f.tip += L"\n" + x[L"path"].str(x.s); }
    else if (t == L"run") { f.label = L"Program"; f.glyph = L"\uE768"; f.tip = it[L"command"].str(); }
    else if (t == L"command") { f.label = id; f.glyph = L"\uEA86"; f.tip = id; }
    else if (t == L"button") { f.label = id; f.glyph = L"\uEA86"; for (auto& b : buttons) if (b.label == id) { f.glyph = b.icon; f.tip = b.tip; } }
    else if (t == L"addons") { f.label = L"Addon buttons"; f.glyph = L"\uEA86"; }
    else if (t == L"sep") f.label = L"Separator"; else if (t == L"gap") f.label = L"Stretching space"; else if (t == L"search") { f.label = L"Search box"; f.glyph = L"\uE721"; }
    if (!name.empty()) f.label = name;
    wstring own = it[L"icon"].str();
    if (IsPictureRef(own)) f.picture = own;
    else if (!own.empty()) { f.glyph = own; f.icon = f.pic = -1; }
    else if (t != L"path" && iconSet.t == J::Obj) { wstring k = t == L"act" || t == L"menu" || t == L"command" || t == L"button" ? id : t; if (InIconSet(k).t != J::Null) f.picture = L"set:" + k; }
    if (!it[L"color"].str().empty() && f.tint == CLR_INVALID) f.tint = ParseColor(it[L"color"].str());
    f.emoji = !f.glyph.empty() && !IsGlyph(f.glyph);
    return f;
}
// Draws a button's icon in a box S(20) wide.
void DrawFace(HDC dc, const Face& f, int x, int top, int bottom, COLORREF c, int px) {
    int mid = (top + bottom) / 2;
    if (Thumb t = f.picture.empty() ? Thumb{} : PictureFor(f.picture, px); t.bmp) DrawBmp(dc, t, x + (S(20) - t.w) / 2, mid - t.h / 2);
    else if (f.icon >= 0) ImageList_Draw(SmallIcons(), f.icon, dc, x, mid - S(8), ILD_TRANSPARENT);
    else if (f.pic >= 0) Picture(dc, f.pic, x, mid - S(8), C::text);
    else Text(dc, f.glyph, { x, top, x + S(20), bottom }, f.emoji ? fUi : fTool, c);
}
const wchar_t* ShowOf(const J& it) { static wstring s; s = it[L"show"].str(); return s == L"icon" ? L"icon" : s == L"text" ? L"text" : L"both"; }

// ---------- what buttons do ----------
bool OpenInConsole(const wstring& file, const vector<wstring>& more, const wstring& cwd);
void Popup(const wchar_t* which, POINT at);
void OpenPlace(const wstring& raw, bool tab) {
    wstring p = Expand(raw);
    if (p.empty() || IsDir(p)) { if (tab) NewTab(A(), p, false); else Go(A(), p); SetFocus(A().list); }
    else if (!Exists(p) && p.rfind(L"shell:", 0)) Toast(L"Can't find " + p);  // shell: names such as shell:RecycleBinFolder
    else if (OpenInConsole(p, {}, Parent(p))) return;
    else if ((INT_PTR)ShellExecuteW(wnd, nullptr, p.c_str(), nullptr, Parent(p).c_str(), SW_SHOWNORMAL) <= 32) Toast(L"Couldn't open " + Leaf(p));
}
void OpenTabSet(const J& it) {
    Pane& p = A();
    COLORREF c = ParseColor(it[L"color"].str(), kColors[0].second);
    wstring name = it[L"name"].str();
    for (auto& g : tabGroups) if (g.name == name && g.color == c && !name.empty()) for (int i = 0; i < 2; i++) if (int k = GroupStart(P[i], g.id); k >= 0 && (dual || i == act)) { act = i; g.shut = false; if (P[i].t().group != g.id) SetTab(P[i], k); Redraw(); return; }
    int id = FreeGroupId(), first = (int)p.tabs.size();
    tabGroups.push_back({ id, name, c });
    for (auto& x : it[L"tabs"].a) { auto t = TabFrom(x); t->group = id; p.tabs.push_back(std::move(t)); }
    if (first == (int)p.tabs.size()) return;
    TidyGroups();
    SetTab(p, first);
}
// Runs a program of the user's own. {files} becomes every selected file, {file} the first one, {folder} and {other} the two folders.
wstring BarCommand(const J& it, vector<wstring>& args) {
    auto sel = Selected(A());
    wstring cmd = it[L"command"].str();
    int n = 0;
    LPWSTR* v = cmd.empty() ? nullptr : CommandLineToArgvW(cmd.c_str(), &n);
    if (!v) return L"This button has no program yet. Right-click it to choose one.";
    for (int i = 0; i < n; i++) {
        wstring a = v[i];
        if (a == L"{files}") { if (sel.empty()) return L"Select some files first"; args.insert(args.end(), sel.begin(), sel.end()); continue; }
        auto put = [&](const wchar_t* k, const wstring& with) { for (size_t at = 0; (at = a.find(k, at)) != wstring::npos; at += with.size()) a.replace(at, wcslen(k), with); };
        if (a.find(L"{file}") != wstring::npos && sel.empty()) return L"Select a file first";
        put(L"{file}", sel.empty() ? L"" : sel[0]); put(L"{folder}", A().t().path); put(L"{other}", P[1 - act].t().path);
        args.push_back(i ? a : Expand(a));
    }
    LocalFree(v);
    return args.empty() ? L"This button has no program yet" : L"";
}
void RunButton(const J& it) {
    vector<wstring> args;
    wstring e = BarCommand(it, args), rest;
    if (!e.empty()) { Toast(e); return; }
    if (wstring exe = FindProgram(args[0]); OpenInConsole(exe, { args.begin() + 1, args.end() }, A().t().path)) return;
    for (size_t i = 1; i < args.size(); i++) rest += (i > 1 ? L" " : L"") + QuoteArg(args[i]);
    if ((INT_PTR)ShellExecuteW(wnd, nullptr, FindProgram(args[0]).c_str(), rest.c_str(), A().t().path.c_str(), SW_SHOWNORMAL) <= 32) Toast(L"Couldn't start " + args[0]);
}
void Press(const J& item, RECT r, bool ctrl, bool middle = false);
void ListMenu(const J& holder, POINT at) {  // the buttons kept inside a drop-down one
    HMENU m = CreatePopupMenu();
    vector<J> all;
    std::function<void(HMENU, const J&)> fill = [&](HMENU m, const J& h) {
        for (auto& x : h[L"items"].a) {
            Face f = FaceOf(x);
            wstring t = x[L"type"].str();
            if (t == L"sep") { AppendMenuW(m, MF_SEPARATOR, 0, nullptr); continue; }
            all.push_back(x);
            HBITMAP b = f.picture.empty() ? nullptr : PictureFor(f.picture, S(18)).bmp;
            if (!b) b = f.icon >= 0 ? IconBitmap(t == L"path" ? PathIcon(Expand(x[L"path"].str()), true) : f.icon) : f.emoji || f.glyph.empty() ? nullptr : GlyphBitmap(f.glyph[0], fGlyph, S(18), f.tint == CLR_INVALID ? C::accent : f.tint);
            if (t == L"folder") { HMENU s = CreatePopupMenu(); int id = (int)all.size(); fill(s, x); PictureItem(m, id, f.label, b, 0, s); }
            else PictureItem(m, (UINT)all.size(), f.label, b);
        }
        if (h[L"items"].a.empty()) AppendMenuW(m, MF_GRAYED, 0, L"Empty: drag folders or files onto the button");
    };
    fill(m, holder);
    int c = ShowMenu(m, at, true);
    DestroyMenu(m);
    if (c > 0 && c <= (int)all.size()) Press(all[c - 1], {}, GetKeyState(VK_CONTROL) < 0);
}
void Press(const J& item, RECT r, bool ctrl, bool middle) {
    const J it = item;  // what it does may change the toolbars
    wstring t = it[L"type"].str(), id = it[L"id"].str();
    POINT at{ r.left, r.bottom };
    if (r.right) ClientToScreen(wnd, &at); else GetCursorPos(&at);
    if (t == L"act") Do(id);
    else if (t == L"menu") Popup(id.c_str(), at);
    else if (t == L"path") OpenPlace(it[L"path"].str(), ctrl || middle);
    else if (t == L"folder") ListMenu(it, at);
    else if (t == L"tabs") OpenTabSet(it);
    else if (t == L"run") RunButton(it);
    else if (t == L"command") { for (auto c : vector<Command>(commands)) if (c.title.substr(0, c.title.find(L'\t')) == id && js) { js->Call(c.cb, J::Array()); return; } Toast(L"The addon with \"" + id + L"\" is not on"); }
    else if (t == L"button") { for (auto b : vector<Button>(buttons)) if (b.label == id && js) { js->Call(ctrl && b.ctrl ? b.ctrl : b.cb, J::Array()); return; } Toast(L"The addon with \"" + id + L"\" is not on"); }
}
int MarksBar() {  // the bar new bookmarks go to
    for (int i = 0; i < (int)barsJ.a.size(); i++) if (barsJ.a[i][L"name"].str() == L"Bookmarks") return i;
    for (int i = (int)barsJ.a.size() - 1; i >= 0; i--) if (BarH(barsJ.a[i])) return i;
    J b;
    barsJ.push(b.set(L"name", L"Bookmarks").set(L"items", J::Array()));
    return (int)barsJ.a.size() - 1;
}
void AddItem(const J& it) {
    J was = barsJ;
    int b = MarksBar();
    barsJ.a[b].set(L"off", J(false));
    Items(barsJ.a[b]).push_back(it);
    BarsChanged(was);
    Toast(L"Added to " + barsJ.a[b][L"name"].str(L"the toolbar"));
}
void AddMark(const wstring& path) { AddItem(PathBtn(path)); }
void SaveGroupMark(Pane& p, const TabGroup& g) {
    J it, ts = J::Array();
    for (auto& t : p.tabs) if (t->group == g.id) { J x = TabJ(*t); std::erase_if(x.o, [](auto& k) { return k.first == L"group"; }); ts.push(x); }
    AddItem(it.set(L"type", L"tabs").set(L"name", g.name.empty() ? L"Tabs" : g.name).set(L"color", ColorText(g.color)).set(L"tabs", ts));
}

// ---------- dragging ----------
struct BarAimed { int bar = -1, item = 0, into = -1; RECT mark{}; int side = 0; bool split = false; };  // side: -1 left, 1 right; split: a stretching space has to come first
struct BarDrag { bool armed = false, on = false, fresh = false; J item; int bar = -1, idx = -1; POINT from{}, at{}; BarAimed aim; wstring hint; } BD;
// Where something dropped at q would go. "into" is a drop-down button, or a folder for files, right under the mouse.
bool TakesIn(const J& it, bool files) {
    wstring t = it[L"type"].str(), p = files && t == L"path" ? Expand(it[L"path"].str()) : L"", x = Ext(p);
    return t == L"folder" || (!p.empty() && (x.empty() || x == L".exe" || x == L".lnk" || x == L".bat" || x == L".cmd" || IsDir(p)));
}
// The free part of a toolbar, whose halves dock a button to the left or to the right: a stretching space, or what is left after the last button.
RECT DockSpace(int bar, bool* gap = nullptr) {
    auto& v = barsJ.a[bar][L"items"].a;
    int gaps = 0, last = barRows[bar].left + S(6), shown = -1;
    RECT r{};
    for (auto& s : barSlots) if (s.bar == bar) { last = s.r.right; shown = s.item; if (v[s.item][L"type"].str() == L"gap") { gaps++; r = s.r; } }
    if (gap) *gap = gaps > 0;
    if (gaps > 1 || (!v.empty() && shown + 1 < (int)v.size())) return {};  // several spaces, or no room for all buttons
    if (!gaps) r = { last + S(2), barRows[bar].top + S(4), barRows[bar].right - S(6), barRows[bar].bottom - S(4) };
    return Width(r) < S(48) ? RECT{} : r;
}
BarAimed AimBar(POINT q, bool files = false) {
    BarAimed r;
    for (int b = 0; b < (int)barRows.size(); b++) if (PtInRect(&barRows[b], q)) {
        r.bar = b;
        r.item = (int)barsJ.a[b][L"items"].a.size();
        int x = barRows[b].left + S(4), y0 = barRows[b].top + S(5), y1 = barRows[b].bottom - S(5);
        for (auto& s : barSlots) if (s.bar == b) {
            int edge = std::min(S(12), Width(s.r) / 4);
            if (PtInRect(&s.r, q) && q.x > s.r.left + edge && q.x < s.r.right - edge && TakesIn(barsJ.a[b][L"items"].at(s.item), files)) { r.into = s.item; r.item = s.item; r.mark = s.r; return r; }
            if (q.x < (s.r.left + s.r.right) / 2) { r.item = s.item; x = s.r.left - S(1); break; }
            x = s.r.right + S(1);
            r.item = s.item + 1;
        }
        r.mark = { x - S(1), y0, x + S(1), y1 };
        if (bool gap; customizing && BD.on && BD.item[L"type"].str() != L"gap") if (RECT d = DockSpace(b, &gap); d.right && q.x >= d.left && q.x < (gap ? d.right : barRows[b].right)) {
            r.side = q.x < (d.left + d.right) / 2 ? -1 : 1;
            if (r.side > 0 && !gap) { r.split = true; r.mark = { d.right - S(2), y0, d.right, y1 }; }
        }
        return r;
    }
    return r;
}
// Once the last button docked to the right is gone, the space that held it there goes too.
void DropEndGap(vector<J>& v, const J& moved) { if (moved[L"type"].str() != L"gap" && !v.empty() && v.back()[L"type"].str() == L"gap") v.pop_back(); }
// Puts a button where it was dropped. A new or copied one is added; otherwise it moves.
void DropItem(const J& it, const BarAimed& a, int fromBar, int fromIdx, bool copy) {
    J was = barsJ;
    if (a.bar < 0) {  // off the toolbars: gone
        if (fromBar < 0 || !customizing) return;
        auto& v = Items(barsJ.a[fromBar]);
        v.erase(v.begin() + fromIdx);
        DropEndGap(v, it);
        selItem = -1;
        BarsChanged(was);
        return;
    }
    bool inside = a.into >= 0 && barsJ.a[a.bar][L"items"].at(a.into)[L"type"].str() == L"folder" && it[L"type"].str() != L"search" && !(a.bar == fromBar && a.into == fromIdx);
    int to = a.item;
    if (a.split) { auto& v = Items(barsJ.a[a.bar]); v.push_back(Btn(L"gap")); to = (int)v.size(); }
    if (inside) Items(Items(barsJ.a[a.bar])[a.into]).push_back(it);
    if (fromBar >= 0 && !copy) {
        auto& v = Items(barsJ.a[fromBar]);
        if (!inside && fromBar == a.bar && (to == fromIdx || to == fromIdx + 1)) return;
        v.erase(v.begin() + fromIdx);
        if (fromBar == a.bar && to > fromIdx) to--;
    }
    if (!inside) { auto& v = Items(barsJ.a[a.bar]); to = std::clamp(to, 0, (int)v.size()); v.insert(v.begin() + to, it); selBar = a.bar; selItem = to; }
    else selItem = -1;
    if (fromBar >= 0 && !copy) DropEndGap(Items(barsJ.a[fromBar]), it);
    BarsChanged(was);
}
bool Locked() { return setJ[L"lockBars"].b() && !customizing; }
bool BarDown(POINT q) {
    BD = {};
    for (auto& s : barSlots) if (PtInRect(&s.r, q)) {
        const J& it = barsJ.a[s.bar][L"items"].at(s.item);
        if (customizing) { selBar = s.bar; selItem = s.item; CustomRedraw(); InvalidateRect(wnd, nullptr, FALSE); }
        if (!customizing && (Locked() || !IsMark(it))) return false;
        BD.armed = true; BD.item = it; BD.bar = s.bar; BD.idx = s.item; BD.from = q;
        return customizing;
    }
    return customizing && AimBar(q).bar >= 0;
}
bool BarMove(POINT q, bool ctrl) {
    if (!BD.armed || (!BD.on && abs(q.x - BD.from.x) + abs(q.y - BD.from.y) < S(8))) return BD.armed;
    BD.on = true; BD.at = q;
    BD.aim = AimBar(q);
    BD.hint = BD.aim.bar < 0 ? (BD.fresh ? L"" : customizing ? L"Remove" : L"") : BD.aim.into >= 0 ? L"Put inside" : BD.aim.side ? (BD.aim.side < 0 ? L"Left side" : L"Right side") : BD.fresh ? L"Add here" : ctrl ? L"Copy here" : L"Move here";
    InvalidateRect(wnd, nullptr, FALSE);
    return true;
}
bool BarUp(POINT q, bool ctrl) {
    BarDrag d = std::move(BD);
    BD = {};
    if (!d.on) return false;
    DropItem(d.item, d.aim, d.fresh ? -1 : d.bar, d.idx, ctrl);
    InvalidateRect(wnd, nullptr, FALSE);
    return true;
}
struct { bool on = false; BarAimed aim; wstring text; } barDrop;  // files held over a toolbar
void DropMarks(const vector<wstring>& files, BarAimed a) {
    if (a.bar < 0 || files.empty()) return;
    J was = barsJ;
    bool inside = a.into >= 0 && barsJ.a[a.bar][L"items"].at(a.into)[L"type"].str() == L"folder";
    auto& v = inside ? Items(Items(barsJ.a[a.bar])[a.into]) : Items(barsJ.a[a.bar]);
    int at = inside ? (int)v.size() : std::clamp(a.item, 0, (int)v.size());
    for (auto& f : files) v.insert(v.begin() + at++, PathBtn(f));
    BarsChanged(was);
}

// ---------- menus ----------
void ToolbarsSubmenu(HMENU m) {
    for (int i = 0; i < (int)barsJ.a.size(); i++) AppendMenuW(m, barsJ.a[i][L"off"].b() ? 0 : MF_CHECKED, 200 + i, MenuText(barsJ.a[i][L"name"].str(L"Toolbar")).c_str());
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, 0, 30, L"New toolbar\u2026");
    AppendMenuW(m, 0, 31, L"Put the usual toolbars back\u2026");
}
void EditButton(int bar, int item, int what) {  // 1 name, 2 command or path
    J it = barsJ.a[bar][L"items"].at(item), was = barsJ;
    const wchar_t* key = what == 1 ? L"name" : it[L"type"].str() == L"run" ? L"command" : L"path";
    wstring s = what == 1 ? FaceOf(it).label : it[key].str();
    if (!Ask(what == 1 ? L"Name on the button" : it[L"type"].str() == L"run" ? L"Program and what to give it: {files} {file} {folder} {other}" : L"Folder, file or program", s)) return;
    if (item >= (int)barsJ.a[bar][L"items"].a.size()) return;
    Items(barsJ.a[bar])[item].set(key, Trim(s));
    BarsChanged(was);
}
void NewBar() {
    wstring n = L"Toolbar " + std::to_wstring(barsJ.a.size() + 1);
    if (!Ask(L"Name for the new toolbar", n) || Trim(n).empty()) return;
    J was = barsJ, b;
    barsJ.push(b.set(L"name", Trim(n)).set(L"items", J::Array()));
    BarsChanged(was);
}
void ResetBars() {
    if (!testMode && MessageBoxW(wnd, L"Put the toolbars back as they were when Tandem was new? Your bookmarks on them go too. Undo in the Customize window brings everything back.", L"Tandem", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
    J was = barsJ;
    barsJ = DefaultBars();
    selItem = -1;
    BarsChanged(was);
}
void BarMenu(int bar, int item, POINT q) {
    if (bar < 0 || bar >= (int)barsJ.a.size()) return;
    const J it = barsJ.a[bar][L"items"].at(item);
    wstring t = it[L"type"].str(), path = t == L"path" ? Expand(it[L"path"].str()) : L"";
    bool file = t == L"path" && !path.empty() && !IsDir(path);
    HMENU m = CreatePopupMenu(), show = CreatePopupMenu(), bars = CreatePopupMenu();
    auto add = [&](HMENU to, int id, const wchar_t* s, UINT fl = 0) { AppendMenuW(to, fl, id, s); };
    auto sep = [&] { AppendMenuW(m, MF_SEPARATOR, 0, nullptr); };
    if (item >= 0) {
        if (t == L"path") { add(m, 1, L"Open"); if (!file) { add(m, 2, L"Open in a new tab"); add(m, 3, L"Open in the other pane"); add(m, 4, L"Folders inside"); } add(m, 5, L"Show in its folder", path.empty() ? MF_GRAYED : 0); sep(); }
        if (t != L"sep" && t != L"gap" && t != L"search" && t != L"addons") {
            add(m, 10, L"Rename the button\u2026");
            if (t == L"path") add(m, 11, L"Change where it goes\u2026"); if (t == L"run") add(m, 11, L"Change the program\u2026");
            wstring s = ShowOf(it);
            add(show, 12, L"Icon and name", s == L"both" ? MF_CHECKED : 0); add(show, 13, L"Icon only", s == L"icon" ? MF_CHECKED : 0); add(show, 14, L"Name only", s == L"text" ? MF_CHECKED : 0);
            AppendMenuW(m, MF_POPUP, (UINT_PTR)show, L"Show");
        }
        add(m, 15, L"Remove from the toolbar");
        sep();
    }
    add(m, 20, L"Bookmark this folder", A().t().path.empty() ? MF_GRAYED : 0); add(m, 21, L"New drop-down button\u2026"); add(m, 22, L"New program button\u2026");
    sep();
    add(m, 23, L"Customize\u2026", customizing ? MF_CHECKED : 0);
    ToolbarsSubmenu(bars);
    AppendMenuW(m, MF_POPUP, (UINT_PTR)bars, L"Toolbars");
    add(m, 24, L"Lock the toolbars", setJ[L"lockBars"].b() ? MF_CHECKED : 0); add(m, 25, L"Large buttons", barsJ.a[bar][L"big"].b() ? MF_CHECKED : 0); add(m, 26, L"Hide this toolbar");
    int c = ShowMenu(m, q, true);
    DestroyMenu(m);
    J was = barsJ;
    auto put = [&](J x) { auto& v = Items(barsJ.a[bar]); v.insert(item >= 0 ? v.begin() + std::min((int)v.size(), item + 1) : v.end(), x); BarsChanged(was); };
    if (c == 1) OpenPlace(path, false);
    else if (c == 2) OpenPlace(path, true);
    else if (c == 3) { if (!dual) Do(L"dual"); Go(P[1 - act], path); }
    else if (c == 4) FolderMenu(A(), path, q);
    else if (c == 5) { wstring up = Parent(path); Go(A(), up); A().t().wantFocus = up.empty() ? path : Leaf(path); }
    else if (c == 10) EditButton(bar, item, 1);
    else if (c == 11) EditButton(bar, item, 2);
    else if (c >= 12 && c <= 14) { Items(barsJ.a[bar])[item].set(L"show", c == 12 ? L"both" : c == 13 ? L"icon" : L"text"); BarsChanged(was); }
    else if (c == 15) { auto& v = Items(barsJ.a[bar]); v.erase(v.begin() + item); selItem = -1; BarsChanged(was); }
    else if (c == 20) put(PathBtn(A().t().path));
    else if (c == 21) { wstring n = L"Folders"; J x; if (Ask(L"Name for the drop-down button", n)) put(x.set(L"type", L"folder").set(L"name", Trim(n)).set(L"items", J::Array())); }
    else if (c == 22) { wstring n = L"notepad.exe {files}"; J x; if (Ask(L"Program and what to give it: {files} {file} {folder} {other}", n) && !Trim(n).empty()) { wstring name = Leaf(n.substr(0, n.find(L' '))); put(x.set(L"type", L"run").set(L"name", name.substr(0, name.find(L'.'))).set(L"command", Trim(n))); } }
    else if (c == 23) Customize(!customizing);
    else if (c == 24) { setJ.set(L"lockBars", J(!setJ[L"lockBars"].b())); SaveSoon(); }
    else if (c == 25) { barsJ.a[bar].set(L"big", J(!barsJ.a[bar][L"big"].b())); BarsChanged(was); }
    else if (c == 26) {
        int left = 0;
        for (auto& b : barsJ.a) left += BarH(b) > 0;
        barsJ.a[bar].set(L"off", J(true));
        BarsChanged(was);
        if (left == 1) Toast(L"No toolbars left. Ctrl+K, then \"Customize\", brings them back.");
    }
    else if (c == 30) NewBar();
    else if (c == 31) ResetBars();
    else if (c >= 200 && c - 200 < (int)barsJ.a.size()) { auto& b = barsJ.a[c - 200]; b.set(L"off", J(!b[L"off"].b())); BarsChanged(was); }
}

// ---------- drawing ----------
void PaintSearch(HDC dc) {
    Tab& at = A().t();
    int bh = searchR.top + searchR.bottom;  // text is centered on the box
    auto line = [&](int l, int r) { return RECT{ l, searchR.top, r, searchR.bottom }; };
    (void)bh;
    Round(dc, searchR, S(5), C::field, edMode == Ed::Search ? C::accent : Hot(searchR) ? C::dim : C::line);
    const int tx = S(searchMenu ? SEARCH_MENU_W : 28);
    RECT pick{ searchR.left, searchR.top, searchR.left + tx - S(2), searchR.bottom };
    bool over = searchMenu && Hot(pick);
    if (over) Round(dc, pick, S(5), C::hot);
    Text(dc, L"\uE721", line(searchR.left + S(7), searchR.left + S(26)), fGlyph, over ? C::text : C::dim);
    if (searchMenu) Text(dc, L"\uE70D", line(searchR.left + S(25), searchR.left + S(37)), fTiny, over ? C::text : C::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    wstring hint = searchHint;
    if (size_t k = hint.find(L"{folder}"); k != wstring::npos) hint.replace(k, 8, at.path.empty() ? L"this PC" : Leaf(at.path));
    if (edMode != Ed::Search) Text(dc, searchText.empty() ? hint : searchText, line(searchR.left + tx, searchR.right - S(6)), fUi, searchText.empty() ? C::dim : C::text);
    AddZone(searchR, L"Search (F3)", [](bool) { Do(L"search"); }, [](POINT) { OpenSearchMenu(); });
    if (searchMenu) AddZone(pick, L"Choose how to search (Down arrow while typing)", [](bool) { OpenSearchMenu(); }, [](POINT) { OpenSearchMenu(); });
}
int PaintUpdate(HDC dc, RECT row) {  // the button at the end of the first toolbar once a new version is there; returns where it starts
    int w = TextW(dc, L"Update", fBold) + S(44), mid = (row.top + row.bottom) / 2;
    RECT r{ row.right - w - S(8), mid - S(13), row.right - S(8), mid + S(13) };
    COLORREF c = Brightness(C::accent) > .5 ? RGB(16, 18, 22) : RGB(255, 255, 255);
    updateR = r;
    Round(dc, r, S(5), Hot(r) ? Mix(C::accent, C::text, .25) : C::accent);
    Text(dc, L"\uE777", { r.left + S(10), r.top, r.left + S(28), r.bottom }, fGlyph, c);
    Text(dc, L"Update", { r.left + S(32), r.top, r.right, r.bottom }, fBold, c);
    AddZone(r, L"Restart with the new version. Your tabs stay open.", [](bool) { Restart(); });
    return r.left - S(6);
}
void PaintBars(HDC dc, RECT rc) {
    barSlots.clear();
    barRows.assign(barsJ.a.size(), RECT{});
    searchR = {};
    std::set<wstring> placed;  // addon buttons with a place of their own
    std::function<void(const J&)> note = [&](const J& h) { for (auto& x : h[L"items"].a) { if (x[L"type"].str() == L"button") placed.insert(x[L"id"].str()); note(x); } };
    for (auto& b : barsJ.a) note(b);
    updateR = {};
    int y = 0;
    for (int bi = 0; bi < (int)barsJ.a.size(); bi++) {
        const J& bar = barsJ.a[bi];
        int h = BarH(bar);
        if (!h) continue;
        bool big = bar[L"big"].b();
        RECT row{ 0, y, rc.right, y + h };
        Fill(dc, row, C::bar);
        int edge = rc.right;
        if (!y && updateReady) edge = PaintUpdate(dc, row);
        barRows[bi] = { 0, y, edge, y + h };
        y += h;
        AddZone(barRows[bi], L"", nullptr, [bi](POINT q) { BarMenu(bi, -1, q); });
        struct Piece { J it; Face f; int item, w; wstring show; };
        vector<Piece> ps;
        const auto& items = bar[L"items"].a;
        for (int i = 0; i < (int)items.size(); i++) {
            wstring t = items[i][L"type"].str();
            if (t == L"search" && !searchCb && !customizing) continue;
            auto one = [&](const J& it) {
                Piece p{ it, FaceOf(it), i, 0, ShowOf(it) };
                if (t == L"sep") p.w = S(10); else if (t == L"gap") p.w = 0; else if (t == L"search") p.w = S(294);
                else {
                    bool icon = p.show != L"text" && (p.f.icon >= 0 || p.f.pic >= 0 || !p.f.glyph.empty() || !p.f.picture.empty()), text = p.show != L"icon" || !icon;
                    if (!icon) p.show = L"text";
                    p.w = S(big ? 16 : 14) + (icon ? S(22) : 0) + (text ? std::min(TextW(dc, p.f.label, fUi), S(180)) + (icon ? S(4) : 0) : 0) + (p.f.arrow ? S(14) : 0) + S(2);
                    if (!text) p.f.label.clear();
                }
                ps.push_back(std::move(p));
            };
            if (t == L"addons" && !customizing) { for (auto& b : buttons) if (!placed.count(b.label)) { J x = Btn(L"button", b.label.c_str()); one(x); } }
            else one(items[i]);
        }
        // Too narrow: the search box gives way first, then buttons move to a menu at the end.
        int total = S(12), gaps = 0;
        for (auto& p : ps) { total += p.w; gaps += p.it[L"type"].str() == L"gap"; }
        for (auto& p : ps) if (p.it[L"type"].str() == L"search" && total > edge) { int w = std::max(S(150), p.w - (total - (int)edge)); total -= p.w - w; p.w = w; }
        size_t fit = ps.size();
        if (total > edge) { int x = S(12) + S(30); for (fit = 0; fit < ps.size() && x + ps[fit].w <= edge; fit++) x += ps[fit].w; }
        int spare = std::max(0, (int)edge - total), x = S(6);
        for (size_t i = 0; i < fit; i++) {
            Piece& p = ps[i];
            wstring t = p.it[L"type"].str();
            int item = p.item, w = p.w;
            if (t == L"gap") w = std::max(customizing ? S(16) : 0, spare / std::max(1, gaps));
            RECT r{ x, row.top + (big ? S(5) : S(3)), x + w - S(2), row.bottom - (big ? S(5) : S(3)) };
            x += w;
            barSlots.push_back({ r, bi, item });
            bool chosen = customizing && bi == selBar && item == selItem;
            auto menu = [bi, item](POINT q) { BarMenu(bi, item, q); };
            if (t == L"sep") Fill(dc, { r.left + S(3), r.top + S(3), r.left + S(4), r.bottom - S(3) }, C::line);
            else if (t == L"gap") { if (customizing) for (int k = r.left + S(3); k < r.right - S(3); k += S(6)) Fill(dc, { k, (r.top + r.bottom) / 2, k + S(3), (r.top + r.bottom) / 2 + 1 }, C::dim); }
            else if (t == L"search") { searchR = { r.left + S(4), r.top + (big ? S(4) : S(1)), r.right - S(4), r.bottom - (big ? S(4) : S(1)) }; if (!customizing) PaintSearch(dc); else { Round(dc, searchR, S(5), C::field, C::line); Text(dc, L"Search box", { searchR.left + S(10), searchR.top, searchR.right, searchR.bottom }, fUi, C::dim); } }
            else {
                Face& f = p.f;
                bool h = Hot(r), aimed = (barDrop.on && barDrop.aim.bar == bi && barDrop.aim.into == item) || (BD.on && BD.aim.bar == bi && BD.aim.into == item);
                if (f.on || h || aimed) Round(dc, r, S(5), f.on || aimed ? C::sel : C::hot, (f.on && h) || aimed ? C::accent : CLR_INVALID);
                int cx = r.left + S(big ? 8 : 6);
                COLORREF ic = f.tint != CLR_INVALID ? Readable(f.tint) : h ? C::hotText : C::accent;
                if (p.show != L"text") {
                    DrawFace(dc, f, cx, r.top, r.bottom, ic, S(big ? 20 : 16));
                    cx += S(22);
                }
                if (!f.label.empty()) Text(dc, f.label, { cx + S(2), r.top, r.right - (f.arrow ? S(14) : S(2)), r.bottom }, fUi, C::text);
                if (customizing) { if (h || chosen) Round(dc, r, S(5), CLR_INVALID, chosen ? C::accent : C::dim); }
                const Act* a = t == L"act" ? ActFor(p.it[L"id"].str()) : nullptr;
                RECT ar{ r.right - S(17), r.top, r.right, r.bottom };
                if (f.arrow) Text(dc, L"\uE70D", { r.right - S(15), r.top + S(1), r.right - S(3), r.bottom }, fTiny, a && Hot(ar) ? C::text : C::dim);
                if (!customizing) {
                    AddZone(r, (t == L"act" || t == L"menu") && !f.label.empty() ? L"" : f.tip, [it = p.it, r](bool ctrl) { Press(it, r, ctrl); }, menu, [it = p.it, r] { if (it[L"type"].str() == L"path") Press(it, r, false, true); });
                    if (a && a->menu) AddZone(ar, L"More choices", [r, w = a->menu](bool) { POINT q{ r.left, r.bottom }; ClientToScreen(wnd, &q); Popup(w, q); }, menu);
                }
            }
            if (customizing) AddZone(r, L"Drag to move, Ctrl+drag to copy, drag off the toolbar to remove", nullptr, menu);
        }
        if (fit < ps.size()) {  // no room: the rest go in a menu
            RECT r{ edge - S(30), row.top + S(4), edge - S(4), row.bottom - S(4) };
            if (Hot(r)) Round(dc, r, S(5), C::hot);
            Text(dc, L"\uE712", r, fGlyph, C::accent, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            J rest, list = J::Array();
            for (size_t i = fit; i < ps.size(); i++) if (wstring t = ps[i].it[L"type"].str(); t != L"gap" && t != L"search") list.push(ps[i].it);
            rest.set(L"items", list);
            AddZone(r, L"More buttons", [rest, r](bool) { POINT q{ r.left, r.bottom }; ClientToScreen(wnd, &q); ListMenu(rest, q); });
        }
    }
    if (y) Fill(dc, { 0, y - 1, rc.right, y }, Mix(C::bar, C::line, .5));
}
// Drawn last, over everything else: where a drop would land and what it would do.
void PaintBarDrag(HDC dc, RECT rc) {
    const BarAimed* a = BD.on ? &BD.aim : barDrop.on ? &barDrop.aim : nullptr;
    if (BD.on && customizing && BD.item[L"type"].str() != L"gap") for (int i = 0; i < (int)barRows.size(); i++) if (Height(barRows[i])) if (RECT d = DockSpace(i); d.right) for (int side : { -1, 1 }) {
        int half = (d.left + d.right) / 2;
        RECT r{ side < 0 ? d.left : half + S(2), d.top, side < 0 ? half - S(2) : d.right, d.bottom };
        bool here = a->bar == i && a->side == side;
        wstring s = side < 0 ? L"Left side" : L"Right side";
        Round(dc, r, S(5), here ? C::sel : C::field, here ? C::accent : C::line);
        if (TextW(dc, s, fSmall) + S(8) < Width(r)) Text(dc, s, r, fSmall, here ? C::text : C::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    if (!a) return;
    if (a->bar >= 0 && a->into < 0) Round(dc, a->mark, S(1), C::accent);
    wstring s = BD.on ? BD.hint : barDrop.text;
    if (BD.on) { Face f = FaceOf(BD.item); s = f.label + (s.empty() ? L"" : L"  \u2022  " + s); }
    if (s.empty()) return;
    int w = TextW(dc, s, fUi) + S(20), x = BD.on ? BD.at.x + S(12) : a->mark.left + S(6), y = BD.on ? BD.at.y + S(14) : a->mark.bottom + S(6);
    x = std::max(0, std::min<int>(x, rc.right - w - S(4)));
    RECT r{ x, y, x + w, y + S(26) };
    Round(dc, r, S(5), C::hot, C::accent);
    Text(dc, s, r, fUi, C::text, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

// ---------- the Customize window ----------
struct Avail { wstring head; J it; Face f; };
struct { HWND h = nullptr, find = nullptr, name = nullptr, target = nullptr; vector<Avail> list; int scroll = 0, barAt = 0; bool busy = false; vector<Zone> z; POINT down{}; int from = -1, icons = 0; int shownBar = -2, shownItem = -2; } CW;
wstring PickPicture() {
    Com<IFileOpenDialog> d;
    Com<IShellItem> it;
    LPWSTR s = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return L"";
    COMDLG_FILTERSPEC kinds[] = { { L"Icons, pictures and programs", L"*.ico;*.png;*.jpg;*.jpeg;*.gif;*.bmp;*.exe;*.dll" }, { L"All files", L"*.*" } };
    d->SetFileTypes(2, kinds);
    d->SetTitle(L"Choose a picture for the button");
    if (d->Show(CW.h ? CW.h : wnd) != S_OK || FAILED(d->GetResult(&it)) || FAILED(it->GetDisplayName(SIGDN_FILESYSPATH, &s))) return L"";
    wstring r = s;
    CoTaskMemFree(s);
    return r;
}
constexpr const wchar_t kIcons[] = L"\uE8B7\uE838\uE8F4\uE8A5\uE7C3\uE8B9\uE91B\uE714\uE8D6\uE8EC\uE734\uE735\uEB51\uE718\uE80F\uE77B\uE716\uE787\uE823\uE81C\uE721\uE71C\uE8CB\uE8FD\uE8A9\uE80A\uE713\uE90F\uE943\uE756\uE768\uE769\uE71A\uE74D\uE74E\uE8C8\uE77F\uE8C6\uE8DE\uE8AC\uE70F\uE710\uE711\uE73E\uE72C\uE895\uE8AB\uE71B\uE774\uE753\uE896\uE898\uE8F1\uE7BC\uE7F4\uE7F8\uE975\uE977\uE88E\uE839\uE7FC\uE722\uE720\uE767\uE945\uE706\uE708\uE790\uE771\uE8D4\uE72E\uE785\uE7B3\uE8FF\uE946\uE897\uE7BA\uEA3B\uE81E\uE707\uEA86\uE8F9";
void CustomFill() {
    CW.list.clear();
    wstring f = Trim(WinText(CW.find)), head;
    auto section = [&](const wchar_t* s) { head = s; };
    auto add = [&](const J& it, const wstring& more = L"") {
        Avail a{ L"", it, FaceOf(it) };
        a.f.on = false;
        if (!more.empty()) a.f.tip = more;
        if (!f.empty() && !Fuzzy(a.f.label + L" " + a.f.tip, f)) return;
        if (!head.empty()) { CW.list.push_back({ head }); head.clear(); }
        CW.list.push_back(a);
    };
    section(L"Buttons");
    for (auto& a : kActs) add(Btn(L"act", a.act));
    section(L"Menus");
    for (auto& m : kBarMenus) add(Btn(L"menu", m.id));
    section(L"Building blocks");
    J drop, run;
    add(Btn(L"sep"), L"A thin line between buttons"); add(Btn(L"gap"), L"Pushes what follows to the right"); add(Btn(L"search"), L"The search box");
    add(drop.set(L"type", L"folder").set(L"name", L"Drop-down").set(L"items", J::Array()), L"A button that holds other buttons: drop them on it");
    add(run.set(L"type", L"run").set(L"name", L"Program").set(L"command", L"notepad.exe {files}"), L"Starts a program with the selected files");
    add(Btn(L"addons"), L"Every addon button that has no place of its own");
    section(L"Folders");
    add(PathBtn(L""));
    for (auto& k : KnownPlaces()) add(PathBtn(k.second, k.first));
    for (auto& d : DriveItems(false)) add(PathBtn(d.name, d.label));
    for (auto& p : P) for (auto& t : p.tabs) if (!t->path.empty()) add(PathBtn(t->path));
    section(L"Addon buttons");
    for (auto& b : buttons) add(Btn(L"button", b.label.c_str()));
    section(L"Addon commands");
    for (auto& c : commands) add(Btn(L"command", c.title.substr(0, c.title.find(L'\t')).c_str()), c.group);
    CW.scroll = 0;
    CustomRedraw();
}
J* Chosen() { if (selBar < 0 || selBar >= (int)barsJ.a.size() || selItem < 0) return nullptr; auto& v = Items(barsJ.a[selBar]); return selItem < (int)v.size() ? &v[selItem] : nullptr; }
void PlaceCustomFields() {
    if (!CW.h) return;
    J* it = Chosen();
    wstring t = it ? (*it)[L"type"].str() : L"";
    bool named = it && t != L"sep" && t != L"gap" && t != L"search" && t != L"addons", target = t == L"path" || t == L"run";
    if (CW.shownBar != selBar || CW.shownItem != selItem) {
        CW.busy = true;
        SetWindowTextW(CW.name, named ? FaceOf(*it).label.c_str() : L"");
        SetWindowTextW(CW.target, t == L"path" ? (*it)[L"path"].str().c_str() : t == L"run" ? (*it)[L"command"].str().c_str() : L"");
        CW.busy = false;
        CW.shownBar = selBar; CW.shownItem = selItem;
    }
    ShowWindow(CW.name, named ? SW_SHOWNA : SW_HIDE);
    ShowWindow(CW.target, target ? SW_SHOWNA : SW_HIDE);
}
void CustomRedraw() { if (CW.h) { PlaceCustomFields(); InvalidateRect(CW.h, nullptr, FALSE); } }
void PaintCustom(HDC dc, RECT rc) {
    CW.z.clear();
    POINT mouse;
    GetCursorPos(&mouse);
    ScreenToClient(CW.h, &mouse);
    auto hot = [&](const RECT& r) { return !testMode && PtInRect(&r, mouse) && GetCapture() != CW.h; };
    auto zone = [&](RECT r, std::function<void(bool)> f) { CW.z.push_back({ r, L"", f, nullptr, nullptr }); };
    auto button = [&](int& x, int y, const wstring& s, std::function<void(bool)> f, bool on = false, bool live = true) {
        int w = TextW(dc, s, fUi) + S(20);
        RECT r{ x, y, x + w, y + S(26) };
        Round(dc, r, S(5), on ? C::sel : live && hot(r) ? C::hot : C::field, on ? C::accent : C::line);
        Text(dc, s, r, fUi, live ? C::text : C::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (live) zone(r, f);
        x += w + S(6);
    };
    Fill(dc, rc, C::bar);
    int lw = S(300), rx = lw + S(16), right = rc.right - S(14);
    // what can be added
    Round(dc, { S(12), S(12), lw, S(40) }, S(5), C::field, C::line);
    Text(dc, L"\uE721", { S(20), S(12), S(40), S(40) }, fGlyph, C::dim);
    RECT box{ S(12), S(48), lw, rc.bottom - S(12) };
    Round(dc, box, S(5), C::field, C::line);
    HRGN clip = CreateRectRgn(box.left + 1, box.top + S(3), box.right - 1, box.bottom - S(3));
    SelectClipRgn(dc, clip);
    int y = box.top + S(4) - CW.scroll;
    for (int i = 0; i < (int)CW.list.size(); i++, y += S(27)) {
        auto& a = CW.list[i];
        if (y > box.bottom || y + S(27) < box.top) continue;
        RECT r{ box.left + S(4), y, box.right - S(4), y + S(27) };
        if (!a.head.empty()) { Text(dc, a.head, { r.left + S(6), r.top, r.right, r.bottom }, fBold, C::accent); continue; }
        if (hot(r) || CW.from == i) Round(dc, r, S(4), CW.from == i ? C::sel : C::hot);
        Face& f = a.f;
        DrawFace(dc, f, r.left + S(8), r.top, r.bottom, f.tint == CLR_INVALID ? C::accent : f.tint, S(18));
        int w = std::min(TextW(dc, f.label, fUi) + S(8), S(170));
        Text(dc, f.label, { r.left + S(34), r.top, r.left + S(34) + w, r.bottom }, fUi, C::text);
        if (f.tip != f.label) Text(dc, f.tip, { r.left + S(38) + w, r.top, r.right - S(4), r.bottom }, fSmall, C::dim);
    }
    SelectClipRgn(dc, nullptr);
    DeleteObject(clip);
    // the chosen button
    J* it = Chosen();
    y = S(12);
    if (!it) {
        Text(dc, L"Drag anything from the list to a toolbar above.", { rx, y, right, y + S(22) }, fBold, C::text);
        const wchar_t* lines[] = { L"Drag a button to move it, with Ctrl to copy it, or off the toolbar to remove it.", L"The free part of a toolbar has a left and a right side to drop on.", L"Click a button on a toolbar to change its name, icon or what it opens.", L"Folders and files can be dragged from the panes at any time, even with this window closed." };
        for (auto s : lines) { y += S(22); Text(dc, s, { rx, y, right, y + S(20) }, fSmall, C::dim); }
    } else {
        wstring t = (*it)[L"type"].str(), show = ShowOf(*it);
        Face f = FaceOf(*it);
        bool plain = t == L"sep" || t == L"gap" || t == L"search" || t == L"addons";
        Text(dc, plain ? f.label : L"This button", { rx, y, right, y + S(22) }, fBold, C::text);
        y += S(28);
        if (!plain) {
            Text(dc, L"Name", { rx, y, rx + S(70), y + S(26) }, fUi, C::dim);
            Round(dc, { rx + S(70), y, right, y + S(26) }, S(4), C::field, C::line);
            y += S(32);
            if (t == L"path" || t == L"run") { Text(dc, t == L"run" ? L"Program" : L"Opens", { rx, y, rx + S(70), y + S(26) }, fUi, C::dim); Round(dc, { rx + S(70), y, right, y + S(26) }, S(4), C::field, C::line); y += S(30); if (t == L"run") { Text(dc, L"{files} {file} {folder} {other} stand for what is selected and the two folders", { rx + S(70), y, right, y + S(16) }, fSmall, C::dim); y += S(20); } }
            int x = rx + S(70);
            Text(dc, L"Show", { rx, y, rx + S(70), y + S(26) }, fUi, C::dim);
            for (auto& o : { std::pair<const wchar_t*, const wchar_t*>{ L"both", L"Icon and name" }, { L"icon", L"Icon only" }, { L"text", L"Name only" } }) button(x, y, o.second, [k = wstring(o.first)](bool) { if (J* it = Chosen()) { J was = barsJ; it->set(L"show", k); BarsChanged(was); } }, show == o.first);
            y += S(34);
            Text(dc, L"Icon", { rx, y, rx + S(70), y + S(24) }, fUi, C::dim);
            x = rx + S(70);
            wstring now = (*it)[L"icon"].str();
            auto pick = [&](const wstring& g) { RECT r{ x, y, x + S(26), y + S(26) }; if (now == g || hot(r)) Round(dc, r, S(4), now == g ? C::sel : C::hot); Text(dc, g, r, fTool, now == g ? C::accent : C::text, DT_CENTER | DT_VCENTER | DT_SINGLELINE); zone(r, [g](bool) { if (J* it = Chosen()) { J was = barsJ; it->set(L"icon", g); BarsChanged(was); } }); x += S(27); if (x + S(26) > right) { x = rx + S(70); y += S(27); } };
            for (const wchar_t* p = kIcons; *p; p++) pick(wstring(1, *p));
            if (x > rx + S(70)) y += S(27);
            x = rx + S(70); y += S(4);
            button(x, y, L"Its own icon", [](bool) { if (J* it = Chosen()) { J was = barsJ; std::erase_if(it->o, [](auto& k) { return k.first == L"icon"; }); BarsChanged(was); } }, now.empty());
            button(x, y, L"Emoji\u2026", [](bool) { wstring s; if (Ask(L"Paste or type an emoji (Windows key + period)", s) && !Trim(s).empty()) if (J* it = Chosen()) { J was = barsJ; it->set(L"icon", Trim(s)); BarsChanged(was); } }, !now.empty() && !IsGlyph(now) && !IsPictureRef(now));
            button(x, y, L"Picture\u2026", [](bool) { wstring s = PickPicture(); if (!s.empty()) if (J* it = Chosen()) { J was = barsJ; it->set(L"icon", s); BarsChanged(was); } }, IsPictureRef(now));
            y += S(34);
        }
        int x = rx;
        button(x, y, L"\u2190", [](bool) { if (Chosen() && selItem > 0) { J was = barsJ; auto& v = Items(barsJ.a[selBar]); std::swap(v[selItem], v[selItem - 1]); selItem--; BarsChanged(was); } });
        button(x, y, L"\u2192", [](bool) { if (Chosen()) { J was = barsJ; auto& v = Items(barsJ.a[selBar]); if (selItem + 1 < (int)v.size()) { std::swap(v[selItem], v[selItem + 1]); selItem++; BarsChanged(was); } } });
        button(x, y, L"Remove", [](bool) { if (Chosen()) { J was = barsJ; auto& v = Items(barsJ.a[selBar]); v.erase(v.begin() + selItem); selItem = -1; BarsChanged(was); } });
    }
    // the toolbars themselves
    int n = (int)barsJ.a.size(), by = rc.bottom - S(52) - S(34) - n * S(28);
    Fill(dc, { rx, by - S(34), right, by - S(33) }, C::line);
    Text(dc, L"Toolbars", { rx, by - S(28), right, by - S(4) }, fBold, C::text);
    for (int i = 0; i < n; i++, by += S(28)) {
        const J& b = barsJ.a[i];
        RECT tick{ rx, by + S(6), rx + S(14), by + S(20) }, row{ rx - S(4), by, right, by + S(26) };
        bool on = !b[L"off"].b();
        Round(dc, tick, S(3), on ? C::accent : C::field, on ? C::accent : C::dim);
        if (on) Text(dc, L"\uE73E", tick, fGlyph, C::bg, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        Text(dc, b[L"name"].str(L"Toolbar"), { rx + S(22), by, rx + S(170), by + S(26) }, fUi, C::text);
        zone({ row.left, by, rx + S(170), by + S(26) }, [i](bool) { J was = barsJ; barsJ.a[i].set(L"off", J(!barsJ.a[i][L"off"].b())); BarsChanged(was); });
        int x = rx + S(176);
        button(x, by, b[L"big"].b() ? L"Large" : L"Small", [i](bool) { J was = barsJ; barsJ.a[i].set(L"big", J(!barsJ.a[i][L"big"].b())); BarsChanged(was); });
        button(x, by, L"\u2191", [i](bool) { J was = barsJ; std::swap(barsJ.a[i], barsJ.a[i - 1]); selItem = -1; BarsChanged(was); }, false, i > 0);
        button(x, by, L"Rename", [i](bool) { wstring s = barsJ.a[i][L"name"].str(); if (Ask(L"Name for this toolbar", s) && !Trim(s).empty()) { J was = barsJ; barsJ.a[i].set(L"name", Trim(s)); BarsChanged(was); } });
        button(x, by, L"Delete", [i](bool) { J was = barsJ; barsJ.a.erase(barsJ.a.begin() + i); selItem = -1; BarsChanged(was); }, false, n > 1);
    }
    int x = rx;
    button(x, by + S(6), L"New toolbar\u2026", [](bool) { NewBar(); });
    button(x, by + S(6), L"Reset all\u2026", [](bool) { ResetBars(); });
    button(x, by + S(6), L"Undo", [](bool) { if (barsUndo.empty()) return; barsJ = barsUndo.back(); barsUndo.pop_back(); selItem = -1; setJ.set(L"bars", barsJ); SaveSoon(); Layout(); CustomRedraw(); }, false, !barsUndo.empty());
    x = right - TextW(dc, L"Done", fUi) - S(20);
    button(x, by + S(6), L"Done", [](bool) { Customize(false); }, true);
}
LRESULT CALLBACK CustomProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    POINT q{ GET_X_LPARAM(l), GET_Y_LPARAM(l) };
    auto toMain = [&] { POINT p = q; MapWindowPoints(h, wnd, &p, 1); return p; };
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); Buffered(h, dc, PaintCustom); EndPaint(h, &ps); return 0; }
    case WM_CTLCOLOREDIT: SetTextColor((HDC)w, C::text); SetBkColor((HDC)w, C::field); SetDCBrushColor((HDC)w, C::field); return (LRESULT)GetStockObject(DC_BRUSH);
    case WM_COMMAND:
        if (HIWORD(w) != EN_CHANGE || CW.busy) return 0;
        if ((HWND)l == CW.find) CustomFill();
        else if (J* it = Chosen()) {
            wstring s = WinText((HWND)l);
            it->set((HWND)l == CW.name ? L"name" : (*it)[L"type"].str() == L"run" ? L"command" : L"path", Trim(s));
            setJ.set(L"bars", barsJ);
            SaveSoon();
            InvalidateRect(wnd, nullptr, FALSE);
        }
        return 0;
    case WM_MOUSEWHEEL: { RECT r; GetClientRect(h, &r); CW.scroll = std::clamp(CW.scroll - GET_WHEEL_DELTA_WPARAM(w) * S(81) / 120, 0, std::max(0, (int)CW.list.size() * S(27) - ((int)r.bottom - S(68)))); InvalidateRect(h, nullptr, FALSE); return 0; }
    case WM_LBUTTONDOWN: {
        SetFocus(h);
        RECT r;
        GetClientRect(h, &r);
        CW.from = -1;
        if (q.x < S(300) && q.y > S(48) && q.y < r.bottom - S(12)) { int i = (q.y - S(52) + CW.scroll) / S(27); if (i >= 0 && i < (int)CW.list.size() && CW.list[i].head.empty()) { CW.from = i; CW.down = q; BD = {}; BD.armed = BD.fresh = true; BD.item = CW.list[i].it; BD.from = toMain(); SetCapture(h); InvalidateRect(h, nullptr, FALSE); } return 0; }
        for (int i = (int)CW.z.size() - 1; i >= 0; i--) if (PtInRect(&CW.z[i].r, q)) { auto f = CW.z[i].click; f(false); break; }
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (CW.from >= 0) { BarMove(toMain(), false); SetCursor(LoadCursor(nullptr, BD.on && BD.aim.bar < 0 ? IDC_NO : IDC_ARROW)); return 0; }
        InvalidateRect(h, nullptr, FALSE);
        TRACKMOUSEEVENT te{ sizeof te, TME_LEAVE, h, 0 };
        TrackMouseEvent(&te);
        return 0;
    }
    case WM_MOUSELEAVE: InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_LBUTTONUP: if (CW.from >= 0) { CW.from = -1; if (BD.on && BD.aim.bar < 0) BD = {}; else BarUp(toMain(), false); ReleaseCapture(); InvalidateRect(h, nullptr, FALSE); InvalidateRect(wnd, nullptr, FALSE); } return 0;
    case WM_LBUTTONDBLCLK: if (q.x < S(300) && q.y > S(48)) { int i = (q.y - S(52) + CW.scroll) / S(27); if (i >= 0 && i < (int)CW.list.size() && CW.list[i].head.empty()) { int b = selBar >= 0 && selBar < (int)barsJ.a.size() ? selBar : 0; BarAimed a; a.bar = b; a.item = Chosen() ? selItem + 1 : (int)barsJ.a[b][L"items"].a.size(); DropItem(CW.list[i].it, a, -1, -1, true); } } return 0;
    case WM_KEYDOWN: if (w == VK_ESCAPE) Customize(false); else if (w == VK_DELETE && Chosen()) { J was = barsJ; auto& v = Items(barsJ.a[selBar]); v.erase(v.begin() + selItem); selItem = -1; BarsChanged(was); } return 0;
    case WM_CLOSE: Customize(false); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
LRESULT CALLBACK CustomEdit(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (m == WM_CHAR && (w == VK_RETURN || w == VK_ESCAPE)) return 0;
    if (m == WM_KEYDOWN && w == VK_ESCAPE) { Customize(false); return 0; }
    return DefSubclassProc(h, m, w, l);
}
void Customize(bool open) {
    if (open == customizing) { if (open) SetForegroundWindow(CW.h); return; }
    customizing = open;
    selItem = -1; selBar = -1; BD = {};
    if (!open) { HWND h = CW.h; CW.h = nullptr; DestroyWindow(h); Layout(); SetFocus(A().list); return; }
    if (std::none_of(barsJ.a.begin(), barsJ.a.end(), [](const J& b) { return BarH(b) > 0; }) && !barsJ.a.empty()) { J was = barsJ; barsJ.a[0].set(L"off", J(false)); BarsChanged(was); }
    EndEdit(true);
    static bool made = false;
    if (!made) { WNDCLASSEXW wc{ sizeof wc, CS_DBLCLKS, CustomProc, 0, 0, hInst, LoadIconW(hInst, MAKEINTRESOURCEW(1)), LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr, L"TandemCustomize" }; RegisterClassExW(&wc); made = true; }
    RECT o, r{ 0, 0, S(800), S(620) };
    GetWindowRect(wnd, &o);
    AdjustWindowRectEx(&r, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_TOOLWINDOW);
    int top = o.top + S(150), left = (o.left + o.right - Width(r)) / 2;
    MONITORINFO mi{ sizeof mi };
    if (GetMonitorInfoW(MonitorFromWindow(wnd, MONITOR_DEFAULTTONEAREST), &mi)) top = std::max<int>(o.top + S(40) + BarsH(), std::min<int>(top, mi.rcWork.bottom - Height(r)));
    CW.shownBar = CW.shownItem = -2; CW.from = -1;
    CW.h = CreateWindowExW(WS_EX_TOOLWINDOW, L"TandemCustomize", L"Customize the toolbars", WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN, left, top, Width(r), Height(r), wnd, nullptr, hInst, nullptr);
    DarkFrame(CW.h);
    auto field = [](int x, int y, int w) { HWND e = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, x, y, w, S(18), CW.h, nullptr, hInst, nullptr); SendMessageW(e, WM_SETFONT, (WPARAM)fUi, 0); SetWindowSubclass(e, CustomEdit, 1, 0); return e; };
    CW.find = field(S(42), S(17), S(250)); CW.name = field(S(394), S(44), S(382)); CW.target = field(S(394), S(76), S(382));
    ShowWindow(CW.find, SW_SHOWNA);
    SendMessageW(CW.find, EM_SETCUEBANNER, TRUE, (LPARAM)L"Find a button, folder or command");
    CustomFill();
    Layout();
    ShowWindow(CW.h, testMode ? SW_SHOWNA : SW_SHOW);
    if (!testMode) SetFocus(CW.find);
}
