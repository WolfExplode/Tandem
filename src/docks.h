// The docks: five places in the window, each with a strip of tabs. Two in the middle, one on either side and one along the
// bottom. A tab shows a folder or an app: a tool of an addon, a program in the console, the details or the folder tree. Any tab
// can be in any dock, and an app can also have a window of its own (undock.h). Included by main.cpp.
#pragma once

struct PanelField { wstring key, type; HWND h = nullptr, label = nullptr, more = nullptr; RECT box{}; bool away = false; wstring at, hint; bool main = false, on = false, plain = false, enter = false; };  // at: its place in a panel with views
struct RowCell { wstring key, type; HWND h = nullptr; int row = 0, w = 0; RECT box{}; bool focus = false, faint = false, quiet = false, hover = false; };
struct PanelRows { HWND h = nullptr, tips = nullptr; vector<RowCell> c; vector<int> indent; int scroll = 0, tall = 0, hot = -1; bool busy = false; std::list<wstring> tipText; };
struct ViewRow {
    wstring id, text, side, icon, kind, copy;  // kind, in code: add, del, hunk, note or title
    vector<wstring> tags;
    vector<std::pair<wstring, COLORREF>> cells;  // columns at the right, in line with those of the other rows
    COLORREF color = CLR_INVALID, sideColor = CLR_INVALID;
    int tick = -1, a = 0, b = 0, m0 = 0, m1 = 0;  // tick: -1 none, 0 off, 1 on, 2 some of it. a and b are line numbers
    int indent = 0, fold = -1;  // fold: -1 no room for an arrow, 0 closed, 1 open, 2 nothing to fold
    bool head = false, bold = false, faint = false, sel = false;
};
struct LiveView;
struct PanelView {
    wstring key, empty;
    HWND h = nullptr;
    double share = 1;
    bool away = false, code = false, many = true, paths = false, more = false, hotTick = false;
    vector<ViewRow> r;
    vector<std::pair<wstring, wstring>> pics;
    vector<int> cols;  // how wide the cells are
    int top = 0, left = 0, wide = 0, focus = -1, anchor = -1, hot = -1, digits = 0, ticks = 0, charW = 8;
    RECT box{};
    bool isLive = false;  // shows what a program draws (live.h)
    std::shared_ptr<LiveView> live;
};
struct ToolPanel : DockTab {
    HWND pre = nullptr;
    wstring title, status, owner, dock, icon;  // the owner is the addon that opened it. dock: where it would like to be
    vector<PanelField> f;
    vector<HWND> btns;
    PanelRows rw;
    vector<std::unique_ptr<PanelView>> views;
    RECT say{};  // where the status goes in a panel with views
    int press = 0, change = 0, closed = 0, cell = 0, view = 0, id = 0, tall = 0, drag = -1;
    bool busy = false, wide = false;
    bool peek = false;  // a quick look at something: opens in a window over Tandem and leaves the keyboard where it is
    bool fit = true;  // may make the panel taller to show all its fields, until the edge is dragged
};
vector<std::unique_ptr<ToolPanel>> tools;
vector<HWND> frames;      // the windows of apps that are not in a dock
J floatsJ = J::Object();  // by app: where that window was, whether it opens in one, and the dock it was last put in
DockTab treeTab, conTab;  // the folder tree, and the console before any program has run
constexpr int DOCK_BAR = 26, DOCK_MIN = 100, SIDE_MIN = 160, STRIP = 30;
constexpr const wchar_t* kDockIds[DOCKS] = { L"middle", L"middle2", L"left", L"right", L"bottom" };
constexpr const wchar_t* kDockNames[DOCKS] = { L"Middle", L"Second middle", L"Left panel", L"Right panel", L"Bottom panel" };
constexpr int kDockSizes[DOCKS] = { 0, 0, 220, 280, 240 };

void Layout();
void FolderPicked();
int PanelNeeds(const ToolPanel& tp);
void PlacePanel(ToolPanel& tp);
void CloseTool(int id, bool replaced = false);
void CloseRun(std::shared_ptr<Run> r);
wstring RunLabel(const Run& r);
void ConFit(Run& r);
bool TabHidden(const Tab& t);
DockTab* InfoTab();
void EndInfo(bool commit);
// An app, and which kind it is: a tool, a program, or one of Tandem's own.
struct Held { ToolPanel* t = nullptr; std::shared_ptr<Run> r; DockTab* own = nullptr; DockTab* tab() const { return t ? (DockTab*)t : r ? &r->cv : own; } };
Held HeldIn(const DockTab* in) {
    if (!in) return {};
    for (auto& t : tools) if (t.get() == in) return { t.get() };
    for (auto& r : runs) if (&r->cv == in) return { nullptr, r };
    for (DockTab* o : { InfoTab(), &treeTab, &conTab }) if (o == in) return { nullptr, nullptr, o };
    return {};
}
void Undock(Held x, const POINT* at = nullptr);
void Redock(Held x, int dock = -1);
void RaiseFrame(HWND f);
void PlaceFrame(HWND f);
void DropFrame(DockTab& t);
void ShowFrames();
bool FramesUp();
bool OpensOut(const wstring& key);
void KeepPlace(HWND f);
// The window that menus and questions belong to: the one in use.
HWND Owner() { HWND a = GetActiveWindow(); return std::find(frames.begin(), frames.end(), a) != frames.end() ? a : wnd; }
// Holds back Tandem's other windows during a question. Windows does that for the one it belongs to.
struct Modal {
    HWND own = Owner();
    vector<HWND> off;
    Modal() { off = frames; off.push_back(wnd); std::erase_if(off, [&](HWND h) { return h == own || !IsWindowEnabled(h); }); for (HWND h : off) EnableWindow(h, FALSE); }
    ~Modal() { for (HWND h : off) EnableWindow(h, TRUE); }
};


ToolPanel* ToolById(int id) { for (auto& t : tools) if (t->id == id) return t.get(); return nullptr; }
ToolPanel* ToolAt(HWND h) { for (auto& t : tools) if (h && (t->h == h || t->rw.h == h)) return t.get(); return nullptr; }
ToolPanel* ToolOf(HWND h) { for (auto& t : tools) if (IsChild(t->h, h)) return t.get(); return nullptr; }
std::shared_ptr<Run> RunAt(HWND h) { for (auto& r : runs) if (h && r->cv.h == h) return r; return nullptr; }

// ---------- what an app is called ----------
wstring AppKey(const Held& x) { return x.t ? x.t->owner + L"|" + x.t->title : x.own == InfoTab() ? L"|details" : x.own == &treeTab ? L"|tree" : L"|program"; }
wstring AppTitle(const Held& x) { return x.t ? x.t->title : x.r ? RunLabel(*x.r) : x.own == InfoTab() ? L"Details" : x.own == &treeTab ? L"Folders" : L"Console"; }
wstring AppTitle(const Tab& t) { return t.in ? AppTitle(HeldIn(t.in)) : t.app.substr(t.app.find(L'|') + 1); }
wstring AppIcon(const Held& x) {
    if (x.r || x.own == &conTab) return L"\uE756";
    if (!x.t) return x.own == InfoTab() ? L"\uE946" : L"\uED41";
    if (!x.t->icon.empty()) return x.t->icon;
    for (auto& b : buttons) if (b.label == x.t->title && !b.icon.empty()) return b.icon;
    return L"\uE90F";
}

// ---------- where things are ----------
struct Place { int dock = -1, tab = -1; explicit operator bool() const { return dock >= 0; } };
Place PlaceOf(const DockTab* in) { for (int i = 0; i < DOCKS; i++) for (int k = 0; k < (int)P[i].tabs.size(); k++) if (in && P[i].tabs[k]->in == in) return { i, k }; return {}; }
// Whether an app is on show, in its dock or in a window of its own.
bool Seen(const DockTab& t) { if (t.frame) return !IsIconic(t.frame); Place w = PlaceOf(&t); return w && DockOpen(w.dock) && P[w.dock].cur == w.tab; }
DockTab* AppIn(int i) { return P[i].now().in; }  // the one on show in a dock, if it isn't a folder
int DockOf(HWND h) { for (int i = 0; i < DOCKS; i++) if (DockOpen(i)) if (HWND w = P[i].folder() ? P[i].list : AppIn(i) ? AppIn(i)->h : nullptr; w && (w == h || IsChild(w, h))) return i; return -1; }
int DockNamed(const wstring& s) { for (int i = 0; i < DOCKS; i++) if (s == kDockIds[i]) return i; return -1; }
// Where an app opens: where the user last put it, or else the place it asks for.
int HomeOf(const wstring& key, const wstring& asks = L"") {
    int d = DockNamed(floatsJ[key.c_str()][L"dock"].str());
    if (d < 0) d = DockNamed(asks);
    if (d < 0) d = key == L"|details" ? RIGHT : key == L"|tree" ? LEFT : BOTTOM;
    return d <= MID2 && !dual ? solo : d;
}
int HomeOf(const Held& x) { return HomeOf(AppKey(x), x.t ? x.t->dock : L""); }
void KeepHome(const wstring& key, int dock) { J p = floatsJ[key.c_str()]; floatsJ.set(key.c_str(), p.set(L"dock", kDockIds[dock]).set(L"out", J(false))); }
// The program looked at last, out of those in a dock.
std::shared_ptr<Run> LastRun() {
    std::shared_ptr<Run> r;
    uint64_t best = 0;
    for (auto& p : P) for (auto& t : p.tabs) if (t->in && t->used >= best) if (auto x = HeldIn(t->in).r) { r = x; best = t->used; }
    return r;
}
bool IsConsole(const DockTab* in) { return in && (in == &conTab || HeldIn(in).r); }
int ConsoleDock() { for (int i = DOCKS - 1; i >= 0; i--) if (DockOpen(i) && IsConsole(AppIn(i))) return i; return -1; }
bool ConsoleUp() { return ConsoleDock() >= 0; }
HWND ConWnd() { auto r = LastRun(); return r ? r->cv.h : con; }
// The tool in view in a dock, the bottom one first.
ToolPanel* FrontTool() { for (int i = DOCKS - 1; i >= 0; i--) if (i == BOTTOM || DockOpen(i)) if (auto* t = HeldIn(AppIn(i)).t) return t; return nullptr; }

// ---------- the keyboard ----------
void FocusDock(int i) {
    Pane& p = P[i];
    if (p.folder()) { SetFocus(p.list); return; }
    Held x = HeldIn(AppIn(i));
    if (!x.tab()) return;
    HWND to = x.t ? GetNextDlgTabItem(x.t->h, nullptr, FALSE) : nullptr;
    SetFocus(to ? to : x.tab()->h);
}
void FocusHome() { FocusDock(act); }  // to the folder in use, or what covers it

// ---------- tabs coming and going ----------
// The active folder is always one that can be got at.
void FixAct() { if (P[act].last() >= 0 && DockOpen(act)) return; Use(before != act && P[before].last() >= 0 && DockOpen(before) ? before : solo); }
std::unique_ptr<Tab> FolderTab(const wstring& path) { auto t = std::make_unique<Tab>(); t->path = t->deep = path; ApplyView(*t); return t; }
// The middle always has a folder in it, so there is always one to go back to.
void KeepFolder(int i, const wstring& path) { if (i <= MID2 && P[i].last() < 0) P[i].tabs.push_back(FolderTab(path)); }
// Takes a tab out. In place of an app comes what was looked at before it; in place of a folder, the tab beside it.
std::unique_ptr<Tab> TakeTab(int i, int k) {
    Pane& p = P[i];
    auto t = std::move(p.tabs[k]);
    bool shown = p.cur == k;
    p.tabs.erase(p.tabs.begin() + k);
    if (t->isApp()) { if (p.placed == t->in) p.placed = nullptr; } else KeepFolder(i, t->path);
    if (p.cur > k) p.cur--;
    else if (p.cur == k) {
        int to = -1;
        if (t->isApp()) { for (int j = 0; j < (int)p.tabs.size(); j++) if (!TabHidden(*p.tabs[j]) && (to < 0 || p.tabs[j]->used > p.tabs[to]->used)) to = j; }
        else to = NearestTab(p, std::min(k, (int)p.tabs.size() - 1), 0);
        p.cur = std::max(0, to);
    }
    if (p.tabs.empty()) p.cur = 0;
    if (p.tabs.empty() || (shown && t->raised && !p.now().raised)) p.on = false;
    t->raised = false;
    return t;
}
void OpenDock(int i) {
    Pane& p = P[i];
    if (i <= MID2) { if (!DockUp(i)) { dual = true; Load(P[i], P[i].t()); } }
    else { p.on = true; p.shut = false; }
}
void HideDock(int i) {
    if (i <= MID2) return;
    bool keys = DockOf(GetFocus()) == i;
    P[i].on = P[i].shut = false;
    if (Place w = PlaceOf(&conTab); w.dock == i) TakeTab(i, w.tab);
    FixAct();
    Layout();
    if (keys) FocusHome();
    SaveSoon();
}
// Brings an app into view, wherever it is.
void ShowApp(DockTab* in) {
    if (in->frame) { RaiseFrame(in->frame); return; }
    Place w = PlaceOf(in);
    if (!w || Seen(*in)) return;
    Pane& p = P[w.dock];
    p.now().raised = p.now().raised && DockUp(w.dock);
    bool raised = !DockUp(w.dock) || p.now().raised;
    OpenDock(w.dock);
    SetTab(p, w.tab);
    p.now().raised = raised;
    SaveSoon();
}
// Gives an app a tab: the one that has been waiting for it, or a new one at the end.
void AddApp(const Held& x, int dock = -1) {
    wstring key = AppKey(x);
    if (PlaceOf(x.tab())) return;
    for (auto& p : P) for (auto& t : p.tabs) if (t->app == key && !t->in) { t->in = x.tab(); return; }
    Pane& p = P[dock < 0 ? HomeOf(x) : dock];
    auto t = std::make_unique<Tab>();
    t->app = key;
    t->in = x.tab();
    p.tabs.push_back(std::move(t));
}
// Takes an app's tab away. The app itself is for the caller to close or to put elsewhere.
void DropApp(DockTab* in) {
    Place w = PlaceOf(in);
    if (!w) return;
    bool seen = Seen(*in), keys = in->h == GetFocus() || IsChild(in->h, GetFocus());
    ShowWindow(in->h, SW_HIDE);
    TakeTab(w.dock, w.tab);
    TidyGroups();
    Layout();
    if (keys) { if (seen && !P[w.dock].tabs.empty() && IsConsole(in) && IsConsole(AppIn(w.dock))) FocusDock(w.dock); else FocusHome(); }
    SaveSoon();
}
void CloseApp(DockTab* in) {
    Held x = HeldIn(in);
    if (x.t) CloseTool(x.t->id);
    else if (x.r) CloseRun(x.r);
    else if (x.own) {
        if (in == InfoTab()) EndInfo(true);
        if (in->frame) { ShowWindow(in->h, SW_HIDE); SetParent(in->h, wnd); DropFrame(*in); } else DropApp(in);
    }
}
// Opens one of Tandem's own apps: the details, the folder tree or the empty console.
void OpenOwn(DockTab* in, int dock = -1) {
    Held x = HeldIn(in);
    if (!in->frame && !PlaceOf(in)) { if (dock < 0 && OpensOut(AppKey(x))) { Undock(x); return; } AddApp(x, dock); }
    ShowApp(in);
}
void ToggleOwn(DockTab* in) { if (Seen(*in)) CloseApp(in); else OpenOwn(in); }
void ShowConsole() { if (auto r = LastRun()) ShowApp(&r->cv); else OpenOwn(&conTab); }
void ToggleDock(int i) {
    if (DockOpen(i)) { HideDock(i); return; }
    if (P[i].tabs.empty()) { DockTab* in = i == LEFT ? &treeTab : i == RIGHT ? InfoTab() : &conTab; if (Place w = PlaceOf(in); !w && !in->frame) OpenOwn(in, i); else ShowApp(in); }
    else { OpenDock(i); P[i].now().raised = false; Layout(); SaveSoon(); }
    if (i == BOTTOM) FocusDock(i);
}
// Moves tabs to a dock, to position "to" there or to the end, and shows the first of them. Apps remember where they were put.
void MoveTabs(int from, vector<int> which, int dest, int to = -1, int group = 0) {
    if (which.empty()) return;
    EndEdit(true);
    Pane& b = P[dest];
    vector<std::unique_ptr<Tab>> take;
    std::sort(which.begin(), which.end());
    if (to < 0) to = (int)b.tabs.size();
    for (size_t i = which.size(); i-- > 0;) { if (from == dest && which[i] < to) to--; take.insert(take.begin(), TakeTab(from, which[i])); }
    to = std::clamp(to, 0, (int)b.tabs.size());
    int at = to;
    bool folder = false;
    for (auto& t : take) {
        if (from != dest) t->group = 0;
        if (group) t->group = group;
        t->picked = t->pickFrom = false;
        if (!t->owner.empty()) KeepHome(t->owner, dest);
        if (!t->isApp()) folder = true; else if (t->app != L"|program") KeepHome(t->app, dest);  // new programs still open where they always do
        b.tabs.insert(b.tabs.begin() + at++, std::move(t));
    }
    OpenDock(dest);
    if (folder) Use(dest);
    FixAct();
    if (from != dest && !P[from].tabs.empty() && P[from].folder()) { Arrange(P[from]); Load(P[from], P[from].t()); }
    SetTab(b, to);
    TidyGroups();
    FolderPicked();
    Layout();
    SaveSoon();
}

// Lets addons know that another folder is the one in use, or may be.
void FolderPicked() { PostUI([] { Fire(L"active", A().t().path); }); }

// ---------- layout ----------
int DockHeight(int whole, int h) { return std::clamp(S(h), S(DOCK_MIN), std::max(S(DOCK_MIN), whole * 3 / 4)); }
int BottomSize() { auto* t = HeldIn(AppIn(BOTTOM)).t; int h = P[BOTTOM].size; return t && t->fit ? std::max(h, STRIP + std::max(t->tall, PanelNeeds(*t))) : h; }
int SideWidth(int i, int whole) { bool both = DockUp(LEFT) && DockUp(RIGHT); return P[i].shut ? S(STRIP) : std::min(S(P[i].size), both ? std::max(S(120), (whole - S(260)) / 2) : whole / 2); }
void Unveil(const DockTab* in);
// Puts what a dock has on show into its place, and hides the rest.
void PlaceDock(int i) {
    Pane& p = P[i];
    bool up = DockUp(i), open = DockOpen(i), folder = open && p.folder();
    DockTab* in = open ? AppIn(i) : nullptr;
    const void* now = folder ? (const void*)&p : in;
    if (p.placed && p.placed == InfoTab() && now != InfoTab()) EndInfo(true);
    bool strip = up && (open || i == BOTTOM);
    p.tabsR = strip ? RECT{ p.rc.left, p.rc.top, p.rc.right, p.rc.top + S(STRIP) } : RECT{};
    RECT body = open ? RECT{ p.rc.left, p.tabsR.bottom, p.rc.right, p.rc.bottom } : RECT{};
    p.pathR = folder ? RECT{ body.left, body.top, body.right, body.top + S(30) } : RECT{};
    p.statR = folder ? RECT{ body.left, body.bottom - S(26), body.right, body.bottom } : RECT{};
    if (folder) SetWindowPos(p.list, nullptr, body.left, p.pathR.bottom, Width(body), std::max(0L, p.statR.top - p.pathR.bottom), SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
    if (in) {
        SetWindowPos(in->h, nullptr, body.left, body.top, Width(body), std::max(0, Height(body)), SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
        if (auto* t = HeldIn(in).t) PlacePanel(*t);
        ShowWindow(in->h, SW_SHOWNA);
    }
    for (auto& t : p.tabs) if (t->in && t->in != in) ShowWindow(t->in->h, SW_HIDE);
    ShowWindow(p.list, folder ? SW_SHOWNA : SW_HIDE);
    if (!p.tabs.empty()) Arrange(p);
    if (std::exchange(p.placed, now) != now && in) PostUI([in] { Unveil(in); });
}
void PlaceDocks(RECT r) {  // r: the window below the toolbars
    if (DockUp(BOTTOM)) {
        int h = P[BOTTOM].shut ? S(STRIP) : DockHeight(r.bottom, BottomSize());
        P[BOTTOM].rc = { r.left, r.bottom - h, r.right, r.bottom };
        r.bottom -= h;
    }
    int whole = Width(r), lw = DockUp(LEFT) ? SideWidth(LEFT, whole) : 0, rw = DockUp(RIGHT) ? SideWidth(RIGHT, whole) : 0;
    P[LEFT].edgeR = P[RIGHT].edgeR = {};
    if (lw) { P[LEFT].rc = { r.left, r.top, r.left + lw, r.bottom }; r.left += lw; P[LEFT].edgeR = { r.left, r.top, r.left + S(4), r.bottom }; r.left += S(4); }
    if (rw) { P[RIGHT].rc = { r.right - rw, r.top, r.right, r.bottom }; r.right -= rw; P[RIGHT].edgeR = { r.right - S(4), r.top, r.right, r.bottom }; r.right -= S(4); }
    int mid = r.left + (int)(Width(r) * split);
    middleR = r;
    splitR = { mid - S(4) / 2, r.top, mid + S(4) / 2, r.bottom };
    P[MID].rc = P[MID2].rc = r;
    if (dual) { P[MID].rc.right = splitR.left; P[MID2].rc.left = splitR.right; }
    for (int i = 0; i < DOCKS; i++) PlaceDock(i);
}
// The dock whose edge is under the mouse; MID is the divider in the middle. The bottom one also moves by the top of the status
// bars above it: "lift" is how far above.
int EdgeAt(POINT q, int* lift = nullptr) {
    if (lift) *lift = 0;
    if (dual && PtInRect(&splitR, q)) return MID;
    for (int i : { LEFT, RIGHT }) if (DockUp(i) && PtInRect(&P[i].edgeR, q)) return i;
    if (!DockUp(BOTTOM)) return -1;
    if (q.y >= P[BOTTOM].rc.top && q.y < P[BOTTOM].rc.top + S(4)) return BOTTOM;
    for (int i : { MID, MID2, LEFT, RIGHT }) if (RECT r = P[i].statR; Browsing(i) && q.x >= r.left && q.x < r.right && q.y >= r.top && q.y < r.top + S(4)) { if (lift) *lift = P[BOTTOM].rc.top - r.top; return BOTTOM; }
    return -1;
}
// An edge was dragged. Well below the smallest useful size, only the tabs stay; dragging that out opens it again. "was" is the
// size to go back to when it is opened some other way.
void DragDock(int i, int size, int was) {
    Pane& p = P[i];
    int least = i == BOTTOM ? DOCK_MIN : SIDE_MIN;
    bool shut = size < (STRIP + least) / 2;
    if (shut && p.shut) return;
    if (shut && DockOf(GetFocus()) == i) FocusHome();
    p.shut = shut;
    p.size = shut ? was : std::clamp(size, least, 2000);
    if (i == BOTTOM) if (auto* t = HeldIn(AppIn(i)).t) t->fit = shut;
    FixAct();
    Layout();
    SaveSoon();
}
void ShutDock(int i, bool shut) {
    if (i <= MID2) return;
    bool keys = DockOf(GetFocus()) == i;
    P[i].shut = shut;
    FixAct();
    Layout();
    if (keys && shut) FocusHome();
    SaveSoon();
}
void UsualSize(int i) {
    if (i <= MID2) { split = .5; Layout(); SaveSoon(); return; }
    P[i].shut = false;
    P[i].size = kDockSizes[i];
    if (auto* t = HeldIn(AppIn(i)).t) t->fit = true;
    Layout();
    SaveSoon();
}

// ---------- dropping ----------
// The dock that something let go at this point of the main window would land in, and the place that lights up. One that isn't up
// takes it at that edge of the window. "strips": in the middle only the row of tabs counts, for windows that may just be passing.
int DropSpot(POINT q, RECT& r, bool strips = false) {
    RECT c;
    GetClientRect(wnd, &c);
    if (!PtInRect(&c, q) || q.y < middleR.top) return -1;
    int low = DockUp(BOTTOM) ? P[BOTTOM].rc.top : c.bottom;
    if (!DockUp(BOTTOM) && q.y >= c.bottom - S(70)) { r = { 0, c.bottom - S(70), c.right, c.bottom }; return BOTTOM; }
    if (!DockUp(LEFT) && q.x < S(50) && q.y < low) { r = { 0, middleR.top, S(50), low }; return LEFT; }
    if (!DockUp(RIGHT) && q.x >= c.right - S(50) && q.y < low) { r = { c.right - S(50), middleR.top, c.right, low }; return RIGHT; }
    for (int i = 0; i < DOCKS; i++) if (DockUp(i)) {
        r = P[i].rc;
        if (strips && i <= MID2) r = P[i].tabsR;
        if (PtInRect(&r, q)) return i;
    }
    return -1;
}
