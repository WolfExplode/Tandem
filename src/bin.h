// The Recycle Bin as a page in a pane, and the names Windows has for its special folders, such as shell:Downloads.
#pragma once
#include <sddl.h>
constexpr const wchar_t* kBinPlace = L"shell:RecycleBinFolder";
wstring PlaceOf(const Tab& t) { return t.bin ? kBinPlace : t.path; }  // what a bookmark of this tab goes to

// Every drive keeps deleted files in a hidden folder per user: $R... is the file, and $I... beside it notes where it was, its size and when it went.
// Each entry has the file's present address for a name, the folder it came from as its folder, and its old name as the label.
vector<Entry> ReadBin() {
    vector<Entry> r;
    wstring sid;
    HANDLE tok = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) {
        alignas(8) BYTE b[256];
        DWORD n = 0;
        LPWSTR s = nullptr;
        if (GetTokenInformation(tok, TokenUser, b, sizeof b, &n) && ConvertSidToStringSidW(((TOKEN_USER*)b)->User.Sid, &s)) { sid = s; LocalFree(s); }
        CloseHandle(tok);
    }
    if (sid.empty()) return r;
    // One listing per drive finds the files that are there. Notes never change, so each is read once, and many at a time: a full bin has thousands.
    static std::mutex mx;
    static std::unordered_map<wstring, Entry> read;
    vector<wstring> todo;
    vector<Entry> there;
    DWORD drives = GetLogicalDrives();
    for (int d = 0; d < 26; d++) {
        wstring root = wstring(1, (wchar_t)(L'A' + d)) + L":\\", dir = root + L"$Recycle.Bin\\" + sid;
        if (!(drives >> d & 1) || GetDriveTypeW(root.c_str()) != DRIVE_FIXED) continue;
        WIN32_FIND_DATAW f;
        HANDLE h = FindFirstFileExW((dir + L"\\$R*").c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
        if (h == INVALID_HANDLE_VALUE) continue;
        do { Entry e; e.name = Join(dir, f.cFileName); e.attr = f.dwFileAttributes; e.ct = f.ftCreationTime; there.push_back(std::move(e)); } while (FindNextFileW(h, &f));
        FindClose(h);
    }
    { std::lock_guard l(mx); for (auto& e : there) if (!read.count(e.name)) todo.push_back(e.name); }
    std::atomic<size_t> next{ 0 };
    vector<std::thread> readers;
    for (size_t k = 0; k < std::min<size_t>(16, todo.size()); k++) readers.emplace_back([&] {
        for (size_t i; (i = next++) < todo.size();) {
            wstring note = Leaf(todo[i]);
            note[1] = L'I';
            string raw;
            if (!ReadAll(Join(Parent(todo[i]), note), raw) || raw.size() < 28) continue;
            int64_t ver, size;
            Entry e;
            memcpy(&ver, raw.data(), 8); memcpy(&size, raw.data() + 8, 8); memcpy(&e.mt, raw.data() + 16, 8);
            size_t at = ver == 2 ? 28 : 24;  // newer ones give the length of the path first
            wstring was((raw.size() - at) / 2, 0);
            memcpy(was.data(), raw.data() + at, was.size() * 2);
            was.resize(wcsnlen(was.data(), was.size()));
            if (was.empty()) continue;
            e.dir = Parent(was); e.label = Leaf(was); e.size = (uint64_t)size;
            std::lock_guard l(mx);
            read[todo[i]] = std::move(e);
        }
    });
    for (auto& t : readers) t.join();
    std::lock_guard l(mx);
    std::unordered_map<wstring, Entry> kept;  // forgets what has left the bin
    for (auto& x : there) if (auto it = read.find(x.name); it != read.end()) {
        Entry e = it->second;
        kept[x.name] = e;
        e.name = x.name; e.attr = x.attr; e.ct = x.ct;
        r.push_back(std::move(e));
    }
    read = std::move(kept);
    return r;
}
void DropBinNote(const wstring& file) { wstring n = Leaf(file); if (n.rfind(L"$R", 0) == 0) { n[1] = L'I'; DeleteFileW(LongPath(Join(Parent(file), n)).c_str()); } }
// Takes a file back out of the bin. Returns "" on success, otherwise what went wrong.
wstring BinOut(const wstring& from, const wstring& to) {
    SHCreateDirectoryExW(nullptr, Parent(to).c_str(), nullptr);
    if (Exists(to)) return Leaf(to) + L" already exists";
    if (!MoveFileExW(LongPath(from).c_str(), LongPath(to).c_str(), 0)) return WinError(GetLastError());
    DropBinNote(from);
    return L"";
}
void SetupBin(Tab& t) {
    t.results = L"Recycle Bin";
    t.bin = true;
    t.show.clear(); t.then.clear();
    t.thumbs = t.compact = t.pics = false;
    t.sort = t.groupBy = C_DATE; t.desc = true;
}
void ShowBin(Pane& p) {
    if (p.t().lock) NewTab(p, p.t().path);
    ShowResults(p, L"Recycle Bin", {});
    SetupBin(p.t());
    Load(p, p.t(), false);
}
void RestoreBin(Pane& p) {
    wstring problem;
    size_t n = 0;
    for (auto& e : p.t().items) if (e.sel) { wstring bad = BinOut(e.name, Join(e.dir, e.label)); if (bad.empty()) n++; else problem = bad; }
    if (!n && problem.empty()) return;
    Toast(problem.empty() ? L"Restored " + Count(n) : L"Not everything was restored: " + problem);
    Refresh();
}
void EraseBin(Pane& p) {  // Windows asks first
    auto s = Selected(p);
    if (!s.empty()) FileOp(wnd, Op::Erase, s, L"", [s](bool, const OpLog&) { for (auto& x : s) if (!Exists(x)) DropBinNote(x); Refresh(); });
}
void BinMenu(Pane& p, POINT at);

// ---------- names such as shell:Downloads ----------
bool ShellName(const wstring& p) { return Lower(p).rfind(L"shell:", 0) == 0 || p.rfind(L"::{", 0) == 0; }
// Real folders and the Recycle Bin open here; the rest, such as the Control Panel, only Windows can show.
void OpenShellName(Pane& p, const wstring& raw, bool tab) {
    wstring name = Lower(raw).rfind(L"shell:::", 0) == 0 ? raw.substr(6) : raw, path;
    PIDLIST_ABSOLUTE id = nullptr, trash = nullptr;
    if (FAILED(SHParseDisplayName(name.c_str(), nullptr, &id, 0, nullptr))) { Toast(L"Can't find " + raw); return; }
    wchar_t b[MAX_PATH]{};
    if (SHGetPathFromIDListW(id, b)) path = b;
    bool isBin = SUCCEEDED(SHGetKnownFolderIDList(FOLDERID_RecycleBinFolder, 0, nullptr, &trash)) && ILIsEqual(id, trash);
    CoTaskMemFree(id); CoTaskMemFree(trash);
    if (isBin) { if (tab) NewTab(p, p.t().path); ShowBin(p); }
    else if (!path.empty()) { if (tab) NewTab(p, path); else Go(p, path); }
    else if (!OpenOutside(L"open", name[0] == L':' ? L"shell:" + name : name)) Toast(L"Windows couldn't open " + raw);
}
// What a shortcut file points at, or "".
wstring LinkTarget(const wstring& file) {
    Com<IShellLinkW> sl;
    Com<IPersistFile> pf;
    wchar_t b[MAX_PATH]{};
    if (Ext(Leaf(file)) != L".lnk" || FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&sl))) || FAILED(sl.As(&pf)) || FAILED(pf->Load(file.c_str(), STGM_READ)) || FAILED(sl->GetPath(b, MAX_PATH, nullptr, 0)) || !*b) return L"";
    return b;
}
wstring LinkedFolder(const wstring& file) { wstring to = LinkTarget(file); return !to.empty() && IsDir(to) ? to : L""; }
