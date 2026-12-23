// Reading folders, thumbnails, shell file operations, running programs, Everything.
#pragma once
#include "util.h"

// ---------- listing ----------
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
    bool isDir() const { return attr & FILE_ATTRIBUTE_DIRECTORY; }
    const wstring& shown() const { return label.empty() ? name : label; }
};

inline vector<Entry> ListDrives() {
    vector<Entry> r;
    wchar_t b[512];
    GetLogicalDriveStringsW(512, b);
    for (wchar_t* p = b; *p; p += wcslen(p) + 1) {
        Entry e;
        e.name = p;
        e.attr = FILE_ATTRIBUTE_DIRECTORY;
        wchar_t v[64]{};
        if (GetDriveTypeW(p) == DRIVE_FIXED) GetVolumeInformationW(p, v, 64, nullptr, nullptr, nullptr, nullptr, 0);
        e.label = wstring(p, 2) + (*v ? wstring(L"  ") + v : L"");
        r.push_back(std::move(e));
    }
    return r;
}
inline bool ListFolder(const wstring& path, bool hidden, vector<Entry>& out, DWORD& err) {
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileExW(LongPath(Join(path, L"*")).c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) {
        err = GetLastError();
        return err == ERROR_FILE_NOT_FOUND;
    }
    do {
        if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue;
        if (!hidden && (f.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) && f.cFileName[0] != L'.') continue;
        if (!hidden && (f.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) && (f.dwFileAttributes & FILE_ATTRIBUTE_SYSTEM)) continue;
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
inline uint64_t FolderSize(const wstring& root, const std::atomic<bool>& stop, uint64_t* files = nullptr, uint64_t* dirs = nullptr) {
    uint64_t total = 0;
    vector<wstring> todo{ root };
    while (!todo.empty() && !stop) {
        wstring d = std::move(todo.back());
        todo.pop_back();
        WIN32_FIND_DATAW f;
        HANDLE h = FindFirstFileExW(LongPath(Join(d, L"*")).c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) { total += (uint64_t)f.nFileSizeHigh << 32 | f.nFileSizeLow; if (files) ++*files; }
            else if (wcscmp(f.cFileName, L".") && wcscmp(f.cFileName, L"..")) { if (dirs) ++*dirs; if (!(f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) todo.push_back(Join(d, f.cFileName)); }
        } while (!stop && FindNextFileW(h, &f));
        FindClose(h);
    }
    return total;
}

// ---------- thumbnails ----------
struct Thumb { HBITMAP bmp = nullptr; int w = 0, h = 0; };
// Premultiplied 32-bit bitmap from the Windows thumbnail provider, or the file's icon.
inline Thumb LoadThumb(const wstring& path, int px) {
    Thumb t;
    Com<IShellItemImageFactory> f;
    if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&f)))) return t;
    if (FAILED(f->GetImage({ px, px }, SIIGBF_RESIZETOFIT, &t.bmp))) return t;
    DIBSECTION ds{};
    if (GetObjectW(t.bmp, sizeof ds, &ds) && ds.dsBm.bmBits && ds.dsBm.bmBitsPixel == 32) {
        auto* p = (uint32_t*)ds.dsBm.bmBits;
        size_t n = (size_t)ds.dsBm.bmWidth * abs(ds.dsBm.bmHeight);
        if (std::none_of(p, p + n, [](uint32_t c) { return c >> 24; })) for (size_t i = 0; i < n; i++) p[i] |= 0xFF000000;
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

enum class Op { Copy, Move, Trash, Erase };
// Runs on its own thread with the standard Windows progress and conflict dialogs.
inline void FileOp(HWND owner, Op op, vector<wstring> src, wstring dest, std::function<void(bool)> done) {
    std::thread([=] {
        OleInitialize(nullptr);
        bool ok = false;
        {
            Com<IFileOperation> fo;
            Com<IShellItem> to;
            auto arr = ItemArray(src);
            DWORD fl = FOF_ALLOWUNDO | FOF_NOCONFIRMMKDIR | FOFX_ADDUNDORECORD;
            if (op == Op::Trash) fl = FOF_ALLOWUNDO | FOFX_RECYCLEONDELETE | FOFX_ADDUNDORECORD | FOF_NOCONFIRMATION | FOF_WANTNUKEWARNING;
            if (op == Op::Erase) fl = 0;
            bool needDest = op == Op::Copy || op == Op::Move;
            if (arr && SUCCEEDED(CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&fo))) &&
                (!needDest || SUCCEEDED(SHCreateItemFromParsingName(dest.c_str(), nullptr, IID_PPV_ARGS(&to))))) {
                fo->SetOwnerWindow(owner);
                fo->SetOperationFlags(fl);
                HRESULT hr = op == Op::Copy ? fo->CopyItems(arr.Get(), to.Get()) : op == Op::Move ? fo->MoveItems(arr.Get(), to.Get()) : fo->DeleteItems(arr.Get());
                BOOL ab = FALSE;
                ok = SUCCEEDED(hr) && SUCCEEDED(fo->PerformOperations()) && SUCCEEDED(fo->GetAnyOperationsAborted(&ab)) && !ab;
            }
        }
        OleUninitialize();
        PostUI([=] { done(ok); });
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
struct Run {
    int id = 0;
    wstring title;
    HANDLE proc = nullptr, job = nullptr, reader = nullptr;
    std::mutex mx;
    wstring incoming;       // text waiting for the UI thread
    bool posted = false;
    wstring log;
    size_t line = 0;        // start of the last line in log
    bool done = false, stopped = false;
    DWORD code = 0;
    ULONGLONG t0 = GetTickCount64(), t1 = 0;
    ~Run() { if (proc) CloseHandle(proc); if (job) CloseHandle(job); if (reader) CloseHandle(reader); }
};
struct RunOpts {
    vector<wstring> args;   // program + arguments, quoted for you
    wstring cwd, title;
    vector<std::pair<wstring, wstring>> env;
    bool capture = true;    // stream output into the panel
    bool console = false;   // give it a visible console window
};
inline wstring FindProgram(const wstring& name) {
    if (name.find(L'\\') != wstring::npos) return name;
    wchar_t b[4096];
    for (auto e : { L".exe", L".cmd", L".bat" })
        if (SearchPathW(nullptr, name.c_str(), e, 4096, b, nullptr) && !StrStrIW(b, L"\\WindowsApps\\python")) return b;
    return name;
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
inline std::shared_ptr<Run> StartProgram(const RunOpts& o, wstring& err, std::function<void(std::shared_ptr<Run>)> onText, std::function<void(std::shared_ptr<Run>)> onDone) {
    if (o.args.empty() || o.args[0].empty()) { err = L"No program given"; return nullptr; }
    wstring exe = FindProgram(Expand(o.args[0])), x = Ext(exe);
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
    if (o.capture) { env[L"PYTHONUTF8"] = L"1"; env[L"PYTHONUNBUFFERED"] = L"1"; env[L"NO_COLOR"] = L"1"; }
    for (auto& e : o.env) env[e.first] = e.second;
    wstring block;
    for (auto& e : env) { block += e.first + L"=" + e.second; block += L'\0'; }
    block += L'\0';

    auto r = std::make_shared<Run>();
    r->title = o.title.empty() ? Leaf(exe) : o.title;
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof si;
    HANDLE rd = nullptr, wr = nullptr, nul = nullptr;
    vector<char> attr;
    HANDLE inherit[2];
    if (o.capture) {
        SECURITY_ATTRIBUTES sa{ sizeof sa, nullptr, TRUE };
        CreatePipe(&rd, &wr, &sa, 1 << 16);
        SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
        nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
        si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        si.StartupInfo.hStdInput = nul;
        si.StartupInfo.hStdOutput = si.StartupInfo.hStdError = wr;
        SIZE_T n = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &n);
        attr.resize(n);
        si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)attr.data();
        InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &n);
        inherit[0] = wr; inherit[1] = nul;
        UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherit, sizeof inherit, nullptr, nullptr);
    }
    PROCESS_INFORMATION pi{};
    DWORD fl = CREATE_UNICODE_ENVIRONMENT | CREATE_SUSPENDED | (o.capture ? EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW : o.console ? CREATE_NEW_CONSOLE : 0);
    if (!o.capture) si.StartupInfo.cb = sizeof(STARTUPINFOW);
    BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, o.capture, fl, block.data(), o.cwd.empty() ? nullptr : o.cwd.c_str(), &si.StartupInfo, &pi);
    DWORD ge = GetLastError();
    if (si.lpAttributeList) DeleteProcThreadAttributeList(si.lpAttributeList);
    if (wr) CloseHandle(wr);
    if (nul) CloseHandle(nul);
    if (!ok) {
        if (rd) CloseHandle(rd);
        err = L"Couldn't start " + exe + L": " + WinError(ge);
        return nullptr;
    }
    r->proc = pi.hProcess;
    if (o.capture) { r->job = CreateJobObjectW(nullptr, nullptr); AssignProcessToJobObject(r->job, pi.hProcess); }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    if (!o.capture) { r->done = true; return r; }

    std::thread rt([r, rd, onText] {
        string buf;
        char tmp[8192];
        DWORD n;
        while (ReadFile(rd, tmp, sizeof tmp, &n, nullptr) && n) {
            buf.append(tmp, n);
            size_t cut = buf.size();  // hold back a split UTF-8 character
            for (int k = 1; k <= 3 && k <= (int)buf.size(); k++) {
                unsigned char c = buf[buf.size() - k];
                if ((c & 0xC0) == 0x80) continue;
                if ((c >= 0xF0 && k < 4) || (c >= 0xE0 && c < 0xF0 && k < 3) || (c >= 0xC0 && c < 0xE0 && k < 2)) cut = buf.size() - k;
                break;
            }
            if (cut && buf[cut - 1] == '\r') cut--;  // CRLF split across reads
            string part = buf.substr(0, cut);
            buf.erase(0, cut);
            bool utf8 = part.empty() || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, part.data(), (int)part.size(), nullptr, 0);
            wstring t = W(part, utf8 ? CP_UTF8 : CP_OEMCP);
            bool post;
            {
                std::lock_guard l(r->mx);
                if (r->incoming.size() > (4 << 20)) r->incoming.erase(0, 2 << 20);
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
        // A program it launched may still hold the pipe; don't wait for that one.
        for (int i = 0; i < 10 && WaitForSingleObject(r->reader, 100) == WAIT_TIMEOUT; i++) if (i >= 3) CancelSynchronousIo(r->reader);
        DWORD c = 0;
        GetExitCodeProcess(r->proc, &c);
        PostUI([r, c, onDone] { r->code = c; r->done = true; r->t1 = GetTickCount64(); onDone(r); });
    }).detach();
    return r;
}

// ---------- Everything (voidtools) IPC ----------
constexpr DWORD EV_REPLY = 0x7A4D;
#pragma pack(push, 1)
struct EvQuery { DWORD hwnd, msg, flags, offset, max, request, sort; };
struct EvList { DWORD total, count, offset, request, sort; };
struct EvItem { DWORD flags, off; };
#pragma pack(pop)
inline bool EverythingQuery(HWND reply, const wstring& q, DWORD max, DWORD id) {
    HWND ev = FindWindowW(L"EVERYTHING_TASKBAR_NOTIFICATION", nullptr);
    if (!ev) return false;
    vector<char> b(sizeof(EvQuery) + (q.size() + 1) * 2);
    EvQuery h{ (DWORD)(UINT_PTR)reply, id, 0, 0, max, 0x1 | 0x2 | 0x10 | 0x40 | 0x100, 1 };
    memcpy(b.data(), &h, sizeof h);
    memcpy(b.data() + sizeof h, q.c_str(), (q.size() + 1) * 2);
    COPYDATASTRUCT cd{ 18, (DWORD)b.size(), b.data() };
    DWORD_PTR res = 0;
    return SendMessageTimeoutW(ev, WM_COPYDATA, (WPARAM)reply, (LPARAM)&cd, SMTO_ABORTIFHUNG, 3000, &res) && res;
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
