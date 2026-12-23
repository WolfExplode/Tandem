// Running a program unseen for an addon, with exact output, and watching folders for changes. Included by main.cpp.
#pragma once
struct QuietRun { wstring err, text, errText; DWORD code = 0; bool cut = false; };
// "bytes" gives each byte as one character, and takes the input the same way, so that nothing is lost in files that aren't UTF-8.
QuietRun RunQuiet(const vector<wstring>& args, const wstring& cwd, const J& env, const wstring& input, bool bytes, const wstring& saveTo) {
    QuietRun q;
    if (args.empty() || args[0].empty()) { q.err = L"No program given"; return q; }
    wstring exe = FindProgram(Expand(args[0]), cwd), x = Ext(exe), cmd = QuoteArg(exe), block;
    if (x == L".bat" || x == L".cmd") { q.err = L"This can't run a batch file"; return q; }
    for (size_t i = 1; i < args.size(); i++) cmd += L" " + QuoteArg(args[i]);
    if (cmd.size() > 32000) { q.err = L"The command line is too long"; return q; }
    std::map<wstring, wstring, std::function<bool(const wstring&, const wstring&)>> all([](const wstring& a, const wstring& b) { return StrCmpIW(a.c_str(), b.c_str()) < 0; });
    wchar_t* es = GetEnvironmentStringsW();
    for (wchar_t* p = es; *p; p += wcslen(p) + 1) { wstring s = p; size_t k = s.find(L'=', 1); if (k != wstring::npos) all[s.substr(0, k)] = s.substr(k + 1); }
    FreeEnvironmentStringsW(es);
    all[L"NO_COLOR"] = L"1";
    for (auto& e : env.o) all[e.first] = e.second.str();
    for (auto& e : all) { block += e.first + L"=" + e.second; block += L'\0'; }
    block += L'\0';
    SECURITY_ATTRIBUTES sa{ sizeof sa, nullptr, TRUE };
    HANDLE in[2]{}, out[2]{}, er[2]{};
    HANDLE file = saveTo.empty() ? nullptr : CreateFileW(LongPath(saveTo).c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) { q.err = L"Couldn't write " + saveTo; return q; }
    if (!CreatePipe(&in[0], &in[1], &sa, 0) || !CreatePipe(&out[0], &out[1], &sa, 1 << 16) || !CreatePipe(&er[0], &er[1], &sa, 0)) { q.err = WinError(GetLastError()); return q; }
    for (HANDLE h : { in[1], out[0], er[0] }) SetHandleInformation(h, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof si;
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput = in[0]; si.StartupInfo.hStdOutput = file ? file : out[1]; si.StartupInfo.hStdError = er[1];
    // Only these are passed on. Otherwise two programs started at once would hold each other's pipes open.
    HANDLE pass[3]{ in[0], si.StartupInfo.hStdOutput, er[1] };
    SIZE_T n = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &n);
    vector<char> attr(n);
    si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)attr.data();
    InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &n);
    UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, pass, sizeof pass, nullptr, nullptr);
    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT, block.data(), cwd.empty() ? nullptr : cwd.c_str(), &si.StartupInfo, &pi);
    if (!ok) q.err = L"Couldn't start " + Leaf(exe) + L": " + WinError(GetLastError());
    DeleteProcThreadAttributeList(si.lpAttributeList);
    for (HANDLE h : { in[0], out[1], er[1], file }) if (h) CloseHandle(h);
    if (ok) {
        string a, b, give;
        if (bytes) for (wchar_t c : input) give += (char)c; else give = U8(input);
        auto drain = [&q](HANDLE h, string& to, size_t most) {
            char buf[65536];
            for (DWORD got; ReadFile(h, buf, sizeof buf, &got, nullptr) && got;) if (to.size() < most) to.append(buf, got); else q.cut = true;
        };
        std::thread t1([&] { for (size_t i = 0; i < give.size();) { DWORD put = 0; if (!WriteFile(in[1], give.data() + i, (DWORD)std::min<size_t>(give.size() - i, 1 << 16), &put, nullptr)) break; i += put; } CloseHandle(in[1]); in[1] = nullptr; });
        std::thread t2([&] { char buf[4096]; for (DWORD got; ReadFile(er[0], buf, sizeof buf, &got, nullptr) && got;) if (b.size() < 1 << 20) b.append(buf, got); });
        drain(out[0], a, 24 << 20);
        WaitForSingleObject(pi.hProcess, INFINITE);
        t1.join(); t2.join();
        GetExitCodeProcess(pi.hProcess, &q.code);
        CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
        if (bytes) { q.text.reserve(a.size()); for (unsigned char c : a) q.text += (wchar_t)c; } else q.text = W(a);
        q.errText = W(b);
    }
    for (HANDLE h : { in[1], out[0], er[0] }) if (h) CloseHandle(h);
    return q;
}

// Folders an addon keeps an eye on, with everything in them.
struct FolderWatch {
    wstring owner, path;
    int cb = 0;
    HANDLE change = nullptr, wait = nullptr;
    std::atomic<bool> told{ false }, gone{ false };
    ~FolderWatch() { if (wait) UnregisterWaitEx(wait, INVALID_HANDLE_VALUE); if (change) FindCloseChangeNotification(change); }
};
vector<std::shared_ptr<FolderWatch>> watches;
void CALLBACK OnWatched(void* ctx, BOOLEAN) {
    auto* f = (FolderWatch*)ctx;
    FindNextChangeNotification(f->change);
    if (f->gone || f->told.exchange(true)) return;
    PostUI([f] {
        for (auto& w : watches) if (w.get() == f) std::thread([w] {  // changes come in bursts, so wait a little and tell once
            Sleep(300);
            PostUI([w] { w->told = false; if (js && !w->gone) js->Call(w->cb, J::Array().push(w->path)); });
        }).detach();
    });
}
void WatchFolders(const wstring& owner, const vector<wstring>& paths, int cb) {
    std::erase_if(watches, [&](auto& w) { bool off = w->owner == owner && std::find(paths.begin(), paths.end(), w->path) == paths.end(); if (off) w->gone = true; return off; });
    for (auto& p : paths) {
        if (std::any_of(watches.begin(), watches.end(), [&](auto& w) { return w->owner == owner && w->path == p; })) continue;
        auto w = std::make_shared<FolderWatch>();
        w->owner = owner; w->path = p; w->cb = cb;
        w->change = FindFirstChangeNotificationW(LongPath(p).c_str(), TRUE, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE);
        if (w->change == INVALID_HANDLE_VALUE) { w->change = nullptr; continue; }
        watches.push_back(w);
        RegisterWaitForSingleObject(&w->wait, w->change, OnWatched, w.get(), INFINITE, WT_EXECUTEDEFAULT);
    }
}
