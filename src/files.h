// Reading folders, thumbnails, shell file operations, running programs, Everything.
#pragma once
#include "term.h"

// ---------- listing ----------
struct Entry;
// Several files shown as one item, such as the texture maps of a material. An addon makes these for a result list.
struct Bundle { vector<Entry> files; wstring note, kind, picture; mutable wstring words; int ball[5]{ -1, -1, -1, -1, -1 }, ballAt[3]{}; bool gloss = false, directX = false; };  // note: a line under the name. picture: the file to show, if it isn't the first
struct Entry {
    wstring name;   // file name, or "C:\" in the drive list
    wstring dir;    // containing folder; only set in result lists
    wstring label;  // shown instead of name when set
    uint64_t size = 0;
    FILETIME mt{}, ct{};
    DWORD attr = 0;
    bool sel = false, open = false;
    int depth = 0;          // indent level under expanded folders
    int group = 0;          // index into the tab's group names
    std::shared_ptr<const Bundle> set;  // the files it stands for, itself first; none for an ordinary item
    int count() const;      // how many files that is
    bool isDir() const { return attr & FILE_ATTRIBUTE_DIRECTORY; }
    const wstring& shown() const { return label.empty() ? name : label; }
};

inline int Entry::count() const { return set ? (int)set->files.size() : 1; }

// Drives, network shares and Windows' own places have a full address for a name.
inline bool Rooted(const wstring& name) { return name.size() > 1 && (name[1] == L':' || (name[0] == L'\\' && name[1] == L'\\') || (name[0] == L':' && name[1] == L':')); }
inline wstring At(const wstring& base, const Entry& e) { return Rooted(e.name) ? e.name : Join(e.dir.empty() ? base : e.dir, e.name); }
// Is "path" this folder or somewhere inside it? "" is This PC, which holds everything.
inline bool Under(const wstring& path, const wstring& root) { return root.empty() || SameText(path, root) || (path.size() > root.size() && SameText(path.substr(0, root.size()), root) && (root.back() == L'\\' || path[root.size()] == L'\\')); }
// Left out unless hidden files are shown. Names like .gitignore only are if Windows needs them itself.
inline bool Unseen(DWORD attr, const wstring& name) { return (attr & FILE_ATTRIBUTE_HIDDEN) && (name[0] != L'.' || (attr & FILE_ATTRIBUTE_SYSTEM)); }
inline bool ListFolder(const wstring& path, bool hidden, vector<Entry>& out, DWORD& err) {
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileExW(LongPath(Join(path, L"*")).c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) {
        err = GetLastError();
        return err == ERROR_FILE_NOT_FOUND;
    }
    do {
        if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue;
        if (!hidden && Unseen(f.dwFileAttributes, f.cFileName)) continue;
        Entry e;
        e.name = f.cFileName;
        e.size = (uint64_t)f.nFileSizeHigh << 32 | f.nFileSizeLow;
        e.mt = f.ftLastWriteTime;
        e.ct = f.ftCreationTime;
        e.attr = f.dwFileAttributes;
        out.push_back(std::move(e));
    } while (FindNextFileW(h, &f));
    err = GetLastError();
    FindClose(h);
    return err == ERROR_NO_MORE_FILES;
}
// One file or folder that is known by its path, as ListFolder would give it.
inline bool EntryAt(const wstring& path, Entry& e) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(LongPath(path).c_str(), GetFileExInfoStandard, &d)) return false;
    e.name = Leaf(path); e.attr = d.dwFileAttributes; e.mt = d.ftLastWriteTime; e.ct = d.ftCreationTime; e.size = (uint64_t)d.nFileSizeHigh << 32 | d.nFileSizeLow;
    return true;
}
inline const wchar_t* const kGroups[] = { L"Future", L"Today", L"Yesterday", L"Earlier this week", L"Last week", L"Earlier this month", L"Last month", L"Earlier this year", L"Last year", L"Older" };
// Day number in local time, so groups change at local midnight.
inline int LocalDay(const FILETIME& f, SYSTEMTIME& l) {
    SYSTEMTIME u;
    FileTimeToSystemTime(&f, &u);
    SystemTimeToTzSpecificLocalTime(nullptr, &u, &l);
    FILETIME x;
    SystemTimeToFileTime(&l, &x);
    return (int)(((uint64_t)x.dwHighDateTime << 32 | x.dwLowDateTime) / 864000000000ull);
}
inline int DateGroup(const FILETIME& f, const FILETIME& now) {
    SYSTEMTIME a, n;
    int d = LocalDay(f, a), t = LocalDay(now, n), week = t - n.wDayOfWeek;
    int months = (n.wYear - a.wYear) * 12 + n.wMonth - a.wMonth;
    if (d > t) return 0;
    if (d == t) return 1;
    if (d == t - 1) return 2;
    if (d >= week) return 3;
    if (d >= week - 7) return 4;
    if (months == 0) return 5;
    if (months == 1) return 6;
    if (a.wYear == n.wYear) return 7;
    return a.wYear == n.wYear - 1 ? 8 : 9;
}
inline void SortByName(vector<Entry>& v) {
    std::sort(v.begin(), v.end(), [](const Entry& a, const Entry& b) { return a.isDir() != b.isDir() ? a.isDir() : StrCmpLogicalW(a.name.c_str(), b.name.c_str()) < 0; });
}

// ---------- thumbnails ----------
struct Thumb { HBITMAP bmp = nullptr; int w = 0, h = 0; };
// Premultiplied 32-bit bitmap from the Windows thumbnail provider, or the file's icon.
inline Thumb LoadThumb(const wstring& path, int px, SIIGBF how = SIIGBF_RESIZETOFIT) {
    Thumb t;
    Com<IShellItemImageFactory> f;
    if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&f)))) return t;
    if (FAILED(f->GetImage({ px, px }, how, &t.bmp))) return t;
    DIBSECTION ds{};
    if (GetObjectW(t.bmp, sizeof ds, &ds) && ds.dsBm.bmBits && ds.dsBm.bmBitsPixel == 32) {
        auto* p = (uint32_t*)ds.dsBm.bmBits;
        size_t n = (size_t)ds.dsBm.bmWidth * abs(ds.dsBm.bmHeight);
        if (std::none_of(p, p + n, [](uint32_t c) { return c >> 24; })) for (size_t i = 0; i < n; i++) p[i] |= 0xFF000000;
        // Icons often come with plain alpha, but drawing needs colors already multiplied by it.
        else if (std::any_of(p, p + n, [](uint32_t c) { uint32_t a = c >> 24; return (c >> 16 & 255) > a || (c >> 8 & 255) > a || (c & 255) > a; }))
            for (size_t i = 0; i < n; i++) { uint32_t c = p[i], a = c >> 24; auto k = [&](int s) { return ((c >> s & 255) * a + 127) / 255 << s; }; p[i] = a << 24 | k(16) | k(8) | k(0); }
    }
    t.w = ds.dsBm.bmWidth;
    t.h = abs(ds.dsBm.bmHeight);
    return t;
}

// ---------- shell objects ----------
inline Com<IShellItemArray> ItemArray(const vector<wstring>& paths) {
    vector<PIDLIST_ABSOLUTE> ids;
    for (auto& p : paths) {
        PIDLIST_ABSOLUTE id = nullptr;
        if (SUCCEEDED(SHParseDisplayName(p.c_str(), nullptr, &id, 0, nullptr))) ids.push_back(id);
    }
    Com<IShellItemArray> arr;
    if (!ids.empty()) SHCreateShellItemArrayFromIDLists((UINT)ids.size(), (PCIDLIST_ABSOLUTE_ARRAY)ids.data(), &arr);
    for (auto id : ids) CoTaskMemFree(id);
    return arr;
}
inline Com<IDataObject> DataObject(const vector<wstring>& paths) {
    Com<IDataObject> d;
    if (auto a = ItemArray(paths)) a->BindToHandler(nullptr, BHID_DataObject, IID_PPV_ARGS(&d));
    return d;
}
inline bool CopyToClipboard(const vector<wstring>& paths, bool cut) {
    auto d = DataObject(paths);
    if (!d) return false;
    FORMATETC fe{ (CLIPFORMAT)RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT), nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    STGMEDIUM m{ TYMED_HGLOBAL };
    m.hGlobal = GlobalAlloc(GMEM_MOVEABLE, sizeof(DWORD));
    *(DWORD*)GlobalLock(m.hGlobal) = cut ? DROPEFFECT_MOVE : DROPEFFECT_COPY | DROPEFFECT_LINK;
    GlobalUnlock(m.hGlobal);
    if (FAILED(d->SetData(&fe, &m, TRUE))) ReleaseStgMedium(&m);
    return SUCCEEDED(OleSetClipboard(d.Get()));
}
inline bool PasteInto(HWND w, const wstring& folder) {
    Com<IShellItem> it;
    Com<IShellFolder> sf;
    Com<IContextMenu> cm;
    if (FAILED(SHCreateItemFromParsingName(folder.c_str(), nullptr, IID_PPV_ARGS(&it))) || FAILED(it->BindToHandler(nullptr, BHID_SFObject, IID_PPV_ARGS(&sf))) ||
        FAILED(sf->CreateViewObject(w, IID_PPV_ARGS(&cm)))) return false;
    HMENU m = CreatePopupMenu();
    cm->QueryContextMenu(m, 0, 1, 0x7FFF, CMF_NORMAL);
    CMINVOKECOMMANDINFO ci{ sizeof ci, 0, w, "paste", nullptr, nullptr, SW_SHOWNORMAL };
    bool ok = SUCCEEDED(cm->InvokeCommand(&ci));
    DestroyMenu(m);
    return ok;
}

enum class Op { Copy, Move, Trash, Erase, CopyAs, MoveAs };
using Pairs = vector<std::pair<wstring, wstring>>;
struct OpLog { Pairs moved; vector<wstring> made; int replaced = 0; };
// Keeps only the outermost items; what is inside a copied folder goes with it.
inline void Outermost(OpLog& l) {
    std::unordered_set<wstring> tops;
    auto inside = [&](wstring p) { for (p = Parent(p); !p.empty(); p = Parent(p)) if (tops.count(Lower(p))) return true; return false; };
    for (auto& m : l.made) tops.insert(Lower(m));
    std::erase_if(l.made, [&](const wstring& m) { return inside(m); });
    tops.clear();
    for (auto& m : l.moved) tops.insert(Lower(m.first));
    std::erase_if(l.moved, [&](const auto& m) { return inside(m.first); });
}
// Notes what an operation really did, so it can be undone.
struct OpSink : IFileOperationProgressSink {
    LONG n = 1;
    OpLog log;
    std::unordered_set<wstring> there;  // targets that existed already: undoing must never remove those
    void Before(IShellItem* i, IShellItem* dir, LPCWSTR name) { wstring p = Join(Path(dir), name && *name ? wstring(name) : Leaf(Path(i))); if (Exists(p)) there.insert(Lower(p)); }
    bool Fresh(IShellItem* b) { if (!there.count(Lower(Path(b)))) return true; log.replaced++; return false; }
    static wstring Path(IShellItem* i) { LPWSTR s = nullptr; wstring r; if (i && SUCCEEDED(i->GetDisplayName(SIGDN_FILESYSPATH, &s))) r = s; CoTaskMemFree(s); return r; }
    STDMETHODIMP QueryInterface(REFIID r, void** o) override { if (r == IID_IUnknown || r == IID_IFileOperationProgressSink) { *o = this; AddRef(); return S_OK; } *o = nullptr; return E_NOINTERFACE; }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&n); }
    STDMETHODIMP_(ULONG) Release() override { return InterlockedDecrement(&n); }
    STDMETHODIMP StartOperations() override { return S_OK; }
    STDMETHODIMP FinishOperations(HRESULT) override { return S_OK; }
    STDMETHODIMP PreRenameItem(DWORD, IShellItem*, LPCWSTR) override { return S_OK; }
    STDMETHODIMP PostRenameItem(DWORD, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override { return S_OK; }
    STDMETHODIMP PreMoveItem(DWORD, IShellItem* a, IShellItem* d, LPCWSTR n) override { Before(a, d, n); return S_OK; }
    STDMETHODIMP PostMoveItem(DWORD, IShellItem* a, IShellItem*, LPCWSTR, HRESULT hr, IShellItem* b) override { if (SUCCEEDED(hr) && b && Fresh(b)) log.moved.push_back({ Path(a), Path(b) }); return S_OK; }
    STDMETHODIMP PreCopyItem(DWORD, IShellItem* a, IShellItem* d, LPCWSTR n) override { Before(a, d, n); return S_OK; }
    STDMETHODIMP PostCopyItem(DWORD, IShellItem*, IShellItem*, LPCWSTR, HRESULT hr, IShellItem* b) override { if (SUCCEEDED(hr) && b && Fresh(b)) log.made.push_back(Path(b)); return S_OK; }
    STDMETHODIMP PreDeleteItem(DWORD, IShellItem*) override { return S_OK; }
    STDMETHODIMP PostDeleteItem(DWORD, IShellItem* a, HRESULT hr, IShellItem* b) override { if (SUCCEEDED(hr) && b) log.moved.push_back({ Path(a), Path(b) }); return S_OK; }
    STDMETHODIMP PreNewItem(DWORD, IShellItem*, LPCWSTR) override { return S_OK; }
    STDMETHODIMP PostNewItem(DWORD, IShellItem*, LPCWSTR, LPCWSTR, DWORD, HRESULT, IShellItem*) override { return S_OK; }
    STDMETHODIMP UpdateProgress(UINT, UINT) override { return S_OK; }
    STDMETHODIMP ResetTimer() override { return S_OK; }
    STDMETHODIMP PauseTimer() override { return S_OK; }
    STDMETHODIMP ResumeTimer() override { return S_OK; }
};
// Runs on its own thread with the standard Windows progress and conflict dialogs.
// CopyAs and MoveAs take exact source and target paths, creating folders as needed.
// Copies to one drive wait for each other, which is faster than running them side by side.
inline std::function<void()> g_queued;
inline bool g_noDialogs = false;  // for the tests: they must never put a window on the desktop, or wait for an answer
inline std::mutex& DriveLine(const wstring& path) {
    static std::mutex all;
    static std::map<wstring, std::mutex> lines;
    wchar_t root[MAX_PATH]{};
    GetVolumePathNameW(path.c_str(), root, MAX_PATH);
    std::lock_guard l(all);
    return lines[Lower(root)];
}
inline void FileOp(HWND owner, Op op, vector<wstring> src, wstring dest, std::function<void(bool, const OpLog&)> done, Pairs as = {}) {
    std::thread([=] {
        std::unique_lock<std::mutex> turn;
        wstring first = !src.empty() ? src[0] : !as.empty() ? as[0].first : L"", into = !as.empty() ? as[0].second : dest;
        bool copies = op == Op::Copy || op == Op::CopyAs, moves = op == Op::Move || op == Op::MoveAs;
        if ((copies || moves) && !first.empty()) {
            auto& line = DriveLine(into);
            if (copies || &DriveLine(first) != &line) {  // a move within one drive is instant
                turn = std::unique_lock(line, std::try_to_lock);
                if (!turn) { PostUI([] { if (g_queued) g_queued(); }); turn = std::unique_lock(line); }
            }
        }
        OleInitialize(nullptr);
        bool ok = false;
        OpSink sink;
        {
            Com<IFileOperation> fo;
            Com<IShellItem> to;
            DWORD fl = FOF_ALLOWUNDO | FOF_NOCONFIRMMKDIR | FOFX_ADDUNDORECORD;
            if (op == Op::Trash) fl = FOF_ALLOWUNDO | FOFX_RECYCLEONDELETE | FOFX_ADDUNDORECORD | FOF_NOCONFIRMATION | FOF_WANTNUKEWARNING;
            if (op == Op::Erase) fl = 0;
            if (op == Op::Copy && !src.empty() && SameText(Parent(src[0]), dest)) fl |= FOF_RENAMEONCOLLISION;  // copying onto itself makes a second copy
            if (g_noDialogs) fl = (fl & ~FOF_WANTNUKEWARNING) | FOF_NO_UI;
            bool pairs = op == Op::CopyAs || op == Op::MoveAs, needDest = op == Op::Copy || op == Op::Move;
            HRESULT hr = CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&fo));
            if (SUCCEEDED(hr)) { if (owner) fo->SetOwnerWindow(owner); fo->SetOperationFlags(fl); }
            if (SUCCEEDED(hr) && pairs) {
                for (auto& p : as) {
                    Com<IShellItem> a, d;
                    SHCreateDirectoryExW(nullptr, Parent(p.second).c_str(), nullptr);
                    hr = SHCreateItemFromParsingName(p.first.c_str(), nullptr, IID_PPV_ARGS(&a));
                    if (SUCCEEDED(hr)) hr = SHCreateItemFromParsingName(Parent(p.second).c_str(), nullptr, IID_PPV_ARGS(&d));
                    if (SUCCEEDED(hr)) hr = op == Op::CopyAs ? fo->CopyItem(a.Get(), d.Get(), Leaf(p.second).c_str(), &sink) : fo->MoveItem(a.Get(), d.Get(), Leaf(p.second).c_str(), &sink);
                    if (FAILED(hr)) break;
                }
            } else if (SUCCEEDED(hr)) {
                auto arr = ItemArray(src);
                if (needDest) hr = SHCreateItemFromParsingName(dest.c_str(), nullptr, IID_PPV_ARGS(&to));
                DWORD ck = 0;
                if (SUCCEEDED(hr)) hr = fo->Advise(&sink, &ck);
                if (!arr) hr = E_FAIL;
                if (SUCCEEDED(hr)) hr = op == Op::Copy ? fo->CopyItems(arr.Get(), to.Get()) : op == Op::Move ? fo->MoveItems(arr.Get(), to.Get()) : fo->DeleteItems(arr.Get());
            }
            BOOL ab = FALSE;
            ok = SUCCEEDED(hr) && SUCCEEDED(fo->PerformOperations()) && SUCCEEDED(fo->GetAnyOperationsAborted(&ab)) && !ab;
        }
        OleUninitialize();
        Outermost(sink.log);
        PostUI([ok, log = sink.log, done] { done(ok, log); });
    }).detach();
}
// Returns "" on success, otherwise what went wrong.
inline wstring RenamePath(const wstring& from, const wstring& to) {
    wstring leaf = Leaf(to);
    if (leaf.empty() || leaf.find_first_of(L"\\/:*?\"<>|") != wstring::npos) return L"A name can't contain \\ / : * ? \" < > |";
    if (from == to) return L"";
    if (Exists(to) && !SameText(from, to)) return L"\"" + leaf + L"\" already exists here";
    return MoveFileExW(LongPath(from).c_str(), LongPath(to).c_str(), 0) ? L"" : WinError(GetLastError());
}

// ---------- running programs ----------
// Terminal: in the console, as if in a window of its own. App: a program with its own window; what it prints is shown, and it outlives Tandem.
// Hidden: only an addon sees the output. Window: a real console window. Detached: on its own.
enum class How { Terminal, App, Hidden, Window, Detached };
// How an app in a dock is shown: its own window, and the one around that once it has been taken out of the docks.
struct DockTab { HWND h = nullptr, frame = nullptr, kept = nullptr; };  // kept: what had the keyboard in there
struct ConView : DockTab {
    bool follow = true;           // stay at the end as lines arrive
    int64_t top = 0;              // first line on show, when not following
    TermPos a, b;                 // the selection, from where the mouse went down to where it is
    bool drag = false, leaving = false;  // leaving: its window was closed, and it goes once it has ended
    wchar_t high = 0;
};
struct Run {
    int id = 0;
    How how = How::Terminal;
    wstring title, command, cwd;
    HANDLE proc = nullptr, job = nullptr, reader = nullptr, in = nullptr;
    std::mutex mx, ptyMx;
    HPCON pty = nullptr;
    wstring incoming;       // text waiting for the UI thread
    bool posted = false;
    std::atomic<ULONGLONG> heard{ 0 };
    wstring log;            // the output of a hidden one
    std::function<bool(const wstring&)> listen;  // gets the text as it comes, until it returns true
    size_t line = 0;        // start of the last line in log
    std::unique_ptr<Term> term;
    ConView cv;
    bool done = false, stopped = false, quiet = false;  // quiet: the console opens once there is something to read
    DWORD code = 0;
    ULONGLONG t0 = GetTickCount64(), t1 = 0;
    void closePty() { std::lock_guard l(ptyMx); if (pty) ClosePseudoConsole(pty); pty = nullptr; }
    ~Run() { for (HANDLE h : { proc, job, reader, in }) if (h) CloseHandle(h); }
};
struct RunOpts {
    vector<wstring> args;   // program + arguments, quoted for you
    wstring cwd, title;
    vector<std::pair<wstring, wstring>> env;
    How how = How::Terminal;
    int cols = 120, rows = 30;
};
// pyenv puts batch files on the PATH that start the chosen version of a program. This finds the program itself, since a batch file can't be given every file name
// and asks questions when it is stopped. The version comes from PYENV_VERSION, a .python-version in the folder or above it, or the one set for everything.
inline wstring BehindShim(const wstring& shim, const wstring& cwd) {
    wstring dir = Parent(shim), root = Parent(dir), name = Leaf(shim);
    if (Lower(Leaf(dir)) != L"shims" || !Exists(Join(root, L"versions"))) return shim;
    name = name.substr(0, name.rfind(L'.')) + L".exe";
    string text;
    wchar_t v[256];
    if (DWORD n = GetEnvironmentVariableW(L"PYENV_VERSION", v, 256); n && n < 256) text = U8(v);
    for (wstring d = cwd; text.empty() && !d.empty();) { ReadAll(Join(d, L".python-version"), text); wstring up = Parent(d); if (up.size() >= d.size()) break; d = up; }
    if (text.empty()) ReadAll(Join(root, L"version"), text);
    std::wstringstream words(W(text));
    for (wstring w; words >> w;)
        for (auto& at : { Join(Join(root, L"versions"), w), Join(Join(Join(root, L"versions"), w), L"Scripts") })
            if (wstring exe = Join(at, name); Exists(exe)) return exe;
    return shim;
}
// Goes through the PATH a folder at a time, as Windows does, so that a batch file in an early folder comes before a program in a later one.
inline wstring FindProgram(const wstring& name, const wstring& cwd) {
    if (name.find(L'\\') != wstring::npos) return name;
    wchar_t b[4096];
    auto look = [&](const wchar_t* dir) {
        for (auto e : { L".exe", L".cmd", L".bat" })
            if (SearchPathW(dir, name.c_str(), e, 4096, b, nullptr) && !StrStrIW(b, L"\\WindowsApps\\python")) return true;
        return false;
    };
    wstring path(GetEnvironmentVariableW(L"PATH", nullptr, 0), 0);
    if (!path.empty()) path.resize(GetEnvironmentVariableW(L"PATH", path.data(), (DWORD)path.size()));
    std::wstringstream dirs(path);
    for (wstring d; std::getline(dirs, d, L';');) {
        d.erase(std::remove(d.begin(), d.end(), L'"'), d.end());
        if (!d.empty() && look(d.c_str())) return BehindShim(b, cwd);
    }
    return look(nullptr) ? b : name;
}
// 3 for a program that runs in a console, 2 for one with windows of its own, 0 when it can't be told.
inline int Subsystem(const wstring& exe) {
    HANDLE h = CreateFileW(LongPath(exe).c_str(), GENERIC_READ, 7, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return 0;
    IMAGE_DOS_HEADER d{};
    IMAGE_NT_HEADERS32 n{};  // the part read here is the same for 64-bit programs
    DWORD got = 0;
    int r = 0;
    if (ReadFile(h, &d, sizeof d, &got, nullptr) && got == sizeof d && d.e_magic == IMAGE_DOS_SIGNATURE && SetFilePointer(h, d.e_lfanew, nullptr, FILE_BEGIN) != INVALID_SET_FILE_POINTER && ReadFile(h, &n, sizeof n, &got, nullptr) && got == sizeof n && n.Signature == IMAGE_NT_SIGNATURE) r = n.OptionalHeader.Subsystem;
    CloseHandle(h);
    return r;
}
// pythonw and the like exist only to avoid a console window. In the console their talkative twin is better: it says what it does, and what it starts shares its console.
inline wstring TalkingTwin(const wstring& exe) {
    wstring leaf = Lower(Leaf(exe));
    for (auto& x : { std::pair<const wchar_t*, const wchar_t*>{ L"pythonw.exe", L"python.exe" }, { L"pyw.exe", L"py.exe" }, { L"javaw.exe", L"java.exe" } })
        if (leaf == x.first && Exists(Join(Parent(exe), x.second))) return Join(Parent(exe), x.second);
    return exe;
}
// Appends program output to a log. A lone CR rewrites the current line, as progress bars expect.
inline size_t AppendLog(wstring& log, size_t& line, const wstring& in) {
    size_t keep = log.size();
    for (size_t i = 0; i < in.size(); i++) {
        wchar_t c = in[i];
        if (c == L'\n') { log += L"\r\n"; line = log.size(); }
        else if (c == L'\r') {
            if (i + 1 < in.size() && in[i + 1] != L'\n') { log.resize(line); keep = std::min(keep, line); }
        } else if (c == 27) {
            if (i + 1 < in.size() && in[i + 1] == L'[') { i += 2; while (i < in.size() && !(in[i] >= 0x40 && in[i] <= 0x7E)) i++; }
        } else if (c >= 32 || c == L'\t') log += c;
    }
    return keep;
}
// Somewhere for a program with a window of its own to print. It goes on running, and printing, after Tandem has closed, and some crash
// when a pipe breaks. A file has no other end to break. Windows removes it once nobody has it open.
inline bool OpenPrintFile(SECURITY_ATTRIBUTES& sa, HANDLE& rd, HANDLE& wr) {
    wchar_t d[MAX_PATH], f[MAX_PATH];
    if (!GetTempPathW(MAX_PATH, d) || !GetTempFileNameW(d, L"tdm", 0, f)) return false;
    wr = CreateFileW(f, FILE_APPEND_DATA | FILE_READ_ATTRIBUTES | SYNCHRONIZE | DELETE, 7, &sa, OPEN_EXISTING, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (wr == INVALID_HANDLE_VALUE) { wr = nullptr; DeleteFileW(f); return false; }
    rd = CreateFileW(f, GENERIC_READ, 7, nullptr, OPEN_EXISTING, 0, nullptr);
    if (rd == INVALID_HANDLE_VALUE) { rd = nullptr; CloseHandle(wr); wr = nullptr; return false; }
    return true;
}
inline bool StillGoing(HANDLE job) { JOBOBJECT_BASIC_ACCOUNTING_INFORMATION j{}; return QueryInformationJobObject(job, JobObjectBasicAccountingInformation, &j, sizeof j, nullptr) && j.ActiveProcesses > 0; }
inline std::shared_ptr<Run> StartProgram(const RunOpts& o, wstring& err, std::function<void(std::shared_ptr<Run>)> onText, std::function<void(std::shared_ptr<Run>)> onDone, DWORD* code = nullptr) {
    if (o.args.empty() || o.args[0].empty()) { err = L"No program given"; return nullptr; }
    wstring exe = FindProgram(Expand(o.args[0]), o.cwd), x = Ext(exe);
    How how = o.how;
    bool capture = how != How::Window && how != How::Detached;
    if (capture) exe = TalkingTwin(exe);
    if (how == How::Terminal && Subsystem(exe) == IMAGE_SUBSYSTEM_WINDOWS_GUI) how = How::App;
    bool pipe = capture && how != How::Terminal;
    wstring cmd = QuoteArg(exe);
    for (size_t i = 1; i < o.args.size(); i++) {
        // cmd.exe re-reads batch file arguments, so a crafted file name could run commands.
        if ((x == L".bat" || x == L".cmd") && o.args[i].find_first_of(L"%\"\r\n") != wstring::npos) {
            err = L"Can't safely pass this to a batch file: " + o.args[i];
            return nullptr;
        }
        cmd += L" " + ((x == L".bat" || x == L".cmd") ? L"\"" + o.args[i] + L"\"" : QuoteArg(o.args[i]));
    }
    if (cmd.size() > 32000) { err = L"Too many files for one command line. Use app.listFile(paths) instead."; return nullptr; }

    std::map<wstring, wstring, std::function<bool(const wstring&, const wstring&)>> env([](const wstring& a, const wstring& b) { return StrCmpIW(a.c_str(), b.c_str()) < 0; });
    wchar_t* es = GetEnvironmentStringsW();
    for (wchar_t* p = es; *p; p += wcslen(p) + 1) { wstring s = p; size_t q = s.find(L'=', 1); if (q != wstring::npos) env[s.substr(0, q)] = s.substr(q + 1); }
    FreeEnvironmentStringsW(es);
    if (capture) env[L"PYTHONUTF8"] = L"1";
    if (pipe) { env[L"PYTHONUNBUFFERED"] = L"1"; env[L"NO_COLOR"] = L"1"; }
    if (capture && how != How::Hidden) env[L"TANDEM_CONSOLE"] = L"1";
    for (auto& e : o.env) env[e.first] = e.second;
    wstring block;
    for (auto& e : env) { block += e.first + L"=" + e.second; block += L'\0'; }
    block += L'\0';

    auto r = std::make_shared<Run>();
    r->title = o.title.empty() ? Leaf(exe) : o.title;
    r->how = how; r->command = cmd; r->cwd = o.cwd; r->quiet = how == How::App;
    if (capture && how != How::Hidden) r->term = std::make_unique<Term>(o.cols, pipe ? 1 : o.rows, pipe);
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof si;
    HANDLE rd = nullptr, wr = nullptr, nul = nullptr;
    vector<char> attr;
    HANDLE inherit[2];
    bool file = false;
    if (capture) {
        SIZE_T n = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &n);
        attr.resize(n);
        si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)attr.data();
        InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &n);
        si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;  // in a terminal they stay empty, or Tandem's own would be passed on
    }
    if (pipe) {
        SECURITY_ATTRIBUTES sa{ sizeof sa, nullptr, TRUE };
        file = how == How::App && OpenPrintFile(sa, rd, wr);
        if (!file) { CreatePipe(&rd, &wr, &sa, 1 << 16); SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0); }
        nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
        si.StartupInfo.hStdInput = nul;
        si.StartupInfo.hStdOutput = si.StartupInfo.hStdError = wr;
        inherit[0] = wr; inherit[1] = nul;
        UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherit, sizeof inherit, nullptr, nullptr);
    } else if (capture) {
        HANDLE inRd = nullptr;
        CreatePipe(&inRd, &r->in, nullptr, 0);
        CreatePipe(&rd, &wr, nullptr, 1 << 16);
        HRESULT hr = CreatePseudoConsole({ (SHORT)std::clamp(o.cols, 2, 1000), (SHORT)std::clamp(o.rows, 1, 1000) }, inRd, wr, 0, &r->pty);
        CloseHandle(inRd);
        CloseHandle(wr);
        wr = nullptr;
        if (FAILED(hr)) { CloseHandle(rd); DeleteProcThreadAttributeList(si.lpAttributeList); err = L"Couldn't open a console: " + WinError(hr); return nullptr; }
        UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, r->pty, sizeof(HPCON), nullptr, nullptr);
    }
    PROCESS_INFORMATION pi{};
    DWORD fl = CREATE_UNICODE_ENVIRONMENT | CREATE_SUSPENDED | (capture ? EXTENDED_STARTUPINFO_PRESENT : 0) | (pipe ? CREATE_NO_WINDOW : how == How::Window ? CREATE_NEW_CONSOLE : 0);
    if (!capture) si.StartupInfo.cb = sizeof(STARTUPINFOW);
    BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, pipe, fl, block.data(), o.cwd.empty() ? nullptr : o.cwd.c_str(), &si.StartupInfo, &pi);
    DWORD ge = GetLastError();
    if (si.lpAttributeList) DeleteProcThreadAttributeList(si.lpAttributeList);
    if (wr) CloseHandle(wr);
    if (nul) CloseHandle(nul);
    if (!ok) {
        if (HPCON h = std::exchange(r->pty, nullptr)) std::thread([h] { ClosePseudoConsole(h); }).detach();  // may wait for its output to be read, which closing rd ends
        if (rd) CloseHandle(rd);
        if (code) *code = ge;
        err = L"Couldn't start " + exe + L": " + WinError(ge);
        return nullptr;
    }
    r->proc = pi.hProcess;
    if (capture) { r->job = CreateJobObjectW(nullptr, nullptr); AssignProcessToJobObject(r->job, pi.hProcess); }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    if (!capture) { r->done = true; return r; }

    std::thread rt([r, rd, file, onText] {
        string buf;
        char tmp[8192];
        DWORD n;
        for (bool more = true; more;) {
            for (;; Sleep(50)) {
                bool going = file && StillGoing(r->job);  // asked first, so that its last words are read
                more = ReadFile(rd, tmp, sizeof tmp, &n, nullptr) && n;
                if (more || !going) break;
            }
            r->heard = GetTickCount64();
            if (more) buf.append(tmp, n); else if (buf.empty()) break;
            size_t cut = buf.size();  // hold back a split UTF-8 character
            for (int k = 1; more && k <= 3 && k <= (int)buf.size(); k++) {
                unsigned char c = buf[buf.size() - k];
                if ((c & 0xC0) == 0x80) continue;
                if ((c >= 0xF0 && k < 4) || (c >= 0xE0 && c < 0xF0 && k < 3) || (c >= 0xC0 && c < 0xE0 && k < 2)) cut = buf.size() - k;
                break;
            }
            if (more && cut && buf[cut - 1] == '\r') cut--;  // CRLF split across reads
            string part = buf.substr(0, cut);
            buf.erase(0, cut);
            bool utf8 = part.empty() || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, part.data(), (int)part.size(), nullptr, 0);
            wstring t = W(part, utf8 ? CP_UTF8 : CP_OEMCP);
            bool post;
            for (;; Sleep(5)) { std::lock_guard l(r->mx); if (r->incoming.size() < (1 << 20)) break; }  // a program that prints faster than it can be shown has to wait
            {
                std::lock_guard l(r->mx);
                r->incoming += t;
                post = !r->posted;
                r->posted = true;
            }
            if (post) PostUI([r, onText] { onText(r); });
        }
        CloseHandle(rd);
    });
    DuplicateHandle(GetCurrentProcess(), rt.native_handle(), GetCurrentProcess(), &r->reader, 0, FALSE, DUPLICATE_SAME_ACCESS);
    rt.detach();
    std::thread([r, onDone] {
        WaitForSingleObject(r->proc, INFINITE);
        auto others = [&] { return StillGoing(r->job); };
        bool left = false;  // something it started is still going and keeps the console, but it isn't waited for
        if (r->pty) {
            ULONGLONG t = GetTickCount64();
            while (GetTickCount64() - std::max<ULONGLONG>(t, r->heard) < 80 && GetTickCount64() - t < 1500) Sleep(10);  // the last lines are still on their way
            left = others();
            if (!left) r->closePty();
        }
        WaitForSingleObject(r->reader, left ? 0 : 400);
        DWORD c = 0;
        GetExitCodeProcess(r->proc, &c);
        PostUI([r, c, onDone] { r->code = c; r->done = true; r->t1 = GetTickCount64(); onDone(r); });
        while (left && others()) Sleep(500);
        r->closePty();
    }).detach();
    return r;
}
// Types into a program. On a thread of its own, since a program that isn't reading can hold it up.
inline Pool& TypePool() { static Pool p(1, true); return p; }
inline void TypeInto(std::shared_ptr<Run> r, const wstring& s) {
    if (!r->in || r->done || s.empty()) return;
    TypePool().add([r, b = U8(s)] { DWORD n; WriteFile(r->in, b.data(), (DWORD)b.size(), &n, nullptr); });
}

// ---------- Everything (voidtools) IPC ----------
constexpr DWORD EV_REPLY = 0x7A4D;
#pragma pack(push, 1)
struct EvQuery { DWORD hwnd, msg, flags, offset, max, request, sort; };
struct EvList { DWORD total, count, offset, request, sort; };
struct EvItem { DWORD flags, off; };
#pragma pack(pop)
// match: 1 case, 2 whole words, 4 full path, 16 accents
inline bool EverythingAsk(HWND ev, HWND reply, const wstring& q, DWORD max, DWORD id, DWORD match, DWORD request) {
    vector<char> b(sizeof(EvQuery) + (q.size() + 1) * 2);
    EvQuery h{ (DWORD)(UINT_PTR)reply, id, match, 0, max, request, 1 };
    memcpy(b.data(), &h, sizeof h);
    memcpy(b.data() + sizeof h, q.c_str(), (q.size() + 1) * 2);
    COPYDATASTRUCT cd{ 18, (DWORD)b.size(), b.data() };
    DWORD_PTR res = 0;
    return SendMessageTimeoutW(ev, WM_COPYDATA, (WPARAM)reply, (LPARAM)&cd, SMTO_ABORTIFHUNG, 3000, &res) && res;
}
inline bool EverythingQuery(HWND reply, const wstring& q, DWORD max, DWORD id, DWORD match = 0) {
    HWND ev = FindWindowW(L"EVERYTHING_TASKBAR_NOTIFICATION", nullptr);
    return ev && EverythingAsk(ev, reply, q, max, id, match, 0x1 | 0x2 | 0x10 | 0x40 | 0x100);
}
inline vector<Entry> EverythingParse(const COPYDATASTRUCT* cd) {
    vector<Entry> r;
    auto* base = (const char*)cd->lpData;
    size_t n = cd->cbData;
    if (n < sizeof(EvList)) return r;
    auto* L = (const EvList*)base;
    if ((n - sizeof(EvList)) / sizeof(EvItem) < L->count) return r;
    auto* it = (const EvItem*)(L + 1);
    for (DWORD i = 0; i < L->count; i++) {
        size_t p = it[i].off;
        bool ok = true;
        auto get = [&](void* d, size_t k) { if (!ok || k > n || p > n - k) { ok = false; return; } memcpy(d, base + p, k); p += k; };
        auto str = [&](wstring& s) {
            DWORD len = 0;
            get(&len, 4);
            if (!ok || len > 40000) { ok = false; return; }
            s.resize(len);
            get(s.data(), (size_t)len * 2);
            p += 2;
        };
        Entry e;
        DWORD rq = L->request;
        if (rq & 0x1) str(e.name);
        if (rq & 0x2) str(e.dir);
        if (rq & 0x10) get(&e.size, 8);
        if (rq & 0x40) get(&e.mt, 8);
        if (rq & 0x100) get(&e.attr, 4);
        if (!ok) break;
        if (e.attr == INVALID_FILE_ATTRIBUTES) e.attr = 0;
        if (it[i].flags & 1) e.attr |= FILE_ATTRIBUTE_DIRECTORY;
        if (e.isDir()) e.size = 0;
        if (e.dir.size() == 2) e.dir += L'\\';
        r.push_back(std::move(e));
    }
    return r;
}

// ---------- reading many folders at once ----------
// Runs through a tree with several threads. Each has a visitor of its own from "make", called with a folder and the list to add its subfolders to.
// "halt" ends it early, but only between folders.
template <class T, class Make> void EachFolder(vector<T> todo, const std::function<bool()>& halt, Make make) {
    {  // most trees are small, and done before others could help
        auto visit = make();
        vector<T> found;
        for (ULONGLONG end = GetTickCount64() + 10; !todo.empty() && !halt() && GetTickCount64() < end;) {
            T d = std::move(todo.back());
            todo.pop_back();
            found.clear();
            visit(d, found);
            for (auto& f : found) todo.push_back(std::move(f));
        }
    }
    if (todo.empty() || halt()) return;
    static std::atomic<int> helpers{ 0 };  // shared by all the trees being read
    const int most = std::clamp((int)std::thread::hardware_concurrency() - 1, 1, 15);
    std::mutex mx;
    std::condition_variable cv;
    int busy = 0;
    auto work = [&] {
        auto visit = make();
        vector<T> found;
        std::unique_lock l(mx);
        for (;;) {
            cv.wait(l, [&] { return !todo.empty() || !busy; });
            if (todo.empty() || halt()) break;
            T d = std::move(todo.back());
            todo.pop_back();
            busy++;
            l.unlock();
            found.clear();
            visit(d, found);
            l.lock();
            busy--;
            for (auto& f : found) todo.push_back(std::move(f));
            if (!found.empty() || !busy) cv.notify_all();
        }
        todo.clear();  // all done, or halted: nobody needs to wait for more
        cv.notify_all();
    };
    vector<std::thread> team;
    while (helpers.fetch_add(1) < most) team.emplace_back([&] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); work(); helpers--; });
    helpers--;  // the one that didn't fit
    work();
    for (auto& t : team) t.join();
}
// Reads a tree ahead of someone who goes through it in browsing order: a folder, then what is in it. "tidy" sorts each folder.
class ReadAhead {
    struct Node { wstring path; vector<Entry> v; int state = 0; };  // 0 waiting, 1 being read, 2 ready
    using P = std::shared_ptr<Node>;
    std::mutex mx;
    std::condition_variable work, ready;
    std::unordered_map<wstring, P> nodes;
    vector<P> todo;
    vector<std::thread> team;
    size_t held = 0;
    bool over = false, hidden;
    std::function<void(vector<Entry>&, const wstring&)> tidy;
    void Read(const P& n, std::unique_lock<std::mutex>& l) {
        n->state = 1;
        l.unlock();
        DWORD err = 0;
        ListFolder(n->path, hidden, n->v, err);
        tidy(n->v, n->path);
        l.lock();
        Next(n->path, n->v);
        held += n->v.size();
        n->state = 2;
        ready.notify_all();
    }
    void Next(const wstring& path, const vector<Entry>& v) {
        for (auto e = v.rbegin(); e != v.rend(); ++e) if (Into(*e)) { auto k = std::make_shared<Node>(); k->path = Join(path, e->name); nodes[k->path] = k; todo.push_back(k); }  // the first one ends up last, so it is read next
        work.notify_all();
    }
public:
    static bool Into(const Entry& e) { return e.isDir() && !(e.attr & FILE_ATTRIBUTE_REPARSE_POINT); }
    ReadAhead(bool hidden, std::function<void(vector<Entry>&, const wstring&)> tidy) : hidden(hidden), tidy(std::move(tidy)) {
        for (int i = std::clamp((int)std::thread::hardware_concurrency() - 1, 1, 8); i; i--) team.emplace_back([this] {
            CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            {
                std::unique_lock l(mx);
                for (;;) {
                    work.wait(l, [&] { return over || (!todo.empty() && held < 200000); });  // no further ahead than a list can show
                    if (over) break;
                    P n = std::move(todo.back());
                    todo.pop_back();
                    if (!n->state) Read(n, l);
                }
            }
            CoUninitialize();
        });
    }
    void Start(const wstring& path, const vector<Entry>& v) { std::lock_guard l(mx); Next(path, v); }  // with a folder already read
    ~ReadAhead() { { std::lock_guard l(mx); over = true; } work.notify_all(); for (auto& t : team) t.join(); }
    vector<Entry> Take(const wstring& path) {
        std::unique_lock l(mx);
        P n;
        if (auto it = nodes.find(path); it != nodes.end()) n = it->second; else { n = std::make_shared<Node>(); n->path = path; }
        if (!n->state) Read(n, l);
        ready.wait(l, [&] { return n->state == 2; });
        nodes.erase(path);
        held -= n->v.size();
        work.notify_all();
        return std::move(n->v);
    }
};

// ---------- folder sizes ----------
struct SizeSum { uint64_t size = 0, files = 0, dirs = 0; };
// Asks Everything and waits for the answer, which "read" gets and says is good or not. Not for the UI thread.
inline bool EverythingWait(const wstring& q, DWORD max, DWORD match, DWORD request, const std::atomic<bool>& stop, const std::function<bool(const COPYDATASTRUCT*)>& read) {
    static std::timed_mutex turn;  // it answers one question at a time anyway
    std::unique_lock l(turn, std::defer_lock);
    for (int i = 0; !l.try_lock_for(std::chrono::milliseconds(50)); i++) if (stop || i > 60) return false;
    HWND ev = FindWindowW(L"EVERYTHING_TASKBAR_NOTIFICATION", nullptr);
    if (!ev || stop) return false;
    struct Reply { const std::function<bool(const COPYDATASTRUCT*)>& read; DWORD request; bool done = false, ok = false; } r{ read, request };
    static const ATOM cls = [] {
        WNDCLASSW k{};
        k.lpszClassName = L"TandemReply";
        k.hInstance = GetModuleHandleW(nullptr);
        k.lpfnWndProc = [](HWND w, UINT m, WPARAM a, LPARAM b) -> LRESULT {
            auto* r = (Reply*)GetWindowLongPtrW(w, GWLP_USERDATA);
            if (m != WM_COPYDATA || !r) return DefWindowProcW(w, m, a, b);
            auto* cd = (const COPYDATASTRUCT*)b;
            auto* list = (const EvList*)cd->lpData;
            r->done = true;
            r->ok = cd->cbData >= sizeof(EvList) && list->request == r->request && (cd->cbData - sizeof(EvList)) / sizeof(EvItem) >= list->count && r->read(cd);
            return TRUE;
        };
        return RegisterClassW(&k);
    }();
    HWND w = CreateWindowExW(0, MAKEINTATOM(cls), L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!w) return false;
    SetWindowLongPtrW(w, GWLP_USERDATA, (LONG_PTR)&r);
    ChangeWindowMessageFilterEx(w, WM_COPYDATA, MSGFLT_ALLOW, nullptr);  // Everything may have fewer rights than Tandem
    if (EverythingAsk(ev, w, q, max, 1, match, request))
        for (ULONGLONG end = GetTickCount64() + 3000; !r.done && !stop && GetTickCount64() < end;) {
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 20, QS_ALLINPUT);
            MSG m;
            while (PeekMessageW(&m, w, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        }
    DestroyWindow(w);
    return r.ok;
}
inline wstring EverythingUnder(const wstring& root) { return L"\"" + (root.back() == L'\\' ? root : root + L"\\") + L"\""; }  // what is inside a folder; needs the full path matched (4)
// Adds up everything under a folder from Everything's index, which takes milliseconds however many files there are.
// False when Everything isn't running, doesn't cover the folder, or doesn't keep sizes.
inline bool EverythingSize(const wstring& root, const std::atomic<bool>& stop, SizeSum& sum) {
    SizeSum r;
    uint64_t unknown = 0;
    // Matches the full path, accents included: "Cafe" is not "Café".
    bool ok = EverythingWait(EverythingUnder(root), MAXDWORD, 4 | 16, 0x10, stop, [&](const COPYDATASTRUCT* cd) {
        auto* base = (const char*)cd->lpData;
        auto* list = (const EvList*)base;
        if (list->count != list->total) return false;
        auto* it = (const EvItem*)(list + 1);
        for (DWORD i = 0; i < list->count; i++) {
            if (it[i].flags & 1) { r.dirs++; continue; }
            int64_t s;
            if (it[i].off > cd->cbData - sizeof s) return false;
            memcpy(&s, base + it[i].off, sizeof s);
            r.files++;
            if (s < 0) unknown++; else r.size += s;
        }
        return r.files + r.dirs && unknown <= r.files / 1000;  // a few files have no known size
    });
    if (ok) sum = r;
    return ok;
}
inline void SizeOne(const wstring& d, const std::atomic<bool>& stop, SizeSum& sum, vector<wstring>& found) {
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileExW(LongPath(Join(d, L"*")).c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) { sum.size += (uint64_t)f.nFileSizeHigh << 32 | f.nFileSizeLow; sum.files++; }
        else if (wcscmp(f.cFileName, L".") && wcscmp(f.cFileName, L"..")) { sum.dirs++; if (!(f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) found.push_back(Join(d, f.cFileName)); }
    } while (!stop && FindNextFileW(h, &f));
    FindClose(h);
}
// Small folders are read from the disk, which is exact. One that takes longer is looked up in Everything, or else read by several threads.
inline uint64_t FolderSize(const wstring& root, const std::atomic<bool>& stop, uint64_t* files = nullptr, uint64_t* dirs = nullptr) {
    SizeSum sum;
    vector<wstring> todo{ root };
    auto next = [&] { wstring d = std::move(todo.back()); todo.pop_back(); return d; };
    for (ULONGLONG end = GetTickCount64() + 40; !todo.empty() && !stop && GetTickCount64() < end;) { wstring d = next(); SizeOne(d, stop, sum, todo); }
    SizeSum ev;
    // An index with less than was just seen on the disk is behind, or leaves folders out.
    if (!todo.empty() && !stop && EverythingSize(root, stop, ev) && ev.files >= sum.files && ev.dirs >= sum.dirs && ev.size >= sum.size) { sum = ev; todo.clear(); }
    if (!todo.empty() && !stop) {
        std::mutex mx;
        struct Part {
            SizeSum& all; SizeSum mine; std::mutex& mx; const std::atomic<bool>& stop;
            void operator()(const wstring& d, vector<wstring>& found) { SizeOne(d, stop, mine, found); }
            ~Part() { std::lock_guard l(mx); all.size += mine.size; all.files += mine.files; all.dirs += mine.dirs; }
        };
        EachFolder(std::move(todo), [&] { return stop.load(); }, [&] { return Part{ sum, {}, mx, stop }; });
    }
    if (files) *files = sum.files;
    if (dirs) *dirs = sum.dirs;
    return sum.size;
}
