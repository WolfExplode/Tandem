// Tandem: a small two-pane file explorer. Core only; features live in addons\*.js.
#include "meta.h"
#include "drives.h"
#include "script.h"
#include "paint.h"
#include "folder.h"
#include <set>
#include <wincodec.h>

// ---------- state ----------
enum class Flat { Off, Grouped, Mixed, Files };
struct Head { int y; int group; int count; };
struct Spot { Flat flat = Flat::Off; int scroll = 0; wstring focus; };  // how a folder was left, for coming back to it
struct TabGroup { int id; wstring name; COLORREF color; bool shut = false; int was = 0; };
struct Tab {
    wstring path;                 // "" = drive list
    wstring results;              // title of a result list, "" when showing a folder
    vector<wstring> back, fwd;
    vector<Entry> items;
    vector<wstring> groupNames;
    vector<int> vis;              // items on show, in order
    vector<POINT> pos;            // top-left of each one
    vector<Head> heads;
    std::set<wstring> closed, open;
    wstring filter, error, wantFocus;
    vector<wstring> show;         // column keys; empty = the usual set
    int sort = C_NAME, groupBy = -1, scroll = 0, height = 0, cols = 1, focus = -1, anchor = -1;
    vector<std::pair<int, bool>> then;  // further sort columns
    int filtered = 0;             // items the filter hides
    bool autoView = false;
    bool desc = false, thumbs = false, compact = false, pics = false, loading = false;  // neither = details; pics = details with pictures
    bool lock = false, fixed = false;  // fixed: a result list keeps the groups an addon gave it
    wstring from;                 // the folder shown before this one
    wstring deep;                 // the deepest folder visited below this one, shown as faint crumbs
    std::map<wstring, Spot> spots;
    int wantScroll = -1;
    bool visits = false;          // the results are the history
    bool bin = false;             // the results are what is in the Recycle Bin
    int group = 0;                // id of the tab group it is in
    bool picked = false;          // selected together with others by Ctrl+click or Shift+click
    bool pickFrom = false;        // where a Shift+click selects from; without one, it is the tab on show
    wstring name;                 // a name the user gave the tab
    COLORREF color = CLR_INVALID;
    Flat flat = Flat::Off;
    bool partial = false;         // showing part of a flat view that is still being read
    bool fresh = false;           // nothing useful on show yet, so a flat view may fill in as it is read
    int walkMs = 0;               // how long the last flat view took to read
    int gen = 0;
    std::shared_ptr<std::atomic<bool>> stop = std::make_shared<std::atomic<bool>>(false), enough = std::make_shared<std::atomic<bool>>(false);
};
struct Disk { wstring path; uint64_t free = 0, total = 0; ULONGLONG at = 0; bool busy = false; };
struct Slot { RECT r; int tab, group; };  // a piece of the tab strip; tab is -1 for a group's label
constexpr int ZOOM_BASE = 134, ZOOM_MIN = 47, ZOOM_MAX = 268;  // thumbnail sizes: 100%, 35% and 200%
struct Pane {
    vector<std::unique_ptr<Tab>> tabs;
    int cur = 0;
    HWND list = nullptr;
    HANDLE change = nullptr, wait = nullptr;
    wstring watched;
    bool watchDeep = false;
    RECT rc{}, tabsR{}, pathR{}, statR{};
    vector<J> closedTabs;
    vector<bool> bandBase;
    bool band = false, maybeDrag = false, clearOnUp = false;
    POINT down{}, bandEnd{};
    int hotCol = -1, barGrab = -1;
    bool barHot = false;
    int hot = -1, drop = -1, colDrag = -1, colX = 0;
    int head = -1, headAt = 0, headX = 0;  // the column title being pressed or dragged
    bool headMove = false;
    vector<RECT> tabRects;        // by tab; empty for one folded away in its group
    vector<Slot> strip;
    int thumbPx = ZOOM_BASE;      // thumbnail size
    double hud = 0, hudFill = 0;  // the zoom pop-up: how visible it is and how far its bar is filled, 0 to 1
    ULONGLONG hudEnd = 0, hudAt = 0;
    Disk disk;
    Facts facts;
    std::shared_ptr<std::atomic<bool>> factStop = std::make_shared<std::atomic<bool>>(false);
    Tab& t() { return *tabs[cur]; }
};
struct Column { int id; wstring key, title; int w; bool right; int cb; };
struct Button { wstring label, icon, tip; int cb, ctrl; };
struct Command { wstring title; int key, cb; wstring group; };
struct MenuItem { wstring label; int when, cb; wstring group; };
struct Mark { COLORREF color = CLR_INVALID; wstring icon; };
struct MarkRule { wstring pattern; Mark mark; };
struct Quick { wchar_t key; wstring title; int run; vector<wstring> past; };  // what text starting with a symbol such as ">" does in the palette
struct Step { wstring label; Pairs moves; vector<wstring> made; vector<Edit> edits; };
struct Detail { wstring label; int cb; };
// A part of the details pane that an addon fills, asked for only while it is open.
struct Section { wstring title; int when, rows; bool search; bool shown = false, loading = false; int token = 0; vector<vector<wstring>> have; wstring error, filter; };
struct Zone { RECT r; wstring tip; std::function<void(bool)> click; std::function<void(POINT)> menu; std::function<void()> middle; bool hold = false; wstring drop; };  // drop: the folder that files let go here end up in

namespace C {
COLORREF bg = RGB(22, 24, 28), bar = RGB(30, 33, 38), line = RGB(52, 57, 65), text = RGB(228, 231, 235), dim = RGB(146, 153, 163),
    accent = RGB(77, 184, 168), sel = RGB(36, 72, 72), hot = RGB(43, 47, 54), stripe = RGB(25, 28, 32), thumb = RGB(84, 91, 101), hotText = RGB(116, 214, 199), warn = RGB(226, 120, 92), field = RGB(17, 19, 22);
}
struct Look { COLORREF bg, bar, line, text, dim, hot, stripe, thumb, warn, field; };
constexpr Look kDark{ RGB(22, 24, 28), RGB(30, 33, 38), RGB(52, 57, 65), RGB(228, 231, 235), RGB(146, 153, 163), RGB(43, 47, 54), RGB(25, 28, 32), RGB(84, 91, 101), RGB(226, 120, 92), RGB(17, 19, 22) };
constexpr Look kBlack{ RGB(0, 0, 0), RGB(14, 15, 17), RGB(42, 45, 50), RGB(228, 231, 235), RGB(142, 148, 157), RGB(30, 33, 37), RGB(7, 8, 9), RGB(78, 84, 93), RGB(226, 120, 92), RGB(6, 7, 8) };
constexpr Look kLight{ RGB(250, 251, 252), RGB(237, 240, 243), RGB(205, 210, 216), RGB(28, 31, 36), RGB(98, 105, 115), RGB(224, 228, 233), RGB(243, 245, 247), RGB(172, 179, 188), RGB(184, 66, 38), RGB(255, 255, 255) };
COLORREF Mix(COLORREF a, COLORREF b, double k) { auto c = [&](int x, int y) { return (int)(x + (y - x) * k + .5); }; return RGB(c(GetRValue(a), GetRValue(b)), c(GetGValue(a), GetGValue(b)), c(GetBValue(a), GetBValue(b))); }
COLORREF ParseColor(const wstring& s, COLORREF d = CLR_INVALID) { if (s.size() != 7 || s[0] != L'#') return d; unsigned v = wcstoul(s.c_str() + 1, nullptr, 16); return RGB(v >> 16, v >> 8 & 255, v & 255); }
wstring ColorText(COLORREF c) { wchar_t b[8]; swprintf_s(b, L"#%02X%02X%02X", GetRValue(c), GetGValue(c), GetBValue(c)); return c == CLR_INVALID ? L"" : b; }
bool light = false, gridLines = false, checks = false, customizing = false;
J setJ = J::Object();
HINSTANCE hInst;
HWND wnd, edit, tree, con, tipWnd;
HWND lineEdit, tileEdit;  // edit is one of these: a single line, or a centered box that wraps, for names under pictures
Pane P[2];
int act = 0, dpi = 96;
bool dual = true, showTree = false, showDetail = false, hidden = false, testMode = false;
double split = 0.5;
int treeW = 220, detailW = 240, nextGen = 1;
HFONT fItalic, fUi, fSmall, fBold, fGlyph, fTool, fTiny, fMono, fMonoBold;
wstring dataDir, addonDir, toastText;
J storeJ = J::Object(), viewsJ = J::Object(), offJ = J::Array();
vector<Zone> zones;
int hotZone = -1, holdZone = -1;
bool holdFired = false, clickShift = false;  // clickShift: Shift was held for the click being handled
vector<Column> cols;
vector<Button> buttons;
vector<Command> commands;
vector<MenuItem> menus;
vector<Detail> details;
vector<Section> sections;
vector<int> statusCbs;
std::map<wstring, vector<int>> events;
int searchCb = 0, searchMenu = 0, nextCol = 100, testPick = 0;
bool testMenus = false;
wstring searchHint, searchText;
RECT searchR{}, detailR{}, sideR{}, splitR{};
std::unique_ptr<Script> js;
vector<std::shared_ptr<Run>> runs;
std::shared_ptr<Run> shown;
int nextRun = 1, evId = 100;
std::map<int, int> evWait;
vector<Step> steps;  // what can be undone, newest last
std::unordered_map<wstring, Mark> marks;
vector<MarkRule> markRules;
vector<Quick> quicks;
struct Visit { wstring path; uint64_t when; int times; };
vector<Visit> visited;  // folders opened, newest first
vector<TabGroup> tabGroups;
std::map<wstring, Stop> jobStops;  // stops the long tasks an addon started
constexpr int QUICK_W = 132, SEARCH_MENU_W = 42;
enum class Ed { None, Rename, Path, Quick, Search } edMode = Ed::None;
int edPane = 0;
wstring edTarget;
bool edBusy = false, reloadWanted = false;
Pool thumbPool(4), sizePool(4), propPool(2), factPool(2);
std::map<wstring, int> widths;  // column key -> width
struct Cached { Thumb t; std::list<wstring>::iterator it; bool ready = false; };
std::unordered_map<wstring, Cached> cache;
std::list<wstring> lru;
size_t cacheBytes = 0;
HANDLE addonWait = nullptr, addonChange = nullptr;

int S(int v) { return MulDiv(v, dpi, 96); }
Pane& A() { return P[act]; }
int Width(const RECT& r) { return r.right - r.left; }
int Height(const RECT& r) { return r.bottom - r.top; }
void InfoRedraw();
void InfoSync(bool force = false);
void PlaceInfo();
void SyncSections();
void SaveEdits(const wstring& label, vector<Edit> edits, std::function<void(const vector<wstring>&)> done = nullptr, bool undoing = false);
void Redraw() { InfoRedraw(); InvalidateRect(wnd, nullptr, FALSE); for (auto& p : P) InvalidateRect(p.list, nullptr, FALSE); }
void Toast(const wstring& t) {
    toastText = t;
    SetTimer(wnd, 2, 5000, nullptr);
    InvalidateRect(wnd, nullptr, FALSE);
}
wstring Full(const Tab& t, const Entry& e) { return At(t.path, e); }
bool IsDrives(const Tab& t) { return t.path.empty() && t.results.empty(); }
bool DriveTiles(const Tab& t) { return IsDrives(t) && t.thumbs; }
wstring Title(const Tab& t) { return !t.results.empty() ? t.results : !t.name.empty() ? t.name : t.path.empty() ? L"This PC" : Leaf(t.path); }
void Fire(const wchar_t* ev, J arg = J(), J more = J()) {
    if (!js) return;
    auto cbs = events[ev];
    for (int c : cbs) js->Call(c, J::Array().push(arg).push(more));
}
vector<wstring> Selected(Pane& p) {
    vector<wstring> r;
    Tab& t = p.t();
    for (int i : t.vis) if (t.items[i].sel) r.push_back(Full(t, t.items[i]));
    return r;
}
J ItemJ(const Tab& t, const Entry& e) {
    J j;
    j.set(L"name", t.bin ? e.label : e.name).set(L"path", Full(t, e)).set(L"isDir", J(e.isDir())).set(L"size", (double)e.size).set(L"ext", e.isDir() ? L"" : Ext(e.name));
    j.set(L"key", CellCache::Stamp(e));
    j.set(L"modified", (double)(((uint64_t)e.mt.dwHighDateTime << 32 | e.mt.dwLowDateTime) / 10000) - 11644473600000.0);
    return j;
}

// ---------- layout of a list ----------
int HeadH() { return S(26); }
int RowH() { return S(24); }
int BarW() { return S(12); }
Pane& PaneOf(const Tab& t) { for (auto& p : P) if (!p.tabs.empty() && &p.t() == &t) return p; return A(); }
int CellW(const Tab& t) { return S(PaneOf(t).thumbPx + 34); }
int CellH(const Tab& t) { return S(PaneOf(t).thumbPx + 74); }
bool Grid(const Tab& t) { return t.thumbs || t.compact; }
int ItemW(const Tab& t) { return DriveTiles(t) ? S(264) : t.thumbs ? CellW(t) : S(250); }
int ItemH(const Tab& t) { return DriveTiles(t) ? S(76) : t.thumbs ? CellH(t) : t.pics ? S(56) : RowH(); }
int IconW(const Tab& t) { return t.pics ? S(66) : S(24); }
int NameX(const Entry& e) { return S(20) + e.depth * S(16) + (checks ? S(20) : 0); }  // where the icon starts in a details row
bool HasGroups(const Tab& t) { return !t.groupNames.empty(); }
// "~" at the start inverts; "*", "?" or ";" make it a wildcard; otherwise every word must appear.
bool Matches(const wstring& name, wstring f) {
    bool no = f[0] == L'~';
    if (no) f.erase(0, 1);
    if (f.empty()) return true;
    bool hit = true;
    if (f.find_first_of(L"*?;") != wstring::npos) hit = PathMatchSpecExW(name.c_str(), f.c_str(), PMSF_MULTIPLE) == S_OK;
    else {
        wstring n = Lower(name);
        for (size_t a = 0; hit && a < f.size();) { size_t b = std::min(f.find(L' ', a), f.size()); if (b > a) hit = n.find(f.substr(a, b - a)) != wstring::npos; a = b + 1; }
    }
    return hit != no;
}
void Arrange(Pane& p) {
    Tab& t = p.t();
    RECT r;
    GetClientRect(p.list, &r);
    t.vis.clear(); t.pos.clear(); t.heads.clear(); t.filtered = 0;
    wstring f = Lower(t.filter);
    bool g = HasGroups(t);
    int w = std::max<int>(r.right - BarW(), 1), cw = ItemW(t), y = 0, col = 0, last = -1;
    t.cols = Grid(t) ? std::max(1, w / cw) : 1;
    bool shut = false;
    int rh = ItemH(t);
    for (int i = 0; i < (int)t.items.size(); i++) {
        Entry& e = t.items[i];
        if (!f.empty() && !Matches(t.visits ? Full(t, e) : e.shown(), f)) { e.sel = false; t.filtered++; continue; }
        if (g && e.group != last) {
            if (col) { y += rh; col = 0; }
            last = e.group;
            t.heads.push_back({ y, last, 0 });
            shut = t.closed.count(t.groupNames[last]) > 0;
            y += S(30);
        }
        if (g && !e.depth) t.heads.back().count++;
        if (shut) { e.sel = false; continue; }
        t.vis.push_back(i);
        t.pos.push_back({ Grid(t) ? col * cw : 0, y });
        if (!Grid(t)) y += rh;
        else if (++col == t.cols) { col = 0; y += rh; }
    }
    if (col) y += rh;
    t.height = y;
    int page = std::max(0, (int)r.bottom - HeadH());
    t.scroll = std::clamp(t.scroll, 0, std::max(0, y - page));
    InvalidateRect(p.list, nullptr, FALSE);
}
// Where the scroll handle sits, in list coordinates. Empty when everything fits.
RECT ScrollThumb(Pane& p) {
    Tab& t = p.t();
    RECT r;
    GetClientRect(p.list, &r);
    int page = r.bottom - HeadH();
    if (page < 1 || t.height <= page) return {};
    int len = std::max(S(32), (int)((long long)page * page / t.height));
    int y = HeadH() + (int)((long long)(page - len) * t.scroll / (t.height - page));
    return { r.right - BarW(), y, r.right, y + len };
}
void Reveal(Pane& p, int v) {
    Tab& t = p.t();
    if (v < 0 || v >= (int)t.pos.size()) return;
    RECT r;
    GetClientRect(p.list, &r);
    int page = r.bottom - HeadH(), h = ItemH(t), y = t.pos[v].y;
    if (y < t.scroll) t.scroll = y;
    else if (y + h > t.scroll + page) t.scroll = y + h - page;
}
// Looks up facts about the one selected item in the background; a new selection cancels the old lookup.
void UpdateFacts(Pane& p) {
    Tab& t = p.t();
    int one = -1, n = 0;
    for (int i : t.vis) if (t.items[i].sel) { one = i; if (++n > 1) break; }
    wstring want = n == 1 ? Full(t, t.items[one]) : L"";
    if (want == p.facts.path) return;
    *p.factStop = true;
    p.factStop = std::make_shared<std::atomic<bool>>(false);
    p.facts = Facts{ want };
    if (want.empty()) return;
    factPool.add([want, dir = t.items[one].isDir(), stop = p.factStop, pi = (int)(&p - P)] {
        if (*stop) return;
        Facts f = GatherFacts(want, dir, *stop);
        PostUI([f, stop, pi] { if (*stop) return; P[pi].facts = f; InvalidateRect(wnd, nullptr, FALSE); InfoRedraw(); });
    });
}
bool Expands(const Tab& t) { return t.flat == Flat::Off && t.results.empty() && !t.path.empty(); }  // folders can be opened in place
// The little arrow that opens a folder in place, in list coordinates.
RECT ArrowRect(const Tab& t, int v) {
    POINT q = t.pos[v];
    int in = t.items[t.vis[v]].depth;
    if (t.thumbs) return { q.x + S(3), q.y + S(3), q.x + S(23), q.y + S(23) };
    if (t.compact) return { q.x + S(4) + in * S(10), q.y, q.x + S(18) + in * S(10), q.y + ItemH(t) };
    return { S(4) + in * S(16), q.y, S(20) + in * S(16), q.y + ItemH(t) };
}
RECT CheckRect(const Tab& t, int v) {
    POINT q = t.pos[v];
    int n = S(14), x = t.thumbs ? q.x + S(Expands(t) && t.items[t.vis[v]].isDir() ? 24 : 8) : t.compact ? q.x + S(6) + (Expands(t) ? S(14) : 0) + t.items[t.vis[v]].depth * S(10) : S(20) + t.items[t.vis[v]].depth * S(16), y = t.thumbs ? q.y + S(8) : q.y + (ItemH(t) - n) / 2;
    return { x, y, x + n, y + n };
}
void SelChanged(Pane& p) {
    SetTimer(wnd, 7, 120, nullptr);  // refresh the details once the selection settles
    UpdateFacts(p);
    InvalidateRect(p.list, nullptr, FALSE);
    InvalidateRect(wnd, nullptr, FALSE);
    InfoRedraw();
    Fire(L"select", p.t().path);
}
void UpdateDisk(Pane& p) {
    Disk& d = p.disk;
    wstring path = p.t().path;
    if (d.busy || (d.path == path && GetTickCount64() - d.at < 10000)) return;
    if (d.path != path) d.free = d.total = 0;
    d.path = path;
    if (path.empty()) return;
    d.busy = true;
    sizePool.add([path, pi = (int)(&p - P)] {
        ULARGE_INTEGER f{}, t{};
        GetDiskFreeSpaceExW(path.c_str(), &f, &t, nullptr);
        PostUI([=] { Disk& d = P[pi].disk; d.busy = false; d.at = GetTickCount64(); if (d.path == path) { d.free = f.QuadPart; d.total = t.QuadPart; } InvalidateRect(wnd, &P[pi].statR, FALSE); });
    });
}
void SelectOnly(Pane& p, int v) {
    Tab& t = p.t();
    for (auto& e : t.items) e.sel = false;
    if (v >= 0 && v < (int)t.vis.size()) { t.items[t.vis[v]].sel = true; t.focus = t.anchor = v; Reveal(p, v); }
    SelChanged(p);
}

// ---------- loading ----------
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
    for (int i = 0; i < 2; i++) for (auto& tp : P[i].tabs) {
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
void Load(Pane& p, Tab& t, bool keep) {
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
    std::thread([=, path = t.path, open = t.open, res = !t.results.empty(), visits = t.visits, bin = t.bin, have = t.results.empty() ? vector<Entry>() : t.items, sort = t.sort, desc = t.desc, group = t.groupBy, flat = t.flat, fresh = t.fresh, hid = hidden, fixed = t.fixed && !t.results.empty(), names = t.groupNames, then = t.then] {
        auto L = std::make_shared<Loaded>();
        DWORD err = 0;
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        vector<wstring> none;
        if (res) {
            L->items = bin ? ReadBin() : have;
            if (!visits && !bin) std::erase_if(L->items, [&](const Entry& e) { return !*stop && !Exists(At(path, e)); });  // gone since the search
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
    for (auto& p : P) for (auto& tp : p.tabs) if (Tab& t = *tp; IsDrives(t) && !t.loading) {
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
void SaveView(Tab& t) { if (t.results.empty() && !t.visits) viewsJ.set(Lower(t.path).c_str(), ViewJ(t)); }
void ApplyView(Tab& t) {
    const J& own = viewsJ[Lower(t.path).c_str()];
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
}
void EndEdit(bool commit);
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
    Tab& t = p.t();
    Visited(path);
    if (t.lock && !SameText(t.path, path)) { NewTab(p, path); p.t().wantFocus = focus; return; }  // a locked tab stays where it is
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
void SetTab(Pane& p, int i) {
    EndEdit(true);
    p.cur = std::clamp(i, 0, (int)p.tabs.size() - 1);
    if (auto g = GroupBy(p.t().group)) g->shut = false;
    Arrange(p);
    Load(p, p.t());
    Redraw();
}
void NewTab(Pane& p, const wstring& path, bool focus) {
    if (ShellName(path)) { OpenShellName(p, path, true); return; }
    auto t = std::make_unique<Tab>();
    t->path = path.empty() ? L"" : CleanPath(path);
    if (!t->path.empty() && !IsDir(t->path) && Exists(t->path)) { t->wantFocus = Leaf(t->path); t->path = Parent(t->path); }  // a file: its folder, with the file selected
    t->deep = t->path;
    ApplyView(*t);
    if (!p.tabs.empty()) t->group = p.t().group;  // opened from a tab in a group, so it joins
    p.tabs.insert(p.tabs.begin() + (p.tabs.empty() ? 0 : p.cur + 1), std::move(t));
    SaveSoon();
    if (focus) SetTab(p, p.tabs.size() == 1 ? 0 : p.cur + 1); else Redraw();
}
void CloseTab(Pane& p, int i) {
    if (p.tabs.size() < 2) return;
    if (p.tabs[i]->lock) { Toast(L"This tab is locked"); return; }
    p.closedTabs.push_back(TabJ(*p.tabs[i]));
    *p.tabs[i]->stop = true;
    p.tabs.erase(p.tabs.begin() + i);
    int next = p.cur > i || p.cur == (int)p.tabs.size() ? p.cur - 1 : p.cur;
    p.cur = std::min(p.cur, (int)p.tabs.size() - 1);
    if (int k = NearestTab(p, next, 0); k >= 0) next = k;
    SetTab(p, next);
    TidyGroups();
    SaveSoon();
}
// Moves a tab to position "to", in the same pane or the other one.
void MoveTab(int from, int i, int dest, int to) {
    EndEdit(true);
    Pane &a = P[from], &b = P[dest];
    if (i < 0 || i >= (int)a.tabs.size() || (from != dest && a.tabs.size() < 2)) return;
    auto t = std::move(a.tabs[i]);
    a.tabs.erase(a.tabs.begin() + i);
    if (from == dest && to > i) to--;
    to = std::clamp(to, 0, (int)b.tabs.size());
    b.tabs.insert(b.tabs.begin() + to, std::move(t));
    if (from != dest) SetTab(a, std::min(a.cur > i ? a.cur - 1 : a.cur, (int)a.tabs.size() - 1));
    act = dest;
    SetTab(b, to);
    TidyGroups();
    SaveSoon();
}
void ShowResults(Pane& p, const wstring& title, vector<Entry> v, vector<wstring> groups = {}) {
    Tab& t = p.t();
    if (t.results.empty()) { t.back.push_back(t.path); t.fwd.clear(); }
    t.gen = nextGen++;
    *t.stop = true;
    t.results = title; t.items = std::move(v); t.fixed = !groups.empty(); t.groupNames = std::move(groups); t.filter.clear(); t.error.clear(); t.scroll = 0; t.focus = t.anchor = -1; t.loading = false; t.flat = Flat::Off; t.visits = t.bin = false;
    Arrange(p);
    Watch((int)(&p - P));
    InvalidateRect(wnd, nullptr, FALSE);
}
void Refresh() { for (auto& p : P) Load(p, p.t()); }
void SetFlat(Pane& p, Flat f) {
    Tab& t = p.t();
    if (t.path.empty() || !t.results.empty()) { Toast(L"Flat view needs a folder"); return; }
    if (f != Flat::Off) { setJ.set(L"flatMode", (int)f); t.fresh = true; }
    t.flat = f;
    t.scroll = 0;
    Load(p, t);
    InvalidateRect(wnd, nullptr, FALSE);
}

// ---------- thumbnails ----------
Thumb* GetThumb(const wstring& path, const Entry& e, int px) {
    wstring key = path + L"|" + std::to_wstring(px) + L"|" + std::to_wstring(e.mt.dwLowDateTime);
    auto it = cache.find(key);
    if (it != cache.end()) { lru.splice(lru.begin(), lru, it->second.it); return it->second.ready && it->second.t.bmp ? &it->second.t : nullptr; }
    lru.push_front(key);
    cache[key].it = lru.begin();
    thumbPool.add([=, dir = e.isDir() && !Rooted(e.name)] {
        Thumb t = dir ? LoadFolderThumb(path, px) : LoadThumb(path, px);
        PostUI([=] {
            auto f = cache.find(key);
            if (f == cache.end()) { if (t.bmp) DeleteObject(t.bmp); return; }
            f->second.t = t;
            f->second.ready = true;
            cacheBytes += (size_t)t.w * t.h * 4;
            while (cacheBytes > (96u << 20) && lru.size() > 1) {
                auto old = cache.find(lru.back());
                if (old->second.t.bmp) { cacheBytes -= (size_t)old->second.t.w * old->second.t.h * 4; DeleteObject(old->second.t.bmp); }
                cache.erase(old);
                lru.pop_back();
            }
            for (auto& p : P) InvalidateRect(p.list, nullptr, FALSE);
            if (showDetail) InfoRedraw();
        });
    });
    return nullptr;
}
int PathIcon(const wstring& path, bool now = false);
int IconFor(const wstring& full, const Entry& e) {
    if (full.rfind(L"::", 0) == 0) return PathIcon(full);
    static std::unordered_map<wstring, int> icons;
    wstring x = e.isDir() ? L"<dir>" : Ext(e.name);
    bool own = full.size() <= 3 || x == L".exe" || x == L".lnk" || x == L".ico" || x == L".url";
    wstring key = own ? full : x;
    auto it = icons.find(key);
    if (it != icons.end()) return it->second;
    SHFILEINFOW fi{};
    SHGetFileInfoW(own ? full.c_str() : (L"x" + x).c_str(), e.isDir() ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL, &fi, sizeof fi, SHGFI_SYSICONINDEX | SHGFI_SMALLICON | (own ? 0 : SHGFI_USEFILEATTRIBUTES));
    return icons[key] = fi.iIcon;
}
// A folder's own icon, looked up in the background so that a slow drive can't hold up drawing.
int PathIcon(const wstring& path, bool now) {
    static std::unordered_map<wstring, int> have;
    static const int plain = [] { Entry e; e.name = L"x"; e.attr = FILE_ATTRIBUTE_DIRECTORY; return IconFor(L"folder", e); }();
    static const int pc = [] { SHFILEINFOW fi{}; PIDLIST_ABSOLUTE id = nullptr; if (SUCCEEDED(SHGetKnownFolderIDList(FOLDERID_ComputerFolder, 0, nullptr, &id))) SHGetFileInfoW((LPCWSTR)id, 0, &fi, sizeof fi, SHGFI_PIDL | SHGFI_SYSICONINDEX | SHGFI_SMALLICON); CoTaskMemFree(id); return fi.iIcon; }();
    if (path.empty()) return pc;
    wstring key = Lower(path);
    if (auto it = have.find(key); it != have.end() && (it->second >= 0 || !now)) return it->second < 0 ? plain : it->second;
    auto ask = [path] {
        SHFILEINFOW fi{};
        PIDLIST_ABSOLUTE id = nullptr;
        if (FAILED(SHParseDisplayName(path.c_str(), nullptr, &id, 0, nullptr))) return -1;
        bool ok = SHGetFileInfoW((LPCWSTR)id, 0, &fi, sizeof fi, SHGFI_PIDL | SHGFI_SYSICONINDEX | SHGFI_SMALLICON);
        CoTaskMemFree(id);
        return ok ? fi.iIcon : -1;
    };
    if (now && path.size() > 1 && path[1] == L':' && GetDriveTypeW(path.substr(0, 2).append(L"\\").c_str()) == DRIVE_FIXED) { int i = ask(); return have[key] = i < 0 ? plain : i; }
    have[key] = -1;
    propPool.add([ask, key] { int i = ask(); if (i >= 0) PostUI([key, i] { have[key] = i; InvalidateRect(wnd, nullptr, FALSE); }); });
    return plain;
}
HIMAGELIST SmallIcons() { static HIMAGELIST h = [] { IImageList* l = nullptr; SHGetImageList(SHIL_SMALL, IID_PPV_ARGS(&l)); return (HIMAGELIST)l; }(); return h; }
// ---------- drawing ----------
void Fill(HDC dc, const RECT& r, COLORREF c) { SetDCBrushColor(dc, c); FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH)); }
void Text(HDC dc, const wstring& s, RECT r, HFONT f, COLORREF c, UINT fl = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS) {
    if (HasEmoji(s) && EmojiText(dc, s, r, (float)(f == fSmall ? S(11) : S(12)), c, fl)) return;
    SelectObject(dc, f);
    SetTextColor(dc, c);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, s.c_str(), (int)s.size(), &r, fl | DT_NOPREFIX);
}
int TextW(HDC dc, const wstring& s, HFONT f) { SIZE z; SelectObject(dc, f); GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &z); return z.cx; }
void DrawBmp(HDC dc, const Thumb& t, int x, int y, BYTE alpha = 255) {
    HDC m = CreateCompatibleDC(dc);
    auto o = SelectObject(m, t.bmp);
    BLENDFUNCTION b{ AC_SRC_OVER, 0, alpha, AC_SRC_ALPHA };
    AlphaBlend(dc, x, y, t.w, t.h, m, 0, 0, t.w, t.h, b);
    SelectObject(m, o);
    DeleteDC(m);
}
void Frame(HDC dc, RECT r, COLORREF c) { SetDCBrushColor(dc, c); FrameRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH)); }
bool FolderCol(const Tab& t) { return !t.results.empty() || t.flat == Flat::Mixed || t.flat == Flat::Files; }  // where each item is; it always follows the name
struct ColPos { int idx, x, w; };
vector<int> ShownCols(const Tab& t) {  // in the order shown
    vector<int> r{ 0 };
    for (int i = 1; i < (int)cols.size(); i++) if (IsDrives(t) ? DriveCol(cols[i].id) : cols[i].id == C_FOLDER && FolderCol(t)) r.push_back(i);
    if (IsDrives(t)) return r;
    if (!t.show.empty()) for (auto& k : t.show) for (int i = 1; i < (int)cols.size(); i++) if (cols[i].key == k && cols[i].id != C_FOLDER && cols[i].id != C_FOLDERSIZE && !DriveCol(cols[i].id)) { r.push_back(i); break; }
    for (int i = 1; i < (int)cols.size(); i++) {
        const Column& c = cols[i];
        if (t.show.empty() && (c.id == C_DATE || c.id == C_TYPE || c.id == C_SIZE || (c.id >= C_ADDON && c.id < C_PROP)) && !(t.visits && c.id != C_DATE)) r.push_back(i);
    }
    return r;
}
vector<ColPos> ColLayout(const Tab& t) {
    vector<ColPos> r;
    int x = 0, total = 0, room = 0;
    auto shown = ShownCols(t);
    for (int i : shown) total += S(cols[i].w);
    for (auto& p : P) if (!p.tabs.empty() && &p.t() == &t) { RECT c; GetClientRect(p.list, &c); room = c.right - BarW(); }
    // In a narrow pane names shrink first, then types; columns that still don't fit wait until there is room.
    int over = room ? std::max(0, total - room) : 0;
    auto squeeze = [&](int w, int least) { int n = std::max(std::min(w, least), w - over); over -= w - n; return n; };
    std::map<int, int> ws;
    for (int i : shown) ws[i] = S(cols[i].w);
    for (int i : shown) if (cols[i].id == C_FOLDER) ws[i] = squeeze(ws[i], S(130));
    ws[0] = squeeze(ws[0], S(130));
    for (int i : shown) if (cols[i].id == C_TYPE) ws[i] = squeeze(ws[i], S(64));
    for (int i : shown) {
        if (i && over > 0 && x + ws[i] > room) break;
        r.push_back({ i, x, ws[i] });
        x += ws[i];
    }
    return r;
}
// Text for one cell. Slow values are fetched in the background and appear when ready.
wstring CellText(const Tab& t, const Entry& e, const wstring& full, int id, J* ask = nullptr) {
    if (DriveCol(id)) return DriveText(e, id);
    switch (id) {
    case C_NAME: return e.shown();
    case C_DATE: return FmtDate(e.mt);
    case C_CREATED: return FmtDate(e.ct);
    case C_TYPE: return TypeName(e);
    case C_ATTR: return AttrText(e.attr);
    case C_FOLDER: return t.flat == Flat::Off || !Under(e.dir, t.path) ? e.dir : e.dir.size() <= t.path.size() ? L"" : e.dir.substr(t.path.size() + (t.path.back() != L'\\'));  // seen from the folder on show
    case C_SIZE: if (!e.isDir()) return FmtSize(e.size); id = C_FOLDERSIZE; break;
    }
    Cell c;
    if (id == C_FOLDERSIZE && std::none_of(cols.begin(), cols.end(), [](const Column& k) { return k.id == C_FOLDERSIZE; })) return L"";
    wstring key = CellCache::Key(id, full, CellCache::Stamp(e));
    if (g_cells.get(key, c, true)) return c.text;
    if (id >= C_PROP) propPool.add([full, key, id, stop = t.stop] {
        if (*stop) { g_cells.drop(key); return; }
        Cell c = ReadProp(full, kProps[id - C_PROP].prop, *stop);
        if (*stop) g_cells.drop(key); else g_cells.put(key, c);
        PostUI([] { for (auto& p : P) InvalidateRect(p.list, nullptr, FALSE); });
    });
    else if (ask) { J j = ItemJ(t, e); j.set(L"col", id); ask->push(j); }
    return L"";
}
void AskAddons(J ask) {
    if (ask.a.empty() || !js) return;
    PostUI([ask] {
        if (!js) return;
        std::map<int, J> by;
        for (auto& x : ask.a) by[x[L"col"].i()].push(x);
        for (auto& b : by) for (auto k : vector<Column>(cols)) if (k.id == b.first && k.cb) { js->Call(k.cb, J::Array().push(b.second)); break; }
    });
}
double Brightness(COLORREF c) { return (GetRValue(c) * .3 + GetGValue(c) * .59 + GetBValue(c) * .11) / 255; }
COLORREF Readable(COLORREF c);
// The zoom pop-up: a frosted capsule at the bottom of the pane that shows the thumbnail size, then fades.
int ZoomPercent(int px) { return (px * 100 + ZOOM_BASE / 2) / ZOOM_BASE; }
int ZoomPx(int percent) { return (percent * ZOOM_BASE + 50) / 100; }
double ZoomFill(const Pane& p) { return (p.thumbPx - ZOOM_MIN) / (double)(ZOOM_MAX - ZOOM_MIN); }
RECT HudRect(Pane& p) {
    RECT r;
    GetClientRect(p.list, &r);
    int room = r.right - BarW(), w = std::min(S(236), room - S(32)), h = S(40), x = (room - w) / 2, y = r.bottom - S(28) - h;
    if (w < S(170)) { w = S(76); x = (room - w) / 2; }  // no room for the bar
    return y < HeadH() ? RECT{} : RECT{ x, y, x + w, y + h };
}
void PaintHud(Pane& p, HDC dc) {
    RECT r = HudRect(p);
    if (p.hud <= 0 || !p.t().thumbs || DriveTiles(p.t()) || !r.right) return;
    COLORREF tint = light ? C::bg : C::hot;
    Glass(dc, r, S(14), tint, Mix(tint, C::text, .2), p.hud, [&](HDC d) {
        wstring s = std::to_wstring(ZoomPercent(p.thumbPx)) + L"%";
        UINT mid = DT_CENTER | DT_VCENTER | DT_SINGLELINE;
        if (Width(r) < S(170)) { Text(d, s, r, fBold, C::text, mid); return; }
        Text(d, L"\uE91B", { r.left + S(12), r.top, r.left + S(30), r.bottom }, fGlyph, C::dim, mid);
        Text(d, L"\uE91B", { r.right - S(86), r.top, r.right - S(64), r.bottom }, fTool, C::dim, mid);
        Text(d, s, { r.right - S(64), r.top, r.right - S(16), r.bottom }, fBold, C::text, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        int n = S(6), y = (r.top + r.bottom - n) / 2;
        RECT bar{ r.left + S(38), y, r.right - S(94), y + n };
        Round(d, bar, n / 2, Mix(tint, C::text, .25));
        bar.right = bar.left + n + (int)((Width(bar) - n) * p.hudFill + .5);
        Round(d, bar, n / 2, C::accent);
    });
}
void StepHud(Pane& p) {
    BOOL moves = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &moves, 0);
    ULONGLONG now = GetTickCount64();
    double ms = (double)std::min<ULONGLONG>(now - p.hudAt, 33), to = ZoomFill(p);
    bool on = now < p.hudEnd;
    p.hudAt = now;
    p.hud = !moves ? on : std::clamp(p.hud + (on ? ms / 120 : -ms / 260), 0., 1.);
    p.hudFill += (to - p.hudFill) * std::min(1., ms / 50);
    if (!moves || fabs(to - p.hudFill) < .003) p.hudFill = to;
    RECT r = HudRect(p);
    InflateRect(&r, S(14), S(14));
    InvalidateRect(p.list, &r, FALSE);
    if (!on && p.hud <= 0) KillTimer(p.list, 1);
    else SetTimer(p.list, 1, on && p.hud >= 1 && p.hudFill == to ? std::max(15u, (UINT)(p.hudEnd - now)) : 15, nullptr);
}
int ZoomStep(int px, bool up) {  // the next multiple of 5%
    int at = ZoomPercent(px);
    return ZoomPx(up ? at / 5 * 5 + 5 : (at + 4) / 5 * 5 - 5);
}
void SetZoom(Pane& p, int px) {
    if (edMode == Ed::Rename) EndEdit(true);
    if (p.hud <= 0) p.hudFill = ZoomFill(p);
    p.thumbPx = std::clamp(px, ZOOM_MIN, ZOOM_MAX);
    p.hudEnd = GetTickCount64() + 1000;
    Arrange(p);
    StepHud(p);
}
bool IsGlyph(const wstring& s) { return !s.empty() && s[0] >= 0xE700 && s[0] < 0xF900; }
void DriveBar(HDC dc, const RECT& r, const DriveFacts& f) {
    Round(dc, r, S(4), C::line);
    int n = std::max(S(8), (int)(Width(r) * DriveUsed(f)));
    Round(dc, { r.left, r.top, r.left + n, r.bottom }, S(4), DriveUsed(f) > .9 ? C::warn : C::accent);
}
void PaintList(Pane& p, HDC dc, RECT rc) {
    Tab& t = p.t();
    bool active = &p == &A();
    Fill(dc, rc, C::bg);
    int hh = HeadH(), full_w = rc.right;
    rc.right -= BarW();
    auto cl = ColLayout(t);
    J ask = J::Array();
    SetViewportOrgEx(dc, 0, hh, nullptr);
    IntersectClipRect(dc, 0, 0, rc.right, rc.bottom - hh);
    int page = rc.bottom - hh, h = ItemH(t);
    for (auto& g : t.heads) {
        int y = g.y - t.scroll;
        if (y > page || y + S(30) < 0) continue;
        wstring s = t.groupNames[g.group] + L"  (" + std::to_wstring(g.count) + L")";
        RECT a{ S(6), y, S(24), y + S(30) }, b{ S(24), y, rc.right - S(8), y + S(30) };
        Text(dc, t.closed.count(t.groupNames[g.group]) ? L"\uE76C" : L"\uE70D", a, fGlyph, C::accent);
        Text(dc, s, b, fBold, C::text);
        int x = b.left + TextW(dc, s, fBold) + S(12);
        Fill(dc, { x, y + S(15), rc.right - S(12), y + S(15) + 1 }, C::line);
    }
    int first = (int)(std::lower_bound(t.pos.begin(), t.pos.end(), t.scroll - h, [](const POINT& q, int y) { return q.y < y; }) - t.pos.begin());
    for (int v = first; v < (int)t.vis.size() && t.pos[v].y - t.scroll < page; v++) {
        Entry& e = t.items[t.vis[v]];
        wstring full = Full(t, e);
        int x = t.pos[v].x, y = t.pos[v].y - t.scroll;
        COLORREF nameC = (e.attr & FILE_ATTRIBUTE_HIDDEN) ? C::dim : C::text;
        const Mark* mk = nullptr;
        if (!marks.empty()) if (auto it = marks.find(Lower(full)); it != marks.end()) mk = &it->second;
        if (!mk) for (auto& r : markRules) if (PathMatchSpecExW(e.name.c_str(), r.pattern.c_str(), PMSF_MULTIPLE) == S_OK) { mk = &r.mark; break; }
        if (mk && mk->color != CLR_INVALID) nameC = Readable(mk->color);
        auto badge = [&](RECT r) { if (mk && !mk->icon.empty()) Text(dc, mk->icon, r, IsGlyph(mk->icon) ? fGlyph : fUi, C::accent, DT_CENTER | DT_VCENTER | DT_SINGLELINE); };
        auto arrow = [&] {
            if (!e.isDir() || !Expands(t)) return;
            RECT a = ArrowRect(t, v);
            OffsetRect(&a, 0, -t.scroll);
            Text(dc, e.open ? L"\uE70D" : L"\uE76C", a, fGlyph, e.open || v == p.hot ? C::accent : C::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        };
        auto tick = [&] {
            if (!checks) return;
            RECT c = CheckRect(t, v);
            OffsetRect(&c, 0, -t.scroll);
            Round(dc, c, S(3), e.sel ? C::accent : C::field, e.sel ? C::accent : C::dim);
            if (e.sel) Text(dc, L"\uE73E", c, fGlyph, C::bg, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        };
        if (DriveTiles(t)) {
            RECT c{ x + S(3), y + S(3), x + ItemW(t) - S(3), y + h - S(3) };
            bool lit = e.sel || v == p.drop, foc = v == t.focus && active;
            if (lit || v == p.hot || foc) Round(dc, c, S(6), lit ? C::sel : v == p.hot ? C::hot : C::bg, foc || v == p.drop ? C::accent : CLR_INVALID);
            if (Thumb* th = GetThumb(full, e, S(48))) DrawBmp(dc, *th, x + S(10) + (S(48) - th->w) / 2, y + (h - th->h) / 2);
            else ImageList_Draw(SmallIcons(), IconFor(full, e), dc, x + S(26), y + (h - S(16)) / 2, ILD_TRANSPARENT);
            const DriveFacts& f = FactsOf(e);
            RECT n{ x + S(68), y + S(10), c.right - S(8), y + S(28) };
            Text(dc, e.shown(), n, fUi, f.away ? C::dim : C::text);
            if (f.total) { DriveBar(dc, { n.left, y + S(32), n.right, y + S(42) }, f); Text(dc, FmtSize(f.free) + L" free of " + FmtSize(f.total), { n.left, y + S(46), n.right, y + S(62) }, fSmall, C::dim); }
            else Text(dc, DriveText(e, C_DTYPE), { n.left, y + S(30), n.right, y + S(46) }, fSmall, C::dim);
        } else if (t.thumbs) {
            RECT c{ x + S(3), y + S(3), x + ItemW(t) - S(3), y + h - S(3) };
            bool lit = e.sel || v == p.drop, foc = v == t.focus && active;
            if (lit || v == p.hot || foc) Round(dc, c, S(6), lit ? C::sel : v == p.hot ? C::hot : C::bg, foc || v == p.drop ? C::accent : CLR_INVALID);
            int px = S(p.thumbPx);
            if (Thumb* th = GetThumb(full, e, px)) DrawBmp(dc, *th, x + (ItemW(t) - th->w) / 2, y + S(8) + (px - th->h) / 2, e.attr & FILE_ATTRIBUTE_HIDDEN ? 150 : 255);
            else ImageList_Draw(SmallIcons(), IconFor(full, e), dc, x + (ItemW(t) - S(16)) / 2, y + S(8) + (px - S(16)) / 2, ILD_TRANSPARENT);
            // the name takes one or two lines and the details follow straight after it
            RECT n{ x + S(7), y + S(12) + px, x + ItemW(t) - S(7), y + S(42) + px }, m{ 0, 0, Width(n), 0 };
            SelectObject(dc, fSmall);
            DrawTextW(dc, e.shown().c_str(), -1, &m, DT_CALCRECT | DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX);
            if (edMode != Ed::Rename || edPane != &p - P || edTarget != full) Text(dc, e.shown(), n, fSmall, nameC, DT_CENTER | DT_WORDBREAK | DT_EDITCONTROL | DT_END_ELLIPSIS);
            RECT d{ n.left, n.top + std::min<int>(m.bottom, Height(n)) + S(1), n.right, 0 };
            d.bottom = d.top + S(14);
            wstring second = FolderCol(t) ? CellText(t, e, full, C_FOLDER) : FmtDate(e.mt);
            if (!second.empty()) { Text(dc, second, d, fSmall, C::dim, DT_CENTER | DT_SINGLELINE | (FolderCol(t) ? DT_PATH_ELLIPSIS : 0)); OffsetRect(&d, 0, S(14)); }
            Text(dc, CellText(t, e, full, C_SIZE, &ask), d, fSmall, C::dim, DT_CENTER | DT_SINGLELINE);
            badge({ c.right - S(24), c.top + S(2), c.right - S(2), c.top + S(24) });
            arrow();
            tick();
        } else if (t.compact) {
            RECT c{ x + S(2), y, x + ItemW(t) - S(2), y + h };
            bool lit = e.sel || v == p.drop, foc = v == t.focus && active;
            if (lit || v == p.hot || foc) Round(dc, c, S(4), lit ? C::sel : v == p.hot ? C::hot : CLR_INVALID, foc || v == p.drop ? C::accent : CLR_INVALID);
            int l = c.left + S(4) + (checks ? S(20) : 0) + (Expands(t) ? S(14) : 0) + e.depth * S(10);
            ImageList_Draw(SmallIcons(), IconFor(full, e), dc, l, y + (h - S(16)) / 2, ILD_TRANSPARENT);
            Text(dc, e.shown(), { l + S(22), y, c.right - (mk && !mk->icon.empty() ? S(24) : S(6)), y + h }, fUi, nameC);
            badge({ c.right - S(24), y, c.right - S(2), y + h });
            arrow();
            tick();
        } else {
            int right = cl.empty() ? rc.right : cl.back().x + cl.back().w;
            RECT row{ 0, y, right, y + h };
            if (v & 1) Fill(dc, { 0, y, rc.right, y + h }, C::stripe);
            if (gridLines) { Fill(dc, { 0, y + h - 1, rc.right, y + h }, Mix(C::bg, C::line, .6)); for (auto& c : cl) Fill(dc, { c.x + c.w - 1, y, c.x + c.w, y + h }, Mix(C::bg, C::line, .6)); }
            row.right = std::min<int>(row.right, rc.right);
            InflateRect(&row, -S(2), 0);
            bool lit = e.sel || v == p.drop, foc = v == t.focus && active;
            if (lit || v == p.hot || foc) Round(dc, row, S(4), lit ? C::sel : v == p.hot ? C::hot : CLR_INVALID, foc || v == p.drop ? C::accent : CLR_INVALID);
            for (auto& c : cl) {
                Column& k = cols[c.idx];
                RECT q{ c.x + S(6), y, c.x + c.w - S(6), y + h };
                UINT fl = (k.right ? DT_RIGHT : DT_LEFT) | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS;
                if (k.id == 0) {
                    q.left = c.x + S(4) + e.depth * S(16);
                    arrow();
                    tick();
                    q.left = c.x + NameX(e);
                    Thumb* th = t.pics ? GetThumb(full, e, S(48)) : nullptr;
                    if (th) DrawBmp(dc, *th, q.left + (S(58) - th->w) / 2, y + (h - th->h) / 2, e.attr & FILE_ATTRIBUTE_HIDDEN ? 150 : 255);
                    else ImageList_Draw(SmallIcons(), IconFor(full, e), dc, q.left + (t.pics ? S(21) : 0), y + (h - S(16)) / 2, ILD_TRANSPARENT);
                    q.left += IconW(t);
                    if (mk && !mk->icon.empty()) { q.right -= S(20); badge({ q.right, y, q.right + S(20), y + h }); }
                    Text(dc, e.shown(), q, fUi, nameC, fl);
                } else if (k.id == C_DFULL) {
                    const DriveFacts& f = FactsOf(e);
                    if (f.total) { DriveBar(dc, { q.left, y + S(7), q.right - S(34), y + h - S(7) }, f); Text(dc, DriveText(e, C_DFULL), q, fSmall, DriveUsed(f) > .9 ? C::warn : C::dim, DT_RIGHT | DT_VCENTER | DT_SINGLELINE); }
                } else if (k.key == L"System.Rating") Text(dc, wstring(std::clamp(_wtoi(CellText(t, e, full, k.id).c_str()), 0, 5), L'\uE735'), q, fGlyph, C::accent);
                else Text(dc, CellText(t, e, full, k.id, &ask), q, fUi, C::dim, fl | (k.id == C_FOLDER ? DT_PATH_ELLIPSIS : 0));
            }
        }
    }
    if (t.vis.empty() && !t.loading) {
        RECT m{ S(20), S(30), rc.right - S(20), S(80) };
        Text(dc, !t.error.empty() ? t.error : !t.filter.empty() ? L"Nothing here matches \"" + t.filter + L"\"" : t.bin ? L"The Recycle Bin is empty" : !t.results.empty() ? L"No results" : L"This folder is empty", m, fUi, t.error.empty() ? C::dim : C::warn, DT_CENTER | DT_WORDBREAK);
    } else if (t.loading && t.vis.empty()) Text(dc, t.flat == Flat::Off ? L"Reading\u2026" : L"Reading every folder\u2026  Esc stops", { 0, S(30), rc.right, S(60) }, fUi, C::dim, DT_CENTER | DT_SINGLELINE);
    if (p.band) {
        RECT b{ std::min(p.down.x, p.bandEnd.x), std::min(p.down.y, p.bandEnd.y) - t.scroll, std::max(p.down.x, p.bandEnd.x), std::max(p.down.y, p.bandEnd.y) - t.scroll };
        Frame(dc, b, C::accent);
    }
    SelectClipRgn(dc, nullptr);
    SetViewportOrgEx(dc, 0, 0, nullptr);
    // scroll handle, wider under the mouse
    RECT th = ScrollThumb(p);
    if (th.right) {
        bool fat = p.barHot || p.barGrab >= 0;
        int in = fat ? S(2) : S(4);
        Round(dc, { th.left + in, th.top + S(2), th.right - in, th.bottom - S(2) }, S(4), p.barGrab >= 0 ? C::accent : fat ? C::dim : C::thumb);
    }
    Fill(dc, { 0, 0, full_w, hh }, C::bar);
    for (auto& c : cl) {
        Column& k = cols[c.idx];
        if (c.idx == p.hotCol) Fill(dc, { c.x, 0, c.x + c.w, hh }, C::hot);
        bool on = k.id == t.sort;
        RECT q{ c.x + S(6), 0, c.x + c.w - S(6), hh };
        for (size_t i = 0; i < t.then.size(); i++) if (t.then[i].first == k.id && !on) { Text(dc, t.then[i].second ? L"\uE70D" : L"\uE70E", q, fTiny, C::dim, (k.right ? DT_LEFT : DT_RIGHT) | DT_VCENTER | DT_SINGLELINE); if (!k.right) q.right -= S(14); }
        if (on) { Text(dc, t.desc ? L"\uE70D" : L"\uE70E", q, fTiny, C::accent, (k.right ? DT_LEFT : DT_RIGHT) | DT_VCENTER | DT_SINGLELINE); if (!k.right) q.right -= S(14); }
        Text(dc, t.visits && k.id == C_DATE ? L"Visited" : t.bin && k.id == C_DATE ? L"Deleted" : t.bin && k.id == C_FOLDER ? L"Was in" : k.title, q, fUi, on || c.idx == p.hotCol ? C::text : C::dim, (k.right ? DT_RIGHT : DT_LEFT) | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        Fill(dc, { c.x + c.w - 1, S(4), c.x + c.w, hh - S(4) }, C::line);
    }
    if (p.headMove) for (auto& c : cl) if (c.idx && p.headX >= c.x && p.headX < c.x + c.w) { int at = p.headX < c.x + c.w / 2 ? c.x : c.x + c.w; Fill(dc, { at - S(1), 0, at + S(1), hh }, C::accent); }
    PaintHud(p, dc);
    AskAddons(ask);  // only rows actually drawn are asked about
}
#include "pictures.h"
// What the entries of the built-in menus do.
const std::map<int, const wchar_t*> kMenuActs{ { 1, L"details" }, { 2, L"thumbs-on" }, { 4, L"hidden" }, { 5, L"dual" }, { 6, L"tree" }, { 7, L"detail" }, { 8, L"output" }, { 53, L"bottom" }, { 30, L"newfolder" }, { 31, L"rename" }, { 32, L"copy-other" }, { 33, L"move-other" },
    { 34, L"undo" }, { 35, L"new-addon" }, { 36, L"addons" }, { 37, L"reload" }, { 40, L"all" }, { 41, L"invert" }, { 42, L"properties" }, { 43, L"newtab" }, { 44, L"reopen" }, { 3, L"pics" }, { 9, L"list" }, { 11, L"checks" }, { 12, L"grid" }, { 13, L"view-default" }, { 14, L"view-reset" }, { 45, L"undo-list" }, { 47, L"customize" }, { 46, L"history" }, { 50, L"keys" }, { 51, L"guide" }, { 52, L"restart" }, { 54, L"quit" } };
// Gives menu entries their icons. Windows' own entries keep theirs.
void Decorate(HMENU m, bool top = true) {
    static const std::map<UINT, wchar_t> icon{ { 1, 0xE8FD }, { 2, 0xE8B9 }, { 4, 0xE7B3 }, { 5, 0xE89A }, { 6, 0xE838 }, { 7, 0xE946 }, { 8, 0xE756 }, { 3, 0xE8FD }, { 9, 0xE8A9 }, { 10, 0xE7B8 }, { 11, 0xE73A }, { 12, 0xE80A }, { 45, 0xE81C }, { 46, 0xE81C }, { 47, 0xE771 }, { 38, 0xE713 }, { 20, 0xE838 }, { 21, 0xE8FD }, { 22, 0xE7C3 }, { 23, 0xE711 }, { 30, 0xE8F4 }, { 31, 0xE8AC }, { 32, 0xE8C8 }, { 33, 0xE8DE }, { 34, 0xE7A7 },
        { 35, 0xE710 }, { 36, 0xE838 }, { 37, 0xE72C }, { 40, 0xE8B3 }, { 41, 0xE895 }, { 42, 0xE90F }, { 43, 0xE710 }, { 44, 0xE81C }, { 50, 0xE765 }, { 51, 0xE943 }, { 52, 0xE777 }, { 54, 0xE7E8 }, { 900, 0xE8F4 }, { 901, 0xE77F }, { 902, 0xE72C }, { 903, 0xE8AC },
        { 1990, 0xE777 }, { 1991, 0xE9A6 }, { 3990, 0xE74A }, { 3991, 0xE74B }, { 5999, 0xE711 } };
    int n = GetMenuItemCount(m);
    for (int i = 0; i < n; i++) {
        wchar_t text[128]{};
        MENUITEMINFOW mi{ sizeof mi, MIIM_ID | MIIM_SUBMENU | MIIM_FTYPE | MIIM_BITMAP | MIIM_STRING };
        mi.dwTypeData = text;
        mi.cch = 128;
        if (!GetMenuItemInfoW(m, i, TRUE, &mi) || (mi.fType & MFT_SEPARATOR) || mi.hbmpItem) continue;
        wchar_t g = 0;
        wstring name = wstring(text).substr(0, wstring(text).find(L'\t'));
        HBITMAP own = nullptr;
        if (mi.hSubMenu) {
            static const std::map<wstring, wchar_t> subs{ { L"Sort by", 0xE8CB }, { L"Group by", 0xF168 }, { L"Addons", 0xEA86 }, { L"Find", 0xE721 }, { L"Rename", 0xE8AC }, { L"Files", 0xE8A5 }, { L"Details and labels", 0xE8EC }, { L"Pictures and media", 0xE91B }, { L"Archives", 0xF012 }, { L"Windows", 0xE770 }, { L"Panes and tabs", 0xE89F }, { L"Thumbnail size", 0xE740 }, { L"Select", 0xE8B3 }, { L"Archive", 0xF012 }, { L"Copy as text", 0xE8C8 }, { L"Label", 0xE8EC }, { L"Link in the other pane", 0xE71B }, { L"Dates", 0xE787 }, { L"General", 0xE946 }, { L"Video", 0xE714 }, { L"Audio", 0xE8D6 }, { L"Pictures", 0xE91B }, { L"Documents", 0xE8A5 }, { L"Programs", 0xE71D }, { L"Checksums", 0xE928 }, { L"Shelf", 0xE8F1 }, { L"Toolbars", 0xE90E } };
            auto it = subs.find(text);
            if (it == subs.end() && !MenuPicture(name)) continue;
            if (it != subs.end()) g = it->second;
            Decorate(mi.hSubMenu, false);
        } else if (auto it = icon.find(mi.wID); it != icon.end()) { g = it->second; if (auto a = kMenuActs.find(mi.wID); a != kMenuActs.end()) own = MenuPicture(a->second); }
        else if (mi.wID >= 500 && mi.wID < 900 && top) g = !wcsncmp(text, L"Settings", 8) ? 0xE713 : 0xEA86;
        if (!own) own = MenuPicture(name);
        if (!g && !own) continue;
        MENUITEMINFOW up{ sizeof up, MIIM_BITMAP };
        up.hbmpItem = own ? own : GlyphBitmap(g, fGlyph, S(18), C::accent);
        SetMenuItemInfoW(m, i, TRUE, &up);
    }
}
// The same for menus whose entries are numbered freely: icons go by what an entry says.
void DecorateByName(HMENU m) {
    static const std::map<wstring, wchar_t> icon{ { L"New tab to the right", 0xE710 }, { L"Open the folder above in a new tab", 0xE74A }, { L"Remove from group", 0xE711 }, { L"Move tab to new window", 0xE8A7 }, { L"Add tab to new split view", 0xE89F }, { L"Restore", 0xE7A7 }, { L"Delete permanently\u2026", 0xE711 }, { L"Empty the Recycle Bin\u2026", 0xE74D }, { L"Refresh", 0xE72C }, { L"Bookmark this folder", 0xE734 }, { L"Name this tab\u2026", 0xE8AC }, { L"Color", 0xE790 }, { L"Reopen closed tab", 0xE81C },
        { L"Name this group\u2026", 0xE8AC }, { L"New tab in the group", 0xE710 }, { L"Move the group to the other pane", 0xE8DE }, { L"Save the group to the bookmarks bar", 0xE734 }, { L"Ungroup", 0xE7A7 }, { L"Close the group", 0xE711 }, { L"Close tab", 0xE711 },
        { L"Open", 0xE8E5 }, { L"Open in a new tab", 0xE8A7 }, { L"Open in the other pane", 0xE89F }, { L"Folders inside", 0xE8B7 }, { L"Show in its folder", 0xE838 }, { L"Rename the button\u2026", 0xE8AC }, { L"Change where it goes\u2026", 0xE70F }, { L"Change the program\u2026", 0xE70F }, { L"Remove from the toolbar", 0xE74D }, { L"New drop-down button\u2026", 0xE8B7 }, { L"New program button\u2026", 0xE768 }, { L"Customize\u2026", 0xE771 }, { L"Copy the path", 0xE8C8 }, { L"Properties", 0xE90F },
        { L"New tab", 0xE710 }, { L"This PC in a new tab", 0xE977 }, { L"Drives", 0xEDA2 }, { L"Paste into it", 0xE77F }, { L"New shell", 0xE756 }, { L"New shell here", 0xE756 }, { L"Command Prompt", 0xE756 }, { L"Eject", 0xF847 }, { L"Clean up this drive\u2026", 0xE74D }, { L"Run as administrator", 0xEA18 }, { L"Run", 0xE768 }, { L"Rename", 0xE8AC }, { L"Type a path", 0xE8AC },
        { L"Copy", 0xE8C8 }, { L"Copy the name", 0xE8C8 }, { L"Copy this text", 0xE8C8 }, { L"Copy this message", 0xE8C8 }, { L"Copy the tag", 0xE8C8 }, { L"Copy the message", 0xE8C8 }, { L"Select all", 0xE8B3 }, { L"Delete", 0xE74D }, { L"Clear the filter", 0xE711 }, { L"Clear the whole history\u2026", 0xE74D }, { L"Restore everything\u2026", 0xE7A7 }, { L"Open the folder it was in", 0xE838 },
        { L"Swap the two panes", 0xE8AB }, { L"Close", 0xE711 }, { L"Dismiss", 0xE711 }, { L"Choose a picture\u2026", 0xE8B9 }, { L"Paste a picture", 0xE77F }, { L"Save the cover as a file", 0xE74E }, { L"Remove the cover", 0xE74D }, { L"Remove this tag", 0xE74D }, { L"Update and restart", 0xE777 }, { L"Quit Tandem", 0xE7E8 }, { L"About this PC", 0xE946 }, { L"Edit details", 0xE70F } };
    for (int i = 0, n = GetMenuItemCount(m); i < n; i++) {
        wchar_t text[256]{};
        MENUITEMINFOW mi{ sizeof mi, MIIM_FTYPE | MIIM_BITMAP | MIIM_STRING };
        mi.dwTypeData = text;
        mi.cch = 256;
        if (!GetMenuItemInfoW(m, i, TRUE, &mi) || (mi.fType & MFT_SEPARATOR) || mi.hbmpItem) continue;
        wstring s = text;
        s = s.substr(0, s.find(L'\t'));
        wchar_t g = s.find(L"to new window") != wstring::npos ? 0xE8A7 : s.find(L"split view") != wstring::npos ? 0xE89F : s.rfind(L"Add ", 0) == 0 ? 0xF168 : s.rfind(L"Move ", 0) == 0 ? 0xE8DE : 0;
        if (auto it = icon.find(s); it != icon.end()) g = it->second;
        HBITMAP own = MenuPicture(s);
        if (!g && !own) continue;
        MENUITEMINFOW up{ sizeof up, MIIM_BITMAP };
        up.hbmpItem = own ? own : GlyphBitmap(g, fGlyph, S(18), C::accent);
        SetMenuItemInfoW(m, i, TRUE, &up);
    }
}
// Windows' fade-in can lose a menu's first painting, which leaves it blank until the mouse passes over. So menus don't fade, and each is painted once more when it has opened.
#include "menu.h"
int ShowMenu(HMENU m, POINT at, bool byName = false, const std::map<UINT, wstring>* places = nullptr) { if (byName) DecorateByName(m); else Decorate(m); return places ? TrackPlaces(m, at, *places) : Track(m, at, TPM_RIGHTBUTTON); }
void AddZone(RECT r, wstring tip, std::function<void(bool)> click, std::function<void(POINT)> menu = nullptr, std::function<void()> middle = nullptr, bool hold = false) {
    zones.push_back({ r, std::move(tip), std::move(click), std::move(menu), std::move(middle), hold });
}
void Do(const wstring& name);
bool SavePng(HBITMAP b, const wstring& file);
void ApplySettings();
int(WINAPI* setAppMode)(int) = nullptr;
void(WINAPI* flushMenus)() = nullptr;
void StartEdit(Ed mode, int pane, RECT r, const wstring& text, const wstring& target = L"");
void Popup(const wchar_t* which, POINT at);
void OpenSearchMenu();
void Layout();
wstring StatusExtra(Pane& p) {
    wstring s;
    if (js && !js->busy()) for (int c : statusCbs) {
        wstring x = js->Call(c, J::Array().push(p.t().path)).str();
        if (!x.empty()) s += (s.empty() ? L"" : L"   ") + x;
    }
    return s;
}
std::map<wstring, std::pair<ULONGLONG, wstring>> statusCache;

// Toolbar pictures are drawn from lines so they are the app's own.
void Picture(HDC dc, int kind, int x, int y, COLORREF c) {
    int s = S(16);
    RECT o{ x, y + S(1), x + s, y + S(15) };
    if (kind == 2) {  // folder
        Round(dc, { x, y + S(2), x + S(8), y + S(8) }, S(2), C::accent);
        Round(dc, { x, y + S(4), x + s, y + S(14) }, S(2), C::accent);
        Fill(dc, { x + S(2), y + S(6), x + s - S(2), y + S(7) }, C::bar);
        return;
    }
    Frame(dc, o, c);
    if (kind == 0) Fill(dc, { x + s / 2, o.top, x + s / 2 + S(1), o.bottom }, c), Fill(dc, { x + S(3), y + S(4), x + s / 2 - S(2), y + S(6) }, C::accent), Fill(dc, { x + s / 2 + S(3), y + S(4), x + s - S(3), y + S(6) }, C::accent);
    else for (int i = 0; i < 3; i++) Fill(dc, { x + S(3), y + S(4 + i * 4), x + S(5), y + S(6 + i * 4) }, C::accent), Fill(dc, { x + S(7), y + S(4 + i * 4), x + s - S(3), y + S(5 + i * 4) }, c);
}
void TabMenu(int pi, int k, POINT q);
void HistoryMenu(Pane& p, bool fwd, POINT q);
void FolderMenu(Pane& p, const wstring& dir, POINT q);
wstring QuickTitle();
bool Hot(const RECT& r) { POINT q; GetCursorPos(&q); ScreenToClient(wnd, &q); return !testMode && hotZone >= 0 && PtInRect(&r, q); }
template <class F> void Buffered(HWND h, HDC dc, F f) {
    RECT r;
    GetClientRect(h, &r);
    if (r.right < 1 || r.bottom < 1) return;
    HDC m = CreateCompatibleDC(dc);
    HBITMAP b = CreateCompatibleBitmap(dc, r.right, r.bottom);
    auto o = SelectObject(m, b);
    f(m, r);
    BitBlt(dc, 0, 0, r.right, r.bottom, m, 0, 0, SRCCOPY);
    SelectObject(m, o);
    DeleteObject(b);
    DeleteDC(m);
}
#include "bottom.h"
#include "console.h"
void PaintBars(HDC dc, RECT rc);
void PaintBarDrag(HDC dc, RECT rc);
void PaintStrip(HDC dc, int pi);
void PlacesMenu(Pane& p, POINT at);
void PathMenu(int pi, POINT q);
void StatusMenu(int pi, const wstring& says, POINT q);
void ToastMenu(POINT q);
void SplitMenu(POINT q);
int BarsH();
void PaintMain(HDC dc, RECT rc) {
    zones.clear();
    static wstring caption;
    wstring want = Title(A().t()) + L" - Tandem";
    if (want != caption) { caption = want; PostUI([want] { SetWindowTextW(wnd, want.c_str()); }); }
    Fill(dc, rc, C::bg);
    auto isHot = Hot;
    PaintBars(dc, rc);
    for (int i = 0; i < (dual ? 2 : 1); i++) {
        int pi = dual ? i : act;
        Pane& p = P[pi];
        Tab& t = p.t();
        bool on = pi == act;
        PaintStrip(dc, pi);
        // path row
        Fill(dc, p.pathR, C::field);
        int px = p.pathR.left + S(2);
        auto mini = [&](const wchar_t* g, const wstring& tip, bool ok, std::function<void(bool)> f, int at = -1, std::function<void(POINT)> menu = nullptr, std::function<void(POINT)> right = nullptr) {  // "menu" also opens when the button is held
            int l = at >= 0 ? at : px;
            RECT r{ l, p.pathR.top + S(2), l + S(26), p.pathR.bottom - S(2) };
            if (ok && isHot(r)) Round(dc, r, S(4), C::hot);
            Text(dc, g, r, fGlyph, ok ? C::text : C::line, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            if (ok) AddZone(r, tip, f, menu ? menu : right, nullptr, (bool)menu);
            if (at < 0) px += S(27);
        };
        mini(L"\uE72B", L"Back (Alt+Left). Hold or right-click for the list.", !t.back.empty(), [pi](bool) { Back(P[pi]); }, -1, [pi](POINT q) { HistoryMenu(P[pi], false, q); });
        mini(L"\uE72A", L"Forward (Alt+Right). Hold or right-click for the list.", !t.fwd.empty(), [pi](bool) { Back(P[pi], true); }, -1, [pi](POINT q) { HistoryMenu(P[pi], true, q); });
        mini(L"\uE74A", L"Up (Backspace)", !t.path.empty(), [pi](bool) { Go(P[pi], Parent(P[pi].t().path)); }, -1, nullptr, [pi](POINT q) { PlaceMenu(pi, Parent(P[pi].t().path), q); });
        mini(L"\uE72C", L"Refresh (F5)", true, [pi](bool) { Load(P[pi], P[pi].t()); }, -1, nullptr, [pi](POINT q) { PathMenu(pi, q); });
        int rx = p.pathR.right - S(29);
        mini(L"\uE711", L"Close this pane", dual, [pi](bool) { act = 1 - pi; Do(L"dual"); }, rx, nullptr, SplitMenu);
        mini(L"\uE8AB", L"Swap the two panes", dual, [](bool) { Do(L"swap"); }, rx - S(27), nullptr, SplitMenu);
        mini(L"\uE8C8", L"Open this folder in the other pane", dual, [pi](bool) { Go(P[1 - pi], P[pi].t().path); }, rx - S(54), nullptr, SplitMenu);
        RECT box{ px + S(4), p.pathR.top + S(3), rx - S(59), p.pathR.bottom - S(3) }, places{ box.right - S(24), box.top + 1, box.right - 1, box.bottom - 1 };
        Round(dc, box, S(5), on ? C::bg : C::field, edMode == Ed::Path && edPane == pi ? C::accent : isHot(box) ? C::dim : C::line);
        if (t.results.empty()) ImageList_Draw(SmallIcons(), PathIcon(t.path), dc, box.left + S(6), box.top + (Height(box) - S(16)) / 2, ILD_TRANSPARENT);
        else Text(dc, t.visits ? L"\uE81C" : t.bin ? L"\uE74D" : L"\uE721", { box.left + S(6), box.top, box.left + S(26), box.bottom }, fGlyph, C::accent);
        RECT crumbs{ box.left + S(26), box.top + 1, box.right - S(26), box.bottom - 1 };
        if (isHot(places)) Round(dc, places, S(4), C::hot);
        Text(dc, L"\uE70D", places, fTiny, C::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddZone(places, L"Recent folders, drives and the history", [pi, box](bool) { act = pi; POINT q{ box.left, box.bottom }; ClientToScreen(wnd, &q); PlacesMenu(P[pi], q); }, [pi](POINT q) { act = pi; PlacesMenu(P[pi], q); });
        if (t.flat != Flat::Off) {  // says so, and turns it off
            const wchar_t* s = t.flat == Flat::Mixed ? L"Flat, one list" : t.flat == Flat::Files ? L"Flat, files only" : L"Flat view";
            RECT chip{ crumbs.right - TextW(dc, s, fSmall) - S(32), box.top + S(3), crumbs.right, box.bottom - S(3) }, x{ chip.right - S(20), chip.top, chip.right, chip.bottom };
            Round(dc, chip, S(4), C::sel);
            Text(dc, s, { chip.left + S(8), chip.top, chip.right - S(20), chip.bottom }, fSmall, C::hotText);
            Text(dc, L"\uE8BB", x, fTiny, isHot(x) ? C::text : C::hotText, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            auto menu = [pi](POINT q) { act = pi; Popup(L"flat", q); };
            AddZone(chip, L"This lists everything inside the folder and its subfolders. Click to choose how.", [menu, chip](bool) { POINT q{ chip.left, chip.bottom }; ClientToScreen(wnd, &q); menu(q); }, menu);
            AddZone(x, L"Back to the normal list (Ctrl+B)", [pi](bool) { SetFlat(P[pi], Flat::Off); }, menu);
            crumbs.right = chip.left - S(6);
        }
        AddZone({ box.left + S(3), box.top, box.left + S(25), box.bottom }, L"Drag this onto a toolbar, a folder or another program", [pi](bool) { act = pi; Do(L"path"); }, [pi](POINT q) { PathMenu(pi, q); });
        AddZone(crumbs, L"Click to type a path (Alt+D)", [pi](bool) { act = pi; Do(L"path"); }, [pi](POINT q) { PathMenu(pi, q); });
        if (!(edMode == Ed::Path && edPane == pi)) {
            vector<std::pair<wstring, wstring>> seg;
            if (!t.results.empty()) seg.push_back({ t.results, t.path });
            else {
                for (wstring d = t.path; !d.empty(); d = Parent(d)) seg.push_back({ d.size() <= 3 ? d.substr(0, 2) : Leaf(d), d });
                seg.push_back({ L"This PC", L"" });
                std::reverse(seg.begin(), seg.end());
            }
            size_t real = seg.size();  // what follows is where you were further down, kept within reach
            if (t.results.empty() && Under(t.deep, t.path)) {
                vector<std::pair<wstring, wstring>> down;
                for (wstring d = t.deep; !d.empty() && !SameText(d, t.path); d = Parent(d)) down.insert(down.begin(), { d.size() <= 3 ? d.substr(0, 2) : Leaf(d), d });
                int used = 0;
                for (auto& s : seg) used += TextW(dc, s.first, fUi) + S(22);
                for (auto& s : down) { used += TextW(dc, s.first, fItalic) + S(22); if (used > Width(crumbs)) break; seg.push_back(s); }
            }
            int total = 0;
            size_t from = seg.size();
            while (from > 0 && total + TextW(dc, seg[from - 1].first, fUi) + S(22) <= Width(crumbs)) total += TextW(dc, seg[--from].first, fUi) + S(22);
            if (from == seg.size()) from--;
            int cx = crumbs.left;
            for (size_t k = from; k < seg.size(); k++) {
                bool ghost = k >= real;
                int w = TextW(dc, seg[k].first, ghost ? fItalic : fUi) + S(8);
                RECT r{ cx, crumbs.top, std::min<int>(cx + w, crumbs.right), crumbs.bottom };
                if (isHot(r)) Round(dc, r, S(4), C::hot);
                Text(dc, seg[k].first, { r.left + S(4), r.top, r.right, r.bottom }, ghost ? fItalic : fUi, ghost ? isHot(r) ? C::dim : Mix(C::field, C::dim, .65) : on ? C::text : C::dim);
                AddZone(r, seg[k].second, [pi, d = seg[k].second, res = !t.results.empty()](bool ctrl) { act = pi; if (res) return; if (ctrl) NewTab(P[pi], d, false); else Go(P[pi], d); }, [pi, d = seg[k].second, res = !t.results.empty()](POINT q) { if (res) PathMenu(pi, q); else PlaceMenu(pi, d, q); }, [pi, d = seg[k].second] { NewTab(P[pi], d, false); });
                zones.back().drop = seg[k].second;
                cx += w;
                if (k + 1 < seg.size() || (!t.path.empty() && t.results.empty())) {
                    RECT ar{ cx, crumbs.top, cx + S(14), crumbs.bottom };
                    if (isHot(ar)) Round(dc, ar, S(4), C::hot);
                    Text(dc, L"\uE76C", { cx, crumbs.top + S(1), cx + S(14), crumbs.bottom }, fTiny, k + 1 >= real && real < seg.size() ? Mix(C::field, C::dim, .65) : C::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                    if (t.results.empty()) AddZone(ar, L"Folders inside " + seg[k].first, [pi, ar, d = seg[k].second](bool) { POINT q{ ar.left, ar.bottom }; ClientToScreen(wnd, &q); act = pi; FolderMenu(P[pi], d, q); }, [pi, d = seg[k].second](POINT q) { PlaceMenu(pi, d, q); });
                }
                cx += S(14);
            }
        }
        // status
        Fill(dc, p.statR, C::bar);
        int d = 0, f = 0, sd = 0, sf = 0;
        uint64_t b = 0, sb = 0;
        for (int v : t.vis) { Entry& e = t.items[v]; (e.isDir() ? d : f)++; b += e.isDir() ? 0 : e.size; if (e.sel) { (e.isDir() ? sd : sf)++; sb += e.isDir() ? 0 : e.size; } }
        int top = p.statR.top, bot = p.statR.bottom, sx = p.statR.left + S(8), rgt = p.statR.right - S(8);
        auto part = [&](const wstring& s, const wstring& tip, COLORREF c) { int w = TextW(dc, s, fSmall); RECT r{ sx, top, sx + w, bot }; Text(dc, s, r, fSmall, c); AddZone(r, tip, nullptr, [pi, s](POINT q) { StatusMenu(pi, s, q); }); sx += w + S(16); };
        auto glyph = [&](const wchar_t* g) { Text(dc, g, { sx, top, sx + S(18), bot }, fGlyph, C::accent); sx += S(20); };
        if (IsDrives(t)) {
            uint64_t fr = 0, all = 0;
            bool some = sd > 0;
            for (int v : t.vis) if (!some || t.items[v].sel) { auto& k = FactsOf(t.items[v]); fr += k.free; all += k.total; }
            glyph(L"\uE977");
            part(some ? std::to_wstring(sd) + L" / " + std::to_wstring(d) : std::to_wstring(d) + (d == 1 ? L" place" : L" places"), L"Drives and network places", some ? C::text : C::dim);
            if (all) part(FmtSize(fr) + L" free of " + FmtSize(all), some ? L"Space on the selected drives" : L"Space on every drive together", some ? C::text : C::dim);
        } else {
        Picture(dc, 2, sx, top + (bot - top - S(16)) / 2, C::text);
        sx += S(22);
        part(std::to_wstring(sd) + L" / " + std::to_wstring(d), L"Folders: selected / shown", sd ? C::text : C::dim);
        glyph(L"\uE7C3");
        part(std::to_wstring(sf) + L" / " + std::to_wstring(f), L"Files: selected / shown", sf ? C::text : C::dim);
        part(FmtSize(sb) + L" / " + FmtSize(b), L"Size of files: selected / shown", sf ? C::text : C::dim);
        }
        if (t.filtered) part(std::to_wstring(t.filtered) + L" hidden", L"Items the filter leaves out", C::warn);
        // free space, drawn from the right
        UpdateDisk(p);
        if (p.disk.total && p.disk.path == t.path && rgt - sx > S(70)) {
            double used = 1 - (double)p.disk.free / p.disk.total;
            RECT br{ rgt - S(64), top + S(9), rgt, bot - S(9) };
            Round(dc, br, S(4), C::line);
            Round(dc, { br.left, br.top, br.left + std::max(S(6), (int)(Width(br) * used)), br.bottom }, S(4), used > .9 ? C::warn : C::accent);
            wstring fr = FmtSize(p.disk.free) + L" free";
            int w = TextW(dc, fr, fSmall);
            RECT tr{ br.left - w - S(8), top, br.left - S(8), bot };
            if (tr.left < sx) tr.left = br.left; else Text(dc, fr, tr, fSmall, C::dim);  // just the bar when space is tight
            AddZone({ tr.left, top, rgt, bot }, std::to_wstring((int)(used * 100 + .5)) + L"% full: " + FmtSize(p.disk.free) + L" free of " + FmtSize(p.disk.total), nullptr, [pi, path = t.path](POINT q) { PlaceMenu(pi, path.size() > 2 && path[1] == L':' ? path.substr(0, 3) : path, q); });
            rgt = tr.left - S(14);
        }
        auto& sc = statusCache[t.path];
        if (!sc.second.empty()) { int w = TextW(dc, sc.second, fSmall); Text(dc, sc.second, { rgt - w, top, rgt, bot }, fSmall, C::dim); rgt -= w + S(14); }
        if (GetTickCount64() - sc.first > 5000 && !statusCbs.empty()) {
            sc.first = GetTickCount64();
            PostUI([pi, path = t.path] { wstring x = StatusExtra(P[pi]); auto& c = statusCache[path]; if (c.second != x) { c.second = x; InvalidateRect(wnd, &P[pi].statR, FALSE); } });
        }
        // what is selected right now
        wstring info;
        if (t.loading) info = t.flat == Flat::Off || t.items.empty() ? L"Reading\u2026" : L"Reading\u2026 " + std::to_wstring(t.items.size()) + L" so far (Esc stops)";
        else if (sd + sf == 1) for (int v : t.vis) { Entry& e = t.items[v]; if (e.sel) { info = e.shown() + L"   " + TypeName(e) + (p.facts.brief.empty() ? L"" : L"   " + p.facts.brief); break; } }
        if (!info.empty() && rgt - sx > S(40)) { RECT r{ sx, top, rgt, bot }; Text(dc, info, r, fSmall, C::text); AddZone(r, info, nullptr, [pi, info](POINT q) { StatusMenu(pi, info, q); }); }
        if (edMode == Ed::Quick && edPane == pi) {
            Fill(dc, p.statR, C::sel);
            Text(dc, QuickTitle(), { p.statR.left + S(8), p.statR.top, p.statR.left + S(QUICK_W), p.statR.bottom }, fSmall, C::hotText);
        } else if (!t.filter.empty()) {
            RECT fr{ p.statR.right - S(230), p.statR.top + S(2), p.statR.right - S(4), p.statR.bottom - S(2) };
            Fill(dc, fr, C::sel);
            Text(dc, L"Filter: " + t.filter + L"   (Esc clears)", { fr.left + S(6), fr.top, fr.right, fr.bottom }, fSmall, C::text);
        }
    }
    if (dual) Fill(dc, splitR, C::line);
    if (showDetail) Fill(dc, sideR, C::line);
    if (dockOn) PaintDockBar(dc, isHot);
    PaintBarDrag(dc, rc);
    if (!toastText.empty()) {
        int w = std::min(TextW(dc, toastText, fUi) + S(32), S(560));
        RECT r{ rc.right - w - S(8), S(6), rc.right - S(8), S(38) };
        Round(dc, r, S(6), C::sel, C::accent);
        Text(dc, toastText, { r.left + S(12), r.top, r.right - S(12), r.bottom }, fUi, C::text, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        AddZone(r, toastText, [](bool) { toastText.clear(); InvalidateRect(wnd, nullptr, FALSE); }, ToastMenu);
    }
}

// ---------- window layout ----------
void Layout() {
    RECT r;
    GetClientRect(wnd, &r);
    if (r.right < 10) return;
    int top = BarsH(), bottom = r.bottom;
    PlaceDock(r, bottom);
    int l = 0, rr = r.right;
    if (showTree) { MoveWindow(tree, 0, top, S(treeW), bottom - top, TRUE); l = S(treeW) + 1; }
    ShowWindow(tree, showTree ? SW_SHOWNA : SW_HIDE);
    if (showDetail) {
        rr -= std::min(S(detailW), Width(r) / 2);
        sideR = { rr, top, rr + S(4), bottom };
        detailR = { sideR.right, top, r.right, bottom };
    }
    PlaceInfo();
    int gap = S(4), mid = l + (int)((rr - l) * split);
    splitR = { mid - gap / 2, top, mid + gap / 2, bottom };
    for (int i = 0; i < 2; i++) {
        Pane& p = P[i];
        bool vis = dual || i == act;
        p.rc = !dual ? RECT{ l, top, rr, bottom } : i == 0 ? RECT{ l, top, splitR.left, bottom } : RECT{ splitR.right, top, rr, bottom };
        p.tabsR = { p.rc.left, top, p.rc.right, top + S(30) };
        p.pathR = { p.rc.left, p.tabsR.bottom, p.rc.right, p.tabsR.bottom + S(30) };
        p.statR = { p.rc.left, bottom - S(26), p.rc.right, bottom };
        if (vis) SetWindowPos(p.list, nullptr, p.rc.left, p.pathR.bottom, Width(p.rc), p.statR.top - p.pathR.bottom, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
        ShowWindow(p.list, vis ? SW_SHOWNA : SW_HIDE);
        if (!p.tabs.empty()) Arrange(p);
    }
    Redraw();
    // Paint now: while a divider is being dragged, queued painting would lag behind.
    if (IsWindowVisible(wnd)) RedrawWindow(wnd, nullptr, nullptr, RDW_UPDATENOW | RDW_ALLCHILDREN);
}

// ---------- text fields ----------
Com<IAutoComplete2> pathHelp;  // suggests folders while a path is typed
void PlaceEdit(RECT r) {
    int h = edMode == Ed::Rename ? S(22) : S(18);
    r.top += (Height(r) - h) / 2;
    SetWindowPos(edit, HWND_TOP, r.left, r.top, Width(r), h, SWP_SHOWWINDOW | SWP_FRAMECHANGED);
}
// Makes the box under a picture as tall as the name in it, without leaving the list.
RECT tileBox{};
void FitTileEdit() {
    RECT list;
    GetWindowRect(P[edPane].list, &list);
    MapWindowPoints(nullptr, wnd, (POINT*)&list, 2);
    HDC dc = GetDC(edit);
    auto o = SelectObject(dc, fSmall);
    TEXTMETRICW tm;
    GetTextMetricsW(dc, &tm);
    SelectObject(dc, o);
    ReleaseDC(edit, dc);
    int lines = (int)SendMessageW(edit, EM_GETLINECOUNT, 0, 0), h = lines * tm.tmHeight + 2 * S(3);
    int y = std::max<int>(list.top + HeadH(), std::min<int>(tileBox.top, list.bottom - h));
    SetWindowPos(edit, HWND_TOP, tileBox.left, y, Width(tileBox), h, SWP_SHOWWINDOW | SWP_FRAMECHANGED);
    SendMessageW(edit, EM_LINESCROLL, 0, -lines);  // typing scrolled it before it grew
}
void StartEdit(Ed mode, int pane, RECT r, const wstring& text, const wstring& target) {
    EndEdit(true);
    bool tile = mode == Ed::Rename && P[pane].t().thumbs;
    edit = tile ? tileEdit : lineEdit;
    edMode = mode; edPane = pane; edTarget = target;
    edBusy = true;
    if (tile) SetWindowPos(edit, nullptr, r.left, r.top, Width(r), Height(r), SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);  // the width decides where the name wraps
    SetWindowTextW(edit, text.c_str());
    edBusy = false;
    if (tile) { tileBox = r; FitTileEdit(); InvalidateRect(P[pane].list, nullptr, FALSE); } else PlaceEdit(r);
    SetFocus(edit);
    int end = -1;
    if (mode == Ed::Rename && !IsDir(target)) { size_t d = text.find_last_of(L'.'); if (d != wstring::npos && d) end = (int)d; }
    if (pathHelp) pathHelp->Enable(mode == Ed::Path);
    if (mode == Ed::Quick) SendMessageW(edit, EM_SETSEL, text.size(), text.size()); else SendMessageW(edit, EM_SETSEL, 0, end);
    InvalidateRect(wnd, nullptr, FALSE);
}
wstring EditText() { int n = GetWindowTextLengthW(edit); wstring s(n, 0); GetWindowTextW(edit, s.data(), n + 1); return s; }
void Moved(const Pairs& moves) {
    if (moves.empty()) return;
    std::unordered_map<wstring, wstring> to;
    for (auto& m : moves) if (Lower(m.second).find(L"\\$recycle.bin\\") == wstring::npos) to[Lower(m.first)] = m.second;
    for (auto& p : P) for (auto& tp : p.tabs) for (auto& e : tp->items) {  // renamed items keep their place and selection
        auto it = to.find(Lower(Full(*tp, e)));
        if (it == to.end()) continue;
        if (!tp->results.empty()) e.dir = Parent(it->second); else if (!SameText(Parent(it->first), Parent(it->second))) continue;
        e.name = Leaf(it->second);
    }
    J ev = J::Array();
    for (auto& m : moves) ev.push(J::Array().push(m.first).push(m.second));
    PostUI([ev] { Fire(L"moved", ev); });
}
void Remember(const wstring& label, const Pairs& moves, const vector<wstring>& made = {}) {
    if (moves.empty() && made.empty()) return;
    steps.push_back({ label, moves, made, {} });
    if (steps.size() > 100) steps.erase(steps.begin());
    Moved(moves);
}
wstring Count(size_t n) { return std::to_wstring(n) + (n == 1 ? L" item" : L" items"); }
std::function<void(bool, const OpLog&)> Ran(wstring label, std::function<void(bool)> then = nullptr) {
    return [=](bool ok, const OpLog& l) { Remember(label, l.moved, l.made); Refresh(); if (then) then(ok); };
}
void Transfer(Op op, vector<wstring> src, const wstring& dest) {
    if (op == Op::Move) std::erase_if(src, [&](const wstring& s) { return SameText(Parent(s), dest); });
    if (!src.empty()) FileOp(testMode ? nullptr : wnd, op, src, dest, Ran((op == Op::Move ? L"Move " : L"Copy ") + Count(src.size()) + L" to " + Leaf(dest)));
}
wstring BinOut(const wstring& from, const wstring& to);
// Puts back the newest n steps, one after another.
void UndoSteps(int n) {
    if (steps.empty()) { Toast(L"Nothing to undo"); return; }
    Step s = steps.back();
    steps.pop_back();
    if (!s.edits.empty()) {
        std::reverse(s.edits.begin(), s.edits.end());
        SaveEdits(s.label, s.edits, [=](const vector<wstring>& bad) { if (!bad.empty()) return; if (n > 1 && !steps.empty()) UndoSteps(n - 1); else Toast(L"Undone: " + s.label); }, true);
        return;
    }
    Pairs nearby, away, bin;
    vector<wstring> made;
    wstring problem;
    for (auto m = s.moves.rbegin(); m != s.moves.rend(); ++m) {
        if (!Exists(m->second)) { problem = Leaf(m->second) + L" is no longer there"; continue; }
        (Lower(m->second).find(L"\\$recycle.bin\\") != wstring::npos ? bin : SameText(Parent(m->first), Parent(m->second)) ? nearby : away).push_back({ m->second, m->first });
    }
    Moved(RenameAll(nearby, problem));
    for (auto& b : bin) {  // back out of the Recycle Bin, dropping its note about the file
        if (wstring bad = BinOut(b.first, b.second); !bad.empty()) problem = bad; else Moved({ b });
    }
    for (auto& m : s.made) if (Exists(m)) {
        if (s.label != L"New folder") made.push_back(m);
        else if (!RemoveDirectoryW(LongPath(m).c_str())) problem = L"\"" + Leaf(m) + L"\" isn't empty, so it was kept";
    }
    auto finish = [=] { Refresh(); if (n > 1 && !steps.empty() && problem.empty()) UndoSteps(n - 1); else Toast(problem.empty() ? L"Undone: " + s.label : L"Undo: " + problem); };
    auto clear = [=] { if (made.empty()) finish(); else FileOp(testMode ? nullptr : wnd, Op::Trash, made, L"", [=](bool, const OpLog&) { finish(); }); };
    if (away.empty()) clear(); else FileOp(testMode ? nullptr : wnd, Op::MoveAs, {}, L"", [=](bool, const OpLog& l) { Moved(l.moved); clear(); }, away);
}
bool Rename(const wstring& from, const wstring& to) {
    wstring e = RenamePath(from, to);
    if (!e.empty()) { Toast(e); return false; }
    if (from != to) Remember(L"Rename " + Leaf(from), { { from, to } });
    for (auto& p : P) {
        Tab& t = p.t();
        if (!t.results.empty()) { for (auto& x : t.items) if (SameText(Full(t, x), from)) x.name = Leaf(to); }
        else if (SameText(t.path, Parent(to))) { t.wantFocus = Leaf(to); Load(p, t); }
    }
    Redraw();
    return true;
}
void EndEdit(bool commit) {
    if (edMode == Ed::None || edBusy) return;
    edBusy = true;
    Ed m = edMode;
    wstring s = EditText();
    if (m == Ed::Rename) for (auto& c : s) if (c < 32) c = L' ';  // a pasted line break
    edMode = Ed::None;
    ShowWindow(edit, SW_HIDE);
    if (GetFocus() == edit) SetFocus(P[edPane].list);
    edBusy = false;
    if (m == Ed::Rename && commit && !s.empty() && s != Leaf(edTarget)) Rename(edTarget, Join(Parent(edTarget), Trim(s)));
    InvalidateRect(wnd, nullptr, FALSE);
    if (m == Ed::Rename) InvalidateRect(P[edPane].list, nullptr, FALSE);
}
void BeginRename(Pane& p, const wstring& text = L"") {
    Tab& t = p.t();
    if (t.focus < 0 || t.focus >= (int)t.vis.size() || (t.path.empty() && t.results.empty()) || t.bin) return;
    Entry& e = t.items[t.vis[t.focus]];
    Reveal(p, t.focus);
    POINT q = t.pos[t.focus];
    RECT r;
    if (t.thumbs) r = { q.x + S(4), q.y - t.scroll + S(9 + p.thumbPx), q.x + ItemW(t) - S(4), q.y - t.scroll + S(34 + p.thumbPx) };
    else if (t.compact) r = { q.x + S(25) + (checks ? S(20) : 0) + (Expands(t) ? S(14) : 0) + e.depth * S(10), q.y - t.scroll, q.x + ItemW(t) - S(4), q.y - t.scroll + ItemH(t) };
    else { auto cl = ColLayout(t); r = { NameX(e) + IconW(t) - S(2), q.y - t.scroll, cl[0].w, q.y - t.scroll + ItemH(t) }; }
    OffsetRect(&r, 0, HeadH());
    MapWindowPoints(p.list, wnd, (POINT*)&r, 2);
    StartEdit(Ed::Rename, (int)(&p - P), r, text.empty() ? e.name : text, Full(t, e));
}
// ---------- the quick field ----------
// Typing in a list opens it. It filters the folder, or with the setting "typing" at "find" jumps to a matching name.
bool FindsNames() { return setJ[L"typing"].str() == L"find"; }
Quick* QuickFor(const wstring& s) { for (auto& q : quicks) if (!s.empty() && q.key == s[0]) return &q; return nullptr; }
vector<int> FindHits(const Tab& t, const wstring& s) {  // names starting with it first
    vector<int> a, b;
    wstring f = Lower(s);
    for (int v = 0; v < (int)t.vis.size() && !f.empty(); v++) { size_t at = Lower(t.items[t.vis[v]].shown()).find(f); if (!at) a.push_back(v); else if (at != wstring::npos) b.push_back(v); }
    a.insert(a.end(), b.begin(), b.end());
    return a;
}
wstring QuickTitle() {
    wstring s = EditText();
    Tab& t = P[edPane].t();
    if (s[0] == L'*' || !FindsNames()) return L"Filter: " + std::to_wstring(t.vis.size()) + L" shown";
    auto h = FindHits(t, s);
    auto at = std::find(h.begin(), h.end(), t.focus);
    return h.empty() ? L"Find: no match" : L"Find: " + std::to_wstring(at == h.end() ? 1 : at - h.begin() + 1) + L" of " + std::to_wstring(h.size());
}
void SelectOnly(Pane& p, int v);
void OpenItem(Pane& p, int v, bool tab = false, bool other = false);
void QuickChange() {
    Pane& p = P[edPane];
    Tab& t = p.t();
    wstring s = EditText();
    bool filter = !FindsNames() || (!s.empty() && s[0] == L'*');
    wstring f = !filter ? L"" : s[0] == L'*' && FindsNames() ? s.substr(1) : s;
    if (f != t.filter && (filter || FindsNames())) { t.filter = f; t.focus = t.anchor = -1; Arrange(p); }
    if (!filter) { auto h = FindHits(t, s); if (!h.empty()) SelectOnly(p, h[0]); }
    InvalidateRect(wnd, nullptr, FALSE);
}
void StartQuick(int pi, const wstring& text) {
    RECT r = P[pi].statR;
    r.left += S(QUICK_W + 4);
    r.right -= S(6);
    StartEdit(Ed::Quick, pi, r, text);
    QuickChange();
}
// Up, Down, Tab and Enter in the quick field.
void QuickKey(WPARAM w) {
    Pane& p = P[edPane];
    Tab& t = p.t();
    wstring s = EditText();
    if (w == VK_RETURN) {
        EndEdit(false);
        if (s[0] == L'*' || !FindsNames()) { if (!t.vis.empty() && t.focus < 0) SelectOnly(p, 0); }
        else if (!FindHits(t, s).empty()) OpenItem(p, t.focus);
        return;
    }
    if (s[0] == L'*' || !FindsNames()) { EndEdit(false); if (!t.vis.empty()) SelectOnly(p, 0); return; }
    auto h = FindHits(t, s);
    if (h.empty()) return;
    auto at = std::find(h.begin(), h.end(), t.focus);
    int n = (int)h.size(), i = at == h.end() ? 0 : (int)(at - h.begin()) + (w == VK_UP || GetKeyState(VK_SHIFT) < 0 ? n - 1 : 1);
    SelectOnly(p, h[i % n]);
}
// Ctrl+L lower, U upper, W Each Word, P First word, "." turns dots and underscores into spaces.
void RecaseName(WPARAM k) {
    wstring s = EditText();
    DWORD a = 0, b = 0;
    SendMessageW(edit, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
    if (a == b) { a = 0; size_t d = s.find_last_of(L'.'); b = (DWORD)(d == wstring::npos || !d ? s.size() : d); }
    wstring part = s.substr(a, b - a), was = part;
    if (k == VK_OEM_PERIOD) {
        for (size_t i = 0; i < part.size(); i++) if (part[i] == L'_' || (part[i] == L'.' && !(i && i + 1 < part.size() && iswdigit(was[i - 1]) && iswdigit(was[i + 1])))) part[i] = L' ';
    } else if (k == 'U') CharUpperBuffW(part.data(), (DWORD)part.size());
    else {
        CharLowerBuffW(part.data(), (DWORD)part.size());
        bool start = true;
        if (k != 'L') for (auto& c : part) { if (start && IsCharAlphaNumericW(c)) { CharUpperBuffW(&c, 1); start = false; } else if (k == 'W' && wcschr(L" _-([.", c)) start = true; }
    }
    SendMessageW(edit, EM_SETSEL, a, b);
    SendMessageW(edit, EM_REPLACESEL, TRUE, (LPARAM)part.c_str());
    SendMessageW(edit, EM_SETSEL, a, b);
}
LRESULT CALLBACK EditProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (m == WM_GETDLGCODE) return DLGC_WANTALLKEYS;
    if (m == WM_NCCALCSIZE && edMode == Ed::Rename) { InflateRect((RECT*)l, -S(3), h == tileEdit ? -S(3) : -S(2)); return 0; }
    if (m == WM_NCPAINT && edMode == Ed::Rename) {  // an outline, so it reads as a field
        RECT r, c;
        GetWindowRect(h, &r);
        GetClientRect(h, &c);
        MapWindowPoints(h, nullptr, (POINT*)&c, 2);
        OffsetRect(&c, -r.left, -r.top);
        OffsetRect(&r, -r.left, -r.top);
        HDC dc = GetWindowDC(h);
        ExcludeClipRect(dc, c.left, c.top, c.right, c.bottom);
        Fill(dc, r, C::sel);
        Round(dc, r, S(3), C::field, C::accent);
        ReleaseDC(h, dc);
        return 0;
    }
    if (m == WM_CHAR && (w == VK_RETURN || w == VK_ESCAPE || w == VK_TAB || (edMode == Ed::Rename && (w == 12 || w == 21 || w == 23 || w == 16)))) return 0;
    if (m == WM_KEYDOWN) {
        Pane& p = P[edPane];
        Ed mode = edMode;
        if (mode == Ed::Rename && GetKeyState(VK_CONTROL) < 0 && (w == 'L' || w == 'U' || w == 'W' || w == 'P' || w == VK_OEM_PERIOD)) { RecaseName(w); return 0; }
        if (mode == Ed::Rename && w == VK_F2) {  // name, extension, everything
            DWORD a = 0, b = 0;
            int n = GetWindowTextLengthW(h);
            size_t d = EditText().find_last_of(L'.');
            SendMessageW(h, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
            if (d == wstring::npos || !d) SendMessageW(h, EM_SETSEL, 0, -1);
            else if (!a && (int)b == (int)d) SendMessageW(h, EM_SETSEL, d + 1, n);
            else if (a == d + 1) SendMessageW(h, EM_SETSEL, 0, -1);
            else SendMessageW(h, EM_SETSEL, 0, d);
            return 0;
        }
        if (mode == Ed::Quick && (w == VK_RETURN || w == VK_TAB || w == VK_UP || w == VK_DOWN)) { QuickKey(w); return 0; }
        if (w == VK_ESCAPE) {
            if (mode == Ed::Quick) { p.t().filter.clear(); Arrange(p); }
            EndEdit(false);
            return 0;
        }
        if (mode == Ed::Search && w == VK_DOWN && searchMenu) { OpenSearchMenu(); return 0; }
        if (h == tileEdit && (w == VK_UP || w == VK_DOWN)) {  // move through a wrapped name before leaving it
            DWORD a = 0, b = 0;
            SendMessageW(h, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
            int line = (int)SendMessageW(h, EM_LINEFROMCHAR, b, 0), last = (int)SendMessageW(h, EM_GETLINECOUNT, 0, 0) - 1;
            if (a == b && (w == VK_UP ? line > 0 : line < last)) return DefSubclassProc(h, m, w, l);
        }
        if (w == VK_RETURN || w == VK_TAB || ((w == VK_DOWN || w == VK_UP) && mode != Ed::Path && mode != Ed::Search)) {
            wstring s = EditText();
            if (mode == Ed::Search) { searchText = s; EndEdit(false); if (js && !Trim(s).empty()) js->Call(searchCb, J::Array().push(s)); return 0; }
            if (mode == Ed::Path) { EndEdit(false); if (w == VK_RETURN) Go(p, SameText(Trim(s), L"This PC") ? L"" : s); return 0; }
            EndEdit(true);
            if (w != VK_RETURN) {  // carry on renaming the neighbour
                Tab& t = p.t();
                int n = t.focus + (w == VK_UP || GetKeyState(VK_SHIFT) < 0 ? -1 : 1);
                if (n >= 0 && n < (int)t.vis.size()) { t.wantFocus.clear(); SelectOnly(p, n); BeginRename(p); }
            }
            return 0;
        }
    }
    if (m == WM_KILLFOCUS && !edBusy) { if (edMode == Ed::Search) searchText = EditText(); auto r = DefSubclassProc(h, m, w, l); EndEdit(edMode == Ed::Rename); return r; }
    return DefSubclassProc(h, m, w, l);
}
// Lets the search addon show its menu. It gets the text, and whether that search is in use right now.
void OpenSearchMenu() {
    if (!searchMenu || !js) return;
    bool live = edMode == Ed::Search || !A().t().results.empty();
    if (edMode == Ed::Search) { searchText = EditText(); EndEdit(false); }
    js->Call(searchMenu, J::Array().push(searchText).push(J(live)));
    InvalidateRect(wnd, nullptr, FALSE);
}
// A small modal question box for addons.
struct AskState { wstring text; bool ok = false, done = false; HWND e; };
LRESULT CALLBACK AskProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    auto* s = (AskState*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (m == WM_COMMAND && (LOWORD(w) == IDOK || LOWORD(w) == IDCANCEL) && s) {
        if (LOWORD(w) == IDOK) { s->ok = true; int n = GetWindowTextLengthW(s->e); s->text.resize(n); GetWindowTextW(s->e, s->text.data(), n + 1); }
        s->done = true;
        return 0;
    }
    if (m == WM_CLOSE && s) { s->done = true; return 0; }
    if (m == WM_CTLCOLORSTATIC || m == WM_CTLCOLOREDIT || m == WM_CTLCOLORBTN) { SetTextColor((HDC)w, C::text); SetBkColor((HDC)w, C::bar); SetDCBrushColor((HDC)w, C::bar); return (LRESULT)GetStockObject(DC_BRUSH); }
    if (m == WM_ERASEBKGND) { RECT r; GetClientRect(h, &r); Fill((HDC)w, r, C::bar); return 1; }
    return DefWindowProcW(h, m, w, l);
}
void Themed(HWND h, const wchar_t* dark = L"DarkMode_Explorer") { SetWindowTheme(h, light ? L"Explorer" : dark, nullptr); }
void DarkFrame(HWND h) { BOOL on = !light; DwmSetWindowAttribute(h, 20, &on, sizeof on); }
bool Ask(const wstring& title, wstring& text) {
    AskState s;
    RECT o;
    GetWindowRect(wnd, &o);
    int w = S(420), hh = S(130);
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME, L"TandemAsk", title.c_str(), WS_POPUP | WS_CAPTION | WS_SYSMENU, (o.left + o.right - w) / 2, o.top + S(140), w, hh, wnd, nullptr, hInst, nullptr);
    DarkFrame(h);
    SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)&s);
    RECT c;
    GetClientRect(h, &c);
    s.e = CreateWindowExW(0, L"EDIT", text.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL, S(12), S(12), c.right - S(24), S(24), h, (HMENU)10, hInst, nullptr);
    HWND ok = CreateWindowExW(0, L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, c.right - S(184), c.bottom - S(38), S(82), S(26), h, (HMENU)IDOK, hInst, nullptr);
    HWND no = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP, c.right - S(94), c.bottom - S(38), S(82), S(26), h, (HMENU)IDCANCEL, hInst, nullptr);
    for (HWND x : { s.e, ok, no }) { SendMessageW(x, WM_SETFONT, (WPARAM)fUi, 0); Themed(x); }
    EnableWindow(wnd, FALSE);
    ShowWindow(h, SW_SHOW);
    SetFocus(s.e);
    SendMessageW(s.e, EM_SETSEL, 0, -1);
    MSG m;
    while (!s.done && GetMessageW(&m, nullptr, 0, 0)) if (!IsDialogMessageW(h, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    EnableWindow(wnd, TRUE);
    DestroyWindow(h);
    text = s.text;
    return s.ok;
}

J TabJ(const Tab& t);
void FolderMenu(Pane& p, const wstring& dir, POINT q);
void NetworkEntries(Menu& k);
void AddSortMenus(HMENU m, const Tab& t);
bool ColumnCommand(Pane& p, int c);
void OpenAcross(int pi, const wstring& path);
void AddMark(const wstring& path);
#include "acts.h"
#include "update.h"
#include "resident.h"
#include "dock.h"
#include "info.h"
#include "history.h"
#include "bin.h"
#include "strip.h"
#include "bars.h"
void PlaceInfo() { if (!I.h) return; if (showDetail) SetWindowPos(I.h, nullptr, detailR.left, detailR.top, Width(detailR), Height(detailR), SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS); ShowWindow(I.h, showDetail ? SW_SHOWNA : SW_HIDE); }

// ---------- opening and file actions ----------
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
    if (shellMenu) shellMenu->QueryContextMenu(m, GetMenuItemCount(m), SHELL_FIRST, MENU_BASE - 1, (sel.empty() ? CMF_NODEFAULT : CMF_ITEMMENU) | (GetKeyState(VK_SHIFT) < 0 ? CMF_EXTENDEDVERBS : 0));
}
void ItemMenu(Pane& p, POINT at) {
    Tab& t = p.t();
    if (t.bin) { BinMenu(p, at); return; }
    auto sel = Selected(p);
    HMENU m = CreatePopupMenu();
    Menu k(m);
    int n = 0;
    J items = J::Array();
    for (int v : t.vis) if (t.items[v].sel) items.push(ItemJ(t, t.items[v]));
    vector<int> cb;
    std::map<wstring, HMENU> groups;
    if (js) for (auto x : vector<MenuItem>(menus)) {
        if (x.when && !js->Call(x.when, J::Array().push(items)).b()) continue;
        cb.push_back(x.cb);
        if (!x.group.empty() && !groups.count(x.group)) { groups[x.group] = CreatePopupMenu(); AppendMenuW(m, MF_POPUP, (UINT_PTR)groups[x.group], x.group.c_str()); }
        AppendMenuW(x.group.empty() ? m : groups[x.group], 0, ++n, x.label.c_str());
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
        if (IsDrives(t)) { k.sep(); NetworkEntries(k); } else if (!t.path.empty() && t.results.empty()) k.add(L"New shell here", [d = t.path] { OpenShell(d); });
        k.sep();
    } else {
        if (sel.size() == 1 && !t.visits && IsDir(sel[0])) {
            k.add(L"Open in a new tab", [&p, d = sel[0]] { NewTab(p, d, false); });
            k.add(L"Open in the other pane", [&p, d = sel[0]] { OpenAcross(&p == &P[1], d); });
            k.add(L"Bookmark this folder", [d = sel[0]] { AddMark(d); });
        }
        if (sel.size() == 1 && !t.results.empty() && !Parent(sel[0]).empty()) k.add(L"Show in its folder", [&p, f = sel[0]] { NewTab(p, Parent(f)); p.t().wantFocus = Leaf(f); });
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
        else if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) if (auto* q = (const wchar_t*)GlobalLock(h)) { text.assign(q, wcsnlen(q, GlobalSize(h) / 2)); GlobalUnlock(h); }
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
    for (auto& t : tools) ThemePanel(*t);
    TreeView_SetBkColor(tree, C::bg);
    TreeView_SetTextColor(tree, C::text);
    for (auto& p : P) if (!p.tabs.empty()) Arrange(p);
    Layout();
    CustomRedraw();
    RedrawWindow(wnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_FRAME);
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
    else if (c == L"output") { if (ConsoleUp()) HideDock(); else { ShowDock(nullptr); ConFit(); } }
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
    else if (c == L"mark") AddMark(PlaceOf(t));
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
        OpenFile(f);
    } else if (c == L"guide") OpenFile(Join(Parent(addonDir), L"ADDONS.md"));
    else if (c == L"keys") MessageBoxW(wnd, L"Ctrl+K\tFind any command, tab or folder by name\nJust type\tFilter this folder; ~ inverts, Esc clears\nF3\tSearch\nCtrl+F\tFind files\nAlt+D\tType a path\n\nEnter\tOpen\nBackspace\tUp one folder\nTab\tSwitch pane\nMiddle-click\tOpen in a new tab\nDouble-click a blank spot\tUp one folder\nCtrl+B\tFlat view: everything in the subfolders too\nCtrl+Shift+H\tHistory\nCtrl+Shift+B\tBookmark this folder on the toolbar\nCtrl+double-click\tOpen in the other pane\n\nCtrl+E\tEdit details; Tab for the next field, Ctrl+Down for the next file\nAlt+1 to Alt+5\tRate; Alt+0 clears\n\nF2\tRename (Tab or arrows for the next file)\nF5\tRefresh\nF7 / F8\tCopy / move to the other pane\nDelete\tRecycle Bin\nShift+Delete\tDelete permanently\nCtrl+Z\tUndo the last change\nCtrl+Shift+Z\tUndo several changes\n\nCtrl+T / Ctrl+W\tNew / close tab\nCtrl+Tab\tNext tab\nCtrl+click a tab\tPick several, to group, move or close them together\nCtrl+click a heading\tSort by that as well\nCtrl+1 to Ctrl+4\tDetails / thumbnails / with pictures / list\nCtrl+wheel\tThumbnail size in the pane under the mouse\nCtrl+J / Ctrl+`\tShow or hide the bottom panel / its console\nCtrl+Shift+R\tReload addons", L"Tandem shortcuts", MB_OK);
}

// ---------- drag and drop ----------
struct DropSource : IDropSource {
    LONG n = 1;
    STDMETHODIMP QueryInterface(REFIID r, void** o) override { if (r == IID_IUnknown || r == IID_IDropSource) { *o = this; AddRef(); return S_OK; } *o = nullptr; return E_NOINTERFACE; }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&n); }
    STDMETHODIMP_(ULONG) Release() override { LONG c = InterlockedDecrement(&n); if (!c) delete this; return c; }
    STDMETHODIMP QueryContinueDrag(BOOL esc, DWORD k) override { return esc ? DRAGDROP_S_CANCEL : (k & (MK_LBUTTON | MK_RBUTTON)) ? S_OK : DRAGDROP_S_DROP; }
    STDMETHODIMP GiveFeedback(DWORD) override { return DRAGDROP_S_USEDEFAULTCURSORS; }
    virtual ~DropSource() {}
};
int HitItem(Pane& p, POINT q);
// Real files dragged from a file manager. Browsers and mail programs offer temporary ones, which Windows has to handle.
vector<wstring> ShellFiles(IDataObject* d) {
    vector<wstring> r;
    FORMATETC f{ CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL }, own{ (CLIPFORMAT)RegisterClipboardFormatW(CFSTR_SHELLIDLIST), nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    STGMEDIUM m{};
    if (d->QueryGetData(&own) != S_OK || FAILED(d->GetData(&f, &m))) return r;
    auto h = (HDROP)m.hGlobal;
    for (UINT i = 0, n = DragQueryFileW(h, ~0u, nullptr, 0); i < n; i++) { wstring s(DragQueryFileW(h, i, nullptr, 0), 0); DragQueryFileW(h, i, s.data(), (UINT)s.size() + 1); r.push_back(s); }
    ReleaseStgMedium(&m);
    return r;
}
// Hands drops to the shell's own handler for the folder under the mouse, so every source works.
struct DropTarget : IDropTarget {
    LONG n = 1;
    int pane;
    Com<IDataObject> data;
    Com<IDropTarget> to;
    wstring dir;
    DWORD keys = 0;
    ULONGLONG over = 0;  // hovering over a tab opens it after a moment
    int overTab = -1;
    vector<wstring> names;  // what is being dragged over the main window
    explicit DropTarget(int i) : pane(i) {}
    virtual ~DropTarget() {}
    STDMETHODIMP QueryInterface(REFIID r, void** o) override { if (r == IID_IUnknown || r == IID_IDropTarget) { *o = this; AddRef(); return S_OK; } *o = nullptr; return E_NOINTERFACE; }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&n); }
    STDMETHODIMP_(ULONG) Release() override { LONG c = InterlockedDecrement(&n); if (!c) delete this; return c; }
    static int TabUnder(POINTL at, int& pi) {
        POINT q{ at.x, at.y };
        ScreenToClient(wnd, &q);
        for (pi = 0; pi < 2; pi++) if (dual || pi == act) for (int i = 0; i < (int)P[pi].tabRects.size() && i < (int)P[pi].tabs.size(); i++) if (PtInRect(&P[pi].tabRects[i], q)) return i;
        pi = 0;
        return -1;
    }
    void Aim(DWORD k, POINTL at, DWORD* fx) {
        if (k & (MK_LBUTTON | MK_RBUTTON)) keys = k;
        int pi = pane, tab = pane < 0 ? TabUnder(at, pi) : -1;
        wstring under;  // a folder drawn on the main window: a crumb or a button on a toolbar
        if (pane < 0) {
            POINT q{ at.x, at.y };
            ScreenToClient(wnd, &q);
            BarAimed a = AimBar(q, true);
            if (a.bar >= 0 && a.into >= 0) {
                const J& it = barsJ.a[a.bar][L"items"].at(a.into);
                wstring p = Expand(it[L"path"].str());
                if (it[L"type"].str() == L"path") under = p;
            }
            bool was = barDrop.on;
            barDrop.on = a.bar >= 0 && !names.empty();
            barDrop.aim = a;
            barDrop.text = !barDrop.on ? L"" : !under.empty() ? L"Into " + PathName(under) : a.into >= 0 ? L"Add to " + FaceOf(barsJ.a[a.bar][L"items"].at(a.into)).label : L"Add to " + barsJ.a[a.bar][L"name"].str(L"the toolbar");
            if (was || barDrop.on) InvalidateRect(wnd, nullptr, FALSE);
            if (barDrop.on && under.empty()) { if (to) to->DragLeave(); to.Reset(); dir.clear(); *fx = *fx & DROPEFFECT_LINK ? DROPEFFECT_LINK : DROPEFFECT_COPY; return; }
            for (auto z = zones.rbegin(); under.empty() && z != zones.rend(); ++z) if (PtInRect(&z->r, q)) { under = z->drop; break; }
            int id = tab < 0 ? -1 : pi * 1000 + tab;
            if (id != overTab) { overTab = id; over = GetTickCount64(); }
            else if (id >= 0 && P[pi].cur != tab && GetTickCount64() - over > 600) SetTab(P[pi], tab);
        }
        Pane& p = P[pi];
        Tab& t = p.t();
        POINT q{ at.x, at.y };
        ScreenToClient(p.list, &q);
        int v = pane < 0 ? -1 : HitItem(p, q);
        if (v >= 0 && (t.bin || !t.items[t.vis[v]].isDir())) v = -1;
        if (v >= 0 && t.items[t.vis[v]].sel && GetCapture() == p.list) v = -1;
        wstring want = v >= 0 ? Full(t, t.items[t.vis[v]]) : t.results.empty() ? t.path : L"";
        if (pane < 0) want = !under.empty() ? under : tab < 0 ? L"" : p.tabs[tab]->path;
        if (p.drop != v) { p.drop = v; InvalidateRect(p.list, nullptr, FALSE); }
        if (want != dir || !to) {
            if (to) to->DragLeave();
            to.Reset();
            dir = want;
            Com<IShellItem> it;
            if (!want.empty() && SUCCEEDED(SHCreateItemFromParsingName(want.c_str(), nullptr, IID_PPV_ARGS(&it)))) it->BindToHandler(nullptr, BHID_SFUIObject, IID_PPV_ARGS(&to));
            if (to) { DWORD e = *fx; if (FAILED(to->DragEnter(data.Get(), k, at, &e))) to.Reset(); }
        }
        if (to) to->DragOver(k, at, fx); else *fx = DROPEFFECT_NONE;
    }
    STDMETHODIMP DragEnter(IDataObject* d, DWORD k, POINTL at, DWORD* fx) override { data = d; to.Reset(); names = pane < 0 ? ShellFiles(d) : vector<wstring>(); Aim(k, at, fx); return S_OK; }
    STDMETHODIMP DragOver(DWORD k, POINTL at, DWORD* fx) override { Aim(k, at, fx); return S_OK; }
    STDMETHODIMP DragLeave() override { if (to) to->DragLeave(); to.Reset(); data.Reset(); Clear(); return S_OK; }
    void Clear() { overTab = -1; if (barDrop.on) { barDrop.on = false; InvalidateRect(wnd, nullptr, FALSE); } if (pane >= 0) { P[pane].drop = -1; InvalidateRect(P[pane].list, nullptr, FALSE); } }
    STDMETHODIMP Drop(IDataObject* d, DWORD k, POINTL at, DWORD* fx) override {
        Aim(k, at, fx);
        if (barDrop.on && dir.empty()) { DropMarks(ShellFiles(d), barDrop.aim); data.Reset(); Clear(); return S_OK; }
        auto files = (keys & MK_RBUTTON) || !IsDir(dir) ? vector<wstring>() : ShellFiles(d);
        if (to && !files.empty() && (*fx == DROPEFFECT_COPY || *fx == DROPEFFECT_MOVE)) {  // ours to do, so it can be undone
            to->DragLeave();
            Transfer(*fx == DROPEFFECT_MOVE ? Op::Move : Op::Copy, files, dir);
            *fx = DROPEFFECT_NONE;  // the source must not delete anything itself
        } else if (to) to->Drop(d, k, at, fx);
        to.Reset(); data.Reset();
        Clear();
        Refresh();
        return S_OK;
    }
};

// ---------- the file list window ----------
int HitItem(Pane& p, POINT q) {
    Tab& t = p.t();
    RECT cr;
    GetClientRect(p.list, &cr);
    if (q.y < HeadH() || q.x >= cr.right - BarW()) return -1;
    int y = q.y - HeadH() + t.scroll, h = ItemH(t);
    auto it = std::lower_bound(t.pos.begin(), t.pos.end(), y - h + 1, [](const POINT& a, int v) { return a.y < v; });
    for (; it != t.pos.end() && it->y <= y; ++it) {
        if (!Grid(t)) { auto cl = ColLayout(t); return q.x < cl.back().x + cl.back().w ? (int)(it - t.pos.begin()) : -1; }
        if (q.x >= it->x + S(3) && q.x < it->x + ItemW(t) - S(3)) return (int)(it - t.pos.begin());
    }
    return -1;
}
void MoveFocus(Pane& p, int to, bool shift, bool ctrl) {
    Tab& t = p.t();
    if (t.vis.empty()) return;
    to = std::clamp(to, 0, (int)t.vis.size() - 1);
    if (ctrl && !shift) { t.focus = to; Reveal(p, to); InvalidateRect(p.list, nullptr, FALSE); return; }
    if (!shift || t.anchor < 0) { SelectOnly(p, to); return; }
    if (!ctrl) for (auto& e : t.items) e.sel = false;
    for (int i = std::min(to, t.anchor); i <= std::max(to, t.anchor); i++) t.items[t.vis[i]].sel = true;
    t.focus = to;
    Reveal(p, to);
    SelChanged(p);
}
void SelectGroup(Pane& p, int g, bool add) {
    Tab& t = p.t();
    for (int v : t.vis) { Entry& e = t.items[v]; e.sel = e.group == g || (add && e.sel); }
    SelChanged(p);
}
void GroupMenu(Pane& p, int g, POINT at) {
    Tab& t = p.t();
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, 0, 1, t.closed.count(t.groupNames[g]) ? L"Expand this group" : L"Collapse this group");
    AppendMenuW(m, 0, 2, L"Collapse the other groups"); AppendMenuW(m, 0, 3, L"Collapse all"); AppendMenuW(m, 0, 4, L"Expand all");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AddSortMenus(m, t);
    int c = ShowMenu(m, at, true);
    DestroyMenu(m);
    if (c > 4) { ColumnCommand(p, c); return; }
    wstring n = t.groupNames[g];
    if (c == 1) { if (!t.closed.erase(n)) t.closed.insert(n); }
    if (c == 2 || c == 3) { t.closed.clear(); t.closed.insert(t.groupNames.begin(), t.groupNames.end()); if (c == 2) t.closed.erase(n); }
    if (c == 4) t.closed.clear();
    if (c) { t.focus = t.anchor = -1; Arrange(p); }
}
LRESULT CALLBACK ListProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    int pi = (int)GetWindowLongPtrW(h, GWLP_USERDATA);
    Pane& p = P[pi];
    if (p.tabs.empty()) return DefWindowProcW(h, m, w, l);
    Tab& t = p.t();
    POINT q{ GET_X_LPARAM(l), GET_Y_LPARAM(l) };
    bool ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0;
    auto activate = [&] { if (act != pi) { act = pi; Redraw(); SetTimer(wnd, 7, 60, nullptr); } if (GetFocus() != h) SetFocus(h); };
    auto scrollTo = [&](int y) { if (edMode == Ed::Rename) EndEdit(true); t.scroll = y; Arrange(p); };
    switch (m) {
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); Buffered(h, dc, [&](HDC d, RECT r) { PaintList(p, d, r); }); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_SETFOCUS: activate(); return 0;
    case WM_TIMER: StepHud(p); return 0;
    case WM_MOUSEWHEEL: {
        int z = GET_WHEEL_DELTA_WPARAM(w);
        if ((w & MK_CONTROL) && DriveTiles(t)) return 0;
        if ((w & MK_CONTROL) && t.thumbs) SetZoom(p, ZoomStep(p.thumbPx, z > 0));
        else scrollTo(t.scroll - z * (t.thumbs ? ItemH(t) / 2 : t.pics ? ItemH(t) * 2 : RowH() * 3) / 120);
        return 0;
    }
    case WM_SETCURSOR: {
        POINT c;
        GetCursorPos(&c);
        ScreenToClient(h, &c);
        if (c.y >= 0 && c.y < HeadH()) for (auto& k : ColLayout(t)) if (abs(c.x - k.x - k.w) < S(5)) { SetCursor(LoadCursor(nullptr, IDC_SIZEWE)); return TRUE; }
        break;
    }
    case WM_LBUTTONDOWN: {
        EndEdit(true);
        activate();
        RECT th = ScrollThumb(p);
        if (th.right && q.x >= th.left && q.y >= HeadH()) {
            if (q.y < th.top || q.y >= th.bottom) {  // click beside the handle jumps there
                RECT r;
                GetClientRect(h, &r);
                int page = r.bottom - HeadH(), len = Height(th);
                scrollTo((int)((long long)(q.y - HeadH() - len / 2) * (t.height - page) / std::max(1, page - len)));
                th = ScrollThumb(p);
            }
            p.barGrab = q.y - th.top;
            SetCapture(h);
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        if (q.y < HeadH()) {
            auto cl = ColLayout(t);
            for (auto& k : cl) if (abs(q.x - k.x - k.w) < S(5)) { p.colDrag = k.idx; p.colX = q.x - S(cols[k.idx].w); SetCapture(h); return 0; }
            for (auto& k : cl) if (q.x >= k.x && q.x < k.x + k.w) {
                p.head = k.idx; p.headAt = q.x; p.headMove = false;  // a click sorts, a drag moves the column
                SetCapture(h);
                break;
            }
            return 0;
        }
        int cy = q.y - HeadH() + t.scroll;
        for (auto& g : t.heads) if (cy >= g.y && cy < g.y + S(30)) {
            auto& n = t.groupNames[g.group];
            if (q.x < S(24)) { if (!t.closed.erase(n)) t.closed.insert(n); t.focus = t.anchor = -1; Arrange(p); }
            else SelectGroup(p, g.group, ctrl);
            return 0;
        }
        int v = HitItem(p, q);
        p.down = { q.x, cy };
        SetCapture(h);
        if (v < 0) { if (!ctrl) SelectOnly(p, -1); p.bandBase.clear(); for (auto& e : t.items) p.bandBase.push_back(e.sel); p.band = true; p.bandEnd = p.down; return 0; }
        Entry& e = t.items[t.vis[v]];
        if (checks) {
            RECT c = CheckRect(t, v);
            InflateRect(&c, S(4), S(5));
            if (PtInRect(&c, p.down)) { e.sel = !e.sel; t.focus = t.anchor = v; ReleaseCapture(); SelChanged(p); return 0; }
        }
        RECT arrow = ArrowRect(t, v);
        if (e.isDir() && Expands(t) && PtInRect(&arrow, p.down)) {
            wstring k = Lower(Full(t, e));
            if (!t.open.erase(k)) t.open.insert(k);
            ReleaseCapture();
            Load(p, t);
            return 0;
        }
        p.maybeDrag = true;
        if (shift) MoveFocus(p, v, true, ctrl);
        else if (ctrl) { e.sel = !e.sel; t.focus = t.anchor = v; SelChanged(p); }
        else if (e.sel) { p.clearOnUp = true; t.focus = v; InvalidateRect(h, nullptr, FALSE); }
        else SelectOnly(p, v);
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (p.barGrab >= 0) {
            RECT r, th = ScrollThumb(p);
            GetClientRect(h, &r);
            int page = r.bottom - HeadH();
            scrollTo((int)((long long)(q.y - p.barGrab - HeadH()) * (t.height - page) / std::max(1, page - Height(th))));
            UpdateWindow(h);
            return 0;
        }
        if (p.head >= 0) {
            if (p.head && abs(q.x - p.headAt) > S(8)) p.headMove = true;
            if (p.headMove) { p.headX = q.x; InvalidateRect(h, nullptr, FALSE); }
            return 0;
        }
        {
            RECT r;
            GetClientRect(h, &r);
            bool bar = q.x >= r.right - BarW() && q.y >= HeadH();
            int hc = -1;
            if (q.y < HeadH()) for (auto& k : ColLayout(t)) if (q.x >= k.x && q.x < k.x + k.w) hc = k.idx;
            if (bar != p.barHot || hc != p.hotCol) { p.barHot = bar; p.hotCol = hc; InvalidateRect(h, nullptr, FALSE); TRACKMOUSEEVENT te{ sizeof te, TME_LEAVE, h, 0 }; TrackMouseEvent(&te); }
        }
        if (p.colDrag >= 0) { widths[cols[p.colDrag].key] = cols[p.colDrag].w = std::max(40, MulDiv(q.x - p.colX, 96, dpi)); for (auto& x : P) InvalidateRect(x.list, nullptr, FALSE); return 0; }
        int cy = q.y - HeadH() + t.scroll;
        if (p.band) {
            p.bandEnd = { q.x, cy };
            RECT r;
            GetClientRect(h, &r);
            if (q.y > r.bottom) t.scroll += S(20); else if (q.y < HeadH()) t.scroll -= S(20);
            t.scroll = std::clamp(t.scroll, 0, std::max(0, t.height - (int)r.bottom + HeadH()));
            RECT b{ std::min(p.down.x, p.bandEnd.x), std::min(p.down.y, p.bandEnd.y), std::max(p.down.x, p.bandEnd.x) + 1, std::max(p.down.y, p.bandEnd.y) + 1 };
            int cw = Grid(t) ? ItemW(t) : ColLayout(t).back().x + ColLayout(t).back().w, ch = ItemH(t);
            for (size_t i = 0; i < t.vis.size(); i++) { RECT c{ t.pos[i].x, t.pos[i].y, t.pos[i].x + cw, t.pos[i].y + ch }, o; bool in = IntersectRect(&o, &b, &c), base = t.vis[i] < (int)p.bandBase.size() && p.bandBase[t.vis[i]]; t.items[t.vis[i]].sel = in != base; }
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        if (p.maybeDrag && (w & MK_LBUTTON) && (abs(q.x - p.down.x) > S(5) || abs(cy - p.down.y) > S(5))) {
            p.maybeDrag = p.clearOnUp = false;
            ReleaseCapture();
            if (t.bin) return 0;  // these have made-up names until they are restored
            if (auto d = DataObject(Selected(p))) { auto* s = new DropSource; DWORD fx; DoDragDrop(d.Get(), s, DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK, &fx); s->Release(); Refresh(); }
            return 0;
        }
        int v = HitItem(p, q);
        if (v != p.hot) { p.hot = v; InvalidateRect(h, nullptr, FALSE); TRACKMOUSEEVENT te{ sizeof te, TME_LEAVE, h, 0 }; TrackMouseEvent(&te); }
        return 0;
    }
    case WM_MOUSELEAVE: p.hot = p.hotCol = -1; p.barHot = false; InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_LBUTTONUP:
        if (GetCapture() == h) ReleaseCapture();
        p.colDrag = p.barGrab = -1;
        if (p.head >= 0) {
            int from = p.head, id = cols[from].id;
            p.head = -1;
            if (!p.headMove && ctrl && id != t.sort && !(id >= C_FOLDERSIZE && id < C_PROP)) {  // sort by this as well
                auto it = std::find_if(t.then.begin(), t.then.end(), [&](auto& x) { return x.first == id; });
                if (it != t.then.end()) it->second = !it->second; else t.then.push_back({ id, id == C_DATE || id == C_SIZE || id == C_CREATED });
                SaveView(t);
                Load(p, t);
            } else if (!p.headMove) SetSort(p, id, shift ? true : t.sort == id ? !t.desc : id == C_DATE || id == C_SIZE || id == C_CREATED);
            else {
                vector<wstring> keys;
                bool in = false;
                for (auto& c : ColLayout(t)) {
                    if (!c.idx) continue;
                    if (!in && q.x < c.x + c.w / 2) { keys.push_back(cols[from].key); in = true; }
                    if (c.idx != from) keys.push_back(cols[c.idx].key);
                }
                if (!in) keys.push_back(cols[from].key);
                for (int i : ShownCols(t)) if (i && std::find(keys.begin(), keys.end(), cols[i].key) == keys.end()) keys.push_back(cols[i].key);  // ones with no room right now
                t.show = keys;
                SaveView(t);
            }
            p.headMove = false;
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        InvalidateRect(h, nullptr, FALSE);
        if (p.band) { p.band = false; SelChanged(p); }
        if (p.clearOnUp) { p.clearOnUp = false; SelectOnly(p, HitItem(p, q)); }
        p.maybeDrag = false;
        return 0;
    case WM_LBUTTONDBLCLK: {
        if (q.y >= HeadH() && q.x < Width(p.rc) - BarW() && HitItem(p, q) < 0 && setJ[L"blankUp"].b(true)) { for (auto& g : t.heads) if (int cy = q.y - HeadH() + t.scroll; cy >= g.y && cy < g.y + S(30)) return 0; if (t.results.empty()) Do(L"up"); return 0; }
        if (q.y < HeadH()) { for (auto& k : ColLayout(t)) if (abs(q.x - k.x - k.w) < S(5)) { FitColumn(p, k.idx); return 0; } return SendMessageW(h, WM_LBUTTONDOWN, w, l); } p.maybeDrag = p.clearOnUp = false; int v = HitItem(p, q); if (v >= 0 && t.items[t.vis[v]].isDir() && Expands(t)) { RECT a = ArrowRect(t, v); if (PtInRect(&a, { q.x, q.y - HeadH() + t.scroll })) return SendMessageW(h, WM_LBUTTONDOWN, w, l); } if (v >= 0) OpenItem(p, v, GetKeyState(VK_MENU) < 0, ctrl); return 0; }
    case WM_MBUTTONDOWN: { activate(); int v = HitItem(p, q); if (v >= 0 && (t.items[t.vis[v]].isDir() || Ext(t.items[t.vis[v]].name) == L".lnk")) OpenItem(p, v, true); return 0; }
    case WM_XBUTTONUP: activate(); Back(p, GET_XBUTTON_WPARAM(w) == XBUTTON2); return TRUE;
    case WM_RBUTTONUP: {
        activate();
        if (q.y < HeadH()) { int over = -1; for (auto& k : ColLayout(t)) if (q.x >= k.x && q.x < k.x + k.w) over = k.idx; ClientToScreen(h, &q); HeaderMenu(p, q, over); return 0; }
        for (auto& g : t.heads) if (int cy = q.y - HeadH() + t.scroll; cy >= g.y && cy < g.y + S(30) && HitItem(p, q) < 0) { SelectGroup(p, g.group, false); ClientToScreen(h, &q); GroupMenu(p, g.group, q); return 0; }
        int v = HitItem(p, q);
        if (v < 0) SelectOnly(p, -1); else if (!t.items[t.vis[v]].sel) SelectOnly(p, v);
        ClientToScreen(h, &q);
        ItemMenu(p, q);
        return 0;
    }
    case WM_GETDLGCODE: return DLGC_WANTALLKEYS;
    case WM_CHAR:
        if (w > 32 && !ctrl) { wstring c(1, (wchar_t)w); if (w == L'/' || QuickFor(c)) OpenPalette(c); else StartQuick(pi, c); }
        return 0;
    case WM_KEYDOWN: {
        RECT r;
        GetClientRect(h, &r);
        int page = std::max(1, ((int)r.bottom - HeadH()) / ItemH(t)) * t.cols, f = t.focus;
        switch (w) {
        case VK_DOWN: MoveFocus(p, f < 0 ? 0 : f + t.cols, shift, ctrl); return 0;
        case VK_UP: MoveFocus(p, f < 0 ? 0 : f - t.cols, shift, ctrl); return 0;
        case VK_LEFT: case VK_RIGHT:
            if (Grid(t)) MoveFocus(p, f < 0 ? 0 : f + (w == VK_LEFT ? -1 : 1), shift, ctrl);
            else if (f >= 0 && f < (int)t.vis.size() && t.items[t.vis[f]].isDir() && t.items[t.vis[f]].open == (w == VK_LEFT) && Expands(t)) { wstring k = Lower(Full(t, t.items[t.vis[f]])); if (w == VK_LEFT) t.open.erase(k); else t.open.insert(k); Load(p, t); }
            return 0;
        case VK_HOME: MoveFocus(p, 0, shift, ctrl); return 0;
        case VK_END: MoveFocus(p, (int)t.vis.size() - 1, shift, ctrl); return 0;
        case VK_NEXT: MoveFocus(p, f + page, shift, ctrl); return 0;
        case VK_PRIOR: MoveFocus(p, f - page, shift, ctrl); return 0;
        case VK_SPACE: if (f >= 0 && f < (int)t.vis.size()) { Entry& e = t.items[t.vis[f]]; e.sel = !e.sel; SelChanged(p); } return 0;
        case VK_INSERT: if (f >= 0 && f < (int)t.vis.size()) { Entry& e = t.items[t.vis[f]]; e.sel = !e.sel; t.focus = t.anchor = std::min(f + 1, (int)t.vis.size() - 1); Reveal(p, t.focus); SelChanged(p); } return 0;
        case VK_RETURN: OpenItem(p, f, false, ctrl); return 0;
        case VK_BACK: Do(L"up"); return 0;
        case VK_TAB: if (dual) { act = 1 - pi; SetFocus(A().list); Redraw(); } return 0;
        case VK_ESCAPE: if (t.loading && t.flat != Flat::Off) *t.enough = true; else if (!t.filter.empty()) { t.filter.clear(); Arrange(p); Redraw(); } else if (!t.results.empty()) Back(p); else SelectOnly(p, -1); return 0;
        }
        break;
    }
    }
    return DefWindowProcW(h, m, w, l);
}

// ---------- keys ----------
constexpr int K_CTRL = 0x100, K_SHIFT = 0x200, K_ALT = 0x400;
int ParseKey(const wstring& s) {
    int k = 0;
    size_t a = 0;
    while (a < s.size()) {
        size_t b = s.find(L'+', a + 1);
        if (b == wstring::npos) b = s.size();
        wstring x = Lower(Trim(s.substr(a, b - a)));
        a = b + 1;
        if (x == L"ctrl") k |= K_CTRL; else if (x == L"shift") k |= K_SHIFT; else if (x == L"alt") k |= K_ALT;
        else if (x.size() == 1) k |= LOBYTE(VkKeyScanW(x[0]));
        else if (x[0] == L'f' && _wtoi(x.c_str() + 1) > 0) k |= VK_F1 + _wtoi(x.c_str() + 1) - 1;
        else { static const std::map<wstring, int> n{ { L"enter", VK_RETURN }, { L"space", VK_SPACE }, { L"delete", VK_DELETE }, { L"insert", VK_INSERT }, { L"home", VK_HOME }, { L"end", VK_END }, { L"left", VK_LEFT }, { L"right", VK_RIGHT }, { L"up", VK_UP }, { L"down", VK_DOWN } }; auto i = n.find(x); if (i == n.end()) return 0; k |= i->second; }
    }
    return k & 0xFF ? k : 0;
}
bool HandleKey(const MSG& m) {
    if (m.message != WM_KEYDOWN && m.message != WM_SYSKEYDOWN) return false;
    if (m.hwnd != wnd && !IsChild(wnd, m.hwnd)) return false;
    int k = (int)m.wParam | (GetKeyState(VK_CONTROL) < 0 ? K_CTRL : 0) | (GetKeyState(VK_SHIFT) < 0 ? K_SHIFT : 0) | (GetKeyState(VK_MENU) < 0 ? K_ALT : 0);
    if (k == (K_CTRL | VK_OEM_3)) { Do(L"output"); if (ConsoleUp()) SetFocus(con); return true; }
    if (m.hwnd == con && ConLive()) return false;  // the program gets every other key
    if (k == (K_CTRL | 'J') && std::none_of(commands.begin(), commands.end(), [&](auto& c) { return c.key == k; })) { Do(L"bottom"); return true; }
    bool typing = m.hwnd == edit || m.hwnd == con || m.hwnd == tree || InTool(m.hwnd) || IsChild(I.h, m.hwnd);
    if (m.hwnd == edit && edMode == Ed::Rename && m.wParam == VK_F2) return false;
    if (m.hwnd == tree && (m.wParam == VK_F2 || m.wParam == VK_DELETE)) return false;  // never act on files the keyboard isn't pointing at
    if (typing && !(k & K_ALT) && !(m.wParam >= VK_F1 && m.wParam <= VK_F12)) return false;
    for (auto& c : vector<Command>(commands)) if (c.key == k) { js->Call(c.cb, J::Array()); return true; }
    static const std::map<int, const wchar_t*> keys = [] {
        std::map<int, const wchar_t*> r;
        for (auto& x : std::initializer_list<std::pair<const wchar_t*, const wchar_t*>>{ { L"F2", L"rename" }, { L"F3", L"search" }, { L"F5", L"refresh" }, { L"F7", L"copy-other" }, { L"F8", L"move-other" }, { L"Delete", L"trash" }, { L"Shift+Delete", L"erase" }, { L"Ctrl+C", L"copy" }, { L"Ctrl+X", L"cut" },
                 { L"Ctrl+V", L"paste" }, { L"Ctrl+A", L"all" }, { L"Ctrl+Z", L"undo" }, { L"Ctrl+T", L"newtab" }, { L"Ctrl+W", L"closetab" }, { L"Ctrl+Shift+T", L"reopen" }, { L"Ctrl+Shift+N", L"newfolder" }, { L"Ctrl+H", L"hidden" }, { L"Ctrl+1", L"details" }, { L"Ctrl+2", L"thumbs-on" }, { L"Ctrl+I", L"invert" }, { L"Ctrl+3", L"pics" }, { L"Ctrl+4", L"list" }, { L"Ctrl+Shift+Z", L"undo-list" },
                 { L"Alt+D", L"path" }, { L"Alt+Left", L"back" }, { L"Alt+Right", L"forward" }, { L"Alt+Up", L"up" }, { L"Alt+Enter", L"properties" }, { L"Ctrl+Shift+R", L"reload" }, { L"Ctrl+B", L"flat" }, { L"Ctrl+Shift+B", L"mark" }, { L"Ctrl+Shift+H", L"history" }, { L"Ctrl+K", L"palette" }, { L"Ctrl+E", L"edit-details" }, { L"Alt+0", L"rate0" }, { L"Alt+1", L"rate1" }, { L"Alt+2", L"rate2" }, { L"Alt+3", L"rate3" }, { L"Alt+4", L"rate4" }, { L"Alt+5", L"rate5" } }) r[ParseKey(x.first)] = x.second;
        return r;
    }();
    if (((k & 0xFF) == VK_PRIOR || (k & 0xFF) == VK_NEXT) && (k & K_CTRL)) { NextTab(A(), (k & 0xFF) == VK_PRIOR ? -1 : 1); return true; }
    if ((k & 0xFF) == VK_TAB && (k & K_CTRL)) { NextTab(A(), k & K_SHIFT ? -1 : 1); return true; }
    auto it = keys.find(k);
    if (it == keys.end()) return false;
    Do(it->second);
    return true;
}

// ---------- folder tree ----------
wstring TreePath(HTREEITEM i) {
    wstring r;
    for (; i; i = TreeView_GetParent(tree, i)) {
        wchar_t b[512];
        TVITEMW x{ TVIF_TEXT | TVIF_PARAM, i };
        x.pszText = b;
        x.cchTextMax = 512;
        TreeView_GetItem(tree, &x);
        r = x.lParam ? wstring(b, 2) + L"\\" + r : wstring(b) + (r.empty() ? L"" : L"\\" + r);
    }
    return r;
}
void TreeAdd(HTREEITEM parent, const wstring& name, bool drive, const wstring& full) {
    TVINSERTSTRUCTW s{ parent, TVI_LAST };
    s.itemex.mask = TVIF_TEXT | TVIF_PARAM | TVIF_CHILDREN | TVIF_IMAGE | TVIF_SELECTEDIMAGE;
    s.itemex.pszText = (LPWSTR)name.c_str();
    s.itemex.lParam = drive;
    s.itemex.cChildren = 1;
    Entry e;
    e.attr = FILE_ATTRIBUTE_DIRECTORY;
    e.name = name;
    s.itemex.iImage = s.itemex.iSelectedImage = IconFor(drive ? full : L"xxxx", e);
    TreeView_InsertItem(tree, &s);
}

// Opens the tree at the folder shown in the active pane.
void TreeSync() {
    if (!showTree || A().t().path.empty() || !A().t().results.empty()) return;
    wstring want = A().t().path;
    if (SameText(TreePath(TreeView_GetSelection(tree)), want)) return;
    vector<wstring> up;
    for (wstring d = want; !d.empty(); d = Parent(d)) up.push_back(d);
    HTREEITEM at = TreeView_GetRoot(tree), found = nullptr;
    for (auto d = up.rbegin(); d != up.rend(); ++d) {
        while (at && !SameText(TreePath(at), *d)) at = TreeView_GetNextSibling(tree, at);
        if (!at) break;
        found = at;
        if (d + 1 != up.rend()) { TreeView_Expand(tree, at, TVE_EXPAND); at = TreeView_GetChild(tree, at); }
    }
    if (found) { TreeView_SelectItem(tree, found); TreeView_EnsureVisible(tree, found); }
}

#include "context.h"

// ---------- what addons can call ----------
void PaintInfoNow() { HDC s = GetDC(nullptr), d = CreateCompatibleDC(s); RECT c; GetClientRect(I.h, &c); HBITMAP b = CreateCompatibleBitmap(s, std::max<int>(1, c.right), std::max<int>(1, c.bottom)); auto o = SelectObject(d, b); PaintInfo(d, c); SelectObject(d, o); DeleteObject(b); DeleteDC(d); ReleaseDC(nullptr, s); }
J Fail(const wstring& s) { J j; j.set(L"__error", s); return j; }
wstring JsLogPath() { return Join(dataDir, L"addon-log.txt"); }
void AddonError(const wstring& e) {
    Toast(L"Addon problem: " + e.substr(0, e.find(L'\n')));
    string old;
    ReadAll(JsLogPath(), old);
    if (old.size() > 200000) old.erase(0, 100000);
    SYSTEMTIME s;
    GetLocalTime(&s);
    char b[40];
    sprintf_s(b, "%02d:%02d:%02d  ", s.wHour, s.wMinute, s.wSecond);
    WriteAll(JsLogPath(), old + b + U8(e) + "\r\n");
}
bool Snapshot(const wstring& file);
bool SavePng(HBITMAP b, const wstring& file);
J TabJ(const Tab& t) {
    J j, g;
    j.set(L"path", t.path).set(L"name", t.name).set(L"lock", J(t.lock)).set(L"color", ColorText(t.color));
    if (t.flat != Flat::Off) j.set(L"flat", (int)t.flat);
    if (t.bin) j.set(L"bin", J(true));
    if (auto x = GroupBy(t.group)) j.set(L"group", g.set(L"id", x->id).set(L"name", x->name).set(L"color", ColorText(x->color)).set(L"shut", J(x->shut)));
    return j;
}
std::unique_ptr<Tab> TabFrom(const J& j) {  // older sessions stored just the path
    auto t = std::make_unique<Tab>();
    t->path = t->deep = j.t == J::Str ? j.s : j[L"path"].str();
    t->name = j[L"name"].str(); t->lock = j[L"lock"].b(); t->color = ParseColor(j[L"color"].str());
    t->flat = t->path.empty() ? Flat::Off : (Flat)std::clamp(j[L"flat"].i(), 0, 3);
    t->fresh = true;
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
J Host(const wstring& op, const J& a) {
    auto S0 = [&](int i) { return a.at(i).str(); };
    auto cbk = [](int id, J v, const wstring& err = L"") { if (js) js->Call(id, J::Array().push(v).push(err)); };
    if (op.rfind(L"pane.", 0) == 0) {
        int i = a.at(0).i() ? 1 - act : act;
        Pane& p = P[i];
        Tab& t = p.t();
        if (op == L"pane.path") return t.path;
        if (op == L"pane.shown") return J(dual || &p == &A());
        if (op == L"pane.items") { J r = J::Array(); for (int v : t.vis) if (!a.at(1).b() || t.items[v].sel) r.push(ItemJ(t, t.items[v])); return r; }
        if (op == L"pane.go") { if (a.at(2).b()) NewTab(p, S0(1)); else Go(p, S0(1)); }
        if (op == L"pane.select") { std::set<wstring> n; for (auto& s : a.at(1).list()) n.insert(Lower(s));  // names or full paths
             int f = -1; for (int v = 0; v < (int)t.vis.size(); v++) { Entry& e = t.items[t.vis[v]]; e.sel = n.count(Lower(e.name)) || n.count(Lower(Full(t, e))); if (e.sel && f < 0) f = v; } if (f >= 0) { t.focus = t.anchor = f; Reveal(p, f); } UpdateFacts(p); SetTimer(wnd, 7, 120, nullptr); InvalidateRect(p.list, nullptr, FALSE); InvalidateRect(wnd, nullptr, FALSE); PostUI([s = t.path] { Fire(L"select", s); }); }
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
            for (int k = 0; k < (int)p.tabs.size(); k++) { Tab& x = *p.tabs[k]; r.push(TabJ(x).set(L"current", J(k == p.cur))); }
            return r;
        }
        if (op == L"pane.tab") { act = i; SetTab(p, a.at(1).i()); SetFocus(p.list); }
        if (op == L"pane.settabs") {
            if (a.at(1).a.empty()) return Fail(L"There must be at least one tab");
            EndEdit(false);
            for (auto& x : p.tabs) *x->stop = true;
            p.tabs.clear();
            p.cur = 0;
            for (auto& x : a.at(1).a) { if (x[L"current"].b()) p.cur = (int)p.tabs.size(); p.tabs.push_back(TabFrom(x)); }
            TidyGroups();
            SetTab(p, p.cur);
        }
        if (op == L"pane.show") {
            vector<Entry> v;
            vector<wstring> groups;
            size_t at = 0;
            for (auto& f : a.at(2).list()) {
                wstring g = a.at(3).at(at++).str();
                WIN32_FILE_ATTRIBUTE_DATA d;
                if (!GetFileAttributesExW(LongPath(f).c_str(), GetFileExInfoStandard, &d)) continue;
                Entry e;
                e.name = Leaf(f); e.dir = Parent(f); e.attr = d.dwFileAttributes; e.mt = d.ftLastWriteTime; e.ct = d.ftCreationTime; e.size = (uint64_t)d.nFileSizeHigh << 32 | d.nFileSizeLow;
                if (!a.at(3).a.empty()) { if (groups.empty() || groups.back() != g) groups.push_back(g); e.group = (int)groups.size() - 1; }
                v.push_back(std::move(e));
            }
            if (!dual && &p != &A()) Do(L"dual");  // it can't be seen otherwise
            ShowResults(p, S0(1), std::move(v), groups);
        }
        return J();
    }
    if (op == L"reg.button") buttons.push_back({ S0(1), S0(2), S0(3), a.at(4).i(), a.at(5).i() });
    else if (op == L"reg.command") { int k = S0(2).empty() ? 0 : ParseKey(S0(2)); if (!S0(2).empty() && !k) return Fail(L"Can't read the shortcut \"" + S0(2) + L"\""); commands.push_back({ S0(1) + (S0(2).empty() ? L"" : L"\t" + S0(2)), k, a.at(3).i(), S0(4) }); }
    else if (op == L"reg.menu") menus.push_back({ S0(1), a.at(2).i(), a.at(3).i(), S0(4) });
    else if (op == L"reg.search") { searchHint = S0(1); searchCb = a.at(2).i(); searchMenu = a.at(3).i(); }
    else if (op == L"search.hint") { searchHint = S0(0); InvalidateRect(wnd, nullptr, FALSE); }
    else if (op == L"reg.status") statusCbs.push_back(a.at(1).i());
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
        for (int i = 0; i < 2; i++) {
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
        if (!r) PostUI([=] { cbk(cb, J(), err); });
        else if (r->done) PostUI([=] { J v; cbk(cb, v.set(L"code", 0)); });
    } else if (op == L"open") {
        wstring args = a.at(1)[L"args"].str(), verb = a.at(1)[L"verb"].str(), dir = a.at(1)[L"cwd"].str();
        if (verb.empty() && args.empty()) {  // folders open here
            if (wstring d = ShellName(S0(0)) || IsDir(S0(0)) ? S0(0) : LinkedFolder(S0(0)); !d.empty()) { NewTab(A(), d); return J(); }
        }
        if (verb.empty() && args.empty() && OpenInConsole(S0(0), {}, dir.empty() ? Parent(S0(0)) : dir)) return J();
        if (!OpenOutside(verb.c_str(), S0(0), args, dir)) return Fail(L"Couldn't open " + S0(0));
    }
    else if (op == L"toast") Toast(S0(0));
    else if (op == L"error") AddonError(S0(0));
    else if (op == L"log") { string old; ReadAll(JsLogPath(), old); WriteAll(JsLogPath(), old + U8(S0(0) + L": " + S0(1)) + "\r\n"); }
    else if (op == L"ask") { wstring s = S0(1); if (testMode) return s; return Ask(S0(0), s) ? J(s) : J(); }
    else if (op == L"confirm") return testMode || MessageBoxW(wnd, S0(0).c_str(), L"Tandem", MB_OKCANCEL | MB_ICONQUESTION) == IDOK;
    else if (op == L"act") Do(S0(0));
    else if (op == L"buttons") { J r = J::Array(); for (auto& b : buttons) r.push(b.label); return r; }
    else if (op == L"datadir") return dataDir;
    else if (op == L"usualbars") return DefaultBars();
    else if (op == L"clip.get") {
        wstring s;
        if (OpenClipboard(wnd)) { if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) if (auto* q = (const wchar_t*)GlobalLock(h)) { s.assign(q, wcsnlen(q, GlobalSize(h) / 2)); GlobalUnlock(h); } CloseClipboard(); }
        return s;
    } else if (op == L"clip.set") {
        wstring s = S0(0);
        if (OpenClipboard(wnd)) { EmptyClipboard(); HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (s.size() + 1) * 2); memcpy(GlobalLock(h), s.c_str(), (s.size() + 1) * 2); GlobalUnlock(h); SetClipboardData(CF_UNICODETEXT, h); CloseClipboard(); }
    } else if (op == L"listfile") {
        wchar_t d[MAX_PATH], f[MAX_PATH];
        GetTempPathW(MAX_PATH, d);
        if (!GetTempFileNameW(d, L"tdm", 0, f)) return Fail(L"Couldn't create a temporary file");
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
    else if (op == L"env") { wstring s = Expand(L"%" + S0(0) + L"%"); return s == L"%" + S0(0) + L"%" ? L"" : s; }
    else if (op == L"fmtsize") return FmtSize((uint64_t)a.at(0).num());
    else if (op == L"foldersize") {
        int cb = a.at(0).i();
        wstring d = S0(1);
        auto stop = A().t().stop;
        for (auto& p : P) if (p.t().path == Parent(d)) stop = p.t().stop;
        sizePool.add([=] { uint64_t n = FolderSize(d, *stop); bool cut = *stop; PostUI([=] { cbk(cb, cut ? J() : J((double)n)); }); });
    } else if (op == L"disk") { ULARGE_INTEGER f{}, t{}; GetDiskFreeSpaceExW(S0(0).c_str(), &f, &t, nullptr); J r; return r.set(L"free", (double)f.QuadPart).set(L"total", (double)t.QuadPart); }
    else if (op == L"everything") { int id = ++evId; evWait[id] = a.at(0).i(); if (!EverythingQuery(wnd, S0(1), a.at(2).i(5000), id, a.at(3).i())) { evWait.erase(id); int cb = a.at(0).i(); PostUI([=] { cbk(cb, J(), L"Everything isn't running"); }); } }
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
    else if (testMode && op == L"test.right") {  // right-clicks: [x, y] in the window, ["list", x, y], ["info", start of a tip], ["tip", start of a tip], ["exact", tip], ["place", path], ["tree"], ["inside", folder] for the first entry of the open list of its folders, or ["zones"]; then the entry to choose, if any. Returns what the menu offered
        const J& w = a.at(0);
        wstring kind = w.at(0).t == J::Str ? w.at(0).s : L"";
        auto starts = [&](const wstring& s) { return s.rfind(w.at(1).str(), 0) == 0; };
        if (kind == L"zones") { J r = J::Array(); for (auto& z : zones) if (!z.menu) r.push(z.tip); return r; }  // those with nothing to offer
        testAsk = true; testWant = S0(1); testLabels = J::Array();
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
        testAsk = false;
        return testLabels;
    }
    else if (testMode && op == L"test.search") {  // picks a line of the search menu if given, then searches
        if (a.at(1).t == J::Num) { testPick = a.at(1).i(); OpenSearchMenu(); testPick = 0; }
        if (js && !S0(0).empty()) js->Call(searchCb, J::Array().push(S0(0)));
        return searchHint;
    }
    else if (testMode && op == L"test.console") {  // ("type", text), ("key", code), ("stop"), ("height", pixels), ("drag", to this height), ("all"), ("copied"); then what is there
        wstring k = S0(0);
        if (k == L"type") for (wchar_t c : S0(1)) SendMessageW(con, WM_CHAR, c, 0);
        if (k == L"key") SendMessageW(con, WM_KEYDOWN, a.at(1).i(), 0);
        if (k == L"stop") StopRun(shown);
        if (k == L"close" && shown) CloseRun(shown);
        if (k == L"finished") CloseFinished();
        if (k == L"height") { dockH = a.at(1).i(); Layout(); }
        if (k == L"drag") {
            RECT c;
            GetClientRect(wnd, &c);
            int from = dockBar.top + 1, to = c.bottom - S(a.at(1).i());
            SendMessageW(wnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(400, from));
            for (int i = 1; i <= 20; i++) SendMessageW(wnd, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(400, from + (to - from) * i / 20));
            SendMessageW(wnd, WM_LBUTTONUP, 0, MAKELPARAM(400, to));
        }
        if (k == L"all") { ConAll(); return shown && shown->term ? shown->term->text(ConFrom(), ConTo()) : L""; }
        J v, rs = J::Array();
        for (auto& r : runs) { J x; rs.push(x.set(L"title", r->title).set(L"done", J(r->done)).set(L"code", (double)r->code).set(L"how", (int)r->how).set(L"command", r->command)); }
        return v.set(L"open", J(dockOn && !front)).set(L"shut", J(dockShut)).set(L"height", dockH).set(L"runs", rs).set(L"title", shown ? shown->title : L"").set(L"live", J(ConLive())).set(L"text", shown && shown->term ? shown->term->all() : L"").set(L"cols", shown && shown->term ? shown->term->cols : 0).set(L"rows", shown && shown->term ? shown->term->rows : 0).set(L"styles", shown && shown->term ? (int)shown->term->styles.size() : 0);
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
    } else if (testMode && op == L"test.edit") {  // renames the focused item with these keys
        BeginRename(A());
        for (auto& k : a.at(0).a) if (k.t == J::Str) RecaseName(k.s[0]); else SendMessageW(edit, WM_KEYDOWN, k.i(), 0);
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
        Tab& t = A().t();
        J it = J::Array();
        for (int v : t.vis) if (t.items[v].sel) it.push(ItemJ(t, t.items[v]));
        for (auto& x : vector<MenuItem>(menus)) if (x.label == S0(0) && (!x.when || js->Call(x.when, J::Array().push(it)).b())) { js->Call(x.cb, J::Array().push(it)); return true; }
        return false;
    } else if (testMode && op == L"test.fill") { if (!front) return false; for (auto& x : a.at(0).o) PanelSet(*front, x.first, x.second); if (js && front->change) js->Call(front->change, J::Array().push(PanelValues(*front))); }
    else if (testMode && op == L"test.pick") testPick = a.at(0).i();
    else if (testMode && op == L"test.cell") { if (js && front) js->Call(front->cell, J::Array().push(a.at(0)).push(J())); }
    else if (testMode && op == L"test.panelvalue") { if (front) for (auto& c : front->rw.c) if (c.key == S0(0)) return CellValue(c); }
    else if (testMode && op == L"test.press") { if (js && front) js->Call(front->press, J::Array().push(a.at(0).i()).push(PanelValues(*front))); }
    else if (testMode && op == L"test.tools") {  // ("show" or "close", title), ("esc"); then what the bottom panel holds
        for (size_t i = 0; i < tools.size(); i++) if (tools[i]->title == S0(1)) { int id = tools[i]->id; if (S0(0) == L"show") ShowDock(tools[i].get()); if (S0(0) == L"close") CloseTool(id); break; }
        if (S0(0) == L"esc" && front) CloseTool(front->id);
        J r, ts = J::Array();
        for (auto& t : tools) ts.push(t->title);
        return r.set(L"tabs", ts).set(L"front", front ? front->title : L"").set(L"up", J(DockUp())).set(L"shut", J(dockShut)).set(L"tall", dockOn ? MulDiv([] { RECT c; GetClientRect(wnd, &c); return (int)c.bottom; }() - dockBar.top, 96, dpi) : 0);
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
    else if (testMode && op == L"test.act") Do(S0(0));
    else if (testMode && op == L"test.group") {  // ("new", [tabs], name), ("add", [tabs], id), ("leave", [tabs]), ("fold", id, shut), ("close", id), ("move", id, to); then every group
        wstring k = S0(0);
        vector<int> n;
        for (auto& x : a.at(1).a) n.push_back(x.i());
        if (k == L"new") NewGroup(A(), n, S0(2)); if (k == L"add") AddToGroup(A(), n, a.at(2).i()); if (k == L"leave") LeaveGroup(A(), n);
        if (k == L"fold") FoldGroup(act, a.at(1).i(), a.at(2).b()); if (k == L"close") CloseTabs(A(), [&](int j) { return A().tabs[j]->group == a.at(1).i(); });
        if (k == L"move") MoveGroup(act, a.at(1).i(), 1 - act, a.at(2).i()); if (k == L"save") SaveGroupMark(A(), *GroupBy(a.at(1).i())); if (k == L"next") NextTab(A(), 1); if (k == L"window") { TabsToWindow(act, n); return lastWindow; } if (k == L"across") TabsAcross(act, n);
        J r = J::Array();
        for (auto& g : tabGroups) { J x; r.push(x.set(L"id", g.id).set(L"name", g.name).set(L"shut", J(g.shut)).set(L"here", GroupSize(A(), g.id)).set(L"other", GroupSize(P[1 - act], g.id))); }
        return r;
    } else if (testMode && op == L"test.bars") {  // ("drop", [paths], x, y) as if files were let go there, ("press", bar, item), ("mark", path), ("custom", open)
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
            wstring says = barDrop.text;
            fx = 7; t->Drop(d.Get(), keys & ~MK_LBUTTON, { q.x, q.y }, &fx);
            t->Release();
            return says;
        }
        if (k == L"press") Press(barsJ.a[a.at(1).i()][L"items"].at(a.at(2).i()), {}, a.at(3).b());
        if (k == L"mark") AddMark(S0(1)); if (k == L"custom") { Customize(a.at(1).b()); if (a.at(2).t == J::Num) { selBar = a.at(2).i(); selItem = a.at(3).i(); CustomRedraw(); Redraw(); } }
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
    else if (testMode && op == L"test.key") { MSG m{ A().list, WM_KEYDOWN, (WPARAM)a.at(0).i() }; if (!HandleKey(m)) SendMessageW(m.hwnd, m.message, m.wParam, 0); }
    else if (testMode && op == L"test.zoom") {  // turns the wheel with Ctrl held over a pane (0 this one, 1 the other), then reports both sizes
        if (int z = a.at(1).i()) SendMessageW(P[a.at(0).i() ? 1 - act : act].list, WM_MOUSEWHEEL, MAKEWPARAM(MK_CONTROL, z * WHEEL_DELTA), 0);
        J r;
        return r.set(L"here", A().thumbPx).set(L"other", P[1 - act].thumbPx).set(L"hud", A().hud).set(L"otherHud", P[1 - act].hud);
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
    while (!tools.empty()) CloseTool(tools.back()->id);
    marks.clear(); markRules.clear(); quicks.clear();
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
    Redraw();
    SyncSections();
    Fire(L"start");
}
void CALLBACK OnAddonChange(void*, BOOLEAN) { PostMessageW(wnd, WM_APP + 3, 0, 0); }

// ---------- saving and restoring ----------
void SaveSoon() { if (!testMode) SetTimer(wnd, 9, 15000, nullptr); }  // a crash or power cut then costs little
void SaveSession() {
    if (extraWindow) return;  // the first window's tabs and settings are the ones to keep
    SaveHistory();
    J j, ps = J::Array();
    for (auto& p : P) { J q, ts = J::Array(); for (auto& t : p.tabs) ts.push(TabJ(*t)); ps.push(q.set(L"cur", p.cur).set(L"tabs", ts).set(L"zoom", ZoomPercent(p.thumbPx))); }
    WINDOWPLACEMENT wp{ sizeof wp };
    GetWindowPlacement(wnd, &wp);
    J r = J::Array();
    r.push((int)wp.rcNormalPosition.left).push((int)wp.rcNormalPosition.top).push((int)wp.rcNormalPosition.right).push((int)wp.rcNormalPosition.bottom);
    J ww = J::Object();
    for (auto& x : widths) ww.set(x.first.c_str(), x.second);
    j.set(L"widths", ww).set(L"panes", ps).set(L"active", act).set(L"dual", J(dual)).set(L"tree", J(showTree)).set(L"details", J(showDetail)).set(L"sideWidth", detailW).set(L"bottomHeight", dockH).set(L"settings", setJ).set(L"used", [] { J u = J::Object(); for (auto& x : usedValues) u.set(x.first.c_str(), ToJ(x.second)); return u; }()).set(L"hidden", J(hidden)).set(L"split", split).set(L"window", r).set(L"max", J(openMax || wp.showCmd == SW_SHOWMAXIMIZED)).set(L"addonsOff", offJ).set(L"views", viewsJ);
    WriteAll(Join(dataDir, L"session.json"), U8(Dump(j, true)));
}
bool SavePng(HBITMAP b, const wstring& file) {
    Com<IWICImagingFactory> f; Com<IWICBitmap> bm; Com<IWICStream> st; Com<IWICBitmapEncoder> en; Com<IWICBitmapFrameEncode> fr;
    WICPixelFormatGUID pf = GUID_WICPixelFormat24bppBGR;
    return SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&f))) && SUCCEEDED(f->CreateBitmapFromHBITMAP(b, nullptr, WICBitmapIgnoreAlpha, &bm)) && SUCCEEDED(f->CreateStream(&st)) && SUCCEEDED(st->InitializeFromFilename(file.c_str(), GENERIC_WRITE)) &&
        SUCCEEDED(f->CreateEncoder(GUID_ContainerFormatPng, nullptr, &en)) && SUCCEEDED(en->Initialize(st.Get(), WICBitmapEncoderNoCache)) && SUCCEEDED(en->CreateNewFrame(&fr, nullptr)) && SUCCEEDED(fr->Initialize(nullptr)) && SUCCEEDED(fr->SetPixelFormat(&pf)) && SUCCEEDED(fr->WriteSource(bm.Get(), nullptr)) && SUCCEEDED(fr->Commit()) && SUCCEEDED(en->Commit());
}
// Draws the window to a file without it being on screen. Used by the tests.
bool Snapshot(const wstring& file) {
    RECT r;
    GetClientRect(wnd, &r);
    HDC s = GetDC(nullptr), m = CreateCompatibleDC(s);
    HBITMAP b = CreateCompatibleBitmap(s, r.right, r.bottom);
    auto o = SelectObject(m, b);
    PaintMain(m, r);
    auto child = [&](HWND h, auto f) { RECT q; GetWindowRect(h, &q); MapWindowPoints(nullptr, wnd, (POINT*)&q, 2); HDC d = CreateCompatibleDC(s); RECT c{ 0, 0, Width(q), Height(q) }; HBITMAP x = CreateCompatibleBitmap(s, c.right, c.bottom); auto oo = SelectObject(d, x); Fill(d, c, C::field); f(d, h); BitBlt(m, q.left, q.top, c.right, c.bottom, d, 0, 0, SRCCOPY); SelectObject(d, oo); DeleteObject(x); DeleteDC(d); };
    for (int i = 0; i < 2; i++) if (dual || i == act) child(P[i].list, [&](HDC d, HWND h) { RECT c; GetClientRect(h, &c); PaintList(P[i], d, c); });
    auto print = [](HDC d, HWND h) { SendMessageW(h, WM_PRINT, (WPARAM)d, PRF_CLIENT | PRF_NONCLIENT | PRF_ERASEBKGND); };
    if (showTree) child(tree, print);
    if (ConsoleUp()) child(con, [&](HDC d, HWND h) { RECT c; GetClientRect(h, &c); PaintConsole(d, c); });
    if (DockUp() && front) child(front->h, print);
    if (showDetail) child(I.h, [&](HDC d, HWND h) { RECT c; GetClientRect(h, &c); PaintInfo(d, c); if (!I.key.empty()) { DrainUI(); RECT e; GetWindowRect(I.edit, &e); MapWindowPoints(nullptr, h, (POINT*)&e, 2); SetViewportOrgEx(d, e.left, e.top, nullptr); print(d, I.edit); SetViewportOrgEx(d, 0, 0, nullptr); } });
    if (pal.h) { RECT c; GetClientRect(pal.h, &c); HDC d = CreateCompatibleDC(s); HBITMAP x = CreateCompatibleBitmap(s, c.right, c.bottom); auto oo = SelectObject(d, x); PaintPal(d, c); SetViewportOrgEx(d, S(38), S(13), nullptr); print(d, pal.edit); SetViewportOrgEx(d, 0, 0, nullptr); BitBlt(m, (r.right - c.right) / 2, S(60), c.right, c.bottom, d, 0, 0, SRCCOPY); SelectObject(d, oo); DeleteObject(x); DeleteDC(d); }
    SelectObject(m, o);
    bool ok = SavePng(b, file);
    DeleteObject(b);
    DeleteDC(m);
    ReleaseDC(nullptr, s);
    return ok;
}
void MakeFonts() {
    for (HFONT f : { fItalic, fUi, fSmall, fBold, fGlyph, fTool, fTiny, fMono, fMonoBold }) if (f) DeleteObject(f);
    auto mk = [](int px, int w, const wchar_t* n) { return CreateFontW(-S(px), 0, 0, 0, w, 0, 0, 0, DEFAULT_CHARSET, 0, 0, wcsstr(n, L"MDL2") ? ANTIALIASED_QUALITY : CLEARTYPE_QUALITY, 0, n); };
    fUi = mk(12, 400, L"Segoe UI"); { LOGFONTW lf; GetObjectW(fUi, sizeof lf, &lf); lf.lfItalic = TRUE; fItalic = CreateFontIndirectW(&lf); } fSmall = mk(11, 400, L"Segoe UI"); fBold = mk(13, 600, L"Segoe UI"); fGlyph = mk(12, 400, L"Segoe MDL2 Assets"); fTool = mk(16, 400, L"Segoe MDL2 Assets"); fTiny = mk(8, 400, L"Segoe MDL2 Assets"); fMono = mk(12, 400, L"Consolas"); fMonoBold = mk(12, 700, L"Consolas");
    for (HWND h : { lineEdit, tree, I.edit }) SendMessageW(h, WM_SETFONT, (WPARAM)fUi, TRUE);
    SendMessageW(tileEdit, WM_SETFONT, (WPARAM)fSmall, TRUE);
    ConFonts();
}

// ---------- main window ----------
// Ends the program at once. Waiting for the main loop to see a quit message isn't enough: a menu or dialog further in can take it, and the program would stay on without a window.
void Leave() {
    RemoveTray();
    if (js && !js->busy()) js->Stop();
    OleFlushClipboard();
    ExitProcess(0);  // worker threads may still be inside a slow drive
}
LRESULT CALLBACK MainProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    static int dragSplit = 0;  // 1 between the panes, 2 the side column, 3 the bottom panel
    static int dockWas = 0;     // how tall the bottom panel was before its edge was dragged
    static int crumbDrag = -1;  // the pane whose folder is being dragged out of its path box
    static POINT downAt{};
    POINT q{ GET_X_LPARAM(l), GET_Y_LPARAM(l) };
    auto zoneAt = [&](POINT p) { for (int i = (int)zones.size() - 1; i >= 0; i--) if (PtInRect(&zones[i].r, p)) return i; return -1; };
    static bool menuNew = false;
    if (m == WM_INITMENUPOPUP) menuNew = true;
    if (m == WM_ENTERIDLE && w == MSGF_MENU && menuNew) { menuNew = false; RedrawWindow((HWND)l, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_UPDATENOW); }
    if (shellMenu && (m == WM_INITMENUPOPUP || m == WM_DRAWITEM || m == WM_MEASUREITEM || m == WM_MENUCHAR)) {
        Com<IContextMenu3> c3; Com<IContextMenu2> c2; LRESULT r = 0;
        if (SUCCEEDED(shellMenu.As(&c3))) { if (SUCCEEDED(c3->HandleMenuMsg2(m, w, l, &r))) return r; }
        else if (SUCCEEDED(shellMenu.As(&c2)) && SUCCEEDED(c2->HandleMenuMsg(m, w, l))) return 0;
    }
    if (taskbarCreated && m == taskbarCreated) { AddTray(); return 0; }  // Explorer started again
    switch (m) {
    case WM_TRAY: TrayEvent(l); return 0;
    case WM_ENDSESSION: if (w) SaveSession(); return 0;
    case WM_UICALL: DrainUI(); return 0;
    case WM_APP + 2: SetTimer(h, 10 + (UINT_PTR)w, P[w].t().flat == Flat::Off ? 250 : std::clamp(P[w].t().walkMs * 3, 500, 20000), nullptr); return 0;
    case WM_DEVICECHANGE: ReadDrives(true); return TRUE;
    case WM_APP + 3: SetTimer(h, 5, 300, nullptr); return 0;
    case WM_TIMER:
        KillTimer(h, w);
        if (w == 2) { toastText.clear(); InvalidateRect(h, nullptr, FALSE); }
        if (w == 5) {
            if (addonWait) UnregisterWaitEx(addonWait, INVALID_HANDLE_VALUE);
            addonWait = nullptr;
            FindNextChangeNotification(addonChange);
            RegisterWaitForSingleObject(&addonWait, addonChange, OnAddonChange, nullptr, INFINITE, WT_EXECUTEONLYONCE);
            LoadAddons();
        }
        if (w == 6 && holdZone >= 0 && holdZone < (int)zones.size() && zones[holdZone].menu) { holdFired = true; ReleaseCapture(); auto f = zones[holdZone].menu; POINT c{ zones[holdZone].r.left, zones[holdZone].r.bottom }; ClientToScreen(h, &c); f(c); }
        if (w == 7) InfoSync();
        if (w == 8) { CheckUpdate(); SetTimer(h, 8, 2000, nullptr); }
        if (w == 9) SaveSession();
        if (w == 20 || w == 21) Load(P[w - 20], P[w - 20].t());
        if (w == 10 || w == 11) {
            Pane& p = P[w - 10];
            if (!p.change) return 0;
            if (p.wait) UnregisterWaitEx(p.wait, INVALID_HANDLE_VALUE);
            p.wait = nullptr;
            FindNextChangeNotification(p.change);
            RegisterWaitForSingleObject(&p.wait, p.change, OnFolderChange, (void*)(INT_PTR)(w - 10), INFINITE, WT_EXECUTEONLYONCE);
            if (p.t().loading) SetTimer(h, w, 500, nullptr); else if (edMode != Ed::Rename) Load(p, p.t());
        }
        return 0;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); Buffered(h, dc, PaintMain); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_CAPTURECHANGED: if (TD.on || BD.on) { TD = {}; BD = {}; TidyGroups(); InvalidateRect(h, nullptr, FALSE); } return 0;
    case WM_SIZE: if (w != SIZE_MINIMIZED) { EndEdit(false); Layout(); } return 0;
    case WM_GETMINMAXINFO: ((MINMAXINFO*)l)->ptMinTrackSize = { S(640), S(360) }; return 0;
    case WM_DPICHANGED: { dpi = HIWORD(w); MakeFonts(); auto* r = (RECT*)l; SetWindowPos(h, nullptr, r->left, r->top, Width(*r), Height(*r), SWP_NOZORDER); Layout(); return 0; }
    case WM_SETFOCUS: SetFocus(A().list); return 0;
    case WM_SETCURSOR: { POINT c; GetCursorPos(&c); ScreenToClient(h, &c); if ((HWND)w == h && ((dual && PtInRect(&splitR, c)) || (showDetail && PtInRect(&sideR, c)))) { SetCursor(LoadCursor(nullptr, IDC_SIZEWE)); return TRUE; } if ((HWND)w == h && OnDockEdge(c)) { SetCursor(LoadCursor(nullptr, IDC_SIZENS)); return TRUE; } break; }
    case WM_LBUTTONDOWN: {
        dragSplit = dual && PtInRect(&splitR, q) ? 1 : showDetail && PtInRect(&sideR, q) ? 2 : OnDockEdge(q) ? 3 : 0;
        if (dragSplit) { dockWas = dockH; SetCapture(h); return 0; }
        StripDown(q);
        crumbDrag = -1;
        for (int i = 0; i < 2; i++) if ((dual || i == act) && q.y >= P[i].pathR.top && q.y < P[i].pathR.bottom && q.x >= P[i].pathR.left + S(114) && q.x < P[i].pathR.left + S(136) && P[i].t().results.empty() && !P[i].t().path.empty()) crumbDrag = i;
        downAt = q;
        if (BarDown(q)) { holdZone = -1; SetCapture(h); return 0; }
        int z = zoneAt(q);
        holdZone = z; holdFired = false;
        SendMessageW(tipWnd, TTM_POP, 0, 0);
        SetCapture(h);
        if (z >= 0 && zones[z].hold) SetTimer(h, 6, 450, nullptr);
        return 0;
    }
    case WM_LBUTTONUP: {
        KillTimer(h, 6);
        crumbDrag = -1;
        bool ctrl = w & MK_CONTROL, moved = !dragSplit && (StripUp(ctrl) | BarUp(q, ctrl));  // before letting go of the mouse, which cancels a drag
        if (GetCapture() == h) ReleaseCapture();
        if (dragSplit) { dragSplit = 0; return 0; }
        if (moved) { holdZone = -1; InvalidateRect(h, nullptr, FALSE); return 0; }
        int z = zoneAt(q);
        static ULONGLONG lastBlank = 0;
        for (int i = 0; i < 2; i++) if (z < 0 && (dual || i == act) && PtInRect(&P[i].tabsR, q)) {  // double-click beside the tabs opens one
            ULONGLONG now = GetTickCount64();
            if (now - lastBlank < GetDoubleClickTime()) { lastBlank = 0; act = i; NewTab(P[i], P[i].t().path); } else lastBlank = now;
            break;
        }
        if (!holdFired && z >= 0 && z == holdZone && zones[z].click) { auto f = zones[z].click; clickShift = w & MK_SHIFT; f(w & MK_CONTROL); clickShift = false; }
        holdZone = -1;
        return 0;
    }
    case WM_MBUTTONUP: { int z = zoneAt(q); if (z >= 0 && zones[z].middle) { auto f = zones[z].middle; f(); } return 0; }
    case WM_RBUTTONUP: { int z = zoneAt(q); if (z >= 0 && zones[z].menu && !(dual && PtInRect(&splitR, q)) && !(showDetail && PtInRect(&sideR, q))) { auto f = zones[z].menu; ClientToScreen(h, &q); f(q); } else AreaMenu(q); return 0; }
    case WM_MENURBUTTONUP: PlaceInMenu((HMENU)l, (int)w); return 0;
    case WM_MOUSEMOVE: {
        if ((w & MK_LBUTTON) && StripMove(q, w & MK_CONTROL)) { KillTimer(h, 6); return 0; }
        if ((w & MK_LBUTTON) && BarMove(q, w & MK_CONTROL) && BD.on) { KillTimer(h, 6); SetCursor(LoadCursor(nullptr, BD.aim.bar < 0 && !customizing ? IDC_NO : IDC_ARROW)); return 0; }
        if (crumbDrag >= 0 && (w & MK_LBUTTON) && abs(q.x - downAt.x) + abs(q.y - downAt.y) > S(8)) {
            wstring path = P[crumbDrag].t().path;
            crumbDrag = holdZone = -1;
            ReleaseCapture();
            if (auto d = DataObject({ path })) { auto* s = new DropSource; DWORD fx; DoDragDrop(d.Get(), s, DROPEFFECT_COPY | DROPEFFECT_LINK, &fx); s->Release(); }
            return 0;
        }
        if (dragSplit == 2) { RECT r; GetClientRect(h, &r); detailW = std::clamp(MulDiv(r.right - q.x, 96, dpi), 180, 1200); Layout(); return 0; }
        if (dragSplit == 3) { RECT r; GetClientRect(h, &r); DragDock(MulDiv(r.bottom - q.y, 96, dpi), dockWas); return 0; }
        if (dragSplit) { RECT r; GetClientRect(h, &r); int a = showTree ? S(treeW) : 0, b = showDetail ? sideR.left : r.right; split = std::clamp((q.x - a) / (double)(b - a), 0.15, 0.85); Layout(); return 0; }
        int z = zoneAt(q);
        if (z != hotZone) {
            hotZone = z;
            SendMessageW(tipWnd, TTM_POP, 0, 0);
            TTTOOLINFOW ti{ sizeof ti, 0, h, 1 };
            ti.lpszText = z >= 0 && !zones[z].tip.empty() ? (LPWSTR)zones[z].tip.c_str() : (LPWSTR)L"";
            SendMessageW(tipWnd, TTM_UPDATETIPTEXTW, 0, (LPARAM)&ti);
            InvalidateRect(h, nullptr, FALSE);
            TRACKMOUSEEVENT te{ sizeof te, TME_LEAVE, h, 0 };
            TrackMouseEvent(&te);
        }
        return 0;
    }
    case WM_MOUSELEAVE: hotZone = -1; InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_COMMAND:
        if ((HWND)l == tileEdit && HIWORD(w) == EN_CHANGE && edMode == Ed::Rename && !edBusy) FitTileEdit();
        if ((HWND)l == edit && HIWORD(w) == EN_CHANGE && edMode == Ed::Quick && !edBusy) QuickChange();
        return 0;
    case WM_CTLCOLOREDIT: case WM_CTLCOLORSTATIC: SetTextColor((HDC)w, C::text); SetBkColor((HDC)w, C::field); SetDCBrushColor((HDC)w, C::field); return (LRESULT)GetStockObject(DC_BRUSH);
    case WM_NOTIFY: {
        auto* n = (NMTREEVIEWW*)l;
        if (n->hdr.hwndFrom != tree) break;
        if (n->hdr.code == TVN_ITEMEXPANDINGW && n->action == TVE_EXPAND && !TreeView_GetChild(tree, n->itemNew.hItem)) {
            wstring d = TreePath(n->itemNew.hItem);
            vector<Entry> v;
            DWORD e;
            ListFolder(d, hidden, v, e);
            SortByName(v);
            for (auto& x : v) if (x.isDir()) TreeAdd(n->itemNew.hItem, x.name, false, L"");
        }
        if (n->hdr.code == NM_RCLICK) { PostUI(TreeMenu); return 1; }
        if (n->hdr.code == NM_RETURN) { Go(A(), TreePath(TreeView_GetSelection(tree))); return 1; }
        if (n->hdr.code == TVN_SELCHANGEDW && n->action == TVC_BYMOUSE) Go(A(), TreePath(n->itemNew.hItem));
        return 0;
    }
    case WM_COPYDATA: {
        auto* cd = (COPYDATASTRUCT*)l;
        if (cd->dwData == EV_REPLY) { if (cd->cbData >= 2 && !(cd->cbData % 2)) { wstring p((const wchar_t*)cd->lpData, cd->cbData / 2 - 1); PostUI([p] { if (!p.empty()) NewTab(A(), p); }); } ShowMain(); return TRUE; }
        auto it = evWait.find((int)cd->dwData);
        if (it == evWait.end()) return FALSE;
        int cb = it->second;
        evWait.erase(it);
        J r = J::Array();
        for (auto& e : EverythingParse(cd)) r.push(Join(e.dir, e.name));
        PostUI([=] { if (js) js->Call(cb, J::Array().push(r)); });
        return TRUE;
    }
    case WM_CLOSE: {
        bool again = restarting, really = again || quitting;
        restarting = quitting = false;
        if (!really && ClosesToTray()) {
            EndEdit(false);
            EndInfo(true);
            ClosePalette();
            if (customizing) Customize(false);
            ShowWindow(h, SW_HIDE);
            TrayHint();
            SaveSession();
            return 0;
        }
        if (!StopRuns()) return 0;
        EndEdit(false);
        EndInfo(true);
        while (metaBusy) Sleep(20);  // let details finish saving
        SaveSession();
        if (again && !StartAgain()) { Toast(L"Couldn't start Tandem again"); return 0; }
        for (auto& p : P) RevokeDragDrop(p.list);
        RevokeDragDrop(h);
        DestroyWindow(h);
        Leave();
        return 0;
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int show) {
    hInst = inst;
    SetConsoleCtrlHandler(nullptr, FALSE);  // or programs could inherit from whatever started Tandem that Ctrl+C is ignored
    wstring openPath, testFile;
    J windowTabs;
    bool after = false;  // started by another copy that is closing
    bool minimized = false;  // wait in the tray, as when starting with Windows
    NoteExe();
    dataDir = Join(ExeDir(), L"data");
    addonDir = Join(ExeDir(), L"addons");
    int argc;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; i < argc; i++) {
        wstring a = argv[i];
        if (a == L"--test" && i + 1 < argc) { testFile = CleanPath(argv[++i]); testMode = true; keepArgs += L" --test " + QuoteArg(testFile); }
        else if (a == L"--data" && i + 1 < argc) { dataDir = CleanPath(argv[++i]); keepArgs += L" --data " + QuoteArg(dataDir); }
        else if (a == L"--after" && i + 1 < argc) { WaitForOld(_wtoi(argv[++i])); after = true; }
        else if (a == L"--minimized") minimized = true;
        else if (a == L"--window" && i + 1 < argc) { windowTabs = Parse(argv[++i]); extraWindow = true; }  // a window beside the first one, with these tabs
        else openPath = ShellName(a) ? a : CleanPath(a);
    }
    LocalFree(argv);
    OleInitialize(nullptr);
    string raw;
    J s;
    if (ReadAll(Join(dataDir, L"session.json"), raw)) s = Parse(W(raw));
    if (!testMode && !extraWindow) {
        HANDLE one = CreateMutexW(nullptr, TRUE, L"Local\\TandemFileExplorer");
        DWORD e = GetLastError();  // access denied: held by a copy running as administrator
        if (e == ERROR_ALREADY_EXISTS || e == ERROR_ACCESS_DENIED) if (HWND o = FindWindowW(L"TandemMain", nullptr)) {
            if (minimized) return 0;
            AllowSetForegroundWindow(ASFW_ANY);
            COPYDATASTRUCT cd{ EV_REPLY, (DWORD)(openPath.size() + 1) * 2, (void*)openPath.c_str() };
            SendMessageW(o, WM_COPYDATA, 0, (LPARAM)&cd);
            return 0;
        }
        if (!after && !Elevated() && s[L"settings"][L"runAsAdmin"].b()) {
            if (one) CloseHandle(one);
            if (StartElevated((minimized ? L" --minimized" : L"") + (openPath.empty() ? L"" : L" " + QuoteArg(openPath)))) return 0;
            CreateMutexW(nullptr, TRUE, L"Local\\TandemFileExplorer");  // declined: carry on without
        }
    }
    ULONG_PTR gdip;
    Gdiplus::GdiplusStartupInput gin;
    Gdiplus::GdiplusStartup(&gdip, &gin, nullptr);
    SetErrorMode(SEM_FAILCRITICALERRORS);
    INITCOMMONCONTROLSEX ic{ sizeof ic, ICC_TREEVIEW_CLASSES | ICC_BAR_CLASSES };
    InitCommonControlsEx(&ic);
    CreateDirectoryW(dataDir.c_str(), nullptr);
    CreateDirectoryW(addonDir.c_str(), nullptr);
    if (HMODULE ux = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) { using F = int(WINAPI*)(int); using G = void(WINAPI*)(); setAppMode = (F)GetProcAddress(ux, MAKEINTRESOURCEA(135)); flushMenus = (G)GetProcAddress(ux, MAKEINTRESOURCEA(136)); }
    if (ReadAll(Join(dataDir, L"addon-data.json"), raw)) { storeJ = Parse(W(raw)); if (storeJ.t != J::Obj) storeJ = J::Object(); }
    dual = s[L"dual"].b(true); showTree = s[L"tree"].b(); showDetail = s[L"details"].b(); hidden = s[L"hidden"].b(); act = s[L"active"].i() ? 1 : 0;
    if (extraWindow) { dual = false; act = 0; }
    split = std::clamp(s[L"split"].num(0.5), 0.15, 0.85);
    for (auto& x : s[L"widths"].o) widths[x.first] = std::clamp(x.second.i(90), 40, 1200);
    if (s[L"views"].t == J::Obj) viewsJ = s[L"views"];
    if (s[L"settings"].t == J::Obj) setJ = s[L"settings"];
    detailW = std::clamp(s[L"sideWidth"].i(280), 180, 1200); dockH = std::clamp(s[L"bottomHeight"].i(s[L"consoleHeight"].i(240)), DOCK_MIN, 2000);
    LoadHistory(s[L"recent"].list());
    for (auto& x : s[L"used"].o) usedValues[x.first] = x.second.list();
    if (s[L"addonsOff"].t == J::Arr) offJ = s[L"addonsOff"]; else { offJ = ToJ({ L"example-bookmarks", L"example-tool-buttons" }); if (testMode) for (auto& n : AddonNames()) if (n.rfind(L"my-", 0) == 0) offJ.push(n); }  // tests leave personal addons out

    WNDCLASSEXW wc{ sizeof wc, CS_DBLCLKS, MainProc, 0, 0, inst, LoadIconW(inst, MAKEINTRESOURCEW(1)), LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr, extraWindow ? L"TandemExtra" : L"TandemMain", LoadIconW(inst, MAKEINTRESOURCEW(1)) };
    wc.style = 0;
    RegisterClassExW(&wc);
    const wchar_t* wcMain = wc.lpszClassName;
    wc.style = CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW; wc.lpfnWndProc = ListProc; wc.lpszClassName = L"TandemList";
    RegisterClassExW(&wc);
    wc.lpfnWndProc = AskProc; wc.lpszClassName = L"TandemAsk";
    RegisterClassExW(&wc);
    dpi = GetDpiForSystem();
    const J& wr = s[L"window"];
    RECT r{ wr.at(0).i(120), wr.at(1).i(80), wr.at(2).i(120 + S(1300)), wr.at(3).i(80 + S(760)) };
    if (extraWindow) OffsetRect(&r, S(40), S(40));
    if (testMode) r = { 0, 0, 1920, 1040 };
    else if (!MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) r = { 120, 80, 120 + S(1300), 80 + S(760) };
    wnd = g_ui = CreateWindowExW(0, wcMain, L"Tandem", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, r.left, r.top, Width(r), Height(r), nullptr, nullptr, inst, nullptr);
    dpi = GetDpiForWindow(wnd);
    DarkFrame(wnd);
    for (int i = 0; i < 2; i++) {
        P[i].list = CreateWindowExW(0, L"TandemList", L"", WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 10, 10, wnd, nullptr, inst, nullptr);
        SetWindowLongPtrW(P[i].list, GWLP_USERDATA, i);
        SetWindowTheme(P[i].list, L"DarkMode_Explorer", nullptr);
        auto* d = new DropTarget(i);
        RegisterDragDrop(P[i].list, d);
        d->Release();
    }
    edit = lineEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, wnd, nullptr, inst, nullptr);
    tileEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_MULTILINE | ES_CENTER | ES_AUTOVSCROLL, 0, 0, 10, 10, wnd, nullptr, inst, nullptr);
    {
        Com<IUnknown> src;
        Com<IACList2> lst;
        if (SUCCEEDED(CoCreateInstance(CLSID_ACListISF, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&src))) && SUCCEEDED(CoCreateInstance(CLSID_AutoComplete, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pathHelp)))) {
            if (SUCCEEDED(src.As(&lst))) lst->SetOptions(ACLO_FILESYSDIRS);
            pathHelp->Init(edit, src.Get(), nullptr, nullptr);
            pathHelp->SetOptions(ACO_AUTOSUGGEST | ACO_UPDOWNKEYDROPSLIST);
            pathHelp->Enable(FALSE);
        }
    }
    g_queued = [] { Toast(L"Waiting for another copy to finish"); };
    for (HWND e : { lineEdit, tileEdit }) SetWindowSubclass(e, EditProc, 1, 0);
    tree = CreateWindowExW(0, WC_TREEVIEWW, L"", WS_CHILD | TVS_HASBUTTONS | TVS_FULLROWSELECT | TVS_SHOWSELALWAYS, 0, 0, 10, 10, wnd, nullptr, inst, nullptr);
    SetWindowTheme(tree, L"DarkMode_Explorer", nullptr);
    TreeView_SetBkColor(tree, C::bg);
    TreeView_SetTextColor(tree, C::text);
    TreeView_SetImageList(tree, SmallIcons(), TVSIL_NORMAL);
    for (auto& d : DriveItems(false)) TreeAdd(TVI_ROOT, d.label, true, d.name);
    MakeConsole();
    tipWnd = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, 0, 0, 0, 0, wnd, nullptr, inst, nullptr);
    TTTOOLINFOW ti{ sizeof ti, TTF_SUBCLASS, wnd, 1, { 0, 0, 20000, 20000 } };
    ti.lpszText = (LPWSTR)L"";
    SendMessageW(tipWnd, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    SendMessageW(tipWnd, TTM_SETMAXTIPWIDTH, 0, S(420));
    SetWindowTheme(tipWnd, L"DarkMode_Explorer", nullptr);
    MakeDock();
    MakeInfo();
    g_extraProp = ExtraProp;
    MakeFonts();
    { auto* d = new DropTarget(-1); RegisterDragDrop(wnd, d); d->Release(); }  // the tabs
    ApplySettings();

    wchar_t prof[MAX_PATH];
    SHGetFolderPathW(nullptr, CSIDL_PROFILE, nullptr, 0, prof);
    if (viewsJ.t == J::Null) viewsJ = J::Object();
    if (s.t != J::Obj) { J v; viewsJ.set(Lower(Join(prof, L"Downloads")).c_str(), v.set(L"sort", (int)C_DATE).set(L"desc", J(true)).set(L"thumbs", J(true)).set(L"groupBy", (int)C_DATE)); }
    for (int i = 0; i < 2; i++) {
        const J& q = s[L"panes"].at(i);
        P[i].thumbPx = std::clamp(q[L"zoom"].t == J::Num ? ZoomPx(q[L"zoom"].i()) : std::max(ZOOM_BASE, q[L"thumb"].i()), ZOOM_MIN, ZOOM_MAX);  // older sessions kept pixels, from when 100% was smaller
        for (auto& x : extraWindow ? (i ? J() : windowTabs).a : s[L"panes"].at(i)[L"tabs"].a) P[i].tabs.push_back(TabFrom(x));
        if (P[i].tabs.empty()) { auto t = std::make_unique<Tab>(); t->path = Join(prof, i ? L"Documents" : L"Downloads"); ApplyView(*t); P[i].tabs.push_back(std::move(t)); }
        P[i].cur = std::clamp(extraWindow ? 0 : s[L"panes"].at(i)[L"cur"].i(), 0, (int)P[i].tabs.size() - 1);
    }
    TidyGroups();
    LoadAddons();
    Layout();
    for (auto& p : P) Load(p, p.t(), false);
    if (!openPath.empty()) NewTab(A(), openPath);
    addonChange = FindFirstChangeNotificationW(addonDir.c_str(), FALSE, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE);
    if (addonChange != INVALID_HANDLE_VALUE) RegisterWaitForSingleObject(&addonWait, addonChange, OnAddonChange, nullptr, INFINITE, WT_EXECUTEONLYONCE);
    if (testMode) {
        string code;
        wstring err;
        if (!ReadAll(testFile, code) || !js || !js->Eval(L"(function (app) {" + W(code) + L"\n})(__make('test'));", L"test", err)) { WriteAll(Join(dataDir, L"addon-log.txt"), "test failed to load: " + U8(err)); return 2; }
    } else {
        if (!extraWindow) { StartTray(); if (keepArgs.empty()) RefreshStartup(AdminOn()); }
        if (minimized) openMax = s[L"max"].b();
        else {
            ShowWindow(wnd, s[L"max"].b() && !extraWindow ? SW_SHOWMAXIMIZED : show);
            if (after || extraWindow) SetForegroundWindow(wnd);
            SetFocus(A().list);
        }
    }
    SetTimer(wnd, 8, 2000, nullptr);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0)) { if (HandleKey(m) || (InTool(m.hwnd) && IsDialogMessageW(front->h, &m))) continue; TranslateMessage(&m); DispatchMessageW(&m); }
    Leave();
}
