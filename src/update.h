// Notices when Tandem.exe has been replaced by a newer build, and starts that one in place of this one.
#pragma once
wstring exePath, keepArgs;  // what to start again, and with which --test and --data
ULONGLONG exeStamp = 0, exeSeen = 0;
bool updateReady = false, restarting = false;
bool extraWindow = false;  // opened from a tab; it saves no tabs or settings
wstring lastWindow;         // what the last new window was started with, for the tests
RECT updateR{};

ULONGLONG ExeStamp() {
    WIN32_FILE_ATTRIBUTE_DATA d;
    return GetFileAttributesExW(exePath.c_str(), GetFileExInfoStandard, &d) ? ((ULONGLONG)d.ftLastWriteTime.dwHighDateTime << 32 | d.ftLastWriteTime.dwLowDateTime) ^ d.nFileSizeLow : 0;
}
void NoteExe() {
    wchar_t b[MAX_PATH * 4]{};
    GetModuleFileNameW(nullptr, b, MAX_PATH * 4);
    exePath = b;
    exeStamp = ExeStamp();
}
void CheckUpdate() {  // every few seconds; the file has to stay the same between two looks, so a half-written one isn't offered
    ULONGLONG now = ExeStamp();
    bool ready = now && now != exeStamp && now == exeSeen;
    exeSeen = now;
    if (ready == updateReady) return;
    updateReady = ready;
    if (ready && !BarsH()) Toast(L"A new version of Tandem is ready. Ctrl+K, then \"Restart\", starts it.");  // no toolbar to show the button on
    InvalidateRect(wnd, nullptr, FALSE);
}
void Restart() { restarting = true; PostMessageW(wnd, WM_CLOSE, 0, 0); }
bool Start(const wstring& args) {
    wstring cmd = QuoteArg(exePath) + args + keepArgs;
    STARTUPINFOW si{ sizeof si };
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exePath.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, Parent(exePath).c_str(), &si, &pi)) return false;
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}
bool OpenWindow(const J& tabs) {
    lastWindow = L" --window " + QuoteArg(Dump(tabs));
    return testMode || Start(lastWindow);
}
bool StartAgain() {
    wstring args = L" --after " + std::to_wstring(GetCurrentProcessId());
    if (extraWindow) { J ts = J::Array(); for (auto& p : P) if (dual || &p == &A()) for (auto& t : p.tabs) ts.push(TabJ(*t)); args += L" --window " + QuoteArg(Dump(ts)); }
    return Start(args);
}
void WaitForOld(DWORD pid) { if (HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid)) { WaitForSingleObject(h, 15000); CloseHandle(h); } }

