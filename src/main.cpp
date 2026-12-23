// Tandem: a small two-pane file explorer. Core only; features live in addons\*.js.
#include "tools.h"
#include "script.h"
#include "paint.h"
#include <set>
#include <wincodec.h>

// ---------- state ----------
enum class Flat { Off, Grouped, Mixed, Files };
struct Head { int y; int group; int count; };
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
    bool desc = false, thumbs = false, compact = false, pics = false, loading = false;  // neither = details; pics = details with pictures
    bool lock = false, fixed = false;  // fixed: a result list keeps the groups an addon gave it
    wstring from;                 // the folder shown before this one
    wstring name;                 // a name the user gave the tab
    COLORREF color = CLR_INVALID;
    Flat flat = Flat::Off;
    int gen = 0;
    std::shared_ptr<std::atomic<bool>> stop = std::make_shared<std::atomic<bool>>(false);
};
struct Disk { wstring path; uint64_t free = 0, total = 0; ULONGLONG at = 0; bool busy = false; };
struct Pane {
    vector<std::unique_ptr<Tab>> tabs;
    int cur = 0;
    HWND list = nullptr;
    HANDLE change = nullptr, wait = nullptr;
    wstring watched;
    RECT rc{}, tabsR{}, pathR{}, statR{};
    vector<wstring> closedTabs;
    bool band = false, maybeDrag = false, clearOnUp = false;
    POINT down{}, bandEnd{};
    int hotCol = -1, barGrab = -1;
    bool barHot = false;
    int hot = -1, drop = -1, colDrag = -1, colX = 0;
    int head = -1, headAt = 0, headX = 0;  // the column title being pressed or dragged
    bool headMove = false;
    vector<RECT> tabRects;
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
struct Step { wstring label; Pairs moves; vector<wstring> made; };
struct Detail { wstring label; int cb; };
struct Zone { RECT r; wstring tip; std::function<void(bool)> click; std::function<void(POINT)> menu; std::function<void()> middle; bool hold = false; };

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
bool light = false, gridLines = false, checks = false;
J setJ = J::Object();
HINSTANCE hInst;
HWND wnd, edit, tree, out, tipWnd;
Pane P[2];
int act = 0, dpi = 96;
bool dual = true, showTree = false, showDetail = false, showOut = false, showPreview = false, showPanel = false, hidden = false, testMode = false;
double split = 0.5;
int outH = 190, treeW = 220, detailW = 240, thumbPx = 96, panelH = 236, nextGen = 1;
HFONT fUi, fSmall, fBold, fGlyph, fTool, fTiny, fMono;
wstring dataDir, addonDir, toastText;
J storeJ = J::Object(), viewsJ = J::Object(), offJ = J::Array();
vector<Zone> zones;
int hotZone = -1, holdZone = -1;
bool holdFired = false;
vector<Column> cols;
vector<Button> buttons;
vector<Command> commands;
vector<MenuItem> menus;
vector<Detail> details;
vector<int> statusCbs;
std::map<wstring, vector<int>> events;
int searchCb = 0, nextCol = 100;
wstring searchHint, searchText;
RECT searchR{}, detailR{}, previewR{}, sideR{}, outBar{}, splitR{}, panelR{};
int tabFrom = -1, tabPane = 0, tabAt = 0;  // a tab being dragged
bool tabMove = false;
POINT tabX{};
std::unique_ptr<Script> js;
vector<std::shared_ptr<Run>> runs;
std::shared_ptr<Run> shown;
int nextRun = 1, evId = 100;
std::map<int, int> evWait;
vector<Step> steps;  // what can be undone, newest last
std::unordered_map<wstring, Mark> marks;
vector<wstring> recent;
Stop jobStop = std::make_shared<std::atomic<bool>>(false);
enum class Ed { None, Rename, Path, Filter, Search } edMode = Ed::None;
int edPane = 0;
wstring edTarget;
bool edBusy = false, reloadWanted = false;
Pool thumbPool(4), sizePool(2), propPool(2), factPool(2);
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
void Redraw() { InvalidateRect(wnd, nullptr, FALSE); for (auto& p : P) InvalidateRect(p.list, nullptr, FALSE); }
void Toast(const wstring& t) {
    toastText = t;
    SetTimer(wnd, 2, 5000, nullptr);
    InvalidateRect(wnd, nullptr, FALSE);
}
wstring Full(const Tab& t, const Entry& e) { return Join(e.dir.empty() ? t.path : e.dir, e.name); }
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
    j.set(L"name", e.name).set(L"path", Full(t, e)).set(L"isDir", J(e.isDir())).set(L"size", (double)e.size).set(L"ext", e.isDir() ? L"" : Ext(e.name));
    j.set(L"key", CellCache::Stamp(e));
    j.set(L"modified", (double)(((uint64_t)e.mt.dwHighDateTime << 32 | e.mt.dwLowDateTime) / 10000) - 11644473600000.0);
    return j;
}

// ---------- layout of a list ----------
int HeadH() { return S(26); }
int RowH() { return S(24); }
int BarW() { return S(12); }
int CellW() { return S(thumbPx + 34); }
int CellH() { return S(thumbPx + 74); }
bool Grid(const Tab& t) { return t.thumbs || t.compact; }
int ItemW(const Tab& t) { return t.thumbs ? CellW() : S(250); }
int ItemH(const Tab& t) { return t.thumbs ? CellH() : t.pics ? S(56) : RowH(); }
int IconW(const Tab& t) { return t.pics ? S(66) : S(24); }
int NameX(const Entry& e) { return S(20) + e.depth * S(16) + (checks ? S(20) : 0); }  // where the icon starts in a details row
bool HasGroups(const Tab& t) { return !t.groupNames.empty(); }
void Arrange(Pane& p) {
    Tab& t = p.t();
    RECT r;
    GetClientRect(p.list, &r);
    t.vis.clear(); t.pos.clear(); t.heads.clear();
    wstring f = Lower(t.filter);
    bool g = HasGroups(t);
    int w = std::max<int>(r.right - BarW(), 1), cw = ItemW(t), y = 0, col = 0, last = -1;
    t.cols = Grid(t) ? std::max(1, w / cw) : 1;
    bool shut = false;
    int rh = ItemH(t);
    for (int i = 0; i < (int)t.items.size(); i++) {
        Entry& e = t.items[i];
        if (!f.empty() && Lower(e.shown()).find(f) == wstring::npos) { e.sel = false; continue; }
        if (g && e.group != last) {
            if (col) { y += rh; col = 0; }
            last = e.group;
            t.heads.push_back({ y, last, 0 });
            shut = t.closed.count(t.groupNames[last]) > 0;
            y += S(30);
        }
        if (g) t.heads.back().count++;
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
        PostUI([f, stop, pi] { if (*stop) return; P[pi].facts = f; InvalidateRect(wnd, nullptr, FALSE); });
    });
}
RECT CheckRect(const Tab& t, int v) {
    POINT q = t.pos[v];
    int n = S(14), x = t.thumbs ? q.x + S(8) : t.compact ? q.x + S(6) : S(20) + t.items[t.vis[v]].depth * S(16), y = t.thumbs ? q.y + S(8) : q.y + (ItemH(t) - n) / 2;
    return { x, y, x + n, y + n };
}
void SelChanged(Pane& p) {
    SetTimer(wnd, 7, 120, nullptr);  // refresh the preview once the selection settles
    UpdateFacts(p);
    InvalidateRect(p.list, nullptr, FALSE);
    InvalidateRect(wnd, nullptr, FALSE);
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
    if (want == p.watched) return;
    if (p.wait) UnregisterWaitEx(p.wait, INVALID_HANDLE_VALUE);
    if (p.change) FindCloseChangeNotification(p.change);
    p.wait = p.change = nullptr;
    p.watched = want;
    if (want.empty()) return;
    HANDLE h = FindFirstChangeNotificationW(LongPath(want).c_str(), FALSE, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE);
    if (h == INVALID_HANDLE_VALUE) return;
    p.change = h;
    RegisterWaitForSingleObject(&p.wait, h, OnFolderChange, (void*)(INT_PTR)i, INFINITE, WT_EXECUTEONLYONCE);
}
struct Loaded { vector<Entry> items; vector<wstring> groups; wstring error; bool capped = false; };
void Load(Pane& p, Tab& t, bool keep) {
    int gen = t.gen = nextGen++;
    *t.stop = true;
    t.stop = std::make_shared<std::atomic<bool>>(false);
    t.loading = true;
    auto stop = t.stop;
    std::thread([=, path = t.path, open = t.open, res = !t.results.empty(), have = t.results.empty() ? vector<Entry>() : t.items, sort = t.sort, desc = t.desc, group = t.groupBy, flat = t.flat, hid = hidden, fixed = t.fixed && !t.results.empty(), names = t.groupNames] {
        auto L = std::make_shared<Loaded>();
        DWORD err = 0;
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        vector<wstring> none;
        if (res) {
            L->items = have;
            std::erase_if(L->items, [&](const Entry& e) { return !*stop && !Exists(Join(e.dir.empty() ? path : e.dir, e.name)); });  // gone since the search
            if (fixed) L->groups = names; else Organize(L->items, path, sort, desc, group, L->groups, *stop);
        } else if (path.empty()) L->items = ListDrives();
        else if (flat == Flat::Off) {
            if (!ListFolder(path, hid, L->items, err)) L->error = WinError(err);
            Organize(L->items, path, sort, desc, group, L->groups, *stop);
            if (group < 0) for (size_t i = 0; i < L->items.size() && !*stop; i++) {  // splice in expanded folders
                if (!L->items[i].isDir()) continue;
                wstring full = Join(L->items[i].dir.empty() ? path : L->items[i].dir, L->items[i].name);
                if (!open.count(Lower(full))) continue;
                vector<Entry> kids;
                ListFolder(full, hid, kids, err);
                for (auto& k : kids) { k.dir = full; k.depth = L->items[i].depth + 1; }
                Organize(kids, full, sort, desc, -1, none, *stop);
                L->items[i].open = true;
                L->items.insert(L->items.begin() + i + 1, std::make_move_iterator(kids.begin()), std::make_move_iterator(kids.end()));
            }
        } else {
            vector<wstring> todo{ path };
            while (!todo.empty() && !*stop) {
                wstring d = todo.back();
                todo.pop_back();
                vector<Entry> v;
                if (!ListFolder(d, hid, v, err) && d == path) L->error = WinError(err);
                if (flat == Flat::Grouped) Organize(v, d, sort, desc, -1, none, *stop); else SortByName(v);
                for (auto it = v.rbegin(); it != v.rend(); ++it)
                    if (it->isDir() && !(it->attr & FILE_ATTRIBUTE_REPARSE_POINT)) todo.push_back(Join(d, it->name));
                bool any = false;
                for (auto& e : v) {
                    if (flat == Flat::Files && e.isDir()) continue;
                    e.dir = d;
                    e.group = (int)L->groups.size();
                    any = true;
                    L->items.push_back(std::move(e));
                }
                if (flat == Flat::Grouped && any) L->groups.push_back(d == path ? L"This folder" : d.substr(path.size() + (path.back() != L'\\')));
                if (L->items.size() >= 200000) { L->capped = true; break; }
            }
            if (flat != Flat::Grouped) Organize(L->items, path, sort, desc, group, L->groups, *stop);
        }
        CoUninitialize();
        if (*stop) return;
        PostUI([=] {
            for (int i = 0; i < 2; i++) for (auto& tp : P[i].tabs) {
                Tab& t = *tp;
                if (t.gen != gen) continue;
                std::unordered_set<wstring> sel;
                wstring foc;
                if (keep) {
                    for (auto& e : t.items) { wstring f = Full(t, e); if (e.sel) sel.insert(f); }
                    if (t.focus >= 0 && t.focus < (int)t.vis.size()) foc = Full(t, t.items[t.vis[t.focus]]);
                }
                bool explicitFocus = !t.wantFocus.empty();
                if (explicitFocus) { foc = Join(t.path, t.wantFocus); sel = { foc }; t.wantFocus.clear(); }
                for (auto& e : L->items) {
                    e.sel = !sel.empty() && sel.count(Full(t, e)) > 0;
                }
                t.items = std::move(L->items);
                t.groupNames = L->groups;
                t.error = L->error;
                t.loading = false;
                t.focus = t.anchor = -1;
                if (L->capped) Toast(L"Showing the first 200,000 items");
                if (&t != &P[i].t()) return;
                Arrange(P[i]);
                if (!foc.empty()) for (int v = 0; v < (int)t.vis.size(); v++) if (SameText(Full(t, t.items[t.vis[v]]), foc)) { t.focus = t.anchor = v; if (explicitFocus) Reveal(P[i], v); break; }
                Watch(i);
                UpdateFacts(P[i]);
                InvalidateRect(wnd, nullptr, FALSE);
                SetTimer(wnd, 7, 120, nullptr);
                if (!keep) { J x; Fire(L"navigate", t.path, x.set(L"active", J(i == act)).set(L"from", t.from)); }
                return;
            }
        });
    }).detach();
}
void SaveView(Tab& t) {
    if (!t.results.empty()) return;
    J v;
    v.set(L"sort", t.sort).set(L"desc", J(t.desc)).set(L"thumbs", J(t.thumbs)).set(L"compact", J(t.compact)).set(L"pics", J(t.pics)).set(L"groupBy", t.groupBy).set(L"columns", ToJ(t.show));
    viewsJ.set(Lower(t.path).c_str(), v);
}
void ApplyView(Tab& t) {
    const J& v = viewsJ[Lower(t.path).c_str()];
    t.sort = v[L"sort"].i(C_NAME);
    if (t.sort >= C_FOLDERSIZE && t.sort < C_PROP) t.sort = C_NAME;  // addon columns are numbered afresh each run
    t.desc = v[L"desc"].b();
    t.thumbs = v[L"thumbs"].b(); t.compact = v[L"compact"].b(); t.pics = v[L"pics"].b();
    t.groupBy = v[L"groupBy"].i(-1);
    t.show = v[L"columns"].list();
}
void EndEdit(bool commit);
void NewTab(Pane& p, const wstring& path, bool focus = true);
void Go(Pane& p, wstring path, bool push = true) {
    EndEdit(false);
    wstring focus;
    if (!path.empty()) {
        path = CleanPath(path);
        if (!IsDir(path)) {
            if (!Exists(path)) { Toast(L"Can't find " + path); return; }
            focus = Leaf(path);
            path = Parent(path);
        }
    }
    Tab& t = p.t();
    if (!path.empty()) { std::erase_if(recent, [&](const wstring& r) { return SameText(r, path); }); recent.insert(recent.begin(), path); if (recent.size() > 25) recent.pop_back(); }
    if (t.lock && !SameText(t.path, path)) { NewTab(p, path); p.t().wantFocus = focus; return; }  // a locked tab stays where it is
    if (push && (t.path != path || !t.results.empty())) { t.back.push_back(t.path); t.fwd.clear(); }
    if (focus.empty() && !t.path.empty() && SameText(Parent(t.path), path)) focus = path.empty() ? t.path : Leaf(t.path);
    t.from = t.path;
    t.path = path; t.results.clear(); t.filter.clear(); t.items.clear(); t.open.clear(); t.scroll = 0; t.flat = Flat::Off; t.wantFocus = focus;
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
void SetTab(Pane& p, int i) {
    EndEdit(true);
    p.cur = std::clamp(i, 0, (int)p.tabs.size() - 1);
    Arrange(p);
    Load(p, p.t());
    Redraw();
}
void NewTab(Pane& p, const wstring& path, bool focus) {
    auto t = std::make_unique<Tab>();
    t->path = path.empty() ? L"" : CleanPath(path);
    ApplyView(*t);
    p.tabs.insert(p.tabs.begin() + (p.tabs.empty() ? 0 : p.cur + 1), std::move(t));
    if (focus) SetTab(p, p.tabs.size() == 1 ? 0 : p.cur + 1); else Redraw();
}
void CloseTab(Pane& p, int i) {
    if (p.tabs.size() < 2) return;
    if (p.tabs[i]->lock) { Toast(L"This tab is locked"); return; }
    p.closedTabs.push_back(p.tabs[i]->path);
    *p.tabs[i]->stop = true;
    p.tabs.erase(p.tabs.begin() + i);
    SetTab(p, p.cur > i || p.cur == (int)p.tabs.size() ? p.cur - 1 : p.cur);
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
}
void ShowResults(Pane& p, const wstring& title, vector<Entry> v, vector<wstring> groups = {}) {
    Tab& t = p.t();
    if (t.results.empty()) { t.back.push_back(t.path); t.fwd.clear(); }
    t.gen = nextGen++;
    *t.stop = true;
    t.results = title; t.items = std::move(v); t.fixed = !groups.empty(); t.groupNames = std::move(groups); t.filter.clear(); t.error.clear(); t.scroll = 0; t.focus = t.anchor = -1; t.loading = false; t.flat = Flat::Off;
    Arrange(p);
    Watch((int)(&p - P));
    InvalidateRect(wnd, nullptr, FALSE);
}
void Refresh() { for (auto& p : P) Load(p, p.t()); }
void SetFlat(Pane& p, Flat f) {
    Tab& t = p.t();
    if (t.path.empty() || !t.results.empty()) { Toast(L"Flat view needs a folder"); return; }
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
    thumbPool.add([=] {
        Thumb t = LoadThumb(path, px);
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
            if (showDetail) InvalidateRect(wnd, &detailR, FALSE);
            if (showPreview) InvalidateRect(wnd, &previewR, FALSE);
        });
    });
    return nullptr;
}
int IconFor(const wstring& full, const Entry& e) {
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
void DrawBmp(HDC dc, const Thumb& t, int x, int y) {
    HDC m = CreateCompatibleDC(dc);
    auto o = SelectObject(m, t.bmp);
    BLENDFUNCTION b{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    AlphaBlend(dc, x, y, t.w, t.h, m, 0, 0, t.w, t.h, b);
    SelectObject(m, o);
    DeleteDC(m);
}
void Frame(HDC dc, RECT r, COLORREF c) { SetDCBrushColor(dc, c); FrameRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH)); }
bool FolderCol(const Tab& t) { return !t.results.empty() || t.flat != Flat::Off; }
struct ColPos { int idx, x, w; };
vector<int> ShownCols(const Tab& t) {  // in the order shown
    vector<int> r{ 0 };
    if (!t.show.empty()) for (auto& k : t.show) for (int i = 1; i < (int)cols.size(); i++) if (cols[i].key == k && cols[i].id != C_FOLDER && cols[i].id != C_FOLDERSIZE) { r.push_back(i); break; }
    for (int i = 1; i < (int)cols.size(); i++) {
        const Column& c = cols[i];
        if (c.id == C_FOLDER ? FolderCol(t) : t.show.empty() && (c.id == C_DATE || c.id == C_TYPE || c.id == C_SIZE || (c.id >= C_ADDON && c.id < C_PROP))) r.push_back(i);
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
    switch (id) {
    case C_NAME: return e.shown();
    case C_DATE: return FmtDate(e.mt);
    case C_CREATED: return FmtDate(e.ct);
    case C_TYPE: return TypeName(e);
    case C_ATTR: return AttrText(e.attr);
    case C_FOLDER: return e.dir;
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
COLORREF Readable(COLORREF c);
bool IsGlyph(const wstring& s) { return !s.empty() && s[0] >= 0xE700 && s[0] < 0xF900; }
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
        if (!marks.empty()) if (auto it = marks.find(Lower(full)); it != marks.end()) { mk = &it->second; if (mk->color != CLR_INVALID) nameC = Readable(mk->color); }
        auto badge = [&](RECT r) { if (mk && !mk->icon.empty()) Text(dc, mk->icon, r, IsGlyph(mk->icon) ? fGlyph : fUi, C::accent, DT_CENTER | DT_VCENTER | DT_SINGLELINE); };
        auto tick = [&] {
            if (!checks) return;
            RECT c = CheckRect(t, v);
            OffsetRect(&c, 0, -t.scroll);
            Round(dc, c, S(3), e.sel ? C::accent : C::field, e.sel ? C::accent : C::dim);
            if (e.sel) Text(dc, L"\uE73E", c, fGlyph, C::bg, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        };
        if (t.thumbs) {
            RECT c{ x + S(3), y + S(3), x + CellW() - S(3), y + CellH() - S(3) };
            bool lit = e.sel || v == p.drop, foc = v == t.focus && active;
            if (lit || v == p.hot || foc) Round(dc, c, S(6), lit ? C::sel : v == p.hot ? C::hot : C::bg, foc || v == p.drop ? C::accent : CLR_INVALID);
            int px = S(thumbPx);
            if (Thumb* th = GetThumb(full, e, px)) DrawBmp(dc, *th, x + (CellW() - th->w) / 2, y + S(8) + (px - th->h) / 2);
            else ImageList_Draw(SmallIcons(), IconFor(full, e), dc, x + (CellW() - S(16)) / 2, y + S(8) + (px - S(16)) / 2, ILD_TRANSPARENT);
            // the name takes one or two lines and the details follow straight after it
            RECT n{ x + S(7), y + S(12) + px, x + CellW() - S(7), y + S(42) + px }, m{ 0, 0, Width(n), 0 };
            SelectObject(dc, fSmall);
            DrawTextW(dc, e.shown().c_str(), -1, &m, DT_CALCRECT | DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX);
            Text(dc, e.shown(), n, fSmall, nameC, DT_CENTER | DT_WORDBREAK | DT_EDITCONTROL | DT_END_ELLIPSIS);
            RECT d{ n.left, n.top + std::min<int>(m.bottom, Height(n)) + S(1), n.right, 0 };
            d.bottom = d.top + S(14);
            Text(dc, FmtDate(e.mt), d, fSmall, C::dim, DT_CENTER | DT_SINGLELINE);
            OffsetRect(&d, 0, S(14));
            Text(dc, CellText(t, e, full, C_SIZE, &ask), d, fSmall, C::dim, DT_CENTER | DT_SINGLELINE);
            badge({ c.right - S(24), c.top + S(2), c.right - S(2), c.top + S(24) });
            tick();
        } else if (t.compact) {
            RECT c{ x + S(2), y, x + ItemW(t) - S(2), y + h };
            bool lit = e.sel || v == p.drop, foc = v == t.focus && active;
            if (lit || v == p.hot || foc) Round(dc, c, S(4), lit ? C::sel : v == p.hot ? C::hot : CLR_INVALID, foc || v == p.drop ? C::accent : CLR_INVALID);
            int l = c.left + S(4) + (checks ? S(20) : 0);
            ImageList_Draw(SmallIcons(), IconFor(full, e), dc, l, y + (h - S(16)) / 2, ILD_TRANSPARENT);
            Text(dc, e.shown(), { l + S(22), y, c.right - (mk && !mk->icon.empty() ? S(24) : S(6)), y + h }, fUi, nameC);
            badge({ c.right - S(24), y, c.right - S(2), y + h });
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
                    if (e.isDir() && t.flat == Flat::Off && t.results.empty() && !HasGroups(t) && !t.path.empty())
                        Text(dc, e.open ? L"\uE70D" : L"\uE76C", { q.left, y, q.left + S(14), y + h }, fGlyph, C::dim);
                    tick();
                    q.left = c.x + NameX(e);
                    Thumb* th = t.pics ? GetThumb(full, e, S(48)) : nullptr;
                    if (th) DrawBmp(dc, *th, q.left + (S(58) - th->w) / 2, y + (h - th->h) / 2);
                    else ImageList_Draw(SmallIcons(), IconFor(full, e), dc, q.left + (t.pics ? S(21) : 0), y + (h - S(16)) / 2, ILD_TRANSPARENT);
                    q.left += IconW(t);
                    if (mk && !mk->icon.empty()) { q.right -= S(20); badge({ q.right, y, q.right + S(20), y + h }); }
                    Text(dc, e.shown(), q, fUi, nameC, fl);
                } else Text(dc, CellText(t, e, full, k.id, &ask), q, fUi, C::dim, fl | (k.id == C_FOLDER ? DT_PATH_ELLIPSIS : 0));
            }
        }
    }
    if (t.vis.empty() && !t.loading) {
        RECT m{ S(20), S(30), rc.right - S(20), S(80) };
        Text(dc, !t.error.empty() ? t.error : !t.filter.empty() ? L"Nothing here matches \"" + t.filter + L"\"" : !t.results.empty() ? L"No results" : L"This folder is empty", m, fUi, t.error.empty() ? C::dim : C::warn, DT_CENTER | DT_WORDBREAK);
    } else if (t.loading && t.vis.empty()) Text(dc, L"Reading\u2026", { 0, S(30), rc.right, S(60) }, fUi, C::dim, DT_CENTER | DT_SINGLELINE);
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
        if (on) { Text(dc, t.desc ? L"\uE70D" : L"\uE70E", q, fTiny, C::accent, (k.right ? DT_LEFT : DT_RIGHT) | DT_VCENTER | DT_SINGLELINE); if (!k.right) q.right -= S(14); }
        Text(dc, k.title, q, fUi, on || c.idx == p.hotCol ? C::text : C::dim, (k.right ? DT_RIGHT : DT_LEFT) | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        Fill(dc, { c.x + c.w - 1, S(4), c.x + c.w, hh - S(4) }, C::line);
    }
    if (p.headMove) for (auto& c : cl) if (c.idx && p.headX >= c.x && p.headX < c.x + c.w) { int at = p.headX < c.x + c.w / 2 ? c.x : c.x + c.w; Fill(dc, { at - S(1), 0, at + S(1), hh }, C::accent); }
    AskAddons(ask);  // only rows actually drawn are asked about
}
// Gives menu entries their icons. Windows' own entries keep theirs.
void Decorate(HMENU m, bool top = true) {
    static const std::map<UINT, wchar_t> icon{ { 1, 0xE8FD }, { 2, 0xE8B9 }, { 4, 0xE7B3 }, { 5, 0xE89A }, { 6, 0xE838 }, { 7, 0xE946 }, { 8, 0xE756 }, { 3, 0xE8FD }, { 9, 0xE8A9 }, { 10, 0xE7B8 }, { 11, 0xE73A }, { 12, 0xE80A }, { 45, 0xE81C }, { 38, 0xE713 }, { 20, 0xE838 }, { 21, 0xE8FD }, { 22, 0xE7C3 }, { 23, 0xE711 }, { 30, 0xE8F4 }, { 31, 0xE8AC }, { 32, 0xE8C8 }, { 33, 0xE8DE }, { 34, 0xE7A7 },
        { 35, 0xE710 }, { 36, 0xE838 }, { 37, 0xE72C }, { 40, 0xE8B3 }, { 41, 0xE895 }, { 42, 0xE90F }, { 43, 0xE710 }, { 44, 0xE81C }, { 50, 0xE765 }, { 51, 0xE943 }, { 900, 0xE8F4 }, { 901, 0xE77F }, { 902, 0xE72C }, { 903, 0xE8AC },
        { 1990, 0xE777 }, { 1991, 0xE9A6 }, { 3990, 0xE74A }, { 3991, 0xE74B }, { 5999, 0xE711 } };
    int n = GetMenuItemCount(m);
    for (int i = 0; i < n; i++) {
        wchar_t text[128]{};
        MENUITEMINFOW mi{ sizeof mi, MIIM_ID | MIIM_SUBMENU | MIIM_FTYPE | MIIM_BITMAP | MIIM_STRING };
        mi.dwTypeData = text;
        mi.cch = 128;
        if (!GetMenuItemInfoW(m, i, TRUE, &mi) || (mi.fType & MFT_SEPARATOR) || mi.hbmpItem) continue;
        wchar_t g = 0;
        if (mi.hSubMenu) {
            static const std::map<wstring, wchar_t> subs{ { L"Sort by", 0xE8CB }, { L"Group by", 0xF168 }, { L"Addons", 0xEA86 }, { L"Find", 0xE721 }, { L"Rename", 0xE8AC }, { L"Files", 0xE8A5 }, { L"Details and labels", 0xE8EC }, { L"Pictures and media", 0xE91B }, { L"Archives", 0xF012 }, { L"Windows", 0xE770 }, { L"Panes and tabs", 0xE89F }, { L"Thumbnail size", 0xE740 }, { L"Select", 0xE8B3 }, { L"Archive", 0xF012 }, { L"Copy as text", 0xE8C8 }, { L"Label", 0xE8EC }, { L"Link in the other pane", 0xE71B }, { L"Dates", 0xE787 }, { L"General", 0xE946 }, { L"Video", 0xE714 }, { L"Audio", 0xE8D6 }, { L"Pictures", 0xE91B }, { L"Documents", 0xE8A5 }, { L"Programs", 0xE71D }, { L"Checksums", 0xE928 } };
            auto it = subs.find(text);
            if (it == subs.end()) continue;
            g = it->second;
            Decorate(mi.hSubMenu, false);
        } else if (auto it = icon.find(mi.wID); it != icon.end()) g = it->second;
        else if (mi.wID >= 500 && mi.wID < 900 && top) g = !wcsncmp(text, L"Settings", 8) ? 0xE713 : 0xEA86;
        if (!g) continue;
        MENUITEMINFOW up{ sizeof up, MIIM_BITMAP };
        up.hbmpItem = GlyphBitmap(g, fGlyph, S(18), C::accent);
        SetMenuItemInfoW(m, i, TRUE, &up);
    }
}
int ShowMenu(HMENU m, POINT at) { Decorate(m); return TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, at.x, at.y, 0, wnd, nullptr); }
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
void PaintPreview(HDC dc);
void PaintMain(HDC dc, RECT rc) {
    zones.clear();
    static wstring caption;
    wstring want = Title(A().t()) + L" - Tandem";
    if (want != caption) { caption = want; PostUI([want] { SetWindowTextW(wnd, want.c_str()); }); }
    static const int folderIcon = [] { Entry e; e.name = L"x"; e.attr = FILE_ATTRIBUTE_DIRECTORY; return IconFor(L"folder", e); }();
    Fill(dc, rc, C::bg);
    int bh = S(44), x = S(6);
    Fill(dc, { 0, 0, rc.right, bh }, C::bar);
    auto isHot = [&](const RECT& r) { POINT q; GetCursorPos(&q); ScreenToClient(wnd, &q); return !testMode && hotZone >= 0 && PtInRect(&r, q); };
    auto tool = [&](const wchar_t* glyph, const wstring& label, const wstring& tip, bool on, bool arrow, std::function<void(bool)> click, std::function<void(POINT)> menu = nullptr, int pic = -1, bool emoji = false) {
        int gw = pic >= 0 || (glyph && *glyph) ? S(22) : 0;
        int w = S(16) + gw + (label.empty() ? 0 : TextW(dc, label, fUi) + S(4)) + (arrow ? S(14) : 0);
        RECT r{ x, S(5), x + w, bh - S(5) };
        bool h = isHot(r);
        if (on || h) Round(dc, r, S(5), on ? C::sel : C::hot, on && h ? C::accent : CLR_INVALID);
        int cx = x + S(8);
        if (pic >= 0) Picture(dc, pic, cx, (bh - S(16)) / 2, C::text);
        else if (gw) Text(dc, glyph, { cx, 0, cx + S(20), bh }, emoji ? fUi : fTool, h ? C::hotText : C::accent);
        cx += gw;
        if (!label.empty()) Text(dc, label, { cx + S(2), 0, r.right, bh }, fUi, C::text);
        if (arrow) Text(dc, L"\uE70D", { r.right - S(15), S(2), r.right - S(3), bh }, fTiny, C::dim);
        AddZone(r, tip, click, menu, nullptr, pic == 1);
        x += w + S(2);
        return r;
    };
    auto drop = [](const wchar_t* w, int left) { return [w, left](bool) { POINT q{ left, S(40) }; ClientToScreen(wnd, &q); Popup(w, q); }; };
    auto sep = [&] { Fill(dc, { x + S(4), S(8), x + S(5), bh - S(8) }, C::line); x += S(10); };
    Tab& at = A().t();
    tool(L"\uE8FD", L"View", L"How files are shown", false, true, drop(L"view", x));
    tool(L"\uE8B9", L"Thumbnails", L"Switch between thumbnails and details (Ctrl+1 / Ctrl+2)", at.thumbs, false, [](bool) { Do(L"thumbs"); }, [](POINT q) { Popup(L"view", q); });
    tool(L"\uE90F", L"Tools", L"File tasks and addons", false, true, drop(L"tools", x));
    tool(L"\uE712", L"", L"More", false, false, drop(L"more", x));
    sep();
    tool(nullptr, L"", L"Flat view: list everything inside this folder and its subfolders.\nHold or right-click to choose how.", at.flat != Flat::Off, false, [](bool) { SetFlat(A(), A().t().flat == Flat::Off ? Flat::Mixed : Flat::Off); }, [](POINT q) { Popup(L"flat", q); }, 1);
    tool(nullptr, L"", L"Two panes: show a second folder beside this one (F3)", dual, false, [](bool) { Do(L"dual"); }, nullptr, 0);
    sep();
    tool(L"\uE897", L"Help", L"Shortcuts and the addon guide", false, true, drop(L"help", x));
    tool(L"\uE946", L"Details", L"Show details of the selected file", showDetail, false, [](bool) { Do(L"detail"); });
    tool(L"\uE8FF", L"Preview", L"Show what is inside the selected file (F4)", showPreview, false, [](bool) { Do(L"preview"); });
    searchR = {};
    if (searchCb) {
        searchR = { x + S(6), S(9), x + S(286), bh - S(9) };
        Round(dc, searchR, S(5), C::field, edMode == Ed::Search ? C::accent : isHot(searchR) ? C::dim : C::line);
        Text(dc, L"\uE721", { searchR.left + S(7), 0, searchR.left + S(26), bh }, fGlyph, C::dim);
        wstring where = at.path.empty() ? L"this PC" : Leaf(at.path);
        if (edMode != Ed::Search) Text(dc, searchText.empty() ? searchHint + L" in " + where : searchText, { searchR.left + S(28), 0, searchR.right - S(6), bh }, fUi, searchText.empty() ? C::dim : C::text);
        AddZone(searchR, L"Search (Ctrl+F)", [](bool) { Do(L"search"); });
        x = searchR.right + S(8);
    }
    tool(nullptr, L"Folder Tree", L"Show the folder tree", showTree, false, [](bool) { Do(L"tree"); }, nullptr, 2);
    for (size_t bi = 0; bi < buttons.size(); bi++) {
        auto& b = buttons[bi];
        int need = S(44) + TextW(dc, b.label, fUi);
        if (x + need > rc.right - (bi + 1 < buttons.size() ? S(40) : 0)) {  // no room: the rest go in a menu
            tool(L"\uE76C", L"", L"More buttons", false, false, [bi, left = x](bool ctrl) {
                HMENU m = CreatePopupMenu();
                for (size_t i = bi; i < buttons.size(); i++) AppendMenuW(m, 0, i + 1, buttons[i].label.c_str());
                POINT q{ left, S(40) };
                ClientToScreen(wnd, &q);
                int c = TrackPopupMenu(m, TPM_RETURNCMD, q.x, q.y, 0, wnd, nullptr);
                DestroyMenu(m);
                if (c > 0 && c <= (int)buttons.size() && js) { Button b = buttons[c - 1]; js->Call(ctrl && b.ctrl ? b.ctrl : b.cb, J::Array()); }
            });
            break;
        }
        bool emoji = !b.icon.empty() && !(b.icon[0] >= 0xE700 && b.icon[0] < 0xF900);
        tool(b.icon.c_str(), b.label, b.tip, false, false, [b](bool ctrl) { if (js) js->Call(ctrl && b.ctrl ? b.ctrl : b.cb, J::Array()); }, nullptr, -1, emoji);
    }
    for (int i = 0; i < (dual ? 2 : 1); i++) {
        int pi = dual ? i : act;
        Pane& p = P[pi];
        Tab& t = p.t();
        bool on = pi == act;
        // tabs
        Fill(dc, p.tabsR, C::bar);
        int n = (int)p.tabs.size(), avail = Width(p.tabsR) - S(30), tx = p.tabsR.left;
        p.tabRects.clear();
        for (int k = 0; k < n; k++) {
            Tab& tb = *p.tabs[k];
            wstring s = Title(tb);
            int w = std::min(std::min(TextW(dc, s, fUi) + S(56), S(200)), avail / n);
            RECT r{ tx, p.tabsR.top + S(2), tx + w, p.tabsR.bottom };
            bool cur = k == p.cur;
            bool th = isHot(r), wide = w > S(54);
            if (cur || th) { Round(dc, { r.left, r.top, r.right, r.bottom + S(8) }, S(6), cur ? C::field : C::hot); }
            if (cur) Round(dc, { r.left + S(8), r.top, r.right - S(8), r.top + S(2) }, S(1), on ? C::accent : C::dim);
            p.tabRects.push_back(r);
            if (tb.color != CLR_INVALID) Round(dc, { r.left + S(5), r.bottom - S(3), r.right - S(5), r.bottom }, S(1), tb.color);
            if (tb.lock) Text(dc, L"\uE72E", { r.left + S(8), r.top, r.left + S(26), r.bottom }, fGlyph, C::accent);
            else ImageList_Draw(SmallIcons(), folderIcon, dc, r.left + S(7), r.top + (Height(r) - S(16)) / 2, ILD_TRANSPARENT);
            Text(dc, s, { r.left + S(28), r.top, r.right - (wide ? S(24) : S(4)), r.bottom }, fUi, cur ? C::text : C::dim);
            if (!cur && !th && k + 1 != p.cur) Fill(dc, { r.right - 1, r.top + S(8), r.right, r.bottom - S(7) }, C::line);
            AddZone(r, p.tabs[k]->path, [pi, k](bool) { act = pi; SetTab(P[pi], k); SetFocus(P[pi].list); },
                [pi, k](POINT q) {
                    TabMenu(pi, k, q);
                }, [pi, k] { CloseTab(P[pi], k); });
            if (n > 1 && wide && !tb.lock && (cur || th)) {
                RECT xr{ r.right - S(23), r.top + S(6), r.right - S(5), r.top + S(24) };
                if (isHot(xr)) Round(dc, xr, S(4), C::line);
                Text(dc, L"\uE8BB", xr, fTiny, isHot(xr) ? C::text : C::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                AddZone(xr, L"Close tab (Ctrl+W)", [pi, k](bool) { CloseTab(P[pi], k); }, nullptr, [pi, k] { CloseTab(P[pi], k); });
            }
            tx += w;
        }
        if (tabMove && tabX.y == pi && tabX.x >= 0) { int at = tabX.x < n ? p.tabRects[tabX.x].left : tx; Fill(dc, { at - S(1), p.tabsR.top + S(3), at + S(1), p.tabsR.bottom }, C::accent); }
        RECT plus{ tx + S(3), p.tabsR.top + S(4), tx + S(27), p.tabsR.bottom - S(2) };
        if (isHot(plus)) Round(dc, plus, S(4), C::hot);
        Text(dc, L"\uE710", plus, fGlyph, C::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddZone(plus, L"New tab (Ctrl+T)", [pi](bool) { act = pi; NewTab(P[pi], P[pi].t().path); });
        // path row
        Fill(dc, p.pathR, C::field);
        int px = p.pathR.left + S(2);
        auto mini = [&](const wchar_t* g, const wstring& tip, bool ok, std::function<void(bool)> f, int at = -1) {
            int l = at >= 0 ? at : px;
            RECT r{ l, p.pathR.top + S(2), l + S(26), p.pathR.bottom - S(2) };
            if (ok && isHot(r)) Round(dc, r, S(4), C::hot);
            Text(dc, g, r, fGlyph, ok ? C::text : C::line, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            if (ok) AddZone(r, tip, f);
            if (at < 0) px += S(27);
        };
        mini(L"\uE72B", L"Back (Alt+Left)", !t.back.empty(), [pi](bool) { Back(P[pi]); });
        mini(L"\uE72A", L"Forward (Alt+Right)", !t.fwd.empty(), [pi](bool) { Back(P[pi], true); });
        mini(L"\uE74A", L"Up (Backspace)", !t.path.empty(), [pi](bool) { Go(P[pi], Parent(P[pi].t().path)); });
        mini(L"\uE72C", L"Refresh (F5)", true, [pi](bool) { Load(P[pi], P[pi].t()); });
        int rx = p.pathR.right - S(29);
        mini(L"\uE711", L"Close this pane", dual, [pi](bool) { act = 1 - pi; Do(L"dual"); }, rx);
        mini(L"\uE8AB", L"Swap the two panes", dual, [](bool) { EndEdit(false); std::swap(P[0].tabs, P[1].tabs); std::swap(P[0].cur, P[1].cur); act = 1 - act; for (auto& q : P) Arrange(q); Watch(0); Watch(1); Redraw(); }, rx - S(27));
        mini(L"\uE8C8", L"Open this folder in the other pane", dual, [pi](bool) { Go(P[1 - pi], P[pi].t().path); }, rx - S(54));
        RECT box{ px + S(4), p.pathR.top + S(3), rx - S(59), p.pathR.bottom - S(3) }, places{ box.right - S(24), box.top + 1, box.right - 1, box.bottom - 1 };
        Round(dc, box, S(5), on ? C::bg : C::field, edMode == Ed::Path && edPane == pi ? C::accent : isHot(box) ? C::dim : C::line);
        ImageList_Draw(SmallIcons(), t.path.size() == 3 ? IconFor(t.path, [&] { Entry e; e.name = t.path; e.attr = FILE_ATTRIBUTE_DIRECTORY; return e; }()) : folderIcon, dc, box.left + S(6), box.top + (Height(box) - S(16)) / 2, ILD_TRANSPARENT);
        RECT crumbs{ box.left + S(26), box.top + 1, box.right - S(26), box.bottom - 1 };
        if (isHot(places)) Round(dc, places, S(4), C::hot);
        Text(dc, L"\uE70D", places, fTiny, C::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddZone(places, L"Recent folders and places", [pi, places](bool) { act = pi; POINT q{ places.left - S(200), places.bottom }; ClientToScreen(wnd, &q); Popup(L"places", q); });
        AddZone(crumbs, L"Click to type a path (Alt+D)", [pi](bool) { act = pi; Do(L"path"); });
        if (!(edMode == Ed::Path && edPane == pi)) {
            vector<std::pair<wstring, wstring>> seg;
            if (!t.results.empty()) seg.push_back({ t.results, t.path });
            else {
                for (wstring d = t.path; !d.empty(); d = Parent(d)) seg.push_back({ d.size() <= 3 ? d.substr(0, 2) : Leaf(d), d });
                seg.push_back({ L"This PC", L"" });
                std::reverse(seg.begin(), seg.end());
            }
            int total = 0;
            size_t from = seg.size();
            while (from > 0 && total + TextW(dc, seg[from - 1].first, fUi) + S(22) <= Width(crumbs)) total += TextW(dc, seg[--from].first, fUi) + S(22);
            if (from == seg.size()) from--;
            int cx = crumbs.left;
            for (size_t k = from; k < seg.size(); k++) {
                int w = TextW(dc, seg[k].first, fUi) + S(8);
                RECT r{ cx, crumbs.top, std::min<int>(cx + w, crumbs.right), crumbs.bottom };
                if (isHot(r)) Round(dc, r, S(4), C::hot);
                Text(dc, seg[k].first, { r.left + S(4), r.top, r.right, r.bottom }, fUi, on ? C::text : C::dim);
                AddZone(r, seg[k].second, [pi, d = seg[k].second](bool) { act = pi; Go(P[pi], d); }, nullptr, [pi, d = seg[k].second] { NewTab(P[pi], d, false); });
                cx += w;
                if (k + 1 < seg.size() || !t.path.empty()) Text(dc, L"\uE76C", { cx, crumbs.top + S(1), cx + S(14), crumbs.bottom }, fTiny, C::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                cx += S(14);
            }
        }
        // status
        Fill(dc, p.statR, C::bar);
        int d = 0, f = 0, sd = 0, sf = 0;
        uint64_t b = 0, sb = 0;
        for (int v : t.vis) { Entry& e = t.items[v]; (e.isDir() ? d : f)++; b += e.isDir() ? 0 : e.size; if (e.sel) { (e.isDir() ? sd : sf)++; sb += e.isDir() ? 0 : e.size; } }
        int top = p.statR.top, bot = p.statR.bottom, sx = p.statR.left + S(8), rgt = p.statR.right - S(8);
        auto part = [&](const wstring& s, const wstring& tip, COLORREF c) { int w = TextW(dc, s, fSmall); RECT r{ sx, top, sx + w, bot }; Text(dc, s, r, fSmall, c); AddZone(r, tip, nullptr); sx += w + S(16); };
        auto glyph = [&](const wchar_t* g) { Text(dc, g, { sx, top, sx + S(18), bot }, fGlyph, C::accent); sx += S(20); };
        Picture(dc, 2, sx, top + (bot - top - S(16)) / 2, C::text);
        sx += S(22);
        part(std::to_wstring(sd) + L" / " + std::to_wstring(d), L"Folders: selected / shown", sd ? C::text : C::dim);
        glyph(L"\uE7C3");
        part(std::to_wstring(sf) + L" / " + std::to_wstring(f), L"Files: selected / shown", sf ? C::text : C::dim);
        part(FmtSize(sb) + L" / " + FmtSize(b), L"Size of files: selected / shown", sf ? C::text : C::dim);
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
            AddZone({ tr.left, top, rgt, bot }, std::to_wstring((int)(used * 100 + .5)) + L"% full: " + FmtSize(p.disk.free) + L" free of " + FmtSize(p.disk.total), nullptr);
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
        if (t.loading) info = L"Reading\u2026";
        else if (sd + sf == 1) for (int v : t.vis) { Entry& e = t.items[v]; if (e.sel) { info = e.shown() + L"   " + TypeName(e) + (p.facts.brief.empty() ? L"" : L"   " + p.facts.brief); break; } }
        if (!info.empty() && rgt - sx > S(40)) { RECT r{ sx, top, rgt, bot }; Text(dc, info, r, fSmall, C::text); AddZone(r, info, nullptr); }
        if (!t.filter.empty() && !(edMode == Ed::Filter && edPane == pi)) {
            RECT fr{ p.statR.right - S(230), p.statR.top + S(2), p.statR.right - S(4), p.statR.bottom - S(2) };
            Fill(dc, fr, C::sel);
            Text(dc, L"Filter: " + t.filter + L"   (Esc clears)", { fr.left + S(6), fr.top, fr.right, fr.bottom }, fSmall, C::text);
        }
    }
    if (dual) Fill(dc, splitR, C::line);
    if (showDetail || showPreview) Fill(dc, sideR, C::line);
    if (showPreview) PaintPreview(dc);
    if (showDetail) {
        int keepDc = SaveDC(dc);
        IntersectClipRect(dc, detailR.left, detailR.top, detailR.right, detailR.bottom);
        Fill(dc, detailR, C::bar);
        int y = detailR.top + S(10), l = detailR.left + S(12), r = detailR.right - S(12);
        Pane& ap = A();
        int n = 0, one = -1;
        uint64_t total = 0;
        std::map<wstring, int> kinds;
        for (int v : at.vis) if (at.items[v].sel) { Entry& e = at.items[v]; n++; one = v; total += e.isDir() ? 0 : e.size; kinds[TypeName(e)]++; }
        auto line = [&](const wstring& a, const wstring& b) { if (b.empty()) return; Text(dc, a, { l, y, l + S(74), y + S(20) }, fSmall, C::dim); Text(dc, b, { l + S(76), y, r, y + S(20) }, fSmall, C::text); y += S(20); };
        auto head = [&](const wstring& s) {
            RECT z{ 0, 0, r - l, 0 };
            SelectObject(dc, fBold);
            DrawTextW(dc, s.c_str(), -1, &z, DT_CALCRECT | DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX);
            int h = std::min<int>(z.bottom, S(54));
            Text(dc, s, { l, y, r, y + h }, fBold, C::text, DT_WORDBREAK | DT_EDITCONTROL | DT_END_ELLIPSIS);
            y += h + S(8);
        };
        if (n == 1) {
            Entry& e = at.items[one];
            wstring full = Full(at, e);
            if (Thumb* th = showPreview ? nullptr : GetThumb(full, e, r - l & ~15)) { DrawBmp(dc, *th, l + (r - l - th->w) / 2, y); y += th->h + S(10); }
            head(e.shown());
            line(L"Type", TypeName(e));
            if (!e.isDir()) line(L"Size", FmtSize(e.size));
            line(L"Modified", FmtDate(e.mt));
            line(L"Created", FmtDate(e.ct));
            line(L"Attributes", AttrText(e.attr));
            if (ap.facts.path == full) for (auto& x : ap.facts.lines) line(x.first, x.second);
            static wstring lastPath;
            static vector<wstring> vals;
            if (lastPath != full || vals.size() != details.size()) {
                lastPath = full;
                vals.assign(details.size(), L"");
                if (!details.empty()) PostUI([j = ItemJ(at, e)] { if (js) for (size_t i = 0; i < details.size() && i < vals.size(); i++) vals[i] = js->Call(details[i].cb, J::Array().push(j)).str(); InvalidateRect(wnd, &detailR, FALSE); });
            }
            for (size_t i = 0; i < vals.size(); i++) line(details[i].label, vals[i]);
        } else if (n > 1) {
            head(std::to_wstring(n) + L" items selected");
            line(L"File size", FmtSize(total));
            vector<std::pair<int, wstring>> k;
            for (auto& x : kinds) k.push_back({ x.second, x.first });
            std::sort(k.rbegin(), k.rend());
            for (size_t i = 0; i < k.size() && i < 8; i++) line(std::to_wstring(k[i].first), k[i].second);
        } else {
            head(Title(at));
            int nd = 0, nf = 0;
            for (int v : at.vis) { Entry& e = at.items[v]; (e.isDir() ? nd : nf)++; total += e.isDir() ? 0 : e.size; }
            line(L"Path", at.path);
            line(L"Folders", std::to_wstring(nd));
            line(L"Files", std::to_wstring(nf) + L"  (" + FmtSize(total) + L")");
            if (ap.disk.total) { line(L"Drive free", FmtSize(ap.disk.free)); line(L"Drive size", FmtSize(ap.disk.total)); }
        }
        RestoreDC(dc, keepDc);
    }
    if (showOut) {
        Fill(dc, outBar, C::bar);
        int ox = outBar.left + S(6);
        size_t from = runs.size() > 6 ? runs.size() - 6 : 0;
        for (size_t i = from; i < runs.size(); i++) {
            auto r = runs[i];
            wstring s = r->title + (!r->done ? L"  \u2022 running" : r->stopped ? L"  \u2022 stopped" : r->code ? L"  \u2022 failed (" + std::to_wstring((int)r->code) + L")" : L"  \u2022 done");
            int w = std::min(TextW(dc, s, fSmall) + S(16), S(220));
            RECT q{ ox, outBar.top + S(3), ox + w, outBar.bottom - S(3) };
            Fill(dc, q, r == shown ? C::sel : C::bar);
            Text(dc, s, { q.left + S(8), q.top, q.right - S(4), q.bottom }, fSmall, r->done && r->code && !r->stopped ? C::warn : r->done ? C::dim : C::accent);
            AddZone(q, L"", [r](bool) { shown = r; SetWindowTextW(out, r->log.c_str()); SendMessageW(out, EM_SETSEL, r->log.size(), r->log.size()); SendMessageW(out, EM_SCROLLCARET, 0, 0); InvalidateRect(wnd, &outBar, FALSE); });
            ox += w + S(4);
        }
        int ex = outBar.right;
        auto word = [&](const wstring& s, COLORREF c, std::function<void(bool)> f) { int w = TextW(dc, s, fSmall) + S(18); ex -= w; RECT q{ ex, outBar.top, ex + w, outBar.bottom }; if (isHot(q)) Fill(dc, q, C::hot); Text(dc, s, q, fSmall, c, DT_CENTER | DT_VCENTER | DT_SINGLELINE); AddZone(q, L"", f); };
        word(L"Hide", C::dim, [](bool) { showOut = false; Layout(); });
        if (shown && !shown->done) word(L"Stop", C::warn, [](bool) { if (shown && !shown->done) { shown->stopped = true; TerminateJobObject(shown->job, 1); } });
    }
    if (!toastText.empty()) {
        int w = std::min(TextW(dc, toastText, fUi) + S(32), S(560));
        RECT r{ rc.right - w - S(8), S(6), rc.right - S(8), S(38) };
        Round(dc, r, S(6), C::sel, C::accent);
        Text(dc, toastText, { r.left + S(12), r.top, r.right - S(12), r.bottom }, fUi, C::text, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
}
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

// ---------- window layout ----------
extern HWND pnl;
void PlacePanel();
void PlacePreview();
void Layout() {
    RECT r;
    GetClientRect(wnd, &r);
    if (r.right < 10) return;
    int top = S(44), bottom = r.bottom;
    if (showOut) {
        int h = std::min(S(outH), (int)r.bottom / 2);
        outBar = { 0, bottom - h, r.right, bottom - h + S(26) };
        MoveWindow(out, 0, outBar.bottom, r.right, h - S(26), TRUE);
        bottom -= h;
    }
    ShowWindow(out, showOut ? SW_SHOWNA : SW_HIDE);
    ShowWindow(pnl, showPanel ? SW_SHOWNA : SW_HIDE);
    if (showPanel) {
        int h = std::min(S(panelH), (int)r.bottom / 2);
        panelR = { 0, bottom - h, r.right, bottom };
        MoveWindow(pnl, 0, panelR.top, r.right, h, TRUE);
        PlacePanel();
        bottom -= h;
    }
    int l = 0, rr = r.right;
    if (showTree) { MoveWindow(tree, 0, top, S(treeW), bottom - top, TRUE); l = S(treeW) + 1; }
    ShowWindow(tree, showTree ? SW_SHOWNA : SW_HIDE);
    if (showDetail || showPreview) {
        rr -= std::min(S(detailW), Width(r) / 2);
        sideR = { rr, top, rr + S(4), bottom };
        int half = showDetail && showPreview ? top + (bottom - top) * 45 / 100 : showDetail ? bottom : top;
        detailR = { sideR.right, top, r.right, half };
        previewR = { sideR.right, half, r.right, bottom };
    }
    PlacePreview();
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
void PlaceEdit(RECT r) {
    int h = S(18);
    r.top += (Height(r) - h) / 2;
    SetWindowPos(edit, HWND_TOP, r.left, r.top, Width(r), h, SWP_SHOWWINDOW);
}
void StartEdit(Ed mode, int pane, RECT r, const wstring& text, const wstring& target) {
    EndEdit(true);
    edBusy = true;
    SetWindowTextW(edit, text.c_str());
    edBusy = false;
    edMode = mode; edPane = pane; edTarget = target;
    PlaceEdit(r);
    SetFocus(edit);
    int end = -1;
    if (mode == Ed::Rename && !IsDir(target)) { size_t d = text.find_last_of(L'.'); if (d != wstring::npos && d) end = (int)d; }
    if (mode == Ed::Filter) SendMessageW(edit, EM_SETSEL, text.size(), text.size()); else SendMessageW(edit, EM_SETSEL, 0, end);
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
    steps.push_back({ label, moves, made });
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
// Puts back the newest n steps, one after another.
void UndoSteps(int n) {
    if (steps.empty()) { Toast(L"Nothing to undo"); return; }
    Step s = steps.back();
    steps.pop_back();
    Pairs nearby, away, bin;
    vector<wstring> made;
    wstring problem;
    for (auto m = s.moves.rbegin(); m != s.moves.rend(); ++m) {
        if (!Exists(m->second)) { problem = Leaf(m->second) + L" is no longer there"; continue; }
        (Lower(m->second).find(L"\\$recycle.bin\\") != wstring::npos ? bin : SameText(Parent(m->first), Parent(m->second)) ? nearby : away).push_back({ m->second, m->first });
    }
    Moved(RenameAll(nearby, problem));
    for (auto& b : bin) {  // back out of the Recycle Bin, dropping its note about the file
        SHCreateDirectoryExW(nullptr, Parent(b.second).c_str(), nullptr);
        if (Exists(b.second)) problem = Leaf(b.second) + L" already exists";
        else if (!MoveFileExW(LongPath(b.first).c_str(), LongPath(b.second).c_str(), 0)) problem = WinError(GetLastError());
        else { wstring note = Leaf(b.first); if (note.rfind(L"$R", 0) == 0) { note[1] = L'I'; DeleteFileW(LongPath(Join(Parent(b.first), note)).c_str()); } Moved({ b }); }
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
    edMode = Ed::None;
    ShowWindow(edit, SW_HIDE);
    if (GetFocus() == edit) SetFocus(P[edPane].list);
    edBusy = false;
    if (m == Ed::Rename && commit && !s.empty() && s != Leaf(edTarget)) Rename(edTarget, Join(Parent(edTarget), Trim(s)));
    InvalidateRect(wnd, nullptr, FALSE);
}
void BeginRename(Pane& p, const wstring& text = L"") {
    Tab& t = p.t();
    if (t.focus < 0 || t.focus >= (int)t.vis.size() || (t.path.empty() && t.results.empty())) return;
    Entry& e = t.items[t.vis[t.focus]];
    Reveal(p, t.focus);
    POINT q = t.pos[t.focus];
    RECT r;
    if (t.thumbs) r = { q.x + S(4), q.y - t.scroll + S(12 + thumbPx), q.x + CellW() - S(4), q.y - t.scroll + S(34 + thumbPx) };
    else if (t.compact) r = { q.x + S(28) + (checks ? S(20) : 0), q.y - t.scroll, q.x + ItemW(t) - S(4), q.y - t.scroll + ItemH(t) };
    else { auto cl = ColLayout(t); r = { NameX(e) + IconW(t) - S(2), q.y - t.scroll, cl[0].w, q.y - t.scroll + ItemH(t) }; }
    OffsetRect(&r, 0, HeadH());
    MapWindowPoints(p.list, wnd, (POINT*)&r, 2);
    StartEdit(Ed::Rename, (int)(&p - P), r, text.empty() ? e.name : text, Full(t, e));
}
LRESULT CALLBACK EditProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (m == WM_GETDLGCODE) return DLGC_WANTALLKEYS;
    if (m == WM_CHAR && (w == VK_RETURN || w == VK_ESCAPE || w == VK_TAB)) return 0;
    if (m == WM_KEYDOWN) {
        Pane& p = P[edPane];
        Ed mode = edMode;
        if (w == VK_ESCAPE) {
            if (mode == Ed::Filter) { p.t().filter.clear(); Arrange(p); }
            EndEdit(false);
            return 0;
        }
        if (w == VK_RETURN || w == VK_TAB || ((w == VK_DOWN || w == VK_UP) && mode != Ed::Path && mode != Ed::Search)) {
            wstring s = EditText();
            if (mode == Ed::Search) { searchText = s; EndEdit(false); if (js && !Trim(s).empty()) js->Call(searchCb, J::Array().push(s)); return 0; }
            if (mode == Ed::Path) { EndEdit(false); if (w == VK_RETURN) Go(p, SameText(Trim(s), L"This PC") ? L"" : s); return 0; }
            if (mode == Ed::Filter) { EndEdit(false); if (!p.t().vis.empty()) SelectOnly(p, 0); return 0; }
            EndEdit(true);
            if (w != VK_RETURN) {  // carry on renaming the neighbour
                Tab& t = p.t();
                int n = t.focus + (w == VK_UP || GetKeyState(VK_SHIFT) < 0 ? -1 : 1);
                if (n >= 0 && n < (int)t.vis.size()) { t.wantFocus.clear(); SelectOnly(p, n); BeginRename(p); }
            }
            return 0;
        }
    }
    if (m == WM_KILLFOCUS && !edBusy) { auto r = DefSubclassProc(h, m, w, l); EndEdit(edMode == Ed::Rename); return r; }
    return DefSubclassProc(h, m, w, l);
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

#include "dock.h"

// ---------- opening and file actions ----------
void OpenItem(Pane& p, int v, bool tab = false, bool other = false) {
    Tab& t = p.t();
    if (v < 0 || v >= (int)t.vis.size()) return;
    Entry& e = t.items[t.vis[v]];
    wstring full = Full(t, e);
    if (e.isDir()) {
        if (tab) NewTab(p, full, false);
        else if (other && dual) Go(P[&p == &P[0]], full);
        else Go(p, full);
        return;
    }
    if (Ext(e.name) == L".lnk") {
        Com<IShellLinkW> sl;
        Com<IPersistFile> pf;
        wchar_t b[MAX_PATH]{};
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&sl))) && SUCCEEDED(sl.As(&pf)) && SUCCEEDED(pf->Load(full.c_str(), STGM_READ)) && SUCCEEDED(sl->GetPath(b, MAX_PATH, nullptr, 0)) && *b && IsDir(b)) { Go(p, b); return; }
    }
    wstring dir = Parent(full);
    if ((INT_PTR)ShellExecuteW(wnd, nullptr, full.c_str(), nullptr, dir.c_str(), SW_SHOWNORMAL) <= 32) Toast(L"Couldn't open " + e.name);
}
Com<IContextMenu> shellMenu;
void ItemMenu(Pane& p, POINT at) {
    Tab& t = p.t();
    auto sel = Selected(p);
    HMENU m = CreatePopupMenu();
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
    if (sel.empty()) {
        AppendMenuW(m, 0, 900, L"New folder\tCtrl+Shift+N"); AppendMenuW(m, 0, 901, L"Paste\tCtrl+V"); AppendMenuW(m, 0, 902, L"Refresh\tF5");
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    } else AppendMenuW(m, 0, 903, L"Rename\tF2");
    shellMenu.Reset();
    Com<IShellItem> it;
    Com<IShellFolder> sf;
    if (!sel.empty()) { if (auto a = ItemArray(sel)) a->BindToHandler(nullptr, BHID_SFUIObject, IID_PPV_ARGS(&shellMenu)); }
    else if (!t.path.empty() && t.results.empty() && SUCCEEDED(SHCreateItemFromParsingName(t.path.c_str(), nullptr, IID_PPV_ARGS(&it))) && SUCCEEDED(it->BindToHandler(nullptr, BHID_SFObject, IID_PPV_ARGS(&sf)))) sf->CreateViewObject(wnd, IID_PPV_ARGS(&shellMenu));
    if (shellMenu) shellMenu->QueryContextMenu(m, GetMenuItemCount(m), 1000, 0x7FFF, CMF_NORMAL | (GetKeyState(VK_SHIFT) < 0 ? CMF_EXTENDEDVERBS : 0));
    int c = ShowMenu(m, at);
    if (c > 0 && c <= n) js->Call(cb[c - 1], J::Array().push(items));
    else if (c == 900) Do(L"newfolder");
    else if (c == 901) Do(L"paste");
    else if (c == 902) Do(L"refresh");
    else if (c == 903) Do(L"rename");
    else if (c >= 1000 && shellMenu) {
        wchar_t verb[64]{};
        shellMenu->GetCommandString(c - 1000, GCS_VERBW, nullptr, (LPSTR)verb, 63);
        static const std::map<wstring, const wchar_t*> ours{ { L"delete", L"trash" }, { L"cut", L"cut" }, { L"copy", L"copy" }, { L"paste", L"paste" } };  // Tandem's versions can be undone
        auto own = ours.find(Lower(verb));
        if (own != ours.end() && !(own->first == L"paste" && !sel.empty())) { shellMenu.Reset(); DestroyMenu(m); Do(own->first == L"delete" && GetKeyState(VK_SHIFT) < 0 ? L"erase" : own->second); return; }
        CMINVOKECOMMANDINFOEX ci{ sizeof ci, CMIC_MASK_UNICODE | CMIC_MASK_PTINVOKE, wnd };
        ci.lpVerb = MAKEINTRESOURCEA(c - 1000);
        ci.lpVerbW = MAKEINTRESOURCEW(c - 1000);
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
    if ((INT_PTR)ShellExecuteW(wnd, L"edit", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL) <= 32) ShellExecuteW(wnd, L"open", L"notepad.exe", QuoteArg(p).c_str(), nullptr, SW_SHOWNORMAL);
}
// Sorting, grouping and column menus, shared by the header and the View menu.
void AddSortMenus(HMENU m, const Tab& t) {
    HMENU so = CreatePopupMenu(), gr = CreatePopupMenu();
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
    if (id >= C_FOLDERSIZE && id < C_PROP) { J ask = J::Array(); for (auto& e : t.items) CellText(t, e, Full(t, e), id, &ask); AskAddons(ask); }
    SaveView(t);
    Load(p, t);
}
void SetGroup(Pane& p, int id) {
    Tab& t = p.t();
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
void HeaderMenu(Pane& p, POINT at) {
    Tab& t = p.t();
    HMENU m = CreatePopupMenu();
    std::set<int> on;
    for (int i : ShownCols(t)) on.insert(cols[i].id);
    AppendMenuW(m, MF_CHECKED | MF_GRAYED, 0, L"Name");
    std::map<wstring, HMENU> subs;
    vector<wstring> order;
    for (auto& c : cols) {
        if (c.id == C_NAME || c.id == C_FOLDER || c.id == C_FOLDERSIZE) continue;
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
    int c = ShowMenu(m, at);
    DestroyMenu(m);
    ColumnCommand(p, c);
}
constexpr int kSizes[] = { 48, 64, 96, 160, 256 };
constexpr const wchar_t* kSizeNames[] = { L"Tiny", L"Small", L"Medium", L"Large", L"Huge" };
void Popup(const wchar_t* which, POINT at) {
    HMENU m = CreatePopupMenu(), sub = nullptr;
    Tab& t = A().t();
    vector<wstring> names;
    auto add = [&](int id, const wchar_t* s, bool on = false) { AppendMenuW(m, on ? MF_CHECKED : 0, id, s); };
    auto sep = [&] { AppendMenuW(m, MF_SEPARATOR, 0, nullptr); };
    wstring w = which;
    if (w == L"view") {
        add(1, L"Details\tCtrl+1", !Grid(t) && !t.pics); add(3, L"Details with pictures\tCtrl+3", !Grid(t) && t.pics); add(9, L"List\tCtrl+4", t.compact); add(2, L"Thumbnails\tCtrl+2", t.thumbs);
        sub = CreatePopupMenu();
        for (int i = 0; i < 5; i++) AppendMenuW(sub, thumbPx == kSizes[i] ? MF_CHECKED : 0, 60 + i, kSizeNames[i]);
        AppendMenuW(m, MF_POPUP, (UINT_PTR)sub, L"Thumbnail size"); sep();
        AddSortMenus(m, t); sep(); add(4, L"Show hidden files\tCtrl+H", hidden); add(11, L"Checkboxes", checks); add(12, L"Grid lines", gridLines); sep();
        add(5, L"Two panes\tF3", dual); add(6, L"Folder tree", showTree); add(7, L"Details pane", showDetail); add(10, L"Preview pane\tF4", showPreview); add(8, L"Output panel", showOut);
    } else if (w == L"flat") {
        add(20, L"Grouped by folder", t.flat == Flat::Grouped); add(21, L"Mixed together", t.flat == Flat::Mixed); add(22, L"Mixed, files only", t.flat == Flat::Files); sep(); add(23, L"Off", t.flat == Flat::Off);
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
        add(30, L"New folder\tCtrl+Shift+N"); add(40, L"Select all\tCtrl+A"); add(41, L"Invert selection"); add(42, L"Properties\tAlt+Enter"); sep(); add(43, L"New tab\tCtrl+T"); add(44, L"Reopen closed tab\tCtrl+Shift+T");
    } else if (w == L"undo") {
        for (size_t i = 0; i < steps.size() && i < 30; i++) add(100 + (int)i, steps[steps.size() - 1 - i].label.c_str());
        if (steps.empty()) add(0, L"Nothing to undo");
    } else if (w == L"places") {
        static const std::pair<const wchar_t*, const KNOWNFOLDERID*> known[] = { { L"Desktop", &FOLDERID_Desktop }, { L"Documents", &FOLDERID_Documents }, { L"Downloads", &FOLDERID_Downloads }, { L"Pictures", &FOLDERID_Pictures }, { L"Videos", &FOLDERID_Videos }, { L"Music", &FOLDERID_Music }, { L"Home folder", &FOLDERID_Profile } };
        for (auto& k : known) { LPWSTR s = nullptr; if (SUCCEEDED(SHGetKnownFolderPath(*k.second, 0, nullptr, &s))) { names.push_back(s); add(99 + (int)names.size(), k.first); } CoTaskMemFree(s); }
        for (auto& d : ListDrives()) { names.push_back(d.name); add(99 + (int)names.size(), d.label.c_str()); }
        if (!recent.empty()) sep();
        for (size_t i = 0; i < recent.size() && i < 15; i++) { names.push_back(recent[i]); add(99 + (int)names.size(), recent[i].c_str()); }
    } else { add(50, L"Keyboard shortcuts"); add(51, L"How to write an addon"); }
    int c = ShowMenu(m, at);
    DestroyMenu(m);
    static const std::map<int, const wchar_t*> doit{ { 1, L"details" }, { 2, L"thumbs-on" }, { 4, L"hidden" }, { 5, L"dual" }, { 6, L"tree" }, { 7, L"detail" }, { 8, L"output" }, { 30, L"newfolder" }, { 31, L"rename" }, { 32, L"copy-other" }, { 33, L"move-other" },
        { 34, L"undo" }, { 35, L"new-addon" }, { 36, L"addons" }, { 37, L"reload" }, { 40, L"all" }, { 41, L"invert" }, { 42, L"properties" }, { 43, L"newtab" }, { 44, L"reopen" }, { 3, L"pics" }, { 9, L"list" }, { 10, L"preview" }, { 11, L"checks" }, { 12, L"grid" }, { 45, L"undo-list" }, { 50, L"keys" }, { 51, L"guide" } };
    if (w == L"undo") { if (c >= 100) UndoSteps(c - 99); }
    else if (w == L"places") { if (c >= 100 && c - 100 < (int)names.size()) Go(A(), names[c - 100]); }
    else if (c >= 60 && c <= 64) { thumbPx = kSizes[c - 60]; Do(L"thumbs-on"); for (auto& x : P) Arrange(x); }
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
    } else if (doit.count(c)) Do(doit.at(c));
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
void TabMenu(int pi, int k, POINT q) {
    Pane& p = P[pi];
    Tab& t = *p.tabs[k];
    static const std::pair<const wchar_t*, COLORREF> colors[] = { { L"None", CLR_INVALID }, { L"Red", RGB(214, 84, 84) }, { L"Orange", RGB(224, 145, 63) }, { L"Yellow", RGB(214, 190, 74) }, { L"Green", RGB(104, 178, 98) }, { L"Blue", RGB(88, 146, 222) }, { L"Purple", RGB(158, 118, 214) }, { L"Pink", RGB(214, 112, 168) } };
    HMENU m = CreatePopupMenu(), c = CreatePopupMenu();
    auto add = [&](int id, const wchar_t* s, UINT fl = 0) { AppendMenuW(m, fl, id, s); };
    add(1, L"New tab\tCtrl+T"); add(5, L"Duplicate"); add(6, L"Open in the other pane"); add(7, L"Move to the other pane", p.tabs.size() < 2 ? MF_GRAYED : 0); add(8, L"Open the folder above in a new tab", t.path.empty() ? MF_GRAYED : 0);
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    add(9, L"Lock", t.lock ? MF_CHECKED : 0); add(10, L"Rename tab\u2026");
    for (int i = 0; i < 8; i++) AppendMenuW(c, t.color == colors[i].second ? MF_CHECKED : 0, 20 + i, colors[i].first);
    AppendMenuW(m, MF_POPUP, (UINT_PTR)c, L"Color");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    add(2, L"Close tab\tCtrl+W"); add(3, L"Close other tabs"); add(11, L"Close tabs to the left"); add(12, L"Close tabs to the right"); add(4, L"Reopen closed tab\tCtrl+Shift+T", p.closedTabs.empty() ? MF_GRAYED : 0);
    int r = TrackPopupMenu(m, TPM_RETURNCMD, q.x, q.y, 0, wnd, nullptr);
    DestroyMenu(m);
    wstring path = t.path;
    if (r == 1 || r == 5) { p.cur = k; NewTab(p, path); }
    else if (r == 6) { if (!dual) Do(L"dual"); NewTab(P[1 - pi], path); }
    else if (r == 7) { if (!dual) Do(L"dual"); MoveTab(pi, k, 1 - pi, (int)P[1 - pi].tabs.size()); }
    else if (r == 8) { p.cur = k; NewTab(p, Parent(path)); }
    else if (r == 9) t.lock = !t.lock;
    else if (r == 10) { wstring n = t.name.empty() ? Title(t) : t.name; if (Ask(L"Tab name (empty for the folder's name)", n)) t.name = Trim(n); }
    else if (r >= 20) t.color = colors[r - 20].second;
    else if (r == 2) CloseTab(p, k);
    else if (r == 3 || r == 11 || r == 12) {
        Tab* keep = &t;
        for (int j = (int)p.tabs.size() - 1; j >= 0; j--) if (!p.tabs[j]->lock && j != k && (r == 3 || (r == 11 ? j < k : j > k))) { *p.tabs[j]->stop = true; p.closedTabs.push_back(p.tabs[j]->path); p.tabs.erase(p.tabs.begin() + j); }
        for (int j = 0; j < (int)p.tabs.size(); j++) if (p.tabs[j].get() == keep) SetTab(p, j);
    } else if (r == 4) { act = pi; Do(L"reopen"); }
    Redraw();
}
double Brightness(COLORREF c) { return (GetRValue(c) * .3 + GetGValue(c) * .59 + GetBValue(c) * .11) / 255; }
COLORREF Readable(COLORREF c) { return light && Brightness(c) > .35 ? Mix(c, RGB(0, 0, 0), (Brightness(c) - .35) * 1.05) : c; }  // colors chosen for dark themes
// Theme, accent color and switches. Addons change these through app.settings.
void ApplySettings() {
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
    for (HWND h : { P[0].list, P[1].list, tree, out, tipWnd, pvText }) Themed(h);
    ThemePanel();
    TreeView_SetBkColor(tree, C::bg);
    TreeView_SetTextColor(tree, C::text);
    for (auto& p : P) if (!p.tabs.empty()) Arrange(p);
    RedrawWindow(wnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_FRAME);
}
void Do(const wstring& c) {
    Pane& p = A();
    Tab& t = p.t();
    auto view = [&] { SaveView(t); Arrange(p); if (t.focus >= 0) Reveal(p, t.focus); Redraw(); };
    if (c == L"thumbs") { t.thumbs = !t.thumbs; t.compact = false; view(); }
    else if (c == L"thumbs-on" || c == L"details" || c == L"list" || c == L"pics") { t.thumbs = c == L"thumbs-on"; t.compact = c == L"list"; t.pics = c == L"pics"; view(); }
    else if (c == L"checks" || c == L"grid") { setJ.set(c == L"grid" ? L"gridLines" : L"checkboxes", J(!(c == L"grid" ? gridLines : checks))); ApplySettings(); }
    else if (c == L"preview") { showPreview = !showPreview; if (!showPreview) StopPreview(); Layout(); SetTimer(wnd, 7, 1, nullptr); }
    else if (c == L"undo-list") { POINT q{ p.pathR.left + S(40), p.pathR.bottom }; ClientToScreen(wnd, &q); Popup(L"undo", q); }
    else if (c == L"hidden") { hidden = !hidden; Refresh(); }
    else if (c == L"dual") { dual = !dual; Layout(); if (dual) Load(P[1 - act], P[1 - act].t()); SetFocus(A().list); }
    else if (c == L"tree") { showTree = !showTree; Layout(); }
    else if (c == L"detail") { showDetail = !showDetail; Layout(); }
    else if (c == L"output") { showOut = !showOut; Layout(); }
    else if (c == L"refresh") { g_cells.clear(); for (auto& q : P) { q.disk.at = 0; q.facts.path = L"?"; } Refresh(); }
    else if (c == L"up") { if (!t.path.empty()) Go(p, Parent(t.path)); }
    else if (c == L"back") Back(p);
    else if (c == L"forward") Back(p, true);
    else if (c == L"path") { RECT r = p.pathR; r.left += S(142); r.right -= S(118); StartEdit(Ed::Path, act, r, t.path); }
    else if (c == L"search") { if (searchCb) { RECT r = searchR; r.left += S(28); r.right -= S(6); StartEdit(Ed::Search, act, r, searchText); } }
    else if (c == L"rename") BeginRename(p);
    else if (c == L"newtab") NewTab(p, t.path);
    else if (c == L"closetab") CloseTab(p, p.cur);
    else if (c == L"reopen") { if (!p.closedTabs.empty()) { wstring s = p.closedTabs.back(); p.closedTabs.pop_back(); NewTab(p, s); } }
    else if (c == L"all" || c == L"invert") { for (int v : t.vis) t.items[v].sel = c == L"all" || !t.items[v].sel; SelChanged(p); }
    else if (c == L"copy" || c == L"cut") { auto s = Selected(p); if (!s.empty() && CopyToClipboard(s, c == L"cut")) Toast((c == L"cut" ? L"Cut " : L"Copied ") + std::to_wstring(s.size()) + (s.size() == 1 ? L" item" : L" items")); }
    else if (c == L"paste") { if (!t.path.empty() && t.results.empty()) { if (!Paste(t.path)) Toast(L"Nothing to paste here"); } }
    else if (c == L"trash" || c == L"erase") { auto s = Selected(p); if (!s.empty()) FileOp(wnd, c == L"erase" ? Op::Erase : Op::Trash, s, L"", Ran(L"Delete " + Count(s.size()))); }
    else if (c == L"copy-other" || c == L"move-other") {
        Tab& o = P[1 - act].t();
        auto s = Selected(p);
        if (!dual || o.path.empty() || !o.results.empty()) Toast(L"Open a folder in the other pane first");
        else if (!s.empty()) Transfer(c == L"move-other" ? Op::Move : Op::Copy, s, o.path);
    } else if (c == L"newfolder") {
        if (t.path.empty() || !t.results.empty()) return;
        wstring n = L"New folder";
        for (int i = 2; Exists(Join(t.path, n)); i++) n = L"New folder " + std::to_wstring(i);
        if (Ask(L"New folder", n) && !Trim(n).empty()) {
            n = Trim(n);
            if (n.find_first_of(L"\\/:*?\"<>|") != wstring::npos) Toast(L"A name can't contain \\ / : * ? \" < > |");
            else if (!CreateDirectoryW(LongPath(Join(t.path, n)).c_str(), nullptr)) Toast(WinError(GetLastError()));
            else { Remember(L"New folder", {}, { Join(t.path, n) }); t.wantFocus = n; Load(p, t); }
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
    else if (c == L"keys") MessageBoxW(wnd, L"Just type\tFilter this folder\nEnter\tOpen\nBackspace\tUp one folder\nTab\tSwitch pane\nMiddle-click\tOpen in a new tab\nCtrl+double-click\tOpen in the other pane\n\nF2\tRename (Tab or arrows for the next file)\nF3\tOne or two panes\nF4\tPreview pane\nF5\tRefresh\nF7 / F8\tCopy / move to the other pane\nDelete\tRecycle Bin\nShift+Delete\tDelete permanently\nCtrl+Z\tUndo the last change\nCtrl+Shift+Z\tUndo several changes\n\nCtrl+T / Ctrl+W\tNew / close tab\nCtrl+Tab\tNext tab\nCtrl+1 to Ctrl+4\tDetails / thumbnails / with pictures / list\nCtrl+wheel\tThumbnail size\nCtrl+F\tSearch\nAlt+D\tType a path\nCtrl+Shift+R\tReload addons", L"Tandem shortcuts", MB_OK);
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
        if (pane < 0) {
            int id = tab < 0 ? -1 : pi * 1000 + tab;
            if (id != overTab) { overTab = id; over = GetTickCount64(); }
            else if (id >= 0 && P[pi].cur != tab && GetTickCount64() - over > 600) SetTab(P[pi], tab);
        }
        Pane& p = P[pi];
        Tab& t = p.t();
        POINT q{ at.x, at.y };
        ScreenToClient(p.list, &q);
        int v = pane < 0 ? -1 : HitItem(p, q);
        if (v >= 0 && !t.items[t.vis[v]].isDir()) v = -1;
        if (v >= 0 && t.items[t.vis[v]].sel && GetCapture() == p.list) v = -1;
        wstring want = v >= 0 ? Full(t, t.items[t.vis[v]]) : t.results.empty() ? t.path : L"";
        if (pane < 0) want = tab < 0 ? L"" : p.tabs[tab]->path;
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
    STDMETHODIMP DragEnter(IDataObject* d, DWORD k, POINTL at, DWORD* fx) override { data = d; to.Reset(); Aim(k, at, fx); return S_OK; }
    STDMETHODIMP DragOver(DWORD k, POINTL at, DWORD* fx) override { Aim(k, at, fx); return S_OK; }
    STDMETHODIMP DragLeave() override { if (to) to->DragLeave(); to.Reset(); data.Reset(); Clear(); return S_OK; }
    void Clear() { overTab = -1; if (pane >= 0) { P[pane].drop = -1; InvalidateRect(P[pane].list, nullptr, FALSE); } }
    STDMETHODIMP Drop(IDataObject* d, DWORD k, POINTL at, DWORD* fx) override {
        Aim(k, at, fx);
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
    for (auto& e : t.items) e.sel = false;
    for (int i = std::min(to, t.anchor); i <= std::max(to, t.anchor); i++) t.items[t.vis[i]].sel = true;
    t.focus = to;
    Reveal(p, to);
    SelChanged(p);
}
LRESULT CALLBACK ListProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    int pi = (int)GetWindowLongPtrW(h, GWLP_USERDATA);
    Pane& p = P[pi];
    if (p.tabs.empty()) return DefWindowProcW(h, m, w, l);
    Tab& t = p.t();
    POINT q{ GET_X_LPARAM(l), GET_Y_LPARAM(l) };
    bool ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0;
    auto activate = [&] { if (act != pi) { act = pi; Redraw(); } if (GetFocus() != h) SetFocus(h); };
    auto scrollTo = [&](int y) { t.scroll = y; Arrange(p); };
    switch (m) {
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); Buffered(h, dc, [&](HDC d, RECT r) { PaintList(p, d, r); }); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_SETFOCUS: activate(); return 0;
    case WM_MOUSEWHEEL: {
        int z = GET_WHEEL_DELTA_WPARAM(w);
        if (ctrl && t.thumbs) { thumbPx = std::clamp(thumbPx + (z > 0 ? 16 : -16), 48, 256); for (auto& x : P) Arrange(x); }
        else scrollTo(t.scroll - z * (t.thumbs ? CellH() / 2 : t.pics ? ItemH(t) * 2 : RowH() * 3) / 120);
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
        for (auto& g : t.heads) if (cy >= g.y && cy < g.y + S(30)) { auto& n = t.groupNames[g.group]; if (!t.closed.erase(n)) t.closed.insert(n); t.focus = t.anchor = -1; Arrange(p); return 0; }
        int v = HitItem(p, q);
        p.down = { q.x, cy };
        SetCapture(h);
        if (v < 0) { if (!ctrl) SelectOnly(p, -1); p.band = true; p.bandEnd = p.down; return 0; }
        Entry& e = t.items[t.vis[v]];
        if (checks) {
            RECT c = CheckRect(t, v);
            InflateRect(&c, S(4), S(5));
            if (PtInRect(&c, p.down)) { e.sel = !e.sel; t.focus = t.anchor = v; ReleaseCapture(); SelChanged(p); return 0; }
        }
        int cx = S(4) + e.depth * S(16);
        if (!Grid(t) && e.isDir() && t.flat == Flat::Off && t.results.empty() && !HasGroups(t) && !t.path.empty() && q.x >= cx && q.x < cx + S(16)) {
            wstring k = Lower(Full(t, e));
            if (!t.open.erase(k)) t.open.insert(k);
            ReleaseCapture();
            Load(p, t);
            return 0;
        }
        p.maybeDrag = true;
        if (shift) MoveFocus(p, v, true, false);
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
            for (size_t i = 0; i < t.vis.size(); i++) { RECT c{ t.pos[i].x, t.pos[i].y, t.pos[i].x + cw, t.pos[i].y + ch }, o; t.items[t.vis[i]].sel = IntersectRect(&o, &b, &c); }
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        if (p.maybeDrag && (w & MK_LBUTTON) && (abs(q.x - p.down.x) > S(5) || abs(cy - p.down.y) > S(5))) {
            p.maybeDrag = p.clearOnUp = false;
            ReleaseCapture();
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
            if (!p.headMove) SetSort(p, id, t.sort == id ? !t.desc : id == C_DATE || id == C_SIZE || id == C_CREATED);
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
    case WM_LBUTTONDBLCLK: { if (q.y < HeadH()) { for (auto& k : ColLayout(t)) if (abs(q.x - k.x - k.w) < S(5)) { FitColumn(p, k.idx); return 0; } return SendMessageW(h, WM_LBUTTONDOWN, w, l); } p.maybeDrag = p.clearOnUp = false; int v = HitItem(p, q); if (v >= 0) OpenItem(p, v, false, ctrl); return 0; }
    case WM_MBUTTONDOWN: { activate(); int v = HitItem(p, q); if (v >= 0 && t.items[t.vis[v]].isDir()) OpenItem(p, v, true); return 0; }
    case WM_XBUTTONUP: activate(); Back(p, GET_XBUTTON_WPARAM(w) == XBUTTON2); return TRUE;
    case WM_RBUTTONUP: {
        activate();
        if (q.y < HeadH()) { ClientToScreen(h, &q); HeaderMenu(p, q); return 0; }
        int v = HitItem(p, q);
        if (v < 0) SelectOnly(p, -1); else if (!t.items[t.vis[v]].sel) SelectOnly(p, v);
        ClientToScreen(h, &q);
        ItemMenu(p, q);
        return 0;
    }
    case WM_GETDLGCODE: return DLGC_WANTALLKEYS;
    case WM_CHAR:
        if (w > 32 && !ctrl) { RECT r = p.statR; r.left = r.right - S(224); wstring f = t.filter + (wchar_t)w; StartEdit(Ed::Filter, pi, r, f); t.filter = f; t.focus = t.anchor = -1; Arrange(p); }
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
            else if (f >= 0 && f < (int)t.vis.size() && t.items[t.vis[f]].isDir() && t.items[t.vis[f]].open == (w == VK_LEFT) && !HasGroups(t)) { wstring k = Lower(Full(t, t.items[t.vis[f]])); if (w == VK_LEFT) t.open.erase(k); else t.open.insert(k); Load(p, t); }
            return 0;
        case VK_HOME: MoveFocus(p, 0, shift, ctrl); return 0;
        case VK_END: MoveFocus(p, (int)t.vis.size() - 1, shift, ctrl); return 0;
        case VK_NEXT: MoveFocus(p, f + page, shift, ctrl); return 0;
        case VK_PRIOR: MoveFocus(p, f - page, shift, ctrl); return 0;
        case VK_SPACE: if (f >= 0 && f < (int)t.vis.size()) { Entry& e = t.items[t.vis[f]]; e.sel = !e.sel; SelChanged(p); } return 0;
        case VK_RETURN: OpenItem(p, f, false, ctrl); return 0;
        case VK_BACK: Do(L"up"); return 0;
        case VK_TAB: if (dual) { act = 1 - pi; SetFocus(A().list); Redraw(); } return 0;
        case VK_ESCAPE: if (!t.filter.empty()) { t.filter.clear(); Arrange(p); Redraw(); } else if (!t.results.empty()) Back(p); else SelectOnly(p, -1); return 0;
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
    bool typing = m.hwnd == edit || m.hwnd == out || m.hwnd == pvText || IsChild(pnl, m.hwnd);
    if (typing && !(k & K_ALT) && !(m.wParam >= VK_F1 && m.wParam <= VK_F12)) return false;
    for (auto& c : vector<Command>(commands)) if (c.key == k) { js->Call(c.cb, J::Array()); return true; }
    static const std::map<int, const wchar_t*> keys = [] {
        std::map<int, const wchar_t*> r;
        for (auto& x : std::initializer_list<std::pair<const wchar_t*, const wchar_t*>>{ { L"F2", L"rename" }, { L"F3", L"dual" }, { L"F5", L"refresh" }, { L"F7", L"copy-other" }, { L"F8", L"move-other" }, { L"Delete", L"trash" }, { L"Shift+Delete", L"erase" }, { L"Ctrl+C", L"copy" }, { L"Ctrl+X", L"cut" },
                 { L"Ctrl+V", L"paste" }, { L"Ctrl+A", L"all" }, { L"Ctrl+Z", L"undo" }, { L"Ctrl+T", L"newtab" }, { L"Ctrl+W", L"closetab" }, { L"Ctrl+Shift+T", L"reopen" }, { L"Ctrl+Shift+N", L"newfolder" }, { L"Ctrl+H", L"hidden" }, { L"Ctrl+1", L"details" }, { L"Ctrl+2", L"thumbs-on" }, { L"Ctrl+F", L"search" }, { L"Ctrl+3", L"pics" }, { L"Ctrl+4", L"list" }, { L"F4", L"preview" }, { L"Ctrl+Shift+Z", L"undo-list" },
                 { L"Alt+D", L"path" }, { L"Alt+Left", L"back" }, { L"Alt+Right", L"forward" }, { L"Alt+Up", L"up" }, { L"Alt+Enter", L"properties" }, { L"Ctrl+Shift+R", L"reload" } }) r[ParseKey(x.first)] = x.second;
        return r;
    }();
    if ((k & 0xFF) == VK_TAB && (k & K_CTRL)) { Pane& p = A(); int n = (int)p.tabs.size(); SetTab(p, (p.cur + (k & K_SHIFT ? n - 1 : 1)) % n); return true; }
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

// ---------- what addons can call ----------
J Fail(const wstring& s) { J j; j.set(L"__error", s); return j; }
void ShowRun(std::shared_ptr<Run> r) {
    shown = r;
    SetWindowTextW(out, L"");
    if (!showOut) { showOut = true; Layout(); }
}
void PullLog(std::shared_ptr<Run> r) {
    wstring in;
    { std::lock_guard l(r->mx); in.swap(r->incoming); r->posted = false; }
    if (in.empty()) return;
    size_t keep = AppendLog(r->log, r->line, in);
    bool cut = r->log.size() > 1000000;
    if (cut) { size_t c = r->log.find(L'\n', 500000); c = c == wstring::npos ? 500000 : c + 1; r->log.erase(0, c); r->line = r->line > c ? r->line - c : 0; }
    if (r != shown) return;
    if (cut) SetWindowTextW(out, r->log.c_str());
    else { SendMessageW(out, EM_SETSEL, keep, -1); SendMessageW(out, EM_REPLACESEL, FALSE, (LPARAM)r->log.substr(keep).c_str()); }
}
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
J TabJ(const Tab& t) { J j; return j.set(L"path", t.path).set(L"name", t.name).set(L"lock", J(t.lock)).set(L"color", ColorText(t.color)); }
std::unique_ptr<Tab> TabFrom(const J& j) {  // older sessions stored just the path
    auto t = std::make_unique<Tab>();
    t->path = j.t == J::Str ? j.s : j[L"path"].str();
    t->name = j[L"name"].str(); t->lock = j[L"lock"].b(); t->color = ParseColor(j[L"color"].str());
    ApplyView(*t);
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
                for (auto& k : cols) if (SameText(k.title, name)) { found = true; if (v[0] == L's') SetSort(p, k.id, desc); else if (v[0] == L'g') SetGroup(p, k.id); else ColumnCommand(p, 2000 + k.id); break; }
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
        if (op == L"pane.settabs") {
            if (a.at(1).a.empty()) return Fail(L"There must be at least one tab");
            EndEdit(false);
            for (auto& x : p.tabs) *x->stop = true;
            p.tabs.clear();
            p.cur = 0;
            for (auto& x : a.at(1).a) { if (x[L"current"].b()) p.cur = (int)p.tabs.size(); p.tabs.push_back(TabFrom(x)); }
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
            ShowResults(p, S0(1), std::move(v), groups);
        }
        return J();
    }
    if (op == L"reg.button") buttons.push_back({ S0(1), S0(2), S0(3), a.at(4).i(), a.at(5).i() });
    else if (op == L"reg.command") { int k = S0(2).empty() ? 0 : ParseKey(S0(2)); if (!S0(2).empty() && !k) return Fail(L"Can't read the shortcut \"" + S0(2) + L"\""); commands.push_back({ S0(1) + (S0(2).empty() ? L"" : L"\t" + S0(2)), k, a.at(3).i(), S0(4) }); }
    else if (op == L"reg.menu") menus.push_back({ S0(1), a.at(2).i(), a.at(3).i(), S0(4) });
    else if (op == L"reg.search") { searchHint = S0(1); searchCb = a.at(2).i(); }
    else if (op == L"reg.status") statusCbs.push_back(a.at(1).i());
    else if (op == L"reg.detail") details.push_back({ S0(1), a.at(2).i() });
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
        o.cwd = S0(2).empty() ? A().t().path : S0(2);
        o.title = S0(3);
        wstring show = S0(4);
        o.capture = show != L"detach" && show != L"window";
        o.console = show == L"window";
        o.env = { { L"TANDEM_PATH", A().t().path }, { L"TANDEM_OTHER", P[1 - act].t().path } };
        wstring err;
        auto r = StartProgram(o, err, PullLog, [cb, cbk](std::shared_ptr<Run> r) {
            PullLog(r);
            InvalidateRect(wnd, nullptr, FALSE);
            J v;
            v.set(L"code", (double)r->code).set(L"stopped", J(r->stopped)).set(L"output", r->log);
            cbk(cb, v);
        });
        if (!r) { PostUI([=] { cbk(cb, J(), err); }); return J(); }
        if (!o.capture) { PostUI([=] { J v; cbk(cb, v.set(L"code", 0)); }); return J(); }
        r->id = nextRun++;
        runs.push_back(r);
        if (runs.size() > 30 && runs.front()->done) runs.erase(runs.begin());
        if (show == L"panel") ShowRun(r);
        InvalidateRect(wnd, nullptr, FALSE);
    } else if (op == L"open") {
        wstring args = a.at(1)[L"args"].str(), verb = a.at(1)[L"verb"].str(), dir = a.at(1)[L"cwd"].str();
        if ((INT_PTR)ShellExecuteW(wnd, verb.empty() ? nullptr : verb.c_str(), S0(0).c_str(), args.empty() ? nullptr : args.c_str(), dir.empty() ? nullptr : dir.c_str(), SW_SHOWNORMAL) <= 32) return Fail(L"Couldn't open " + S0(0));
    }
    else if (op == L"toast") Toast(S0(0));
    else if (op == L"error") AddonError(S0(0));
    else if (op == L"log") { string old; ReadAll(JsLogPath(), old); WriteAll(JsLogPath(), old + U8(S0(0) + L": " + S0(1)) + "\r\n"); }
    else if (op == L"ask") { wstring s = S0(1); if (testMode) return s; return Ask(S0(0), s) ? J(s) : J(); }
    else if (op == L"confirm") return testMode || MessageBoxW(wnd, S0(0).c_str(), L"Tandem", MB_OKCANCEL | MB_ICONQUESTION) == IDOK;
    else if (op == L"act") Do(S0(0));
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
    else if (op == L"mkdir") { bool had = Exists(CleanPath(S0(0))); int e = SHCreateDirectoryExW(nullptr, CleanPath(S0(0)).c_str(), nullptr); if (e && e != ERROR_ALREADY_EXISTS && e != ERROR_FILE_EXISTS) return Fail(WinError(e)); if (!had) Remember(L"New folder", {}, { CleanPath(S0(0)) }); }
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
    else if (op == L"everything") { int id = ++evId; evWait[id] = a.at(0).i(); if (!EverythingQuery(wnd, S0(1), a.at(2).i(5000), id)) { evWait.erase(id); int cb = a.at(0).i(); PostUI([=] { cbk(cb, J(), L"Everything isn't running"); }); } }
    else if (op == L"sleep") { int cb = a.at(0).i(), ms = a.at(1).i(); std::thread([=] { Sleep(ms); PostUI([=] { cbk(cb, J()); }); }).detach(); }
    else if (op == L"store.get") return storeJ[S0(0).c_str()][S0(1).c_str()];
    else if (op == L"store.set") { J s = storeJ[S0(0).c_str()]; s.set(S0(1).c_str(), a.at(2)); storeJ.set(S0(0).c_str(), s); WriteAll(Join(dataDir, L"addon-data.json"), U8(Dump(storeJ, true))); }
    else if (op.rfind(L"panel.", 0) == 0) return PanelOp(op, a);
    else if (op == L"mark") {
        Mark k{ ParseColor(S0(1)), S0(2) };
        wstring f = Lower(S0(0));
        if (k.color == CLR_INVALID && k.icon.empty()) marks.erase(f); else marks[f] = k;
        for (auto& p : P) InvalidateRect(p.list, nullptr, FALSE);
    } else if (op == L"choose") {
        if (testMode) return a.at(1);
        HMENU m = CreatePopupMenu();
        for (size_t i = 0; i < a.at(0).a.size(); i++) { auto s = a.at(0).a[i].str(); if (s.empty()) AppendMenuW(m, MF_SEPARATOR, 0, nullptr); else AppendMenuW(m, 0, i + 1, s.c_str()); }
        POINT q;
        GetCursorPos(&q);
        int c = TrackPopupMenu(m, TPM_RETURNCMD, q.x, q.y, 0, wnd, nullptr);
        DestroyMenu(m);
        return c - 1;
    } else if (op == L"settings.get") return setJ;
    else if (op == L"settings.set") { setJ.set(S0(0).c_str(), a.at(1)); ApplySettings(); }
    else if (op == L"stop") { *jobStop = true; jobStop = std::make_shared<std::atomic<bool>>(false); }
    else if (op == L"find" || op == L"hash" || op == L"image" || op == L"join" || op == L"split" || op == L"getprop") {
        std::thread([=, cb = a.at(0).i(), stop = jobStop] {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            J r;
            wstring e;
            const wstring x = a.at(1).str();
            if (op == L"find") r = FindFiles(a.at(1), stop);
            else if (op == L"hash") { r = HashFile(x, a.at(2).str() == L"md5" ? BCRYPT_MD5_ALGORITHM : BCRYPT_SHA256_ALGORITHM, *stop); if (r.s.empty()) e = L"Couldn't read " + Leaf(x); }
            else if (op == L"getprop") r = ReadProp(x, a.at(2).str().c_str(), *stop).text;
            else if (op == L"image") e = ConvertImage(x, a.at(2).str(), a.at(3));
            else if (op == L"join") e = JoinFiles(a.at(1).list(), a.at(2).str(), stop);
            else e = SplitFile(x, (uint64_t)a.at(2).num(), a.at(3).str(), stop);
            if (*stop) e = L"Stopped";
            CoUninitialize();
            PostUI([=] { cbk(cb, r, e); });
        }).detach();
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
        if (S0(0) == L"header") HeaderMenu(A(), { 300, 200 }); else if (S0(0) == L"item") ItemMenu(A(), { 100, 50 }); else if (S0(0) == L"tab") TabMenu(act, A().cur, { 100, 50 }); else Popup(S0(0).c_str(), { 100, 100 });
    }
    else if (testMode && op == L"test.quit") PostMessageW(wnd, WM_CLOSE, 0, 0);
    else if (testMode && op == L"test.play") { if (!pvPlay || a.at(0).b()) PlayPreview(); MFP_MEDIAPLAYER_STATE s{}; if (pvPlay) pvPlay->GetState(&s); return (int)s; }
    else if (testMode && op == L"test.command") { for (auto& c : vector<Command>(commands)) if (c.title.substr(0, c.title.find(L'\t')) == S0(0)) { js->Call(c.cb, J::Array()); return true; } return false; }
    else if (testMode && op == L"test.item") {
        Tab& t = A().t();
        J it = J::Array();
        for (int v : t.vis) if (t.items[v].sel) it.push(ItemJ(t, t.items[v]));
        for (auto& x : vector<MenuItem>(menus)) if (x.label == S0(0) && (!x.when || js->Call(x.when, J::Array().push(it)).b())) { js->Call(x.cb, J::Array().push(it)); return true; }
        return false;
    } else if (testMode && op == L"test.fill") { for (auto& x : a.at(0).o) PanelSet(x.first, x.second); if (js && TP.change) js->Call(TP.change, J::Array().push(PanelValues())); }
    else if (testMode && op == L"test.press") { if (js) js->Call(TP.press, J::Array().push(a.at(0).i()).push(PanelValues())); }
    else if (testMode && op == L"test.mouse") {  // press, move and release on the main window or, with a third point flag, the list
        HWND h = a.at(4).b() ? A().list : wnd;
        LPARAM from = MAKELPARAM(a.at(0).i(), a.at(1).i()), to = MAKELPARAM(a.at(2).i(), a.at(3).i());
        SendMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, from);
        SendMessageW(h, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM((a.at(0).i() + a.at(2).i()) / 2, (a.at(1).i() + a.at(3).i()) / 2));
        SendMessageW(h, WM_MOUSEMOVE, MK_LBUTTON, to);
        SendMessageW(h, WM_LBUTTONUP, 0, to);
    } else if (testMode && op == L"test.where") {
        J r;
        auto rc = [](RECT q) { return J::Array().push((int)q.left).push((int)q.top).push((int)q.right).push((int)q.bottom); };
        J ts = J::Array(), hs = J::Array();
        for (auto& p : P) { J x = J::Array(); for (auto& q : p.tabRects) x.push(rc(q)); ts.push(x); }
        for (auto& c : ColLayout(A().t())) hs.push(J::Array().push(cols[c.idx].title).push(c.x).push(c.w));
        return r.set(L"tabs", ts).set(L"heads", hs);
    }
    else if (testMode && op == L"test.key") { MSG m{ A().list, WM_KEYDOWN, (WPARAM)a.at(0).i() }; if (!HandleKey(m)) SendMessageW(m.hwnd, m.message, m.wParam, 0); }
    else if (testMode && op == L"test.click") { SendMessageW(A().list, WM_LBUTTONDOWN, 0, MAKELPARAM(a.at(0).i(), a.at(1).i())); SendMessageW(A().list, WM_LBUTTONUP, 0, MAKELPARAM(a.at(0).i(), a.at(1).i())); }
    else if (testMode && op == L"test.state") {
        Tab& t = A().t();
        J r, h = J::Array(), c = J::Array();
        for (auto& g : t.heads) h.push(t.groupNames[g.group] + L"=" + std::to_wstring(g.count));
        for (int v : t.vis) { Cell x; if (g_cells.get(CellCache::Key(a.at(0).i(C_FOLDERSIZE), Full(t, t.items[v]), CellCache::Stamp(t.items[v])), x, false)) c.push(t.items[v].name + L"=" + x.text); }
        return r.set(L"loading", J(t.loading)).set(L"dual", J(dual)).set(L"tabs", (int)A().tabs.size()).set(L"heads", h).set(L"cells", c).set(L"buttons", (int)buttons.size()).set(L"toast", toastText).set(L"error", t.error).set(L"act", act).set(L"title", Title(t)).set(L"facts", A().facts.brief).set(L"disk", (double)A().disk.total).set(L"undo", (int)steps.size()).set(L"marks", [] { J k = J::Array(); for (auto& x : marks) k.push(Leaf(x.first)); return k; }()).set(L"preview", pvKind).set(L"status", TP.status).set(L"panel", showPanel ? TP.title : L"").set(L"text", showPanel ? WinText(TP.pre) : L"").set(L"shownCols", [&] { J k = J::Array(); for (int i : ShownCols(t)) k.push(cols[i].title); return k; }());
    } else return Fail(L"Unknown call: " + op);
    return J();
}
void LoadAddons() {
    if (js && js->busy()) { reloadWanted = true; PostUI([] { if (reloadWanted) { reloadWanted = false; LoadAddons(); } }); return; }
    ClosePanel();
    marks.clear();
    if (js) js->Stop();
    js = std::make_unique<Script>();
    buttons.clear(); commands.clear(); menus.clear(); details.clear(); statusCbs.clear(); events.clear(); evWait.clear(); statusCache.clear();
    searchCb = 0; nextCol = 100;
    cols.clear();
    auto col = [](int id, const wchar_t* key, const wchar_t* title, int w, bool right) { cols.push_back({ id, key, title, widths.count(key) ? widths[key] : w, right, 0 }); };
    col(C_NAME, L"name", L"Name", 270, false); col(C_DATE, L"modified", L"Modified", 140, true); col(C_TYPE, L"type", L"Type", 110, false); col(C_SIZE, L"size", L"Size", 80, true);
    col(C_FOLDER, L"folder", L"Folder", 260, false); col(C_ATTR, L"attr", L"Attributes", 70, false); col(C_CREATED, L"created", L"Created", 140, true);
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
    Fire(L"start");
}
void CALLBACK OnAddonChange(void*, BOOLEAN) { PostMessageW(wnd, WM_APP + 3, 0, 0); }

// ---------- saving and restoring ----------
void SaveSession() {
    J j, ps = J::Array();
    for (auto& p : P) { J q, ts = J::Array(); for (auto& t : p.tabs) ts.push(TabJ(*t)); ps.push(q.set(L"cur", p.cur).set(L"tabs", ts)); }
    WINDOWPLACEMENT wp{ sizeof wp };
    GetWindowPlacement(wnd, &wp);
    J r = J::Array();
    r.push((int)wp.rcNormalPosition.left).push((int)wp.rcNormalPosition.top).push((int)wp.rcNormalPosition.right).push((int)wp.rcNormalPosition.bottom);
    J ww = J::Object();
    for (auto& x : widths) ww.set(x.first.c_str(), x.second);
    j.set(L"widths", ww).set(L"panes", ps).set(L"active", act).set(L"dual", J(dual)).set(L"tree", J(showTree)).set(L"details", J(showDetail)).set(L"preview", J(showPreview)).set(L"sideWidth", detailW).set(L"panelHeight", panelH).set(L"settings", setJ).set(L"recent", ToJ(recent)).set(L"hidden", J(hidden)).set(L"split", split).set(L"thumb", thumbPx).set(L"window", r).set(L"max", J(wp.showCmd == SW_SHOWMAXIMIZED)).set(L"addonsOff", offJ).set(L"views", viewsJ);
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
    if (showOut) child(out, print);
    if (IsWindowVisible(pvText) || pvKind == 2) child(pvText, print);
    if (showPanel) child(pnl, print);
    SelectObject(m, o);
    bool ok = SavePng(b, file);
    DeleteObject(b);
    DeleteDC(m);
    ReleaseDC(nullptr, s);
    return ok;
}
void MakeFonts() {
    for (HFONT f : { fUi, fSmall, fBold, fGlyph, fTool, fTiny, fMono }) if (f) DeleteObject(f);
    auto mk = [](int px, int w, const wchar_t* n) { return CreateFontW(-S(px), 0, 0, 0, w, 0, 0, 0, DEFAULT_CHARSET, 0, 0, wcsstr(n, L"MDL2") ? ANTIALIASED_QUALITY : CLEARTYPE_QUALITY, 0, n); };
    fUi = mk(12, 400, L"Segoe UI"); fSmall = mk(11, 400, L"Segoe UI"); fBold = mk(13, 600, L"Segoe UI"); fGlyph = mk(12, 400, L"Segoe MDL2 Assets"); fTool = mk(16, 400, L"Segoe MDL2 Assets"); fTiny = mk(8, 400, L"Segoe MDL2 Assets"); fMono = mk(12, 400, L"Consolas");
    for (HWND h : { edit, tree }) SendMessageW(h, WM_SETFONT, (WPARAM)fUi, TRUE);
    for (HWND h : { out, pvText }) SendMessageW(h, WM_SETFONT, (WPARAM)fMono, TRUE);
}

// ---------- main window ----------
LRESULT CALLBACK MainProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    static int dragSplit = 0;  // 1 between the panes, 2 the side column, 3 the tool panel
    POINT q{ GET_X_LPARAM(l), GET_Y_LPARAM(l) };
    auto zoneAt = [&](POINT p) { for (int i = (int)zones.size() - 1; i >= 0; i--) if (PtInRect(&zones[i].r, p)) return i; return -1; };
    if (shellMenu && (m == WM_INITMENUPOPUP || m == WM_DRAWITEM || m == WM_MEASUREITEM || m == WM_MENUCHAR)) {
        Com<IContextMenu3> c3; Com<IContextMenu2> c2; LRESULT r = 0;
        if (SUCCEEDED(shellMenu.As(&c3))) { if (SUCCEEDED(c3->HandleMenuMsg2(m, w, l, &r))) return r; }
        else if (SUCCEEDED(shellMenu.As(&c2)) && SUCCEEDED(c2->HandleMenuMsg(m, w, l))) return 0;
    }
    switch (m) {
    case WM_UICALL: DrainUI(); return 0;
    case WM_APP + 2: SetTimer(h, 10 + (UINT_PTR)w, 250, nullptr); return 0;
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
        if (w == 7) SetPreview();
        if (w == 20 || w == 21) Load(P[w - 20], P[w - 20].t());
        if (w == 10 || w == 11) {
            Pane& p = P[w - 10];
            if (!p.change) return 0;
            if (p.wait) UnregisterWaitEx(p.wait, INVALID_HANDLE_VALUE);
            p.wait = nullptr;
            FindNextChangeNotification(p.change);
            RegisterWaitForSingleObject(&p.wait, p.change, OnFolderChange, (void*)(INT_PTR)(w - 10), INFINITE, WT_EXECUTEONLYONCE);
            if (edMode != Ed::Rename && p.t().flat == Flat::Off) Load(p, p.t());
        }
        return 0;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); Buffered(h, dc, PaintMain); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: if (w != SIZE_MINIMIZED) { EndEdit(false); Layout(); } return 0;
    case WM_GETMINMAXINFO: ((MINMAXINFO*)l)->ptMinTrackSize = { S(640), S(360) }; return 0;
    case WM_DPICHANGED: { dpi = HIWORD(w); MakeFonts(); auto* r = (RECT*)l; SetWindowPos(h, nullptr, r->left, r->top, Width(*r), Height(*r), SWP_NOZORDER); Layout(); return 0; }
    case WM_SETFOCUS: SetFocus(A().list); return 0;
    case WM_SETCURSOR: { POINT c; GetCursorPos(&c); ScreenToClient(h, &c); if ((HWND)w == h && ((dual && PtInRect(&splitR, c)) || ((showDetail || showPreview) && PtInRect(&sideR, c)))) { SetCursor(LoadCursor(nullptr, IDC_SIZEWE)); return TRUE; } break; }
    case WM_LBUTTONDOWN: {
        dragSplit = dual && PtInRect(&splitR, q) ? 1 : (showDetail || showPreview) && PtInRect(&sideR, q) ? 2 : 0;
        if (dragSplit) { SetCapture(h); return 0; }
        tabFrom = -1;
        for (int i = 0; i < 2; i++) if (dual || i == act) for (int k = 0; k < (int)P[i].tabRects.size(); k++) if (PtInRect(&P[i].tabRects[k], q)) { tabPane = i; tabFrom = k; tabAt = q.x; tabMove = false; }
        int z = zoneAt(q);
        holdZone = z; holdFired = false;
        SendMessageW(tipWnd, TTM_POP, 0, 0);
        SetCapture(h);
        if (z >= 0 && zones[z].hold) SetTimer(h, 6, 450, nullptr);
        return 0;
    }
    case WM_LBUTTONUP: {
        KillTimer(h, 6);
        if (GetCapture() == h) ReleaseCapture();
        if (dragSplit) { dragSplit = 0; return 0; }
        if (tabMove) { tabMove = false; if (tabX.x >= 0) MoveTab(tabPane, tabFrom, tabX.y, tabX.x); tabFrom = holdZone = -1; Redraw(); return 0; }
        tabFrom = -1;
        int z = zoneAt(q);
        if (!holdFired && z >= 0 && z == holdZone && zones[z].click) { auto f = zones[z].click; f(w & MK_CONTROL); }
        holdZone = -1;
        return 0;
    }
    case WM_MBUTTONUP: { int z = zoneAt(q); if (z >= 0 && zones[z].middle) { auto f = zones[z].middle; f(); } return 0; }
    case WM_RBUTTONUP: { int z = zoneAt(q); if (z >= 0 && zones[z].menu) { auto f = zones[z].menu; ClientToScreen(h, &q); f(q); } return 0; }
    case WM_MOUSEMOVE: {
        if (tabFrom >= 0 && (w & MK_LBUTTON) && (tabMove || abs(q.x - tabAt) > S(10))) {
            tabMove = true;
            tabX = { -1, 0 };
            for (int i = 0; i < 2; i++) if ((dual || i == act) && q.x >= P[i].tabsR.left && q.x < P[i].tabsR.right && abs(q.y - P[i].tabsR.top) < S(60)) {
                int k = 0;
                for (auto& r : P[i].tabRects) if (q.x > (r.left + r.right) / 2) k++;
                tabX = { k, i };
            }
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        if (dragSplit == 2) { RECT r; GetClientRect(h, &r); detailW = std::clamp(MulDiv(r.right - q.x, 96, dpi), 180, 1200); Layout(); return 0; }
        if (dragSplit) { RECT r; GetClientRect(h, &r); int a = showTree ? S(treeW) : 0, b = showDetail || showPreview ? sideR.left : r.right; split = std::clamp((q.x - a) / (double)(b - a), 0.15, 0.85); Layout(); return 0; }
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
        if ((HWND)l == edit && HIWORD(w) == EN_CHANGE && edMode == Ed::Filter && !edBusy) { Tab& t = P[edPane].t(); t.filter = EditText(); t.focus = t.anchor = -1; Arrange(P[edPane]); InvalidateRect(h, nullptr, FALSE); }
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
        if (n->hdr.code == TVN_SELCHANGEDW && n->action == TVC_BYMOUSE) Go(A(), TreePath(n->itemNew.hItem));
        return 0;
    }
    case WM_COPYDATA: {
        auto* cd = (COPYDATASTRUCT*)l;
        if (cd->dwData == EV_REPLY) { if (cd->cbData >= 2 && !(cd->cbData % 2)) { wstring p((const wchar_t*)cd->lpData, cd->cbData / 2 - 1); PostUI([p] { if (!p.empty()) NewTab(A(), p); }); } if (IsIconic(h)) ShowWindow(h, SW_RESTORE); SetForegroundWindow(h); return TRUE; }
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
        int live = 0;
        for (auto& r : runs) live += !r->done;
        if (live && !testMode && MessageBoxW(h, (std::to_wstring(live) + L" running task(s) will be stopped. Close anyway?").c_str(), L"Tandem", MB_OKCANCEL | MB_ICONWARNING) != IDOK) return 0;
        for (auto& r : runs) if (!r->done) TerminateJobObject(r->job, 1);
        EndEdit(false);
        SaveSession();
        DestroyWindow(h);
        return 0;
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int show) {
    hInst = inst;
    wstring openPath, testFile;
    dataDir = Join(ExeDir(), L"data");
    addonDir = Join(ExeDir(), L"addons");
    int argc;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; i < argc; i++) {
        wstring a = argv[i];
        if (a == L"--test" && i + 1 < argc) { testFile = CleanPath(argv[++i]); testMode = true; }
        else if (a == L"--data" && i + 1 < argc) dataDir = CleanPath(argv[++i]);
        else openPath = CleanPath(a);
    }
    LocalFree(argv);
    if (!testMode) {
        CreateMutexW(nullptr, TRUE, L"Local\\TandemFileExplorer");
        if (GetLastError() == ERROR_ALREADY_EXISTS) if (HWND o = FindWindowW(L"TandemMain", nullptr)) { AllowSetForegroundWindow(ASFW_ANY); COPYDATASTRUCT cd{ EV_REPLY, (DWORD)(openPath.size() + 1) * 2, (void*)openPath.c_str() }; SendMessageW(o, WM_COPYDATA, 0, (LPARAM)&cd); return 0; }
    }
    OleInitialize(nullptr);
    ULONG_PTR gdip;
    Gdiplus::GdiplusStartupInput gin;
    Gdiplus::GdiplusStartup(&gdip, &gin, nullptr);
    SetErrorMode(SEM_FAILCRITICALERRORS);
    INITCOMMONCONTROLSEX ic{ sizeof ic, ICC_TREEVIEW_CLASSES | ICC_BAR_CLASSES };
    InitCommonControlsEx(&ic);
    CreateDirectoryW(dataDir.c_str(), nullptr);
    CreateDirectoryW(addonDir.c_str(), nullptr);
    if (HMODULE ux = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) { using F = int(WINAPI*)(int); using G = void(WINAPI*)(); setAppMode = (F)GetProcAddress(ux, MAKEINTRESOURCEA(135)); flushMenus = (G)GetProcAddress(ux, MAKEINTRESOURCEA(136)); }
    string raw;
    J s;
    if (ReadAll(Join(dataDir, L"session.json"), raw)) s = Parse(W(raw));
    if (ReadAll(Join(dataDir, L"addon-data.json"), raw)) { storeJ = Parse(W(raw)); if (storeJ.t != J::Obj) storeJ = J::Object(); }
    dual = s[L"dual"].b(true); showTree = s[L"tree"].b(); showDetail = s[L"details"].b(); showPreview = s[L"preview"].b(); hidden = s[L"hidden"].b(); act = s[L"active"].i() ? 1 : 0;
    split = std::clamp(s[L"split"].num(0.5), 0.15, 0.85); thumbPx = std::clamp(s[L"thumb"].i(96), 48, 256);
    for (auto& x : s[L"widths"].o) widths[x.first] = std::clamp(x.second.i(90), 40, 1200);
    if (s[L"views"].t == J::Obj) viewsJ = s[L"views"];
    if (s[L"settings"].t == J::Obj) setJ = s[L"settings"];
    detailW = std::clamp(s[L"sideWidth"].i(280), 180, 1200); panelH = std::clamp(s[L"panelHeight"].i(236), 150, 900);
    recent = s[L"recent"].list();
    if (s[L"addonsOff"].t == J::Arr) offJ = s[L"addonsOff"]; else offJ = ToJ({ L"example-bookmarks", L"example-tool-buttons", L"my-tools" });

    WNDCLASSEXW wc{ sizeof wc, CS_DBLCLKS, MainProc, 0, 0, inst, LoadIconW(inst, MAKEINTRESOURCEW(1)), LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr, L"TandemMain", LoadIconW(inst, MAKEINTRESOURCEW(1)) };
    wc.style = 0;
    RegisterClassExW(&wc);
    wc.style = CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW; wc.lpfnWndProc = ListProc; wc.lpszClassName = L"TandemList";
    RegisterClassExW(&wc);
    wc.lpfnWndProc = AskProc; wc.lpszClassName = L"TandemAsk";
    RegisterClassExW(&wc);
    dpi = GetDpiForSystem();
    const J& wr = s[L"window"];
    RECT r{ wr.at(0).i(120), wr.at(1).i(80), wr.at(2).i(120 + S(1300)), wr.at(3).i(80 + S(760)) };
    if (testMode) r = { 0, 0, 1920, 1040 };
    else if (!MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) r = { 120, 80, 120 + S(1300), 80 + S(760) };
    wnd = g_ui = CreateWindowExW(0, L"TandemMain", L"Tandem", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, r.left, r.top, Width(r), Height(r), nullptr, nullptr, inst, nullptr);
    dpi = GetDpiForWindow(wnd);
    DarkFrame(wnd);
    for (int i = 0; i < 2; i++) {
        P[i].list = CreateWindowExW(0, L"TandemList", L"", WS_CHILD, 0, 0, 10, 10, wnd, nullptr, inst, nullptr);
        SetWindowLongPtrW(P[i].list, GWLP_USERDATA, i);
        SetWindowTheme(P[i].list, L"DarkMode_Explorer", nullptr);
        auto* d = new DropTarget(i);
        RegisterDragDrop(P[i].list, d);
        d->Release();
    }
    edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, wnd, nullptr, inst, nullptr);
    SetWindowSubclass(edit, EditProc, 1, 0);
    tree = CreateWindowExW(0, WC_TREEVIEWW, L"", WS_CHILD | TVS_HASBUTTONS | TVS_FULLROWSELECT | TVS_SHOWSELALWAYS, 0, 0, 10, 10, wnd, nullptr, inst, nullptr);
    SetWindowTheme(tree, L"DarkMode_Explorer", nullptr);
    TreeView_SetBkColor(tree, C::bg);
    TreeView_SetTextColor(tree, C::text);
    TreeView_SetImageList(tree, SmallIcons(), TVSIL_NORMAL);
    for (auto& d : ListDrives()) TreeAdd(TVI_ROOT, d.label, true, d.name);
    out = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, 0, 0, 10, 10, wnd, nullptr, inst, nullptr);
    SetWindowTheme(out, L"DarkMode_Explorer", nullptr);
    SendMessageW(out, EM_SETLIMITTEXT, 0, 0);
    tipWnd = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, 0, 0, 0, 0, wnd, nullptr, inst, nullptr);
    TTTOOLINFOW ti{ sizeof ti, TTF_SUBCLASS, wnd, 1, { 0, 0, 20000, 20000 } };
    ti.lpszText = (LPWSTR)L"";
    SendMessageW(tipWnd, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    SendMessageW(tipWnd, TTM_SETMAXTIPWIDTH, 0, S(420));
    SetWindowTheme(tipWnd, L"DarkMode_Explorer", nullptr);
    MakeDock();
    MakeFonts();
    { auto* d = new DropTarget(-1); RegisterDragDrop(wnd, d); d->Release(); }  // the tabs
    ApplySettings();

    wchar_t prof[MAX_PATH];
    SHGetFolderPathW(nullptr, CSIDL_PROFILE, nullptr, 0, prof);
    if (viewsJ.t == J::Null) viewsJ = J::Object();
    if (s.t != J::Obj) { J v; viewsJ.set(Lower(Join(prof, L"Downloads")).c_str(), v.set(L"sort", (int)C_DATE).set(L"desc", J(true)).set(L"thumbs", J(true)).set(L"groupBy", (int)C_DATE)); }
    for (int i = 0; i < 2; i++) {
        for (auto& x : s[L"panes"].at(i)[L"tabs"].a) P[i].tabs.push_back(TabFrom(x));
        if (P[i].tabs.empty()) { auto t = std::make_unique<Tab>(); t->path = Join(prof, i ? L"Documents" : L"Downloads"); ApplyView(*t); P[i].tabs.push_back(std::move(t)); }
        P[i].cur = std::clamp(s[L"panes"].at(i)[L"cur"].i(), 0, (int)P[i].tabs.size() - 1);
    }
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
        ShowWindow(wnd, s[L"max"].b() ? SW_SHOWMAXIMIZED : show);
        SetFocus(A().list);
    }
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0)) { if (HandleKey(m) || (showPanel && IsChild(pnl, m.hwnd) && IsDialogMessageW(pnl, &m))) continue; TranslateMessage(&m); DispatchMessageW(&m); }
    StopPreview();
    for (auto& p : P) RevokeDragDrop(p.list);
    RevokeDragDrop(wnd);
    if (js) js->Stop();
    OleFlushClipboard();
    ExitProcess(0);  // worker threads may still be inside a slow drive
}
