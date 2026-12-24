// Staying ready: the tray icon, starting with Windows, and running as administrator.
#pragma once
#include <exdisp.h>
#include <sddl.h>
#include <servprov.h>
#include <shldisp.h>
#include <taskschd.h>
constexpr UINT WM_TRAY = WM_APP + 4;
bool quitting = false;    // close for real, also when closing normally only hides the window
bool openMax = false;     // the hidden window has not been shown yet, and was maximized last time
bool testStartup = false;
UINT taskbarCreated = 0;
bool trayOn = false;

struct Bstr {
    BSTR s;
    Bstr(const wstring& t) : s(SysAllocStringLen(t.c_str(), (UINT)t.size())) {}
    ~Bstr() { SysFreeString(s); }
    Bstr(const Bstr&) = delete;
    operator BSTR() const { return s; }
};
void Quit() { quitting = true; PostMessageW(wnd, WM_CLOSE, 0, 0); }

// ---------- administrator ----------
bool Elevated() {
    static const bool on = [] {
        HANDLE t;
        TOKEN_ELEVATION e{};
        DWORD n = 0;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) return false;
        bool ok = GetTokenInformation(t, TokenElevation, &e, sizeof e, &n) && e.TokenIsElevated;
        CloseHandle(t);
        return ok;
    }();
    return on;
}
// Windows asks first; false when that was declined.
bool StartElevated(const wstring& args) {
    wstring all = args + keepArgs, dir = Parent(exePath);
    SHELLEXECUTEINFOW x{ sizeof x, SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI, wnd, L"runas", exePath.c_str(), all.c_str(), dir.c_str(), SW_SHOWNORMAL };
    return ShellExecuteExW(&x);
}
// A way to ask Explorer, which runs as the ordinary user, to open something.
Com<IShellDispatch2> ExplorerShell() {
    Com<IShellWindows> all; Com<IDispatch> desk, back, app; Com<IServiceProvider> sp; Com<IShellBrowser> br; Com<IShellView> view; Com<IShellFolderViewDual> dual2; Com<IShellDispatch2> sh;
    VARIANT where{}, none{};
    where.vt = VT_I4; where.lVal = CSIDL_DESKTOP;
    long h = 0;
    if (FAILED(CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&all))) || all->FindWindowSW(&where, &none, SWC_DESKTOP, &h, SWFO_NEEDDISPATCH, &desk) != S_OK || FAILED(desk.As(&sp)) ||
        FAILED(sp->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(&br))) || FAILED(br->QueryActiveShellView(&view)) || FAILED(view->GetItemObject(SVGIO_BACKGROUND, IID_PPV_ARGS(&back))) ||
        FAILED(back.As(&dual2)) || FAILED(dual2->get_Application(&app)) || FAILED(app.As(&sh))) return nullptr;
    return sh;
}
bool OpenThroughExplorer(const wchar_t* verb, const wstring& file, const wstring& args, const wstring& dir) {
    auto sh = ExplorerShell();
    if (!sh) return false;
    Bstr f(file), a(args), d(dir), v(verb ? verb : L"");
    auto var = [](const Bstr& b) { VARIANT x{}; if (SysStringLen(b)) { x.vt = VT_BSTR; x.bstrVal = b; } return x; };
    VARIANT show{};
    show.vt = VT_I4; show.lVal = SW_SHOWNORMAL;
    AllowSetForegroundWindow(ASFW_ANY);
    return SUCCEEDED(sh->ShellExecute(f, var(a), var(d), var(v), show));
}
// Opens a file, program or address with Windows. What Tandem opens doesn't inherit its administrator rights, unless Explorer isn't there to ask.
bool OpenOutside(const wchar_t* verb, const wstring& file, const wstring& args = L"", const wstring& dir = L"") {
    bool plain = !verb || !*verb || SameText(verb, L"open") || SameText(verb, L"edit");
    if (plain && Elevated() && OpenThroughExplorer(verb, file, args, dir)) return true;
    return (INT_PTR)ShellExecuteW(wnd, verb && *verb ? verb : nullptr, file.c_str(), args.empty() ? nullptr : args.c_str(), dir.empty() ? nullptr : dir.c_str(), SW_SHOWNORMAL) > 32;
}
// Everything's program holds the index; its service alone can't answer. True once the program has read its index.
bool EverythingReady() {
    HWND ev = FindWindowW(L"EVERYTHING_TASKBAR_NOTIFICATION", nullptr);
    DWORD_PTR loaded = 0;
    return ev && SendMessageTimeoutW(ev, WM_USER, 401, 0, SMTO_ABORTIFHUNG, 1000, &loaded) && loaded;
}
// Starts Everything in the background if it is installed and not running. False if there is nothing to wait for.
bool StartEverything() {
    if (FindWindowW(L"EVERYTHING_TASKBAR_NOTIFICATION", nullptr)) return true;
    wchar_t desk[64]{};
    GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, desk, sizeof desk, nullptr);
    if (!SameText(desk, L"Default")) return false;  // on the tests' hidden desktop it would run where nobody can reach it
    static ULONGLONG at = 0;
    if (at && GetTickCount64() - at < 60000) return true;
    for (auto dir : { L"%ProgramFiles%", L"%ProgramFiles(x86)%" }) if (wstring exe = Expand(wstring(dir) + L"\\Everything\\Everything.exe"); Exists(exe)) {
        if (!OpenOutside(nullptr, exe, L"-startup", Parent(exe))) return false;
        at = GetTickCount64();
        Toast(L"Starting Everything\u2026");
        return true;
    }
    return false;
}
// Windows starts these in its own folder whatever it is told, so the shell is asked to go to the right one.
void OpenAdminShell(const wstring& dir, const wstring& command) {
    int n = 0;
    LPWSTR* v = CommandLineToArgvW(command.c_str(), &n);
    if (!v || !n) { LocalFree(v); return; }
    wstring exe = v[0], args, name = Lower(Leaf(exe));
    for (int i = 1; i < n; i++) args += QuoteArg(v[i]) + L" ";
    LocalFree(v);
    if (name.size() > 4 && Ext(name) == L".exe") name.resize(name.size() - 4);
    if (dir.empty()) {}
    else if (name == L"cmd") args += L"/k pushd \"" + dir + L"\"";
    else if (name == L"powershell" || name == L"pwsh") {
        wstring q;
        for (wchar_t c : dir) { q += c; if (c == L'\'' || (c >= 0x2018 && c <= 0x201B)) q += c; }  // PowerShell takes curly quotes for straight ones
        args += L"-NoExit -Command " + QuoteArg(L"Set-Location -LiteralPath '" + q + L"'");
    }
    if (testMode) { Toast(L"As administrator: " + exe + L" " + args); return; }
    if (!OpenOutside(L"runas", exe, args, dir) && GetLastError() != ERROR_CANCELLED) Toast(L"Couldn't start " + exe);
}

// ---------- starting with Windows ----------
// An entry in the user's Run key or, to start as administrator without being asked, a task at sign-in: Windows doesn't start Run entries elevated.
constexpr const wchar_t *RUN_KEY = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", *START_NAME = L"Tandem";
wstring StartupArgs() { return L"--minimized" + keepArgs; }
wstring RunEntry() {
    wchar_t b[4096];
    DWORD n = sizeof b;
    return RegGetValueW(HKEY_CURRENT_USER, RUN_KEY, START_NAME, RRF_RT_REG_SZ, nullptr, b, &n) ? L"" : b;
}
HRESULT SetRunEntry(bool on) {
    wstring c = QuoteArg(exePath) + L" " + StartupArgs();
    LSTATUS e = on ? RegSetKeyValueW(HKEY_CURRENT_USER, RUN_KEY, START_NAME, REG_SZ, c.c_str(), (DWORD)(c.size() + 1) * 2) : RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN_KEY, START_NAME);
    return !on && e == ERROR_FILE_NOT_FOUND ? S_OK : HRESULT_FROM_WIN32(e);
}
Com<ITaskFolder> TaskRoot() {
    Com<ITaskService> s;
    Com<ITaskFolder> f;
    VARIANT none{};
    if (SUCCEEDED(CoCreateInstance(__uuidof(TaskScheduler), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&s))) && SUCCEEDED(s->Connect(none, none, none, none))) s->GetFolder(Bstr(L"\\"), &f);
    return f;
}
bool HasTask() { Com<ITaskFolder> f = TaskRoot(); Com<IRegisteredTask> t; return f && SUCCEEDED(f->GetTask(Bstr(START_NAME), &t)); }
wstring UserSid() {
    HANDLE t;
    BYTE b[256];
    DWORD n = 0;
    LPWSTR s = nullptr;
    wstring r;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) return r;
    if (GetTokenInformation(t, TokenUser, b, sizeof b, &n) && ConvertSidToStringSidW(((TOKEN_USER*)b)->User.Sid, &s)) { r = s; LocalFree(s); }
    CloseHandle(t);
    return r;
}
wstring TaskXml() {
    auto esc = [](const wstring& s) { wstring r; for (wchar_t c : s) r += c == L'&' ? L"&amp;" : c == L'<' ? L"&lt;" : c == L'>' ? L"&gt;" : wstring(1, c); return r; };
    wstring user = UserSid();
    return L"<?xml version=\"1.0\"?><Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">"
        L"<RegistrationInfo><Description>Starts Tandem as administrator when you sign in.</Description></RegistrationInfo>"
        L"<Triggers><LogonTrigger><Enabled>true</Enabled><UserId>" + user + L"</UserId></LogonTrigger></Triggers>"
        L"<Principals><Principal id=\"Author\"><UserId>" + user + L"</UserId><LogonType>InteractiveToken</LogonType><RunLevel>HighestAvailable</RunLevel></Principal></Principals>"
        L"<Settings><MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy><DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries><StopIfGoingOnBatteries>false</StopIfGoingOnBatteries><ExecutionTimeLimit>PT0S</ExecutionTimeLimit><Priority>4</Priority></Settings>"
        L"<Actions Context=\"Author\"><Exec><Command>" + esc(exePath) + L"</Command><Arguments>" + esc(StartupArgs()) + L"</Arguments></Exec></Actions></Task>";
}
HRESULT CreateTask(long flags = TASK_CREATE_OR_UPDATE) {
    Com<ITaskFolder> f = TaskRoot();
    Com<IRegisteredTask> t;
    VARIANT none{};
    return f ? f->RegisterTask(Bstr(START_NAME), Bstr(TaskXml()), flags, none, none, TASK_LOGON_INTERACTIVE_TOKEN, none, &t) : E_FAIL;
}
bool Startup() { return testMode ? testStartup : !RunEntry().empty() || HasTask(); }
HRESULT SetStartup(bool on, bool admin) {
    if (testMode) { testStartup = on; return S_OK; }
    if (on && admin && Elevated()) { HRESULT e = CreateTask(); return FAILED(e) ? e : SetRunEntry(false); }
    if (HRESULT e = SetRunEntry(on); FAILED(e)) return e;
    return HasTask() ? TaskRoot()->DeleteTask(Bstr(START_NAME), 0) : S_OK;
}
// Follows the program when it was moved and, as administrator, changes between the entry and the task to match the setting.
void RefreshStartup(bool admin) {
    std::thread([admin] {
        if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return;
        wstring was = RunEntry();
        if (Elevated() ? Startup() : !was.empty() && !SameText(was, QuoteArg(exePath) + L" " + StartupArgs())) { if (Elevated()) SetStartup(true, admin); else SetRunEntry(true); }
        CoUninitialize();
    }).detach();
}

// ---------- opening folders for Windows ----------
// Makes Tandem what opens folders and drives from the desktop, Explorer and other programs, and what Win+E starts. Only for this user.
// Pages such as the Control Panel stay with Explorer, and so does showing a file in its folder.
bool testFolders = false;
constexpr const wchar_t *DIR_VERBS[] = { L"Software\\Classes\\Directory\\shell", L"Software\\Classes\\Drive\\shell" },
    *WIN_E = L"Software\\Classes\\CLSID\\{52205fd8-5dfb-447d-801a-d0b52f2e83e1}\\shell\\opennewwindow";
wstring UserReg(const wstring& key, const wchar_t* name = nullptr) {
    wchar_t b[4096];
    DWORD n = sizeof b;
    return RegGetValueW(HKEY_CURRENT_USER, key.c_str(), name, RRF_RT_REG_SZ, nullptr, b, &n) ? L"" : b;
}
LSTATUS SetUserReg(const wstring& key, const wchar_t* name, const wstring& v) { return RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), name, REG_SZ, v.c_str(), (DWORD)(v.size() + 1) * 2); }
wstring FolderCommand() { return L"\"" + exePath + L"\" \"%1\\.\""; }  // the dot keeps the \ of "C:\" from escaping the quote
bool OurCommand(const wstring& key) { return Lower(UserReg(key + L"\\command")).find(L"\\tandem.exe\"") != wstring::npos; }
bool OpensFolders() {
    if (testMode) return testFolders;
    for (auto k : DIR_VERBS) if (!SameText(UserReg(k), L"open") || !OurCommand(wstring(k) + L"\\open")) return false;
    return true;
}
HRESULT SetOpensFolders(bool on) {
    if (testMode) { testFolders = on; return S_OK; }
    LSTATUS bad = 0;
    auto did = [&](LSTATUS e) { if (e && e != ERROR_FILE_NOT_FOUND && !bad) bad = e; };
    for (wstring k : DIR_VERBS) {
        wstring open = k + L"\\open";
        if (on) { did(SetUserReg(open + L"\\command", nullptr, FolderCommand())); did(SetUserReg(k, nullptr, L"open")); }
        else if (OurCommand(open)) { did(RegDeleteTreeW(HKEY_CURRENT_USER, open.c_str())); if (SameText(UserReg(k), L"open")) did(RegDeleteKeyValueW(HKEY_CURRENT_USER, k.c_str(), nullptr)); }
    }
    // Windows has a handler of its own for Win+E, which an empty DelegateExecute turns off.
    if (on) { wstring c = wstring(WIN_E) + L"\\command"; did(SetUserReg(c, nullptr, L"\"" + exePath + L"\"")); did(SetUserReg(c, L"DelegateExecute", L"")); }
    else if (OurCommand(WIN_E)) did(RegDeleteTreeW(HKEY_CURRENT_USER, WIN_E));
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return HRESULT_FROM_WIN32(bad);
}
// Follows the program when it was moved.
void RefreshFolders() { if (OpensFolders() && !SameText(UserReg(wstring(DIR_VERBS[0]) + L"\\open\\command"), FolderCommand())) SetOpensFolders(true); }

// ---------- tray icon ----------
NOTIFYICONDATAW TrayData(UINT flags) {
    NOTIFYICONDATAW d{ sizeof d, wnd, 1, flags, WM_TRAY };
    static HICON icon = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    d.hIcon = icon;
    wcscpy_s(d.szTip, L"Tandem");
    return d;
}
void AddTray() {
    auto d = TrayData(NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP);
    trayOn = Shell_NotifyIconW(NIM_ADD, &d);
    d.uVersion = NOTIFYICON_VERSION_4;
    if (trayOn) Shell_NotifyIconW(NIM_SETVERSION, &d);
}
void RemoveTray() { if (!trayOn) return; auto d = TrayData(0); Shell_NotifyIconW(NIM_DELETE, &d); trayOn = false; }
void StartTray() {
    taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    // Explorer, Everything and a second copy have fewer rights than an elevated Tandem, and Windows would drop their messages.
    if (Elevated()) for (UINT m : { taskbarCreated, WM_TRAY, (UINT)WM_COPYDATA }) ChangeWindowMessageFilterEx(wnd, m, MSGFLT_ALLOW, nullptr);
    AddTray();
}
void ShowMain() {
    if (!IsWindowVisible(wnd)) ShowWindow(wnd, openMax ? SW_SHOWMAXIMIZED : SW_SHOW);
    openMax = false;
    ShowFrames();
    if (IsIconic(wnd)) ShowWindow(wnd, SW_RESTORE);
    SetForegroundWindow(wnd);
}
bool ClosesToTray() { return (trayOn || testMode) && setJ[L"closeToTray"].b(true); }
void TrayHint() {
    if (!trayOn || setJ[L"trayHintShown"].b()) return;
    setJ.set(L"trayHintShown", J(true));
    auto d = TrayData(NIF_INFO);
    wcscpy_s(d.szInfoTitle, L"Tandem is still running");
    wcscpy_s(d.szInfo, L"Click its tray icon to open it, or right-click to quit. You can change this in Settings.");
    d.dwInfoFlags = NIIF_USER;
    Shell_NotifyIconW(NIM_MODIFY, &d);
}
void TrayEvent(LPARAM l) {
    UINT e = LOWORD(l);
    if (e == NIN_SELECT || e == NIN_KEYSELECT) ShowMain();
    if (e != WM_CONTEXTMENU) return;
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, 0, 1, L"Open Tandem");
    if (updateReady) AppendMenuW(m, 0, 2, L"Update and restart");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, 0, 3, L"Quit Tandem");
    SetMenuDefaultItem(m, 1, FALSE);
    POINT p;
    GetCursorPos(&p);
    SetForegroundWindow(wnd);  // or the menu stays open when you click elsewhere
    int c = TrackPopupMenu(m, TPM_NOANIMATION | TPM_RETURNCMD | TPM_NONOTIFY | TPM_BOTTOMALIGN, p.x, p.y, 0, wnd, nullptr);
    PostMessageW(wnd, WM_NULL, 0, 0);
    DestroyMenu(m);
    if (c == 1) ShowMain(); else if (c == 2) Restart(); else if (c == 3) Quit();
}

// ---------- the two settings that need more than remembering ----------
// Asks about programs still running in the console, and stops them. Those with windows of their own carry on without Tandem.
bool StopRuns() {
    wstring live;
    for (auto& r : runs) if (!r->done && r->how != How::App) live += L"\n" + r->title;
    if (!live.empty() && !testMode && MessageBoxW(wnd, (L"These are still running and will be stopped:\n" + live + L"\n\nClose anyway?").c_str(), L"Tandem", MB_OKCANCEL | MB_ICONWARNING) != IDOK) return false;
    for (auto& r : runs) if (!r->done && r->how != How::App) TerminateJobObject(r->job, 1);
    return true;
}
bool AdminOn() { return setJ[L"runAsAdmin"].b(); }
void SetAdmin(bool on) {
    if (on == AdminOn()) return;
    if (testMode) { setJ.set(L"runAsAdmin", J(on)); return; }
    if (on && !Elevated()) {
        if (!StopRuns()) return;
        if (!StartElevated(L" --after " + std::to_wstring(GetCurrentProcessId()))) { Toast(L"Not running as administrator: Windows' question was declined"); return; }
        setJ.set(L"runAsAdmin", J(true));
        Quit();  // saves the setting; the new copy waits for that
        return;
    }
    setJ.set(L"runAsAdmin", J(on));
    if (Startup()) if (HRESULT e = SetStartup(true, on); FAILED(e)) Toast(L"Couldn't change how Tandem starts with Windows: " + WinError(e));
    if (!on) Toast(L"Tandem stops running as administrator once you quit it and open it again");
}
