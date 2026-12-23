// Folders opened before: kept between sessions, offered from the path box and shown as a page grouped by day.
#pragma once
constexpr size_t kVisits = 3000;
wstring HistoryPath() { return Join(dataDir, L"history.json"); }
bool historyDirty = false;
void SaveSoon();
void Visited(const wstring& path) {
    if (path.empty() || !setJ[L"history"].b(true)) return;
    FILETIME f;
    GetSystemTimeAsFileTime(&f);
    Visit v{ path, (uint64_t)f.dwHighDateTime << 32 | f.dwLowDateTime, 1 };
    for (auto it = visited.begin(); it != visited.end(); ++it) if (SameText(it->path, path)) { v.times = it->times + 1; visited.erase(it); break; }
    visited.insert(visited.begin(), v);
    if (visited.size() > kVisits) visited.pop_back();
    historyDirty = true;
    SaveSoon();
}
void LoadHistory(const vector<wstring>& older) {  // older sessions kept a short list without times
    string raw;
    if (ReadAll(HistoryPath(), raw)) { for (auto& x : Parse(W(raw)).a) visited.push_back({ x.at(0).str(), (uint64_t)(x.at(1).num() * 10000), std::max(1, x.at(2).i()) }); return; }
    FILETIME f;
    GetSystemTimeAsFileTime(&f);
    uint64_t now = (uint64_t)f.dwHighDateTime << 32 | f.dwLowDateTime;
    for (auto& p : older) visited.push_back({ p, now -= 600000000ull, 1 });
}
void SaveHistory() {
    if (!historyDirty) return;
    J a = J::Array();
    for (auto& v : visited) a.push(J::Array().push(v.path).push((double)(v.when / 10000)).push(v.times));
    if (WriteAll(HistoryPath(), U8(Dump(a)))) historyDirty = false;
}
void ShowHistory(Pane& p) {
    vector<Entry> v;
    for (auto& x : visited) {
        Entry e;
        e.dir = Parent(x.path);
        e.name = e.dir.empty() ? x.path : Leaf(x.path);
        e.attr = FILE_ATTRIBUTE_DIRECTORY;
        e.mt = { (DWORD)x.when, (DWORD)(x.when >> 32) };
        v.push_back(std::move(e));
    }
    if (v.empty()) { Toast(L"No folders in the history yet"); return; }
    if (p.t().lock) NewTab(p, p.t().path);
    ShowResults(p, L"History", std::move(v));
    Tab& t = p.t();
    t.visits = true;
    t.show.clear(); t.then.clear();
    t.thumbs = t.compact = t.pics = false;
    t.sort = t.groupBy = C_DATE; t.desc = true;
    Load(p, t);
}
void Forget(Pane& p, bool all) {
    if (all) visited.clear();
    else { auto s = Selected(p); std::erase_if(visited, [&](const Visit& v) { return std::any_of(s.begin(), s.end(), [&](const wstring& x) { return SameText(x, v.path); }); }); }
    historyDirty = true;
    SaveSoon();
    Tab& t = p.t();
    std::erase_if(t.items, [&](const Entry& e) { return all || e.sel; });
    t.focus = t.anchor = -1;
    Arrange(p);
    Load(p, t);
    Toast(all ? L"History cleared" : L"Removed from the history. The folders themselves are untouched.");
}

// ---------- menus with real icons ----------
HBITMAP IconBitmap(int icon) {
    static std::map<int, HBITMAP> have;
    auto& b = have[icon];
    if (b) return b;
    int n = S(16);
    BITMAPINFO bi{ { sizeof(BITMAPINFOHEADER), n, -n, 1, 32 } };
    void* bits;
    HDC dc = CreateCompatibleDC(nullptr);
    b = CreateDIBSection(dc, &bi, 0, &bits, nullptr, 0);
    auto o = SelectObject(dc, b);
    if (HICON h = ImageList_GetIcon(SmallIcons(), icon, ILD_TRANSPARENT)) { DrawIconEx(dc, 0, 0, h, n, n, 0, nullptr, DI_NORMAL); DestroyIcon(h); }
    SelectObject(dc, o);
    DeleteDC(dc);
    return b;
}
wstring MenuText(wstring s) { for (size_t a = 0; (a = s.find(L'&', a)) != wstring::npos; a += 2) s.insert(a, 1, L'&'); return s; }
void PictureItem(HMENU m, UINT id, const wstring& text, HBITMAP b, UINT state = 0, HMENU sub = nullptr) {
    wstring s = MenuText(text);
    MENUITEMINFOW mi{ sizeof mi, MIIM_ID | MIIM_STRING | MIIM_BITMAP | MIIM_STATE | (sub ? MIIM_SUBMENU : 0u) };
    mi.wID = id; mi.dwTypeData = s.data(); mi.hbmpItem = b; mi.fState = state; mi.hSubMenu = sub;
    InsertMenuItemW(m, GetMenuItemCount(m), TRUE, &mi);
}
void PlaceItem(HMENU m, UINT id, const wstring& path, const wstring& text, UINT state = 0) { PictureItem(m, id, text, IconBitmap(PathIcon(path, true)), state); }
vector<std::pair<wstring, wstring>> KnownPlaces() {  // name, path
    static const std::pair<const wchar_t*, const KNOWNFOLDERID*> known[] = { { L"Desktop", &FOLDERID_Desktop }, { L"Documents", &FOLDERID_Documents }, { L"Downloads", &FOLDERID_Downloads }, { L"Pictures", &FOLDERID_Pictures }, { L"Videos", &FOLDERID_Videos }, { L"Music", &FOLDERID_Music }, { L"Home folder", &FOLDERID_Profile } };
    vector<std::pair<wstring, wstring>> r;
    for (auto& k : known) { LPWSTR s = nullptr; if (SUCCEEDED(SHGetKnownFolderPath(*k.second, 0, nullptr, &s))) r.push_back({ k.first, s }); CoTaskMemFree(s); }
    return r;
}
// The list under the path box: where you were lately, then the standard folders and drives.
void PlacesMenu(Pane& p, POINT at) {
    HMENU m = CreatePopupMenu(), k = CreatePopupMenu(), d = CreatePopupMenu();
    vector<wstring> go;
    std::map<UINT, wstring> places;
    wstring here = p.t().results.empty() ? p.t().path : L"?";
    auto add = [&](HMENU to, const wstring& path, const wstring& text) { go.push_back(path); places[99 + (UINT)go.size()] = path; PlaceItem(to, 99 + (UINT)go.size(), path, text, SameText(path, here) ? MFS_DEFAULT | MFS_CHECKED : 0); };
    for (size_t i = 0; i < visited.size() && i < 20; i++) add(m, visited[i].path, visited[i].path);
    if (!visited.empty()) AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    for (auto& x : KnownPlaces()) add(k, x.second, x.first);
    add(d, L"", L"This PC");
    for (auto& x : DriveItems(false)) add(d, x.name, x.label);
    PictureItem(m, 0, L"Folders", IconBitmap(PathIcon(go.size() > 20 ? KnownPlaces()[1].second : L"", true)), 0, k);
    PictureItem(m, 0, L"Drives", IconBitmap(PathIcon(L"")), 0, d);
    AppendMenuW(m, 0, 46, L"Show the whole history\tCtrl+Shift+H");
    int c = ShowMenu(m, at, false, &places);
    DestroyMenu(m);
    if (c == 46) ShowHistory(p);
    else if (c >= 100 && c - 100 < (int)go.size()) Go(p, go[c - 100]);
}
