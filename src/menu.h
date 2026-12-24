// A right-click menu built from entries that each carry what they do. Included by main.cpp.
#pragma once
constexpr UINT MENU_BASE = 30000;  // numbers below this belong to menus that number their own entries
J testLabels = J::Array();          // for the tests: what the last menu offered,
wstring testWant;                   // and the entry to choose from the next one
bool testAsk = false;

void ListLabels(HMENU m, const wstring& before, UINT& found) {
    for (int i = 0, n = GetMenuItemCount(m); i < n; i++) {
        wchar_t s[300]{};
        MENUITEMINFOW mi{ sizeof mi, MIIM_ID | MIIM_SUBMENU | MIIM_FTYPE | MIIM_STATE | MIIM_STRING };
        mi.dwTypeData = s; mi.cch = 300;
        if (!GetMenuItemInfoW(m, i, TRUE, &mi)) continue;
        if (mi.fType & MFT_SEPARATOR) { if (before.empty()) testLabels.push(L"-"); continue; }
        wstring t = s;
        t = before + t.substr(0, t.find(L'\t'));
        if (mi.hSubMenu) { ListLabels(mi.hSubMenu, t + L" > ", found); continue; }
        bool off = mi.fState & MFS_DISABLED;
        testLabels.push(off ? L"(" + t + L")" : t);
        if (t == testWant && !off) found = mi.wID;
    }
}
HWND Owner();
// Shows a menu and returns the number of the chosen entry.
int Track(HMENU m, POINT at, UINT flags = 0) {
    if (testMode && testAsk) { UINT found = 0; testAsk = false; testLabels = J::Array(); ListLabels(m, L"", found); return (int)found; }
    return TrackPopupMenu(m, TPM_NOANIMATION | TPM_RETURNCMD | flags, at.x, at.y, 0, Owner(), nullptr);
}
// Menus that list folders let each one be right-clicked in turn. This says which entry is which folder.
const std::map<UINT, wstring>* menuPlaces = nullptr;
int TrackPlaces(HMENU m, POINT at, const std::map<UINT, wstring>& places) {
    auto was = std::exchange(menuPlaces, &places);
    int c = Track(m, at);  // the right button has to stay free for that, so it doesn't choose here
    menuPlaces = was;
    return c;
}

struct Menu {
    HMENU m;
    std::shared_ptr<vector<std::function<void()>>> run = std::make_shared<vector<std::function<void()>>>();
    explicit Menu(HMENU to = nullptr) : m(to ? to : CreatePopupMenu()) {}
    static wstring Plain(const wstring& s) { wstring r; for (wchar_t c : s) { r += c; if (c == L'&') r += c; } return r; }
    void add(const wstring& s, std::function<void()> f, bool ok = true, bool on = false) {
        run->push_back(std::move(f));
        AppendMenuW(m, (ok ? 0 : MF_GRAYED) | (on ? MF_CHECKED : 0), MENU_BASE + run->size(), Plain(s).c_str());
    }
    void sep() {  // never first, never twice
        int n = GetMenuItemCount(m);
        if (n > 0 && !(GetMenuState(m, n - 1, MF_BYPOSITION) & MF_SEPARATOR)) AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    }
    Menu sub(const wstring& s) {
        Menu k;
        k.run = run;
        AppendMenuW(m, MF_POPUP, (UINT_PTR)k.m, Plain(s).c_str());
        return k;
    }
    void tidy() { int n = GetMenuItemCount(m); if (n > 0 && (GetMenuState(m, n - 1, MF_BYPOSITION) & MF_SEPARATOR)) DeleteMenu(m, n - 1, MF_BYPOSITION); }
    bool act(int c) const { size_t i = (size_t)c - MENU_BASE - 1; if (c <= (int)MENU_BASE || i >= run->size()) return false; auto f = (*run)[i]; f(); return true; }
    void show(POINT at) {
        tidy();
        DecorateByName(m);
        int c = GetMenuItemCount(m) ? Track(m, at, TPM_RIGHTBUTTON) : 0;
        DestroyMenu(m);
        act(c);
    }
};
// The menu of a folder, a drive, This PC, the Recycle Bin or a file; the same wherever one of them is shown.
void PlaceEntries(Menu& k, int pi, const wstring& path, bool full = true);
void PlaceMenu(int pi, const wstring& path, POINT q);
void CopyText(const wstring& s, const wstring& say);
