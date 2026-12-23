// The bottom panel: one strip along the bottom of the window that the console and the tools share. Each program and
// each tool is a tab on its bar, one is in view at a time, and they all have the same height, edge and Hide. Included by main.cpp.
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
struct ToolPanel {
    HWND h = nullptr, pre = nullptr;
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
bool dockOn = false, dockShut = false;  // shown at all; collapsed to its bar
bool conOpen = false;  // the console was in view before the tools, so it is what they leave behind
int dockH = 240;
RECT dockBar{};
constexpr int DOCK_BAR = 26, DOCK_MIN = 100;

void Layout();
int PanelNeeds(const ToolPanel& tp);
void PlacePanel(ToolPanel& tp);
void CloseTool(int id, bool replaced = false);

ToolPanel* ToolById(int id) { for (auto& t : tools) if (t->id == id) return t.get(); return nullptr; }
ToolPanel* ToolAt(HWND h) { for (auto& t : tools) if (h && (t->h == h || t->rw.h == h)) return t.get(); return nullptr; }
bool DockUp() { return dockOn && !dockShut; }
bool ConsoleUp() { return DockUp() && !front; }
bool InTool(HWND h) { return front && IsChild(front->h, h); }
int DockHeight(int whole, int h) { return std::clamp(S(h), S(DOCK_MIN), std::max(S(DOCK_MIN), whole * 3 / 4)); }
int FrontHeight() { return front && front->fit ? std::max(dockH, DOCK_BAR + std::max(front->tall, PanelNeeds(*front))) : dockH; }

void LeaveDock() { HWND f = GetFocus(); if (f && (f == con || InTool(f))) SetFocus(A().list); }
void ShowDock(ToolPanel* t) {  // with this tool in view, or the console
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
        if (!dockShut) MoveWindow(front ? front->h : con, 0, dockBar.bottom, r.right, h - S(DOCK_BAR), TRUE);
        if (!dockShut && front) PlacePanel(*front);
        bottom -= h;
    }
    ShowWindow(con, ConsoleUp() ? SW_SHOWNA : SW_HIDE);
    for (auto& t : tools) ShowWindow(t->h, DockUp() && t.get() == front ? SW_SHOWNA : SW_HIDE);
}
// The panel is dragged by its own top edge, or by that of the status bar above it. Returns how far above the panel the
// edge under the mouse is, or -1 when there is none.
int DockEdge(POINT q) {
    if (!dockOn) return -1;
    if (q.y >= dockBar.top && q.y < dockBar.top + S(4)) return 0;
    for (int i = 0; i < 2; i++) if (RECT r = P[i].statR; (dual || i == act) && q.x >= r.left && q.x < r.right && q.y >= r.top && q.y < r.top + S(4)) return dockBar.top - r.top;
    return -1;
}
