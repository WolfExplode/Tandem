// The bottom panel: one strip along the bottom of the window that the console and the tools share. Each program and
// each tool is a tab on its bar, one is in view at a time, and they all have the same height, edge and Hide. Included by main.cpp.
#pragma once

struct PanelField { wstring key, type; HWND h = nullptr, label = nullptr, more = nullptr; RECT box{}; bool away = false; };
struct RowCell { wstring key, type; HWND h = nullptr; int row = 0, w = 0; RECT box{}; bool focus = false, faint = false, quiet = false, hover = false; };
struct PanelRows { HWND h = nullptr, tips = nullptr; vector<RowCell> c; vector<int> indent; int scroll = 0, tall = 0, hot = -1; bool busy = false; std::list<wstring> tipText; };
struct ToolPanel {
    HWND h = nullptr, pre = nullptr;
    wstring title, status, owner;  // the owner is the addon that opened it
    vector<PanelField> f;
    vector<HWND> btns;
    PanelRows rw;
    int press = 0, change = 0, closed = 0, cell = 0, id = 0, tall = 0;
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
}
void HideDock() {
    LeaveDock();
    dockOn = dockShut = conOpen = false;
    Layout();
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
bool OnDockEdge(POINT q) { return dockOn && q.y >= dockBar.top && q.y < dockBar.top + S(4); }
