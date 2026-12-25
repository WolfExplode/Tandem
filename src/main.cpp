// Tandem: a small two-pane file explorer. Core only; features live in addons\*.js.
#include "meta.h"
#include "drives.h"
#include "script.h"
#include "paint.h"
#include "folder.h"
#include "textpic.h"
#include "ball.h"
#include <set>
#include <wincodec.h>

// ---------- state ----------
enum class Flat { Off, Grouped, Mixed, Files };
struct Head { int y; int group; int count; };
struct Spot { Flat flat = Flat::Off; int scroll = 0; wstring focus; };  // how a folder was left, for coming back to it
struct TabGroup { int id; wstring name; COLORREF color; bool shut = false; int was = 0; };
// Which part of an addon's list is on show: every word, one of the kinds, and somewhere below the folder. Empty parts let everything through.
struct Sift { vector<wstring> words; std::set<wstring> kinds; wstring under; bool any() const { return !words.empty() || !kinds.empty() || !under.empty(); } };
// A list that an addon keeps in a tab of its own, such as the assets of the library. "key" is the addon and its name for it.
struct OwnList { wstring key, icon, empty; int fill = 0; };
vector<OwnList> ownLists;
OwnList* ListOf(const wstring& key) { for (auto& l : ownLists) if (l.key == key) return &l; return nullptr; }
// A tab shows a folder or an app.
struct Tab {
    wstring app;                  // which app it is for, as its addon and title. "" = a folder
    DockTab* in = nullptr;        // the app itself, once it is open
    uint64_t used = 0;            // goes up each time a tab comes into view
    bool raised = false;          // its dock came up for it, and goes again with it
    bool isApp() const { return !app.empty(); }
    wstring owner;                // the addon's list it is for, "" otherwise. Such a tab stays with that list: folders open beside it
    Sift sift;
    bool prune = false;           // files may have gone, so its list is to be checked
    bool plain() const { return app.empty() && owner.empty(); }  // shows folders, and is what addons see as a tab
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
// A dock: tabs, and the one on show. It has a list for its folders, which they share.
struct Pane {
    vector<std::unique_ptr<Tab>> tabs;
    int cur = 0;
    bool on = false, shut = false;  // at the sides and the bottom: shown at all; collapsed to its tabs
    int size = 240, tail = 0;       // how wide or tall it is; how much of its strip the buttons at the end take
    const void* placed = nullptr;   // what was last put on show
    RECT edgeR{};
    Tab none;                       // stands in where there is no folder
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
    bool folder() const { return cur < (int)tabs.size() && !tabs[cur]->isApp(); }  // rather than an app
    int last() const { int r = -1; for (int i = 0; i < (int)tabs.size(); i++) if (!tabs[i]->isApp() && (r < 0 || tabs[i]->used > tabs[r]->used)) r = i; return r; }
    Tab& now() { return cur < (int)tabs.size() ? *tabs[cur] : none; }
    Tab& t() { if (folder()) return *tabs[cur]; int i = last(); return i < 0 ? none : *tabs[i]; }  // the folder on show, or behind the app that is
};
struct Column { int id; wstring key, title; int w; bool right; int cb; };
struct CodeAt { wstring file; int line = 0; };  // a place in an addon or script
struct Button { wstring label, icon, tip; int cb, ctrl; CodeAt at; wstring script; };
struct Command { wstring title; int key, cb; wstring group, owner; CodeAt at; wstring script; };
struct MenuItem { wstring label; int when, cb; wstring group; };
struct Mark { COLORREF color = CLR_INVALID; wstring icon; };
struct MarkRule { wstring pattern; Mark mark; };
struct Quick { wchar_t key; wstring title; int run; vector<wstring> past; };  // what text starting with a symbol such as ">" does in the palette
struct Step { wstring label; Pairs moves; vector<wstring> made; vector<Edit> edits; };
struct Detail { wstring label; int cb; };
// A part of the details pane that an addon fills, asked for only while it is open.
struct Section { wstring title; int when, rows; bool search; bool shown = false, loading = false; int token = 0; vector<vector<wstring>> have; wstring error, filter; };
struct Zone { RECT r; wstring tip; std::function<void(bool)> click; std::function<void(POINT)> menu; std::function<void()> middle; bool hold = false; wstring drop; };  // drop: the folder that files let go here end up in. pull: what dragging it away does, given where the mouse is on the screen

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
enum { MID, MID2, LEFT, RIGHT, BOTTOM, DOCKS };
Pane P[DOCKS];
int act = MID, before = MID2, solo = MID, dpi = 96;  // act: the dock whose folder is in use. before: the one used before it. solo: the middle one to show when there is only one
bool dual = true, hidden = false, testMode = false;
double split = 0.5;
int nextGen = 1;
uint64_t useCount = 0;
HFONT fItalic, fUi, fSmall, fBold, fGlyph, fTool, fTiny, fMono, fMonoBold;
wstring dataDir, addonDir, toastText;
CodeAt toastAt;  // what a click on the message opens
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
struct StatusCb { int text = 0, click = 0; };
vector<StatusCb> statusCbs;
std::map<wstring, vector<int>> events;
int searchCb = 0, searchMenu = 0, nextCol = 100, testPick = 0;
bool testMenus = false;
wstring testPickName, testAnswer;
wstring searchHint, searchText;
RECT searchR{}, splitR{}, middleR{};
std::unique_ptr<Script> js;
vector<std::shared_ptr<Run>> runs;
int nextRun = 1, evId = 100;
std::map<int, int> evWait;
vector<Step> steps;  // what can be undone, newest last
std::unordered_map<wstring, Mark> marks;
vector<MarkRule> markRules;
std::map<wstring, std::unordered_map<wstring, Mark>> markSets;  // whole sets of marks, by addon. They fill in what the others leave open
vector<Quick> quicks;
struct Visit { wstring path; uint64_t when; int times; };
vector<Visit> visited;  // folders opened, newest first
vector<TabGroup> tabGroups;
std::map<wstring, Stop> jobStops;  // stops the long tasks an addon started
constexpr int QUICK_W = 132, SEARCH_MENU_W = 42;
enum class Ed { None, Rename, Path, Quick, Search } edMode = Ed::None;
int edPane = 0;
wstring edTarget;
bool edSet = false;  // the name being edited is that of several files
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
bool DockUp(int i) { return i <= MID2 ? dual || i == solo : P[i].on && !P[i].tabs.empty(); }  // there, if only its tabs
bool DockOpen(int i) { return DockUp(i) && (i <= MID2 || !P[i].shut); }
bool Browsing(int i) { return DockOpen(i) && P[i].folder(); }  // a folder is on show in it
void Use(int i) { if (i <= MID2) solo = i; if (i != act) { before = act; act = i; } }
// The other pane: the folder on screen that was in use before this one.
int Other() {
    if (before != act && Browsing(before)) return before;
    for (int i = 0; i < DOCKS; i++) if (i != act && Browsing(i)) return i;
    return act == MID ? MID2 : act == MID2 ? MID : solo;
}
int Width(const RECT& r) { return r.right - r.left; }
int Height(const RECT& r) { return r.bottom - r.top; }
void InfoRedraw();
void EditAt(const CodeAt& s);
void InfoSync(bool force = false);
void SyncSections();
void SaveEdits(const wstring& label, vector<Edit> edits, std::function<void(const vector<wstring>&)> done = nullptr, bool undoing = false);
void Redraw() { InfoRedraw(); InvalidateRect(wnd, nullptr, FALSE); for (auto& p : P) InvalidateRect(p.list, nullptr, FALSE); }
void Toast(const wstring& t) {
    toastText = t;
    toastAt = {};
    SetTimer(wnd, 2, 5000, nullptr);
    InvalidateRect(wnd, nullptr, FALSE);
}
wstring Full(const Tab& t, const Entry& e) { return At(t.path, e); }
bool IsDrives(const Tab& t) { return t.path.empty() && t.results.empty(); }
bool DriveTiles(const Tab& t) { return IsDrives(t) && t.thumbs; }
wstring AppTitle(const Tab& t);
wstring ListIcon(const Tab& t) { auto* l = ListOf(t.owner); return l && !l->icon.empty() ? l->icon : t.visits ? L"\uE81C" : t.bin ? L"\uE74D" : L"\uE721"; }
wstring Title(const Tab& t) { return t.isApp() ? AppTitle(t) : !t.results.empty() ? t.results : !t.name.empty() ? t.name : t.path.empty() ? L"This PC" : Leaf(t.path); }
void Fire(const wchar_t* ev, J arg = J(), J more = J()) {
    if (!js) return;
    auto cbs = events[ev];
    for (int c : cbs) js->Call(c, J::Array().push(arg).push(more));
}
vector<wstring> Selected(Pane& p) {
    vector<wstring> r;
    Tab& t = p.t();
    for (int i : t.vis) if (const Entry& e = t.items[i]; e.sel) {
        if (e.set) for (auto& f : e.set->files) r.push_back(Full(t, f)); else r.push_back(Full(t, e));
    }
    return r;
}
J ItemJ(const Tab& t, const Entry& e) {
    J j;
    j.set(L"name", t.bin ? e.label : e.name).set(L"path", Full(t, e)).set(L"isDir", J(e.isDir())).set(L"size", (double)e.size).set(L"ext", e.isDir() ? L"" : Ext(e.name));
    j.set(L"key", CellCache::Stamp(e));
    j.set(L"modified", (double)(((uint64_t)e.mt.dwHighDateTime << 32 | e.mt.dwLowDateTime) / 10000) - 11644473600000.0);
    if (e.set) { J f = J::Array(); for (auto& x : e.set->files) f.push(Full(t, x)); j.set(L"label", e.label).set(L"note", e.set->note).set(L"files", f); }
    return j;
}
// The selected items as addons get them: an item that stands for several files is given as those files.
J SelectedJ(const Tab& t) {
    J r = J::Array();
    for (int v : t.vis) if (const Entry& e = t.items[v]; e.sel) {
        if (e.set) for (auto& f : e.set->files) r.push(ItemJ(t, f)); else r.push(ItemJ(t, e));
    }
    return r;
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
bool Passes(const Sift& s, const Entry& e) {
    if (!s.kinds.empty() && !s.kinds.count(e.set ? e.set->kind : L"")) return false;
    if (!s.under.empty()) { size_t n = s.under.size(); if (e.dir.size() < n || (e.dir.size() > n && e.dir[n] != L'\\') || _wcsnicmp(e.dir.c_str(), s.under.c_str(), n)) return false; }
    if (s.words.empty()) return true;
    wstring one;
    if (e.set && e.set->words.empty()) {  // what it can be found by; kept, as every key typed asks again
        wstring w = e.label + L"\n" + e.set->note + L"\n" + Leaf(e.dir) + L"\n" + Leaf(Parent(e.dir));
        for (auto& f : e.set->files) w += L"\n" + f.name;
        e.set->words = Lower(w);
    }
    const wstring& in = e.set ? e.set->words : one = Lower(e.name);
    return std::all_of(s.words.begin(), s.words.end(), [&](auto& w) { return in.find(w) != wstring::npos; });
}
void Arrange(Pane& p) {
    Tab& t = p.t();
    RECT r;
    GetClientRect(p.list, &r);
    t.vis.clear(); t.pos.clear(); t.heads.clear(); t.filtered = 0;
    wstring f = Lower(t.filter);
    bool g = HasGroups(t), sift = t.sift.any();
    int w = std::max<int>(r.right - BarW(), 1), cw = ItemW(t), y = 0, col = 0, last = -1;
    t.cols = Grid(t) ? std::max(1, w / cw) : 1;
    bool shut = false;
    int rh = ItemH(t);
    for (int i = 0; i < (int)t.items.size(); i++) {
        Entry& e = t.items[i];
        if (sift && !Passes(t.sift, e)) { e.sel = false; continue; }
        if (!f.empty() && !Matches(t.visits ? Full(t, e) : e.set ? e.label + L" " + e.name : e.shown(), f)) { e.sel = false; t.filtered++; continue; }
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
// Looks up facts about the one selected item, or adds up several with folders among them, in the background; a new selection cancels the old lookup.
void UpdateFacts(Pane& p) {
    Tab& t = p.t();
    int one = -1, n = 0, dirs = 0;
    size_t mix = 0;  // tells one selection from another without holding all its paths
    for (int i : t.vis) if (Entry& e = t.items[i]; e.sel) {
        one = i; n++; dirs += e.isDir();
        for (size_t h : { std::hash<wstring>()(e.dir), std::hash<wstring>()(e.name), (size_t)e.size }) mix = mix * 1099511628211u + h;
    }
    bool many = n > 1 && dirs && !IsDrives(t);
    wstring want = n == 1 ? Full(t, t.items[one]) : many ? L"*" + std::to_wstring(n) + L"*" + std::to_wstring(mix) + L"*" + t.path : L"";
    if (want == p.facts.path) return;
    *p.factStop = true;
    p.factStop = std::make_shared<std::atomic<bool>>(false);
    p.facts = Facts{ want };
    if (want.empty()) return;
    if (many) {
        p.facts.busy = true;
        vector<wstring> folders;
        vector<std::pair<wstring, uint64_t>> nested;
        uint64_t size = 0;
        for (int i : t.vis) if (Entry& e = t.items[i]; e.sel) {
            if (e.isDir()) folders.push_back(Full(t, e));
            else if (e.dir.empty()) size += e.size;
            else nested.push_back({ Full(t, e), e.size });
        }
        factPool.add([want, folders = std::move(folders), nested = std::move(nested), size, stop = p.factStop, pi = (int)(&p - P)] {
            if (*stop) return;
            Facts f = GatherFacts(want, folders, size, nested, *stop);
            PostUI([f, stop, pi] { if (*stop) return; P[pi].facts = f; InvalidateRect(wnd, nullptr, FALSE); });
        });
        return;
    }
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

#include "loading.h"
// ---------- thumbnails ----------
void ViewsRedraw();
// Addons can make pictures for files that Windows has none of. They are kept in the data folder, by the file and when it was changed.
std::map<wstring, int> pictureMakers;  // by extension
std::set<wstring> pictureAsked;
wstring MadePicture(const wstring& path, const FILETIME& mt) { return Join(dataDir, L"pictures\\" + std::to_wstring(std::hash<wstring>()(Lower(path) + L"|" + std::to_wstring((uint64_t)mt.dwHighDateTime << 32 | mt.dwLowDateTime))) + L".png"); }
void AskPicture(const wstring& path, const wstring& to) {
    auto it = pictureMakers.find(Ext(path));
    if (!js || it == pictureMakers.end() || !pictureAsked.insert(to).second) return;
    CreateDirectoryW(Join(dataDir, L"pictures").c_str(), nullptr);
    js->Call(it->second, J::Array().push(path).push(to));
}
Thumb* GetThumb(const wstring& path, const Entry& e, int px, const BallMaps* ball = nullptr) {
    wstring key = path + L"|" + std::to_wstring(px) + L"|" + std::to_wstring(e.mt.dwLowDateTime) + (ball ? L"|ball" : light ? L"|l" : L"");  // pages of text follow the theme
    auto it = cache.find(key);
    if (it != cache.end()) { lru.splice(lru.begin(), lru, it->second.it); return it->second.ready && it->second.t.bmp ? &it->second.t : nullptr; }
    lru.push_front(key);
    cache[key].it = lru.begin();
    thumbPool.add([=, dir = e.isDir() && !Rooted(e.name), lit = light, most = S(12), maps = ball ? *ball : BallMaps{}, round = ball != nullptr, made = pictureMakers.count(Ext(path)) ? MadePicture(path, e.mt) : L""] {
        Thumb t;
        bool ask = false;
        if (round) t = LoadBall(maps, px);
        else if (!made.empty()) {
            t = LoadThumb(path, px, SIIGBF_RESIZETOFIT | SIIGBF_THUMBNAILONLY);
            if (t.bmp && Blank(t)) { DeleteObject(t.bmp); t = {}; }
            WIN32_FILE_ATTRIBUTE_DATA a{};
            if (!t.bmp) { if (!GetFileAttributesExW(made.c_str(), GetFileExInfoStandard, &a)) ask = true; else if (a.nFileSizeLow) t = LoadThumb(made, px); }  // an empty one: it was tried, in vain
            if (!t.bmp && !ask) t = LoadThumb(path, px, SIIGBF_ICONONLY);
        }
        if (!t.bmp && !ask) t = dir ? LoadFolderThumb(path, px) : LoadFileThumb(path, px, lit, most);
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
            ViewsRedraw();
            InfoRedraw();
            if (ask) AskPicture(path, made);  // last, as the answer can come at once
        });
    });
    return nullptr;
}
// The picture of an item in a list. A material without one of its own is shown on a ball.
Thumb* ItemThumb(const wstring& full, const Entry& e, int px) {
    if (!e.set || !e.set->picture.empty() || (e.set->ball[0] < 0 && e.set->ball[1] < 0)) return GetThumb(e.set && !e.set->picture.empty() ? e.set->picture : full, e, px);
    auto& s = *e.set;
    auto at = [&](int i) { int k = s.ball[i]; return k >= 0 && k < (int)s.files.size() ? Join(s.files[k].dir, s.files[k].name) : wstring(); };
    BallMaps m{ at(0), at(1), at(2), at(3), at(4), s.ballAt[0], s.ballAt[1], s.ballAt[2], s.gloss, s.directX };
    return GetThumb(m.color.empty() ? m.normal : m.color, e, px, &m);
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
        Mark both;
        for (auto& set : markSets) if (auto it = set.second.find(Lower(full)); it != set.second.end()) {
            if (mk) both = *mk;
            if (both.color == CLR_INVALID) both.color = it->second.color;
            if (both.icon.empty()) both.icon = it->second.icon;
            mk = &both;
        }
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
            if (Thumb* th = ItemThumb(full, e, px)) DrawBmp(dc, *th, x + (ItemW(t) - th->w) / 2, y + S(8) + (px - th->h) / 2, e.attr & FILE_ATTRIBUTE_HIDDEN ? 150 : 255);
            else ImageList_Draw(SmallIcons(), IconFor(full, e), dc, x + (ItemW(t) - S(16)) / 2, y + S(8) + (px - S(16)) / 2, ILD_TRANSPARENT);
            // the name takes one or two lines and the details follow straight after it
            RECT n{ x + S(7), y + S(12) + px, x + ItemW(t) - S(7), y + S(42) + px }, m{ 0, 0, Width(n), 0 };
            SelectObject(dc, fSmall);
            DrawTextW(dc, e.shown().c_str(), -1, &m, DT_CALCRECT | DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX);
            if (edMode != Ed::Rename || edPane != &p - P || edTarget != full) Text(dc, e.shown(), n, fSmall, nameC, DT_CENTER | DT_WORDBREAK | DT_EDITCONTROL | DT_END_ELLIPSIS);
            RECT d{ n.left, n.top + std::min<int>(m.bottom, Height(n)) + S(1), n.right, 0 };
            d.bottom = d.top + S(14);
            wstring second = e.set ? e.set->note : FolderCol(t) ? CellText(t, e, full, C_FOLDER) : FmtDate(e.mt);
            if (!second.empty()) { Text(dc, second, d, fSmall, C::dim, DT_CENTER | DT_SINGLELINE | (e.set ? DT_END_ELLIPSIS : FolderCol(t) ? DT_PATH_ELLIPSIS : 0)); OffsetRect(&d, 0, S(14)); }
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
                    Thumb* th = t.pics ? ItemThumb(full, e, S(48)) : nullptr;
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
        Text(dc, !t.error.empty() ? t.error : !t.filter.empty() ? L"Nothing here matches \"" + t.filter + L"\"" : t.bin ? L"The Recycle Bin is empty" : !t.owner.empty() && t.items.empty() && ListOf(t.owner) && !ListOf(t.owner)->empty.empty() ? ListOf(t.owner)->empty : !t.owner.empty() ? L"Nothing matches" : !t.results.empty() ? L"No results" : L"This folder is empty", m, fUi, t.error.empty() ? C::dim : C::warn, DT_CENTER | DT_WORDBREAK);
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
const std::map<int, const wchar_t*> kMenuActs{ { 1, L"details" }, { 2, L"thumbs-on" }, { 4, L"hidden" }, { 5, L"dual" }, { 6, L"tree" }, { 7, L"detail" }, { 8, L"output" }, { 53, L"bottom" }, { 55, L"left" }, { 56, L"right" }, { 30, L"newfolder" }, { 31, L"rename" }, { 32, L"copy-other" }, { 33, L"move-other" },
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
            static const std::map<wstring, wchar_t> subs{ { L"Sort by", 0xE8CB }, { L"Group by", 0xF168 }, { L"Addons", 0xEA86 }, { L"Edit an addon", 0xE70F }, { L"Find", 0xE721 }, { L"Rename", 0xE8AC }, { L"Files", 0xE8A5 }, { L"Details and labels", 0xE8EC }, { L"Pictures and media", 0xE91B }, { L"Archives", 0xF012 }, { L"Windows", 0xE770 }, { L"Panes and tabs", 0xE89F }, { L"Thumbnail size", 0xE740 }, { L"Select", 0xE8B3 }, { L"Archive", 0xF012 }, { L"Label", 0xE8EC }, { L"Link in the other pane", 0xE71B }, { L"Dates", 0xE787 }, { L"General", 0xE946 }, { L"Video", 0xE714 }, { L"Audio", 0xE8D6 }, { L"Pictures", 0xE91B }, { L"Documents", 0xE8A5 }, { L"Programs", 0xE71D }, { L"Checksums", 0xE928 }, { L"Shelf", 0xE8F1 }, { L"Toolbars", 0xE90E } };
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
    static const std::map<wstring, wchar_t> icon{ { L"Remove from group", 0xE711 }, { L"Restore", 0xE7A7 }, { L"Delete permanently\u2026", 0xE711 }, { L"Empty the Recycle Bin\u2026", 0xE74D }, { L"Refresh", 0xE72C }, { L"Name this tab\u2026", 0xE8AC }, { L"Color", 0xE790 }, { L"Reopen closed tab", 0xE81C },
        { L"Name this group\u2026", 0xE8AC }, { L"New tab in the group", 0xE710 }, { L"Move the group to the other pane", 0xE8DE }, { L"Ungroup", 0xE7A7 }, { L"Close the group", 0xE711 }, { L"Close tab", 0xE711 },
        { L"Open", 0xE8E5 }, { L"Open in a new tab", 0xE8A7 }, { L"Open in the other pane", 0xE89F }, { L"Folders inside", 0xE8B7 }, { L"Show in its folder", 0xE838 }, { L"Rename the button\u2026", 0xE8AC }, { L"Change where it goes\u2026", 0xE70F }, { L"Change the program\u2026", 0xE70F }, { L"Remove from the toolbar", 0xE74D }, { L"New drop-down button\u2026", 0xE8B7 }, { L"New program button\u2026", 0xE768 }, { L"Customize\u2026", 0xE771 }, { L"Copy the path", 0xE8C8 }, { L"Properties", 0xE90F },
        { L"New tab", 0xE710 }, { L"This PC in a new tab", 0xE977 }, { L"Drives", 0xEDA2 }, { L"Paste into it", 0xE77F }, { L"PowerShell", 0xE756 }, { L"PowerShell here", 0xE756 }, { L"Command Prompt here", 0xE756 }, { L"Command Prompt", 0xE756 }, { L"Eject", 0xF847 }, { L"Clean up this drive\u2026", 0xE74D }, { L"Run as administrator", 0xEA18 }, { L"Run", 0xE768 }, { L"Rename", 0xE8AC }, { L"Type a path", 0xE8AC },
        { L"Copy", 0xE8C8 }, { L"Copy the name", 0xE8C8 }, { L"Copy full path", 0xE8C8 }, { L"Copy name", 0xE8C8 }, { L"Copy SHA-256", 0xE928 }, { L"Copy this text", 0xE8C8 }, { L"Copy this message", 0xE8C8 }, { L"Copy the tag", 0xE8C8 }, { L"Copy the message", 0xE8C8 }, { L"Select all", 0xE8B3 }, { L"Delete", 0xE74D }, { L"Clear the filter", 0xE711 }, { L"Clear the whole history\u2026", 0xE74D }, { L"Restore everything\u2026", 0xE7A7 }, { L"Open the folder it was in", 0xE838 },
        { L"Swap the two panes", 0xE8AB }, { L"Close", 0xE711 }, { L"Dismiss", 0xE711 }, { L"Choose a picture\u2026", 0xE8B9 }, { L"Paste a picture", 0xE77F }, { L"Save the cover as a file", 0xE74E }, { L"Remove the cover", 0xE74D }, { L"Remove this tag", 0xE74D }, { L"Update and restart", 0xE777 }, { L"Quit Tandem", 0xE7E8 }, { L"About this PC", 0xE946 }, { L"Edit details", 0xE70F } };
    for (int i = 0, n = GetMenuItemCount(m); i < n; i++) {
        wchar_t text[256]{};
        MENUITEMINFOW mi{ sizeof mi, MIIM_FTYPE | MIIM_BITMAP | MIIM_STRING };
        mi.dwTypeData = text;
        mi.cch = 256;
        if (!GetMenuItemInfoW(m, i, TRUE, &mi) || (mi.fType & MFT_SEPARATOR) || mi.hbmpItem) continue;
        wstring s = text;
        s = s.substr(0, s.find(L'\t'));
        wchar_t g = s.rfind(L"Add ", 0) == 0 ? 0xF168 : s.rfind(L"Move ", 0) == 0 ? 0xE8DE : s.rfind(L"Edit ", 0) == 0 ? 0xE70F : s.rfind(L"Run: ", 0) == 0 ? 0xE768 : 0;
        if (auto it = icon.find(s); it != icon.end()) g = it->second;
        HBITMAP own = MenuPicture(s);
        if (!own && (s == L"Copy full path" || s == L"Copy name")) own = MenuPicture(L"Copy as text");  // what sets of icons call it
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
struct StatusBit { wstring text, tip; int click = 0; bool operator==(const StatusBit&) const = default; };
struct StatusBits { ULONGLONG at = 0; vector<StatusBit> bits; };
vector<StatusBit> StatusExtra(Pane& p) {
    vector<StatusBit> r;
    if (js && !js->busy()) for (auto& c : vector<StatusCb>(statusCbs)) {
        J x = js->Call(c.text, J::Array().push(p.t().path));
        StatusBit b{ x.t == J::Obj ? x[L"text"].str() : x.str(), x[L"tip"].str(), c.click };
        if (!b.text.empty()) r.push_back(b);
    }
    return r;
}
std::map<wstring, StatusBits> statusCache;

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
#include "docks.h"
#include "lists.h"
bool Elevated();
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
    for (int pi = 0; pi < DOCKS; pi++) if (DockUp(pi)) {
        Pane& p = P[pi];
        Tab& t = p.t();
        bool on = pi == act, pair = dual && pi <= MID2;
        PaintStrip(dc, pi);
        if (!Browsing(pi)) continue;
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
        mini(L"\uE72C", L"Refresh (F5)", true, [pi](bool) { Reread(P[pi]); }, -1, nullptr, [pi](POINT q) { PathMenu(pi, q); });
        int rx = p.pathR.right - S(29);
        if (pi <= MID2) {
            mini(L"\uE711", L"Close this pane", pair, [pi](bool) { Use(1 - pi); Do(L"dual"); }, rx, nullptr, SplitMenu);
            mini(L"\uE8AB", L"Swap the two panes", pair, [](bool) { Do(L"swap"); }, rx - S(27), nullptr, SplitMenu);
            mini(L"\uE8C8", L"Open this folder in the other pane", pair, [pi](bool) { Go(P[1 - pi], P[pi].t().path); }, rx - S(54), nullptr, SplitMenu);
        }
        RECT box{ px + S(4), p.pathR.top + S(3), pi <= MID2 ? rx - S(59) : p.pathR.right - S(4), p.pathR.bottom - S(3) }, places{ box.right - S(24), box.top + 1, box.right - 1, box.bottom - 1 };
        Round(dc, box, S(5), on ? C::bg : C::field, edMode == Ed::Path && edPane == pi ? C::accent : isHot(box) ? C::dim : C::line);
        if (t.results.empty()) ImageList_Draw(SmallIcons(), PathIcon(t.path), dc, box.left + S(6), box.top + (Height(box) - S(16)) / 2, ILD_TRANSPARENT);
        else Text(dc, ListIcon(t), { box.left + S(6), box.top, box.left + S(26), box.bottom }, fGlyph, C::accent);
        RECT crumbs{ box.left + S(26), box.top + 1, box.right - S(26), box.bottom - 1 };
        if (isHot(places)) Round(dc, places, S(4), C::hot);
        Text(dc, L"\uE70D", places, fTiny, C::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddZone(places, L"Recent folders, drives and the history", [pi, box](bool) { Use(pi); POINT q{ box.left, box.bottom }; ClientToScreen(wnd, &q); PlacesMenu(P[pi], q); }, [pi](POINT q) { Use(pi); PlacesMenu(P[pi], q); });
        if (t.flat != Flat::Off) {  // says so, and turns it off
            const wchar_t* s = t.flat == Flat::Mixed ? L"Flat, one list" : t.flat == Flat::Files ? L"Flat, files only" : L"Flat view";
            RECT chip{ crumbs.right - TextW(dc, s, fSmall) - S(32), box.top + S(3), crumbs.right, box.bottom - S(3) }, x{ chip.right - S(20), chip.top, chip.right, chip.bottom };
            Round(dc, chip, S(4), C::sel);
            Text(dc, s, { chip.left + S(8), chip.top, chip.right - S(20), chip.bottom }, fSmall, C::hotText);
            Text(dc, L"\uE8BB", x, fTiny, isHot(x) ? C::text : C::hotText, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            auto menu = [pi](POINT q) { Use(pi); Popup(L"flat", q); };
            AddZone(chip, L"This lists everything inside the folder and its subfolders. Click to choose how.", [menu, chip](bool) { POINT q{ chip.left, chip.bottom }; ClientToScreen(wnd, &q); menu(q); }, menu);
            AddZone(x, L"Back to the normal list (Ctrl+B)", [pi](bool) { SetFlat(P[pi], Flat::Off); }, menu);
            crumbs.right = chip.left - S(6);
        }
        AddZone({ box.left + S(3), box.top, box.left + S(25), box.bottom }, L"Drag this onto a toolbar, a folder or another program", [pi](bool) { Use(pi); Do(L"path"); }, [pi](POINT q) { PathMenu(pi, q); });
        AddZone(crumbs, L"Click to type a path (Alt+D)", [pi](bool) { Use(pi); Do(L"path"); }, [pi](POINT q) { PathMenu(pi, q); });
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
                AddZone(r, seg[k].second, [pi, d = seg[k].second, res = !t.results.empty()](bool ctrl) { Use(pi); if (res) return; if (ctrl) NewTab(P[pi], d, false); else Go(P[pi], d); }, [pi, d = seg[k].second, res = !t.results.empty()](POINT q) { if (res) PathMenu(pi, q); else PlaceMenu(pi, d, q); }, [pi, d = seg[k].second] { NewTab(P[pi], d, false); });
                zones.back().drop = seg[k].second;
                cx += w;
                if (k + 1 < seg.size() || (!t.path.empty() && t.results.empty())) {
                    RECT ar{ cx, crumbs.top, cx + S(14), crumbs.bottom };
                    if (isHot(ar)) Round(dc, ar, S(4), C::hot);
                    Text(dc, L"\uE76C", { cx, crumbs.top + S(1), cx + S(14), crumbs.bottom }, fTiny, k + 1 >= real && real < seg.size() ? Mix(C::field, C::dim, .65) : C::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                    if (t.results.empty()) AddZone(ar, L"Folders inside " + seg[k].first, [pi, ar, d = seg[k].second](bool) { POINT q{ ar.left, ar.bottom }; ClientToScreen(wnd, &q); Use(pi); FolderMenu(P[pi], d, q); }, [pi, d = seg[k].second](POINT q) { PlaceMenu(pi, d, q); });
                }
                cx += S(14);
            }
        }
        // status
        Fill(dc, p.statR, C::bar);
        int d = 0, f = 0, sd = 0, sf = 0;
        uint64_t b = 0, sb = 0;
        for (int v : t.vis) { Entry& e = t.items[v]; (e.isDir() ? d : f) += e.count(); b += e.isDir() ? 0 : e.size; if (e.sel) { (e.isDir() ? sd : sf) += e.count(); sb += e.isDir() ? 0 : e.size; } }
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
        for (auto b = sc.bits.rbegin(); b != sc.bits.rend(); ++b) {
            int w = TextW(dc, b->text, fSmall);
            if (rgt - w < sx) break;
            RECT r{ rgt - w, top, rgt, bot };
            bool on = b->click && Hot(r);
            Text(dc, b->text, r, fSmall, on ? C::hotText : b->click ? C::accent : C::dim);
            if (b->click || !b->tip.empty()) AddZone(r, b->tip.empty() ? b->text : b->tip, b->click ? std::function<void(bool)>([pi, c = b->click](bool) { Use(pi); if (js) js->Call(c, J::Array().push(P[pi].t().path)); }) : nullptr, [pi, s = b->text](POINT q) { StatusMenu(pi, s, q); });
            rgt -= w + S(14);
        }
        if (GetTickCount64() - sc.at > 5000 && !statusCbs.empty()) {
            sc.at = GetTickCount64();
            PostUI([pi, path = t.path] { if (P[pi].t().path != path) return; auto x = StatusExtra(P[pi]); auto& c = statusCache[path]; if (c.bits != x) { c.bits = x; InvalidateRect(wnd, &P[pi].statR, FALSE); } });
        }
        // what is selected right now
        wstring info;
        if (t.loading) info = t.flat == Flat::Off || t.items.empty() ? L"Reading\u2026" : L"Reading\u2026 " + std::to_wstring(t.items.size()) + L" so far (Esc stops)";
        else if (sd + sf == 1) for (int v : t.vis) { Entry& e = t.items[v]; if (e.sel) { info = e.shown() + L"   " + TypeName(e) + (p.facts.brief.empty() ? L"" : L"   " + p.facts.brief); break; } }
        else if (sd && sd + sf > 1) info = p.facts.busy ? L"Calculating\u2026" : p.facts.brief;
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
    for (int i : { LEFT, RIGHT }) if (DockUp(i)) Fill(dc, P[i].edgeR, C::line);
    PaintBarDrag(dc, rc);
    if (!toastText.empty()) {
        int w = std::min(TextW(dc, toastText, fUi) + S(32), S(560));
        RECT r{ rc.right - w - S(8), S(6), rc.right - S(8), S(38) };
        Round(dc, r, S(6), C::sel, C::accent);
        Text(dc, toastText, { r.left + S(12), r.top, r.right - S(12), r.bottom }, fUi, C::text, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        AddZone(r, toastAt.file.empty() ? toastText : toastText + L"\nClick to edit the addon", [](bool) { CodeAt at = toastAt; toastText.clear(); if (!at.file.empty()) EditAt(at); InvalidateRect(wnd, nullptr, FALSE); }, ToastMenu);
    }
}

// ---------- window layout ----------
void Layout() {
    RECT r;
    GetClientRect(wnd, &r);
    if (r.right < 10) return;
    r.top = BarsH();
    PlaceDocks(r);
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
        if (e.set) {
            auto now = std::make_shared<Bundle>(*e.set);
            bool any = false;
            for (auto& f : now->files) if (auto i = to.find(Lower(Full(*tp, f))); i != to.end()) { if (SameText(now->picture, i->first)) now->picture = i->second; f.dir = Parent(i->second); f.name = Leaf(i->second); now->words.clear(); any = true; }
            if (auto i = to.find(Lower(now->picture)); i != to.end()) now->picture = i->second;
            if (any) { e.name = now->files[0].name; e.dir = now->files[0].dir; e.set = now; }
            continue;
        }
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
// Gives the files of one item a new name in place of the part they all start with, as one step.
void RenameSet(Pane& p, const wstring& path, const wstring& to) {
    Tab& t = p.t();
    for (auto& e : t.items) if (e.set && SameText(Full(t, e), path)) {
        const wstring was = e.label;
        if (to == was) return;
        Pairs ps;
        for (auto& f : e.set->files) {
            if (f.name.size() < was.size() || !SameText(f.name.substr(0, was.size()), was)) { Toast(L"The files of \"" + was + L"\" don't all start with that name. Rename them in their folder"); return; }
            ps.push_back({ Full(t, f), Join(f.dir, to + f.name.substr(was.size())) });
        }
        wstring problem;
        auto done = RenameAll(ps, problem);
        if (problem.empty()) e.label = to;
        Remember(L"Rename " + Count(done.size()), done);  // this moves the items along
        Toast(problem.empty() ? L"Renamed " + Count(done.size()) : problem);
        Redraw();
        return;
    }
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
    if (m == Ed::Rename && commit && !Trim(s).empty() && edSet) RenameSet(P[edPane], edTarget, Trim(s));
    else if (m == Ed::Rename && commit && !s.empty() && s != Leaf(edTarget)) Rename(edTarget, Join(Parent(edTarget), Trim(s)));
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
    StartEdit(Ed::Rename, (int)(&p - P), r, !text.empty() ? text : e.set ? e.label : e.name, Full(t, e));
    edSet = e.set != nullptr;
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
    GetWindowRect(Owner(), &o);
    int w = S(420), hh = S(130);
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME, L"TandemAsk", title.c_str(), WS_POPUP | WS_CAPTION | WS_SYSMENU, (o.left + o.right - w) / 2, o.top + S(140), w, hh, Owner(), nullptr, hInst, nullptr);
    DarkFrame(h);
    SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)&s);
    RECT c;
    GetClientRect(h, &c);
    s.e = CreateWindowExW(0, L"EDIT", text.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL, S(12), S(12), c.right - S(24), S(24), h, (HMENU)10, hInst, nullptr);
    HWND ok = CreateWindowExW(0, L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, c.right - S(184), c.bottom - S(38), S(82), S(26), h, (HMENU)IDOK, hInst, nullptr);
    HWND no = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP, c.right - S(94), c.bottom - S(38), S(82), S(26), h, (HMENU)IDCANCEL, hInst, nullptr);
    for (HWND x : { s.e, ok, no }) { SendMessageW(x, WM_SETFONT, (WPARAM)fUi, 0); Themed(x); }
    Modal hold;
    EnableWindow(hold.own, FALSE);
    ShowWindow(h, SW_SHOW);
    SetFocus(s.e);
    SendMessageW(s.e, EM_SETSEL, 0, -1);
    MSG m;
    while (!s.done && GetMessageW(&m, nullptr, 0, 0)) if (!IsDialogMessageW(h, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    EnableWindow(hold.own, TRUE);  // before the question goes, or another program could come to the front
    DestroyWindow(h);
    text = s.text;
    return s.ok;
}

J TabJ(const Tab& t);
void FolderMenu(Pane& p, const wstring& dir, POINT q);
void NetworkEntries(Menu& k);
void AddSortMenus(HMENU m, const Tab& t);
bool ColumnCommand(Pane& p, int c);
void ShellEntries(Menu& k, const wstring& dir, const wstring& here);
void OpenFile(const wstring& p);
vector<wstring> AddonNames();
#include "acts.h"
#include "update.h"
#include "resident.h"
#include "quiet.h"
#include "edit.h"
#include "panel.h"
#include "undock.h"
#include "info.h"
#include "history.h"
#include "bin.h"
#include "strip.h"
#include "bars.h"

#include "commands.h"
#include "drag.h"
#include "hover.h"
#include "list.h"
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
        else { static const std::map<wstring, int> n{ { L"enter", VK_RETURN }, { L"esc", VK_ESCAPE }, { L"space", VK_SPACE }, { L"delete", VK_DELETE }, { L"insert", VK_INSERT }, { L"home", VK_HOME }, { L"end", VK_END }, { L"left", VK_LEFT }, { L"right", VK_RIGHT }, { L"up", VK_UP }, { L"down", VK_DOWN } }; auto i = n.find(x); if (i == n.end()) return 0; k |= i->second; }
    }
    return k & 0xFF ? k : 0;
}
bool HandleKey(const MSG& m) {
    if (m.message != WM_KEYDOWN && m.message != WM_SYSKEYDOWN) return false;
    if (m.wParam != VK_CONTROL && m.wParam != VK_SHIFT && m.wParam != VK_MENU) HoverOff();
    if (m.hwnd != wnd && !IsChild(wnd, m.hwnd)) return false;
    int k = (int)m.wParam | (GetKeyState(VK_CONTROL) < 0 ? K_CTRL : 0) | (GetKeyState(VK_SHIFT) < 0 ? K_SHIFT : 0) | (GetKeyState(VK_MENU) < 0 ? K_ALT : 0);
    if (k == (K_CTRL | VK_OEM_3)) { Do(L"output"); if (int i = ConsoleDock(); i >= 0) FocusDock(i); return true; }
    auto run = RunAt(m.hwnd);
    if (run && ConLive(*run)) return false;  // the program gets every other key
    if (k == (K_CTRL | 'J') && std::none_of(commands.begin(), commands.end(), [&](auto& c) { return c.key == k; })) { Do(L"bottom"); return true; }
    if ((k & K_CTRL) && ((k & 0xFF) == VK_TAB || (k & 0xFF) == VK_PRIOR || (k & 0xFF) == VK_NEXT)) {  // through the tabs of the dock the keyboard is in
        int i = DockOf(m.hwnd);
        if (i < 0) i = act;
        NextTab(P[i], (k & 0xFF) == VK_PRIOR || ((k & 0xFF) == VK_TAB && (k & K_SHIFT)) ? -1 : 1);
        if (P[i].folder()) { Use(i); FolderPicked(); }
        FocusDock(i);
        return true;
    }
    bool typing = m.hwnd == edit || m.hwnd == con || run || m.hwnd == tree || ToolOf(m.hwnd) || IsChild(I.h, m.hwnd);
    if (m.hwnd == edit && edMode == Ed::Rename && m.wParam == VK_F2) return false;
    if (m.hwnd == tree && (m.wParam == VK_F2 || m.wParam == VK_DELETE)) return false;  // never act on files the keyboard isn't pointing at
    if (typing && !(k & K_ALT) && !(m.wParam >= VK_F1 && m.wParam <= VK_F12)) return false;
    for (auto& c : vector<Command>(commands)) if (c.key == k) {  // one that returns false leaves the key to Tandem
        J r = js->Call(c.cb, J::Array().push(J().set(L"held", J((m.lParam & (1 << 30)) != 0))));
        if (r.t != J::Bool || r.b()) return true;
    }
    static const std::map<int, const wchar_t*> keys = [] {
        std::map<int, const wchar_t*> r;
        for (auto& x : std::initializer_list<std::pair<const wchar_t*, const wchar_t*>>{ { L"F2", L"rename" }, { L"F3", L"search" }, { L"F5", L"refresh" }, { L"F7", L"copy-other" }, { L"F8", L"move-other" }, { L"Delete", L"trash" }, { L"Shift+Delete", L"erase" }, { L"Ctrl+C", L"copy" }, { L"Ctrl+X", L"cut" },
                 { L"Ctrl+V", L"paste" }, { L"Ctrl+A", L"all" }, { L"Ctrl+Z", L"undo" }, { L"Ctrl+T", L"newtab" }, { L"Ctrl+W", L"closetab" }, { L"Ctrl+Shift+T", L"reopen" }, { L"Ctrl+Shift+N", L"newfolder" }, { L"Ctrl+H", L"hidden" }, { L"Ctrl+1", L"details" }, { L"Ctrl+2", L"thumbs-on" }, { L"Ctrl+I", L"invert" }, { L"Ctrl+3", L"pics" }, { L"Ctrl+4", L"list" }, { L"Ctrl+Shift+Z", L"undo-list" },
                 { L"Alt+D", L"path" }, { L"Alt+Left", L"back" }, { L"Alt+Right", L"forward" }, { L"Alt+Up", L"up" }, { L"Alt+Enter", L"properties" }, { L"Ctrl+Shift+R", L"reload" }, { L"Ctrl+B", L"flat" }, { L"Ctrl+Shift+H", L"history" }, { L"Ctrl+K", L"palette" }, { L"Ctrl+E", L"edit-details" }, { L"Alt+0", L"rate0" }, { L"Alt+1", L"rate1" }, { L"Alt+2", L"rate2" }, { L"Alt+3", L"rate3" }, { L"Alt+4", L"rate4" }, { L"Alt+5", L"rate5" } }) r[ParseKey(x.first)] = x.second;
        return r;
    }();
    auto it = keys.find(k);
    if (it == keys.end()) return false;
    Do(it->second);
    return true;
}

// ---------- folder tree ----------
wstring TreePath(HTREEITEM i) {
    wstring r;
    for (; i; i = TreeView_GetParent(tree, i)) {
        wchar_t b[512]{};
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
    if (!Seen(treeTab) || A().t().path.empty() || !A().t().results.empty()) return;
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

bool SnapWindow(HWND h, const wstring& file);
#include "host.h"
// ---------- saving and restoring ----------
void SaveSoon() { if (!testMode) SetTimer(wnd, 9, 15000, nullptr); }  // a crash or power cut then costs little
void SaveSession() {
    SaveHistory();
    J j, ps = J::Array();
    // Programs end with Tandem, so their tabs aren't kept.
    for (auto& p : P) {
        J q, ts = J::Array();
        int cur = 0;
        for (int i = 0; i < (int)p.tabs.size(); i++) if (p.tabs[i]->app != L"|program") { if (i <= p.cur) cur = (int)ts.a.size(); ts.push(TabJ(*p.tabs[i])); }
        ps.push(q.set(L"cur", cur).set(L"tabs", ts).set(L"zoom", ZoomPercent(p.thumbPx)).set(L"on", J(p.on)).set(L"shut", J(p.shut)).set(L"size", p.size));
    }
    WINDOWPLACEMENT wp{ sizeof wp };
    GetWindowPlacement(wnd, &wp);
    J r = J::Array();
    r.push((int)wp.rcNormalPosition.left).push((int)wp.rcNormalPosition.top).push((int)wp.rcNormalPosition.right).push((int)wp.rcNormalPosition.bottom);
    J ww = J::Object();
    for (auto& x : widths) ww.set(x.first.c_str(), x.second);
    j.set(L"widths", ww).set(L"panes", ps).set(L"active", act).set(L"solo", solo).set(L"dual", J(dual)).set(L"tools", ToolsJ()).set(L"floats", floatsJ).set(L"settings", setJ).set(L"used", [] { J u = J::Object(); for (auto& x : usedValues) u.set(x.first.c_str(), ToJ(x.second)); return u; }()).set(L"hidden", J(hidden)).set(L"split", split).set(L"window", r).set(L"max", J(openMax || wp.showCmd == SW_SHOWMAXIMIZED)).set(L"addonsOff", offJ).set(L"views", viewsJ);
    WriteAll(Join(dataDir, L"session.json"), U8(Dump(j, true)));
}
bool SavePng(HBITMAP b, const wstring& file) {
    Com<IWICImagingFactory> f; Com<IWICBitmap> bm; Com<IWICStream> st; Com<IWICBitmapEncoder> en; Com<IWICBitmapFrameEncode> fr;
    WICPixelFormatGUID pf = GUID_WICPixelFormat24bppBGR;
    return SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&f))) && SUCCEEDED(f->CreateBitmapFromHBITMAP(b, nullptr, WICBitmapIgnoreAlpha, &bm)) && SUCCEEDED(f->CreateStream(&st)) && SUCCEEDED(st->InitializeFromFilename(file.c_str(), GENERIC_WRITE)) &&
        SUCCEEDED(f->CreateEncoder(GUID_ContainerFormatPng, nullptr, &en)) && SUCCEEDED(en->Initialize(st.Get(), WICBitmapEncoderNoCache)) && SUCCEEDED(en->CreateNewFrame(&fr, nullptr)) && SUCCEEDED(fr->Initialize(nullptr)) && SUCCEEDED(fr->SetPixelFormat(&pf)) && SUCCEEDED(fr->WriteSource(bm.Get(), nullptr)) && SUCCEEDED(fr->Commit()) && SUCCEEDED(en->Commit());
}
// The same for a window on its own.
bool SnapWindow(HWND h, const wstring& file) {
    RECT r;
    GetClientRect(h, &r);
    HDC s = GetDC(nullptr), m = CreateCompatibleDC(s);
    HBITMAP b = CreateCompatibleBitmap(s, r.right, r.bottom);
    auto o = SelectObject(m, b);
    RedrawWindow(h, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    DwmFlush();
    PrintWindow(h, m, PW_CLIENTONLY | 2);
    SelectObject(m, o);
    bool ok = SavePng(b, file);
    DeleteObject(b);
    DeleteDC(m);
    ReleaseDC(nullptr, s);
    return ok;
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
    auto print = [](HDC d, HWND h) { SendMessageW(h, WM_PRINT, (WPARAM)d, PRF_CLIENT | PRF_NONCLIENT | PRF_ERASEBKGND); };
    for (int i = 0; i < DOCKS; i++) if (Browsing(i)) child(P[i].list, [&](HDC d, HWND h) { RECT c; GetClientRect(h, &c); PaintList(P[i], d, c); });
        else if (Held x = HeldIn(DockOpen(i) ? AppIn(i) : nullptr); !x.tab()) continue;
        else if (IsConsole(x.tab())) child(x.tab()->h, [&](HDC d, HWND h) { RECT c; GetClientRect(h, &c); PaintConsole(d, c, x.r.get()); });
        else if (x.own == &I) child(I.h, [&](HDC d, HWND h) { RECT c; GetClientRect(h, &c); PaintInfo(d, c); if (!I.key.empty()) { DrainUI(); RECT e; GetWindowRect(I.edit, &e); MapWindowPoints(nullptr, h, (POINT*)&e, 2); SetViewportOrgEx(d, e.left, e.top, nullptr); print(d, I.edit); SetViewportOrgEx(d, 0, 0, nullptr); } });
        else child(x.tab()->h, print);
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
[[noreturn]] void Leave() {
    RemoveTray();
    if (js && !js->busy()) js->Stop();
    OleFlushClipboard();
    ExitProcess(0);  // worker threads may still be inside a slow drive
}
LRESULT CALLBACK MainProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    static int dragEdge = -1;   // the dock whose edge is being dragged, as EdgeAt has it
    static int dockWas = 0;     // how large it was before
    static int dockGrab = 0;    // how far outside the dock it was taken hold of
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
        if (w >= 20 && w < 20 + DOCKS) Load(P[w - 20], P[w - 20].t());
        if (w >= 10 && w < 10 + DOCKS) {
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
    case WM_CAPTURECHANGED: if (TD.on || BD.on) { TD = {}; Light(nullptr, nullptr); BD = {}; TidyGroups(); InvalidateRect(h, nullptr, FALSE); } return 0;
    case WM_SIZE: if (w != SIZE_MINIMIZED) { EndEdit(false); Layout(); } return 0;
    case WM_GETMINMAXINFO: ((MINMAXINFO*)l)->ptMinTrackSize = { S(640), S(360) }; return 0;
    case WM_DPICHANGED: { dpi = HIWORD(w); MakeFonts(); auto* r = (RECT*)l; SetWindowPos(h, nullptr, r->left, r->top, Width(*r), Height(*r), SWP_NOZORDER); Layout(); for (HWND f : frames) PlaceFrame(f); return 0; }
    case WM_SETFOCUS: FocusHome(); return 0;
    case WM_ACTIVATE: if (LOWORD(w) != WA_INACTIVE) PostUI([] { Fire(L"focus"); }); break;
    case WM_SETCURSOR: { POINT c; GetCursorPos(&c); ScreenToClient(h, &c); if (int i = (HWND)w == h ? EdgeAt(c) : -1; i >= 0) { SetCursor(LoadCursor(nullptr, i == BOTTOM ? IDC_SIZENS : IDC_SIZEWE)); return TRUE; } break; }
    case WM_LBUTTONDOWN: {
        dragEdge = EdgeAt(q, &dockGrab);
        if (dragEdge == LEFT) dockGrab = q.x - P[LEFT].rc.right; else if (dragEdge == RIGHT) dockGrab = P[RIGHT].rc.left - q.x;
        if (dragEdge >= 0) { dockWas = P[dragEdge].size; SetCapture(h); return 0; }
        StripDown(q);
        crumbDrag = -1;
        for (int i = 0; i < DOCKS; i++) if (Browsing(i) && q.y >= P[i].pathR.top && q.y < P[i].pathR.bottom && q.x >= P[i].pathR.left + S(114) && q.x < P[i].pathR.left + S(136) && P[i].t().results.empty() && !P[i].t().path.empty()) crumbDrag = i;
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
        bool ctrl = w & MK_CONTROL, moved = dragEdge < 0 && (StripUp(ctrl) | BarUp(ctrl));  // before letting go of the mouse, which cancels a drag
        if (GetCapture() == h) ReleaseCapture();
        if (dragEdge >= 0) { dragEdge = -1; return 0; }
        if (moved) { holdZone = -1; InvalidateRect(h, nullptr, FALSE); return 0; }
        int z = zoneAt(q);
        static ULONGLONG lastBlank = 0;
        for (int i = 0; i < DOCKS; i++) if (z < 0 && DockUp(i) && PtInRect(&P[i].tabsR, q)) {  // double-click beside the tabs opens one
            ULONGLONG now = GetTickCount64();
            if (now - lastBlank < GetDoubleClickTime()) { lastBlank = 0; NewFolderTab(i); } else lastBlank = now;
            break;
        }
        if (!holdFired && z >= 0 && z == holdZone && zones[z].click) { auto f = zones[z].click; clickShift = w & MK_SHIFT; f(w & MK_CONTROL); clickShift = false; }
        holdZone = -1;
        return 0;
    }
    case WM_MBUTTONUP: { int z = zoneAt(q); if (z >= 0 && zones[z].middle) { auto f = zones[z].middle; f(); } return 0; }
    case WM_RBUTTONUP: { int z = zoneAt(q); if (z >= 0 && zones[z].menu && EdgeAt(q) < 0) { auto f = zones[z].menu; ClientToScreen(h, &q); f(q); } else AreaMenu(q); return 0; }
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
        if (dragEdge >= 0) {
            RECT r;
            GetClientRect(h, &r);
            if (dragEdge == MID) { split = std::clamp((q.x - middleR.left) / (double)std::max(1, Width(middleR)), 0.15, 0.85); Layout(); }
            else DragDock(dragEdge, MulDiv((dragEdge == LEFT ? q.x : dragEdge == RIGHT ? r.right - q.x : r.bottom - q.y) - dockGrab, 96, dpi), dockWas);
            return 0;
        }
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
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int show) {
    hInst = inst;
    SetConsoleCtrlHandler(nullptr, FALSE);  // or programs could inherit from whatever started Tandem that Ctrl+C is ignored
    wstring openPath, testFile;
    bool after = false;  // started by another copy that is closing
    bool minimized = false;  // wait in the tray, as when starting with Windows
    NoteExe();
    dataDir = Join(ExeDir(), L"data");
    addonDir = Join(ExeDir(), L"addons");
    int argc;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; i < argc; i++) {
        wstring a = argv[i];
        if (a == L"--test" && i + 1 < argc) { testFile = CleanPath(argv[++i]); testMode = g_noDialogs = true; keepArgs += L" --test " + QuoteArg(testFile); }
        else if (a == L"--data" && i + 1 < argc) { dataDir = CleanPath(argv[++i]); keepArgs += L" --data " + QuoteArg(dataDir); }
        else if (a == L"--after" && i + 1 < argc) { WaitForOld(_wtoi(argv[++i])); after = true; }
        else if (a == L"--minimized") minimized = true;
        else openPath = ShellName(a) ? a : CleanPath(a);
    }
    LocalFree(argv);
    OleInitialize(nullptr);
    string raw;
    J s;
    if (ReadAll(Join(dataDir, L"session.json"), raw)) s = Parse(W(raw));
    if (!testMode) {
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
    dual = s[L"dual"].b(true); hidden = s[L"hidden"].b();
    split = std::clamp(s[L"split"].num(0.5), 0.15, 0.85);
    for (auto& x : s[L"widths"].o) widths[x.first] = std::clamp(x.second.i(90), 40, 1200);
    if (s[L"views"].t == J::Obj) viewsJ = s[L"views"];
    if (s[L"settings"].t == J::Obj) setJ = s[L"settings"];
    LoadHistory(s[L"recent"].list());
    for (auto& x : s[L"used"].o) usedValues[x.first] = x.second.list();
    if (s[L"addonsOff"].t == J::Arr) offJ = s[L"addonsOff"]; else if (testMode) for (auto& n : AddonNames()) if (n.rfind(L"my-", 0) == 0) offJ.push(n);  // tests leave personal addons out

    WNDCLASSEXW wc{ sizeof wc, CS_DBLCLKS, MainProc, 0, 0, inst, LoadIconW(inst, MAKEINTRESOURCEW(1)), LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr, L"TandemMain", LoadIconW(inst, MAKEINTRESOURCEW(1)) };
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
    if (testMode) r = { 0, 0, 1920, 1040 };
    else if (!MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) r = { 120, 80, 120 + S(1300), 80 + S(760) };
    wnd = g_ui = CreateWindowExW(0, wcMain, L"Tandem", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, r.left, r.top, Width(r), Height(r), nullptr, nullptr, inst, nullptr);
    dpi = GetDpiForWindow(wnd);
    DarkFrame(wnd);
    for (int i = 0; i < DOCKS; i++) {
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
    treeTab.h = tree;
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
    MakeFrames(LoadIconW(inst, MAKEINTRESOURCEW(1)), nullptr);
    if (s[L"floats"].t == J::Obj) floatsJ = s[L"floats"];
    MakeInfo();
    MakeHover();
    g_extraProp = ExtraProp;
    MakeFonts();
    { auto* d = new DropTarget(-1); RegisterDragDrop(wnd, d); d->Release(); }  // the tabs
    ApplySettings();

    wchar_t prof[MAX_PATH];
    SHGetFolderPathW(nullptr, CSIDL_PROFILE, nullptr, 0, prof);
    if (viewsJ.t == J::Null) viewsJ = J::Object();
    if (s.t != J::Obj) { J v; viewsJ.set(Lower(Join(prof, L"Downloads")).c_str(), v.set(L"sort", (int)C_DATE).set(L"desc", J(true)).set(L"thumbs", J(true)).set(L"groupBy", (int)C_DATE)); }
    OldDocks(s);
    for (int i = 0; i < DOCKS; i++) {
        const J& q = s[L"panes"].at(i);
        P[i].thumbPx = std::clamp(q[L"zoom"].t == J::Num ? ZoomPx(q[L"zoom"].i()) : std::max(ZOOM_BASE, q[L"thumb"].i()), ZOOM_MIN, ZOOM_MAX);  // older sessions kept pixels, from when 100% was smaller
        P[i].on = q[L"on"].b(); P[i].shut = q[L"shut"].b();
        P[i].size = std::clamp(q[L"size"].i(kDockSizes[i]), i == BOTTOM ? DOCK_MIN : SIDE_MIN, 2000);
        for (auto& x : q[L"tabs"].a) P[i].tabs.push_back(TabFrom(x));
        KeepFolder(i, Join(prof, i ? L"Documents" : L"Downloads"));
        P[i].cur = std::clamp(q[L"cur"].i(), 0, std::max(0, (int)P[i].tabs.size() - 1));
        if (i <= MID2 && !P[i].tabs.empty()) P[i].now().used = ++useCount;
    }
    solo = s[L"solo"].i(s[L"active"].i()) == MID2 ? MID2 : MID;
    act = std::clamp(s[L"active"].i(), 0, DOCKS - 1);
    before = act == MID ? MID2 : MID;
    FixAct();
    TidyGroups();
    LoadAddons();
    Layout();
    for (auto& p : P) if (p.last() >= 0) Load(p, p.t(), false);
    RestoreTools(s[L"tools"]);
    FocusHome();  // a tool takes the keyboard when it opens
    if (!openPath.empty()) NewTab(A(), openPath);
    addonChange = FindFirstChangeNotificationW(addonDir.c_str(), FALSE, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE);
    if (addonChange != INVALID_HANDLE_VALUE) RegisterWaitForSingleObject(&addonWait, addonChange, OnAddonChange, nullptr, INFINITE, WT_EXECUTEONLYONCE);
    if (testMode) {
        string code;
        wstring err;
        if (!ReadAll(testFile, code) || !js || !js->Eval(L"(function (app) {" + W(code) + L"\n})(__make('test'));", L"test", err)) { WriteAll(Join(dataDir, L"addon-log.txt"), "test failed to load: " + U8(err)); return 2; }
    } else {
        StartTray(); if (keepArgs.empty()) { RefreshStartup(AdminOn()); RefreshFolders(); }
        if (minimized) openMax = s[L"max"].b();
        else {
            ShowWindow(wnd, s[L"max"].b() ? SW_SHOWMAXIMIZED : show);
            ShowFrames();
            if (after || !frames.empty()) SetForegroundWindow(wnd);
            FocusHome();
        }
    }
    SetTimer(wnd, 8, 2000, nullptr);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0)) { if (HandleKey(m)) continue; if (auto* t = ToolOf(m.hwnd); t && IsDialogMessageW(t->h, &m)) continue; TranslateMessage(&m); DispatchMessageW(&m); }
    Leave();
}
