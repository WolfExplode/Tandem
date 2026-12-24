// The bottom panel: one strip along the bottom of the window that the console and the tools share. Each program and
// each tool is a tab on its bar, one is in view at a time, and they all have the same height, edge and Hide. A tab can also have
// a window of its own (undock.h), and is not on the bar then. Included by main.cpp.
#pragma once

struct PanelField { wstring key, type; HWND h = nullptr, label = nullptr, more = nullptr; RECT box{}; bool away = false; wstring at, hint; bool main = false, on = false, plain = false; };  // at: its place in a panel with views
struct RowCell { wstring key, type; HWND h = nullptr; int row = 0, w = 0; RECT box{}; bool focus = false, faint = false, quiet = false, hover = false; };
struct PanelRows { HWND h = nullptr, tips = nullptr; vector<RowCell> c; vector<int> indent; int scroll = 0, tall = 0, hot = -1; bool busy = false; std::list<wstring> tipText; };
struct ViewRow {
    wstring id, text, side, icon, kind, copy;  // kind, in code: add, del, hunk, note or title
    vector<wstring> tags;
    vector<std::pair<wstring, COLORREF>> cells;  // columns at the right, in line with those of the other rows
    COLORREF color = CLR_INVALID, sideColor = CLR_INVALID;
    int tick = -1, a = 0, b = 0, m0 = 0, m1 = 0;  // tick: -1 none, 0 off, 1 on, 2 some of it. a and b are line numbers
    bool head = false, bold = false, faint = false, sel = false;
};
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
};
struct ToolPanel : DockTab {
    HWND pre = nullptr;
    wstring title, status, owner;  // the owner is the addon that opened it
    vector<PanelField> f;
    vector<HWND> btns;
    PanelRows rw;
    vector<std::unique_ptr<PanelView>> views;
    RECT say{};  // where the status goes in a panel with views
    int press = 0, change = 0, closed = 0, cell = 0, view = 0, id = 0, tall = 0, drag = -1;
    bool busy = false, wide = false;
    bool fit = true;  // may make the panel taller to show all its fields, until the edge is dragged
};
vector<std::unique_ptr<ToolPanel>> tools;
ToolPanel* front = nullptr;  // the tool in view. Without one, it is the console
vector<HWND> frames;         // the windows of tabs that are not in the panel
J floatsJ = J::Object();     // where those were, and which tools open in one
bool dockOn = false, dockShut = false;  // shown at all; collapsed to its bar
bool conOpen = false;  // the console was in view before the tools, so it is what they leave behind
int dockH = 240;
RECT dockBar{};
constexpr int DOCK_BAR = 26, DOCK_MIN = 100;

void Layout();
int PanelNeeds(const ToolPanel& tp);
void PlacePanel(ToolPanel& tp);
void CloseTool(int id, bool replaced = false);
struct Held { ToolPanel* t = nullptr; std::shared_ptr<Run> r; DockTab* tab() const { return t ? (DockTab*)t : r ? &r->cv : nullptr; } };  // a tool or a program
void Undock(Held x, const POINT* at = nullptr);
void Redock(Held x);
void RaiseFrame(HWND f);
void PlaceFrame(HWND f);
void DropFrame(DockTab& t);
void ShowFrames();
bool FramesUp();
bool OpensOut(const ToolPanel& t);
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
bool DockUp() { return dockOn && !dockShut; }
bool ConsoleUp() { return DockUp() && !front; }
ToolPanel* ToolOf(HWND h) { for (auto& t : tools) if (IsChild(t->h, h)) return t.get(); return nullptr; }
bool Seen(const ToolPanel& t) { return t.frame ? !IsIconic(t.frame) : &t == front && DockUp(); }
std::shared_ptr<Run> RunAt(HWND h) { for (auto& r : runs) if (h && r->cv.h == h) return r; return nullptr; }
HWND ConWnd() { return shown ? shown->cv.h : con; }  // the console in the panel. "con" is the empty one
int DockHeight(int whole, int h) { return std::clamp(S(h), S(DOCK_MIN), std::max(S(DOCK_MIN), whole * 3 / 4)); }
int FrontHeight() { return front && front->fit ? std::max(dockH, DOCK_BAR + std::max(front->tall, PanelNeeds(*front))) : dockH; }

void LeaveDock() { HWND f = GetFocus(); if (f && (f == ConWnd() || (front && IsChild(front->h, f)))) SetFocus(A().list); }
// Before a tool goes: the one beside it on the bar comes into view, or else the console if that was there.
void LeaveFront(ToolPanel* t, bool replaced = false) {
    if (t != front) return;
    LeaveDock();
    front = nullptr;
    size_t at = 0;
    while (tools[at].get() != t) at++;
    for (size_t i = at; i-- > 0 && !front;) if (!tools[i]->frame) front = tools[i].get();
    for (size_t i = at + 1; i < tools.size(); i++) if (!tools[i]->frame) { front = tools[i].get(); break; }
    if (replaced) front = nullptr;
    else if (!front && !conOpen) dockOn = dockShut = false;
}
void ShowDock(ToolPanel* t) {  // with this tool in view, or the console
    if (t && t->frame) { RaiseFrame(t->frame); return; }
    if (DockUp() && t == front) return;
    if (t != front) LeaveDock();
    front = t;
    dockOn = true; dockShut = false;
    if (!t) conOpen = true;
    Layout();
    SaveSoon();
}
void HideDock() {
    LeaveDock();
    dockOn = dockShut = conOpen = false;
    Layout();
    SaveSoon();
}
// Its top edge was dragged to this height. Well below the smallest useful one, only the bar with the tabs stays;
// dragging that up opens it again. "was" is the height to go back to when it is opened some other way.
void DragDock(int h, int was) {
    bool shut = h < (DOCK_BAR + DOCK_MIN) / 2;
    if (shut && dockShut) return;
    if (shut) LeaveDock();
    dockShut = shut;
    dockH = shut ? was : std::clamp(h, DOCK_MIN, 2000);
    if (front) front->fit = shut;
    Layout();
    SaveSoon();
}
void PlaceDock(RECT r, int& bottom) {
    if (dockOn) {
        int h = dockShut ? S(DOCK_BAR) : DockHeight(r.bottom, FrontHeight());
        dockBar = { 0, bottom - h, r.right, bottom - h + S(DOCK_BAR) };
        if (!dockShut) MoveWindow(front ? front->h : ConWnd(), 0, dockBar.bottom, r.right, h - S(DOCK_BAR), TRUE);
        if (!dockShut && front) PlacePanel(*front);
        bottom -= h;
    }
    ShowWindow(con, ConsoleUp() && !shown ? SW_SHOWNA : SW_HIDE);
    for (auto& r : runs) if (r->cv.h && !r->cv.frame) ShowWindow(r->cv.h, ConsoleUp() && r == shown ? SW_SHOWNA : SW_HIDE);
    for (auto& t : tools) if (!t->frame) ShowWindow(t->h, DockUp() && t.get() == front ? SW_SHOWNA : SW_HIDE);
}
// The panel is dragged by its own top edge, or by that of the status bar above it. Returns how far above the panel the
// edge under the mouse is, or -1 when there is none.
int DockEdge(POINT q) {
    if (!dockOn) return -1;
    if (q.y >= dockBar.top && q.y < dockBar.top + S(4)) return 0;
    for (int i = 0; i < 2; i++) if (RECT r = P[i].statR; (dual || i == act) && q.x >= r.left && q.x < r.right && q.y >= r.top && q.y < r.top + S(4)) return dockBar.top - r.top;
    return -1;
}
