// What each part of the window offers when right-clicked. Included by main.cpp, after everything the menus call on.
#pragma once
#include <winnetwk.h>
void CopyText(const wstring& s, const wstring& say) { Host(L"clip.set", J::Array().push(s)); Toast(say); }
void Props(const wstring& path) {  // also of places without a path, such as the Recycle Bin
    PIDLIST_ABSOLUTE id = nullptr;
    if (FAILED(SHParseDisplayName(path.empty() ? L"::{20D04FE0-3AEA-1069-A2D8-08002B30309D}" : path.c_str(), nullptr, &id, 0, nullptr))) { Toast(L"Can't find " + path); return; }
    SHELLEXECUTEINFOW x{ sizeof x, SEE_MASK_INVOKEIDLIST, wnd, L"properties" };
    x.lpIDList = id;
    ShellExecuteExW(&x);
    CoTaskMemFree(id);
}
// Runs one of the entries Windows has for a drive, such as "eject".
void DriveVerb(const wstring& root, const char* verb) {
    PIDLIST_ABSOLUTE id = nullptr;
    PCUITEMID_CHILD child;
    Com<IShellFolder> up;
    Com<IContextMenu> cm;
    bool ok = SUCCEEDED(SHParseDisplayName(root.c_str(), nullptr, &id, 0, nullptr)) && SUCCEEDED(SHBindToParent(id, IID_PPV_ARGS(&up), &child)) && SUCCEEDED(up->GetUIObjectOf(wnd, 1, &child, IID_IContextMenu, nullptr, (void**)cm.GetAddressOf()));
    if (ok) {
        HMENU m = CreatePopupMenu();
        cm->QueryContextMenu(m, 0, 1, 0x7FFF, CMF_NORMAL);
        CMINVOKECOMMANDINFO ci{ sizeof ci, 0, wnd, verb, nullptr, nullptr, SW_SHOWNORMAL };
        ok = SUCCEEDED(cm->InvokeCommand(&ci));
        DestroyMenu(m);
    }
    CoTaskMemFree(id);
    if (!ok) Toast(L"Windows couldn't do that with " + root.substr(0, 2));
}

// ---------- the Recycle Bin ----------
bool IsBinName(const wstring& p) { wstring s = Lower(p); return s == Lower(kBinPlace) || s.find(L"{645ff040-5081-101b-9f08-00aa002f954e}") != wstring::npos; }
void EmptyBin() {  // Windows asks first
    if (testMode) return;
    SHEmptyRecycleBinW(wnd, nullptr, 0);
    for (auto& p : P) if (p.last() >= 0 && p.t().bin) Load(p, p.t());
}
void EmptyBinEntry(Menu& k) {
    SHQUERYRBINFO b{ sizeof b };
    bool known = SUCCEEDED(SHQueryRecycleBinW(nullptr, &b));
    k.add(L"Empty the Recycle Bin\u2026" + (known && b.i64NumItems ? L"\t" + Count((size_t)b.i64NumItems) + L", " + FmtSize(b.i64Size) : wstring()), EmptyBin, !known || b.i64NumItems);
}
void BinMenu(Pane& p, POINT at) {
    Tab& t = p.t();
    auto sel = Selected(p);
    Menu k;
    if (!sel.empty()) {
        k.add(L"Restore", [&p] { RestoreBin(p); });
        wstring from;
        for (auto& e : t.items) if (e.sel) from = e.dir;
        if (sel.size() == 1) k.add(L"Open the folder it was in", [&p, from] { NewTab(p, from, false); }, IsDir(from));
        k.add(L"Delete permanently\u2026\tDelete", [&p] { EraseBin(p); });
        k.sep();
    }
    k.add(L"Restore everything\u2026", [&p] {
        if (MessageBoxW(wnd, (L"Put " + Count(p.t().items.size()) + L" back where they were?").c_str(), L"Tandem", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
        for (auto& e : p.t().items) e.sel = true;
        RestoreBin(p);
    }, !t.items.empty());
    EmptyBinEntry(k);
    k.sep();
    k.add(L"Select all\tCtrl+A", [] { Do(L"all"); }, !t.vis.empty());
    k.add(L"Refresh\tF5", [] { Do(L"refresh"); });
    k.add(L"Properties", [] { Props(kBinPlace); });
    k.show(at);
}

// ---------- places ----------
void NetworkEntries(Menu& k) {
    k.add(L"Map a network drive\u2026", [] { WNetConnectionDialog(wnd, RESOURCETYPE_DISK); ReadDrives(true); });
    k.add(L"Disconnect a network drive\u2026", [] { WNetDisconnectDialog(wnd, RESOURCETYPE_DISK); ReadDrives(true); });
}
// Chosen with Ctrl held, a shell runs as administrator.
void ShellEntries(Menu& k, const wstring& dir, const wstring& here) {
    k.add(ShellTitle() + here, [dir] { OpenShell(dir, L"", CtrlHeld()); });
    if (ShellTitle() != L"Command Prompt") k.add(L"Command Prompt" + here, [dir] { OpenShell(dir, L"cmd.exe", CtrlHeld()); });
}
int Across(int pi) { if (pi != act) return act; if (!Browsing(Other()) && !dual) Do(L"dual"); return Other(); }  // the pane beside this one
void OpenAcross(int pi, const wstring& path) { Go(P[Across(pi)], path); }
// `full` is false for a toolbar button, which leaves out the ways to open it: clicking the button does that.
void PlaceEntries(Menu& k, int pi, const wstring& raw, bool full) {
    wstring path = Expand(raw);
    bool special = ShellName(path);
    if (special && !IsBinName(path)) {  // a standard folder by its Windows name
        PIDLIST_ABSOLUTE id = nullptr;
        wchar_t b[MAX_PATH]{};
        if (SUCCEEDED(SHParseDisplayName(path.c_str(), nullptr, &id, 0, nullptr)) && SHGetPathFromIDListW(id, b)) { path = b; special = false; }
        CoTaskMemFree(id);
    }
    auto open = [pi, path](bool tab) { Use(pi); OpenPlace(path, tab); };
    if (full) k.add(L"Open", [open] { open(false); });
    if (special) {
        if (IsBinName(path)) { if (full) k.add(L"Open in a new tab", [open] { open(true); }); k.sep(); EmptyBinEntry(k); }
        k.sep();
        k.add(L"Properties", [path] { Props(path); });
        return;
    }
    bool dir = path.empty() || IsDir(path), root = dir && path.size() == 3 && path[1] == L':';
    if (dir) {
        if (full) k.add(L"Open in a new tab", [open] { open(true); });
        if (full) k.add(L"Open in the other pane", [pi, path] { OpenAcross(pi, path); });
        if (full) k.add(path.empty() ? L"Drives" : L"Folders inside", [pi, path] { Use(pi); POINT q; GetCursorPos(&q); FolderMenu(P[pi], path, q); });
        k.sep();
        if (path.empty()) {
            NetworkEntries(k);
            k.add(L"Disk Management", [] { OpenOutside(nullptr, L"diskmgmt.msc"); });
            k.add(L"About this PC", [] { OpenOutside(nullptr, L"ms-settings:about"); });
        } else {
            k.add(L"Paste into it", [path] { Paste(path); }, IsClipboardFormatAvailable(CF_HDROP) || IsClipboardFormatAvailable(CF_BITMAP) || IsClipboardFormatAvailable(CF_UNICODETEXT));
            ShellEntries(k, path, L" here");
        }
        if (root) {
            UINT type = GetDriveTypeW(path.c_str());
            auto f = g_drives.find(path);
            k.sep();
            if (type == DRIVE_REMOTE) k.add(L"Disconnect", [path] { DriveVerb(path, "disconnect"); ReadDrives(true); });
            else if (type == DRIVE_REMOVABLE || type == DRIVE_CDROM || (f != g_drives.end() && f->second.kind == D_REMOVABLE)) k.add(L"Eject", [path] { DriveVerb(path, "eject"); ReadDrives(true); });
            if (type == DRIVE_FIXED) k.add(L"Clean up this drive\u2026", [path] { OpenOutside(nullptr, L"cleanmgr.exe", L"/d " + path.substr(0, 2)); });
        }
    } else {
        wstring x = Ext(path);
        if (x == L".exe" || x == L".bat" || x == L".cmd" || x == L".msc" || x == L".lnk") k.add(L"Run as administrator", [path] { OpenOutside(L"runas", path, L"", Parent(path)); });
        k.add(L"Show in its folder", [pi, path] { Use(pi); Go(A(), Parent(path)); A().t().wantFocus = Leaf(path); }, Exists(path));
    }
    k.sep();
    if (!path.empty()) k.add(L"Copy the path", [path] { CopyText(path, L"Copied " + path); });
    k.add(L"Properties", [path] { Props(path); }, dir || Exists(path));
}
void PlaceMenu(int pi, const wstring& path, POINT q) { Menu k; PlaceEntries(k, pi, path); k.show(q); }
// A folder was right-clicked inside an open menu. What gets chosen runs once that menu has gone.
void PlaceInMenu(HMENU from, int pos) {
    UINT id = GetMenuItemID(from, pos);
    if (!menuPlaces || !menuPlaces->count(id)) return;
    Menu k;
    PlaceEntries(k, act, menuPlaces->at(id));
    k.tidy();
    DecorateByName(k.m);
    POINT q;
    GetCursorPos(&q);
    int c = Track(k.m, q, TPM_RIGHTBUTTON | TPM_RECURSE);
    DestroyMenu(k.m);
    if (c) { EndMenu(); PostUI([k, c] { k.act(c); }); }
}

// ---------- toolbar buttons ----------
void DoEntries(Menu& k, std::initializer_list<const wchar_t*> acts) {
    for (auto a : acts) {
        if (!wcscmp(a, L"-")) { k.sep(); continue; }
        if (auto x = ActFor(a)) k.add(wstring(x->title) + (*x->key ? L"\t" + wstring(x->key) : L""), [n = wstring(a)] { Do(n); }, true, ActOn(a));
    }
}
void ForgetEverything() {
    if (!testMode && MessageBoxW(wnd, L"Forget every folder you have opened?", L"Tandem", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
    visited.clear();
    historyDirty = true;
    SaveSoon();
    for (auto& p : P) if (p.last() >= 0 && p.t().visits) { p.t().items.clear(); Arrange(p); Load(p, p.t()); }
    Toast(L"History cleared");
}
void DockEntries(Menu& k) {
    ShellEntries(k, L"", L"");
    k.add(L"Close finished programs", [] { CloseFinished(); }, AnyFinished());
}
// What a button on a toolbar offers besides the entries every button has.
void ButtonEntries(Menu& k, const J& it) {
    wstring t = it[L"type"].str(), id = it[L"id"].str();
    auto in = [&](std::initializer_list<const wchar_t*> v) { return std::any_of(v.begin(), v.end(), [&](auto x) { return id == x; }); };
    if (t == L"path") PlaceEntries(k, act, it[L"path"].str(), false);
    else if (t == L"folder") {
        vector<wstring> dirs;
        for (auto& x : it[L"items"].a) if (x[L"type"].str() == L"path") if (wstring d = Expand(x[L"path"].str()); IsDir(d)) dirs.push_back(d);
        k.add(L"Open all its folders in tabs", [dirs] { for (auto& d : dirs) NewTab(A(), d, false); }, !dirs.empty());
    } else if (t == L"tabs") { k.add(L"Open these tabs", [it] { OpenTabSet(it); }); k.add(L"Open in the other pane", [it] { Use(Across(act)); OpenTabSet(it); }); }
    else if (t == L"run") {
        k.add(L"Run", [it] { RunButton(it); });
        EditEntries(k, {}, ScriptIn(it[L"command"].str()));
        k.add(L"Run as administrator", [it] {
            vector<wstring> args;
            wstring e = BarCommand(it, args), rest;
            if (!e.empty()) { Toast(e); return; }
            for (size_t i = 1; i < args.size(); i++) rest += (i > 1 ? L" " : L"") + QuoteArg(args[i]);
            OpenOutside(L"runas", FindProgram(args[0], A().t().path), rest, A().t().path);
        });
        k.add(L"Show the program in its folder", [it] {
            int n = 0;
            LPWSTR* v = CommandLineToArgvW(it[L"command"].str().c_str(), &n);
            wstring exe = n > 0 ? FindProgram(Expand(v[0]), A().t().path) : L"";
            LocalFree(v);
            if (exe.empty() || !Exists(exe) || Parent(exe).empty()) { Toast(L"Can't find the program"); return; }
            Go(A(), Parent(exe)); A().t().wantFocus = Leaf(exe);
        }, !it[L"command"].str().empty());
    } else if (t == L"command" || t == L"button" || t == L"addons") {
        if (t == L"addons") { DoEntries(k, { L"new-addon", L"addons", L"reload" }); return; }
        k.add(L"Run", [it] { Press(it, {}, false); });
        if (t == L"button") { for (auto& b : buttons) if (b.label == id) { EditEntries(k, b.at, b.script); break; } }
        else for (auto& c : commands) if (c.title.substr(0, c.title.find(L'\t')) == id) { EditEntries(k, c.at, c.script); break; }
    }
    else if (t == L"menu") {
        if (id == L"view") DoEntries(k, { L"details", L"pics", L"list", L"thumbs-on", L"-", L"view-default", L"view-reset" });
        else if (id == L"tools") DoEntries(k, { L"new-addon", L"addons", L"reload" });
        else if (id == L"places") { DoEntries(k, { L"history" }); k.add(L"Clear the whole history\u2026", ForgetEverything, !visited.empty()); }
        else if (id == L"help") DoEntries(k, { L"keys", L"guide", L"restart" });
        else DoEntries(k, { L"newfolder", L"newtab", L"reopen" });
    }
    else if (t != L"act") return;
    else if (id == L"bin") PlaceEntries(k, act, kBinPlace, false);
    else if (id == L"pc") PlaceEntries(k, act, L"", false);
    else if (id == L"trash") { DoEntries(k, { L"trash" }); k.add(L"Delete permanently\u2026\tShift+Delete", [] { Do(L"erase"); }, !Selected(A()).empty()); DoEntries(k, { L"undo", L"-", L"bin" }); EmptyBinEntry(k); }
    else if (id == L"history") { DoEntries(k, { L"history" }); k.add(L"Clear the whole history\u2026", ForgetEverything, !visited.empty()); }
    else if (in({ L"undo", L"undo-list" })) DoEntries(k, { L"undo", L"undo-list" });
    else if (in({ L"cut", L"copy", L"paste" })) DoEntries(k, { L"cut", L"copy", L"paste" });
    else if (in({ L"copy-other", L"move-other", L"dual", L"swap" })) DoEntries(k, { L"dual", L"swap", L"copy-other", L"move-other" });
    else if (in({ L"all", L"invert" })) DoEntries(k, { L"all", L"invert" });
    else if (in({ L"rename", L"edit-details", L"properties" })) DoEntries(k, { L"rename", L"edit-details", L"properties" });
    else if (in({ L"back", L"forward", L"up", L"refresh", L"path" })) DoEntries(k, { L"back", L"forward", L"up", L"refresh", L"-", L"path", L"history" });
    else if (in({ L"details", L"thumbs-on", L"thumbs", L"pics", L"list", L"view-default", L"view-reset", L"hidden", L"checks", L"grid" })) DoEntries(k, { L"details", L"pics", L"list", L"thumbs-on", L"-", L"hidden", L"checks", L"grid", L"-", L"view-default", L"view-reset" });
    else if (id == L"flat") { Flat now = A().t().flat; auto f = [&](const wchar_t* s, Flat x) { k.add(s, [x] { SetFlat(A(), x); }, true, now == x); }; f(L"Grouped by folder", Flat::Grouped); f(L"Files in one list", Flat::Files); f(L"Files and folders in one list", Flat::Mixed); f(L"Off", Flat::Off); }
    else if (in({ L"tree", L"detail", L"left", L"right", L"bottom" })) DoEntries(k, { L"left", L"right", L"bottom", L"-", L"tree", L"detail", L"output" });
    else if (in({ L"output", L"shell" })) { DoEntries(k, { L"output" }); DockEntries(k); }
    else if (in({ L"newtab", L"closetab", L"reopen", L"grouptab" })) DoEntries(k, { L"newtab", L"reopen", L"closetab", L"grouptab" });
    else if (in({ L"new-addon", L"addons", L"reload", L"guide" })) DoEntries(k, { L"addons", L"new-addon", L"reload", L"guide" });
    else if (in({ L"restart", L"quit" })) DoEntries(k, { L"restart", L"quit" });
    else DoEntries(k, { id.c_str() });
}
void UpdateMenu(POINT q) { Menu k; k.add(L"Update and restart", [] { Restart(); }); k.add(L"Quit Tandem", [] { Quit(); }); k.show(q); }

// ---------- tabs ----------
void HideEntries(Menu& k, int i) {
    wstring name = i == LEFT ? L"left panel" : i == RIGHT ? L"right panel" : L"bottom panel";
    if (i < LEFT) return;
    k.add(i == BOTTOM ? L"Usual height" : L"Usual width", [i] { UsualSize(i); }, P[i].shut || P[i].size != kDockSizes[i]);
    k.add(P[i].shut ? L"Expand the " + name : L"Collapse the " + name, [i] { ShutDock(i, !P[i].shut); });
    k.add(L"Hide the " + name + (i == BOTTOM ? L"\tCtrl+J" : L""), [i] { HideDock(i); });
}
// Opens one of Tandem's own apps in this dock, or brings it here.
void OpenIn(int pi, DockTab* in) {
    if (in->frame) Redock(HeldIn(in), pi);
    else if (Place w = PlaceOf(in)) { if (w.dock != pi) MoveTabs(w.dock, { w.tab }, pi); else ShowApp(in); }
    else { KeepHome(AppKey(HeldIn(in)), pi); OpenOwn(in, pi); }
}
void OpenEntries(Menu& k, int pi) {
    k.add(L"Details", [pi] { OpenIn(pi, InfoTab()); });
    k.add(L"Folder tree", [pi] { OpenIn(pi, &treeTab); });
    k.add(ShellTitle(), [pi] { OpenShell(); if (auto r = LastRun()) if (Place w = PlaceOf(&r->cv); w && w.dock != pi) { MoveTabs(w.dock, { w.tab }, pi); FocusDock(pi); } });
    vector<std::pair<int, wstring>> away;
    for (auto& t : tools) if (PlaceOf(t.get()).dock != pi) away.push_back({ t->id, t->title });
    if (!away.empty()) k.sep();
    for (auto& x : away) k.add(L"Bring " + x.second + L" here", [pi, id = x.first] { if (auto* t = ToolById(id)) OpenIn(pi, t); });
}
void OpenMenu(int pi, POINT q) {
    Menu k;
    k.add(L"A folder", [pi] { NewFolderTab(pi); });
    OpenEntries(k, pi);
    k.show(q);
}
void StripMenu(int pi, POINT q) {  // the empty part beside the tabs, and the button for a new one
    Pane& p = P[pi];
    if (p.last() >= 0) Use(pi);
    Menu k;
    k.add(L"New tab\tCtrl+T", [pi] { NewFolderTab(pi); });
    k.add(L"This PC in a new tab", [pi] { NewTab(P[pi], L""); });
    Menu in = k.sub(L"New tab in");
    for (auto& x : KnownPlaces()) in.add(x.first, [pi, d = x.second] { NewTab(P[pi], d); });
    in.add(L"Recycle Bin", [pi] { Use(pi); OpenPlace(kBinPlace, true); });
    Menu here = k.sub(L"Open here");
    OpenEntries(here, pi);
    k.add(L"Reopen closed tab\tCtrl+Shift+T", [pi] { Reopen(P[pi]); }, !p.closedTabs.empty());
    k.sep();
    k.add(L"All tabs", [pi, q] { TabListMenu(pi, q); });
    k.add(L"Close other tabs", [pi] { Pane& p = P[pi]; CloseTabs(p, [&p](int j) { return j != p.cur; }); Redraw(); SaveSoon(); }, p.tabs.size() > 1);
    if (pi > MID2) { k.sep(); HideEntries(k, pi); }
    k.show(q);
}

// ---------- the path row ----------
void PathMenu(int pi, POINT q) {
    Use(pi);
    Tab& t = P[pi].t();
    Menu k;
    wstring path = t.path;
    if (t.bin) { PlaceMenu(pi, kBinPlace, q); return; }
    if (!t.results.empty()) {
        k.add(L"Back", [pi] { Back(P[pi]); }, !t.back.empty());
        k.add(L"Refresh", [] { Do(L"refresh"); });
        k.add(L"Copy the paths of everything listed", [pi] { wstring s; Tab& t = P[pi].t(); for (int v : t.vis) s += Full(t, t.items[v]) + L"\r\n"; CopyText(s, L"Copied " + Count(t.vis.size())); }, !t.vis.empty());
        if (t.visits) k.add(L"Clear the whole history\u2026", ForgetEverything);
    } else {
        k.add(L"Type a path\tAlt+D", [] { Do(L"path"); });
        wstring to;
        if (OpenClipboard(wnd)) { to = Trim(ClipText().substr(0, 2000)); CloseClipboard(); }
        if (to.size() > 1 && to.front() == L'"' && to.back() == L'"') to = to.substr(1, to.size() - 2);
        bool goes = to.size() > 2 && (to[1] == L':' || to.rfind(L"\\\\", 0) == 0) && to.find_first_of(L"\r\n") == wstring::npos;
        k.add(L"Go to the copied path", [pi, to] { Go(P[pi], to); }, goes);
        k.sep();
        PlaceEntries(k, pi, path);
    }
    k.show(q);
}

// ---------- the status bar ----------
void PickKind(int pi, int what) {  // 0 none, 1 folders, 2 files
    Pane& p = P[pi];
    Tab& t = p.t();
    for (int v : t.vis) { Entry& e = t.items[v]; e.sel = what && e.isDir() == (what == 1); }
    SelChanged(p);
}
void StatusMenu(int pi, const wstring& says, POINT q) {
    Use(pi);
    Tab& t = P[pi].t();
    Menu k;
    if (!t.filter.empty()) { k.add(L"Clear the filter\tEsc", [pi] { P[pi].t().filter.clear(); Arrange(P[pi]); Redraw(); }); k.sep(); }
    k.add(L"Select all\tCtrl+A", [] { Do(L"all"); }, !t.vis.empty());
    k.add(L"Select only the folders", [pi] { PickKind(pi, 1); }, !t.vis.empty());
    if (!IsDrives(t)) k.add(L"Select only the files", [pi] { PickKind(pi, 2); }, !t.vis.empty());
    k.add(L"Invert selection\tCtrl+I", [] { Do(L"invert"); }, !t.vis.empty());
    k.add(L"Select nothing", [pi] { PickKind(pi, 0); }, !Selected(P[pi]).empty());
    k.sep();
    if (!says.empty()) k.add(L"Copy this text", [says] { CopyText(says, L"Copied"); });
    k.add(L"Show hidden files\tCtrl+H", [] { Do(L"hidden"); }, true, hidden);
    k.show(q);
}

// ---------- dividers, the docks and messages ----------
void SplitMenu(POINT q) {
    Menu k;
    k.add(L"Make both panes the same width", [] { split = .5; Layout(); SaveSoon(); }, fabs(split - .5) > .001);
    k.add(L"Swap the two panes", [] { Do(L"swap"); });
    k.add(L"One pane", [] { Do(L"dual"); });
    k.show(q);
}
void DockMenu(int i, POINT q) {
    if (i <= MID2) { StripMenu(i, q); return; }
    Menu k;
    if (i == BOTTOM) { DockEntries(k); k.sep(); }
    vector<int> ids;
    for (auto& t : P[i].tabs) if (auto* x = HeldIn(t->in).t) ids.push_back(x->id);
    k.add(L"Close all tools", [ids] { for (int id : ids) CloseTool(id); }, !ids.empty());
    HideEntries(k, i);
    k.show(q);
}
void ToolMenu(int id, POINT q) {
    auto t = ToolById(id);
    if (!t) return;
    int dock = PlaceOf(t).dock;
    Menu k;
    if (!Seen(*t)) k.add(L"Show", [id] { if (auto t = ToolById(id)) { ShowApp(t); FocusDock(PlaceOf(t).dock); } });
    if (!t->status.empty()) k.add(L"Copy the message", [s = t->status] { CopyText(s, L"Copied"); });
    if (t->frame) k.add(L"Move back into Tandem", [id] { if (auto t = ToolById(id)) Redock({ t }); });
    else k.add(L"Move to its own window", [id] { if (auto t = ToolById(id)) Undock({ t }); });
    k.add(L"Close", [id] { CloseTool(id); });
    if (dock > MID2) { k.sep(); HideEntries(k, dock); }
    k.show(q);
}
void ToastMenu(POINT q) {
    Menu k;
    if (!toastAt.file.empty()) k.add(L"Edit the addon", [at = toastAt] { EditAt(at); });
    k.add(L"Copy this message", [s = toastText] { Host(L"clip.set", J::Array().push(s)); });
    k.add(L"Dismiss", [] { toastText.clear(); Redraw(); });
    k.show(q);
}
// Parts of the window without a button or text of their own. False when there is nothing here.
bool AreaMenu(POINT q) {
    POINT at = q;
    ClientToScreen(wnd, &at);
    if (int i = EdgeAt(q); i == MID) { SplitMenu(at); return true; } else if (i > MID2) { DockMenu(i, at); return true; }
    for (int i = 0; i < DOCKS; i++) if (DockUp(i)) {
        if (PtInRect(&P[i].tabsR, q)) { if (i == BOTTOM) DockMenu(i, at); else StripMenu(i, at); return true; }
        if (PtInRect(&P[i].pathR, q)) { PathMenu(i, at); return true; }
        if (PtInRect(&P[i].statR, q)) { StatusMenu(i, L"", at); return true; }
        if (i > MID2 && PtInRect(&P[i].rc, q)) { DockMenu(i, at); return true; }
    }
    return false;
}

// ---------- the folder tree ----------
void TreeMenu() {
    POINT q, c;
    GetCursorPos(&q);
    c = q;
    ScreenToClient(tree, &c);
    TVHITTESTINFO hit{ c };
    HTREEITEM i = TreeView_HitTest(tree, &hit);
    Menu k;
    if (i) {
        TreeView_SelectDropTarget(tree, i);  // marks which one the menu is about
        k.add(TreeView_GetItemState(tree, i, TVIS_EXPANDED) & TVIS_EXPANDED ? L"Collapse" : L"Expand", [i] { TreeView_Expand(tree, i, TVE_TOGGLE); });
        k.sep();
        PlaceEntries(k, act, TreePath(i));
        k.sep();
    }
    k.add(L"Collapse everything", [] { for (HTREEITEM r = TreeView_GetRoot(tree); r; r = TreeView_GetNextSibling(tree, r)) TreeView_Expand(tree, r, TVE_COLLAPSE); });
    k.add(L"Hide the folder tree", [] { Do(L"tree"); });
    k.show(q);
    TreeView_SelectDropTarget(tree, nullptr);
}

// ---------- the details pane ----------
void InfoMenu(POINT q) {  // where nothing else is
    auto sel = Selected(A());
    Menu k;
    if (!sel.empty()) {
        k.add(L"Edit details\tCtrl+E", [] { Do(L"edit-details"); }, I.loaded && !I.order.empty());
        k.add(L"Properties\tAlt+Enter", [] { Do(L"properties"); });
        k.sep();
    }
    k.add(L"Close the details", [] { CloseApp(&I); });
    if (int i = PlaceOf(&I).dock; i > MID2) HideEntries(k, i);
    k.show(q);
}
void NameMenu(const wstring& full, POINT q) {
    Menu k;
    k.add(L"Rename\tF2", [] { Do(L"rename"); });
    k.add(L"Copy the name", [full] { CopyText(Leaf(full), L"Copied " + Leaf(full)); });
    k.add(L"Copy the path", [full] { CopyText(full, L"Copied " + full); });
    if (!A().t().results.empty()) k.add(L"Show in its folder", [full] { NewTab(A(), Parent(full)); A().t().wantFocus = Leaf(full); });
    k.sep();
    k.add(L"Properties", [full] { Props(full); });
    k.show(q);
}
void CoverMenu(POINT q) {
    bool some = std::any_of(I.files.begin(), I.files.end(), [](auto& m) { return m.cover; });
    Menu k;
    k.add(L"Choose a picture\u2026", [] { PickCover(); });
    k.add(L"Paste a picture", [] { PasteCover(); }, IsClipboardFormatAvailable(CF_BITMAP) || IsClipboardFormatAvailable(CF_HDROP));
    k.add(L"Save the cover as a file", [] { SaveCover(); }, some && I.files.size() == 1);
    k.sep();
    k.add(L"Remove the cover", [] { SetCover(""); }, some);
    k.show(q);
}
void StarMenu(int now, POINT q) {
    Menu k;
    for (int i = 5; i; i--) k.add(wstring(i, L'\u2605') + L"\tAlt+" + std::to_wstring(i), [i] { RateSelection(i); }, true, i == now);
    k.add(L"No rating\tAlt+0", [] { RateSelection(0); }, true, !now);
    k.show(q);
}
void TagMenu(const wstring& tag, bool can, bool all, POINT q) {
    Menu k;
    if (can && !all) k.add(L"Put it on every selected file", [tag] { SetTag(tag, true); });
    k.add(L"Copy the tag", [tag] { CopyText(tag, L"Copied " + tag); });
    wstring every;
    for (auto& m : I.files) if (auto i = m.v.find(L"tags"); i != m.v.end() && I.files.size() == 1) every = i->second;
    if (!every.empty()) k.add(L"Copy all tags", [every] { CopyText(every, L"Copied the tags"); });
    if (can) { k.sep(); k.add(L"Remove this tag", [tag] { SetTag(tag, false); }); }
    k.show(q);
}
void SectionMenu(int i, POINT q) {
    if (i < 0 || i >= (int)sections.size()) return;
    Menu k;
    bool open = SectionOpen(sections[i]);
    k.add(open ? L"Close" : L"Open", [i] { ToggleSection(i); });
    wstring s;
    for (auto& r : sections[i].have) s += r.empty() ? L"" : r.size() < 2 ? r[0] + L"\r\n" : r[0] + L"\t" + r[1] + L"\r\n";
    k.add(L"Copy everything in it", [s] { CopyText(s, L"Copied"); }, open && !s.empty());
    k.add(L"Read it again", [i] { AskSection(i); InfoRedraw(); }, open && js);
    k.show(q);
}
void RowMenu(const wstring& name, const wstring& value, POINT q) {
    Menu k;
    k.add(L"Copy", [value] { CopyText(value, L"Copied"); });
    k.add(L"Copy with its name", [name, value] { CopyText(name + L": " + value, L"Copied"); });
    k.show(q);
}
