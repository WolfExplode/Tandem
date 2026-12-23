// Opens addons and scripts in the user's editor, at the right line where the editor can be told one. Included by main.cpp.
#pragma once
// How each editor is given a line. Others are just given the file.
wstring LineArgs(const wstring& exe, const wstring& file, int line) {
    wstring n = Lower(Leaf(exe)), at = std::to_wstring(line);
    if (n.size() > 4 && (Ext(n) == L".exe" || Ext(n) == L".cmd")) n.resize(n.size() - 4);
    if (line < 1) return QuoteArg(file);
    for (auto x : { L"code", L"code - insiders", L"vscodium", L"codium", L"cursor", L"windsurf" }) if (n == x) return L"-g " + QuoteArg(file + L":" + at);
    if (n == L"notepad++") return L"-n" + at + L" " + QuoteArg(file);
    for (auto x : { L"sublime_text", L"subl", L"zed" }) if (n == x) return QuoteArg(file + L":" + at);
    return QuoteArg(file);
}
// The program Windows opens .js files with, if it is an editor that takes a line; else one that is installed.
wstring FindEditor() {
    wchar_t b[MAX_PATH];
    DWORD n = MAX_PATH;
    if (SUCCEEDED(AssocQueryStringW(ASSOCF_NONE, ASSOCSTR_EXECUTABLE, L".js", L"open", b, &n)) && Exists(b) && LineArgs(b, L"x", 1) != L"x") return b;
    for (auto p : { L"%LOCALAPPDATA%\\Programs\\Microsoft VS Code\\Code.exe", L"%ProgramFiles%\\Microsoft VS Code\\Code.exe", L"%ProgramFiles%\\Notepad++\\notepad++.exe", L"%ProgramFiles(x86)%\\Notepad++\\notepad++.exe" })
        if (wstring f = Expand(p); Exists(f)) return f;
    return L"";
}
void EditAt(const CodeAt& s) {
    if (!Exists(s.file)) { Toast(L"Can't find " + s.file); return; }
    wstring exe = Expand(Trim(setJ[L"editor"].str())), args;
    if (exe.empty()) exe = FindEditor();
    else if (!Exists(exe)) {  // a command: {file} and {line} say where those go
        int n = 0;
        LPWSTR* v = CommandLineToArgvW(exe.c_str(), &n);
        bool placed = false;
        for (int i = 1; v && i < n; i++) {
            wstring x = v[i];
            for (auto& [k, to] : { std::pair<wstring, wstring>{ L"{line}", std::to_wstring(std::max(1, s.line)) }, std::pair<wstring, wstring>{ L"{file}", s.file } })
                if (size_t p = x.find(k); p != wstring::npos) { x.replace(p, k.size(), to); placed |= k == L"{file}"; }
            args += QuoteArg(x) + L" ";
        }
        exe = v && n ? FindProgram(v[0], L"") : L"";
        LocalFree(v);
        if (!placed) args += LineArgs(exe, s.file, s.line);
    }
    if (exe.empty()) { OpenFile(s.file); return; }
    if (args.empty()) args = LineArgs(exe, s.file, s.line);
    if (testMode) { Toast(L"Editor: " + exe + L" " + args); return; }
    if (!OpenOutside(nullptr, exe, args, Parent(s.file))) Toast(L"Couldn't start " + exe);
}
CodeAt AddonSpot(const wstring& name, int line) { return { Join(addonDir, name + L".js"), line }; }
// The first place in an addon that an error message names.
CodeAt ErrorSpot(const wstring& e) {
    CodeAt r;
    size_t first = wstring::npos;
    for (auto& n : AddonNames()) {
        const wstring k = n + L".js:";
        for (size_t p = e.find(k); p != wstring::npos; p = e.find(k, p + 1)) {
            if (p && e[p - 1] != L'(' && e[p - 1] != L' ') continue;
            int line = _wtoi(e.c_str() + p + k.size());
            if (!line) { if (p) continue; size_t q = e.find(L"(line "); if (r.file.empty()) r = AddonSpot(n, q == wstring::npos ? 0 : _wtoi(e.c_str() + q + 6)); continue; }
            if (p < first) { first = p; r = AddonSpot(n, line); }
            break;
        }
    }
    return r;
}
// The entries of something an addon made.
void EditEntries(Menu& k, const CodeAt& at, const wstring& script) {
    if (Exists(at.file)) { wstring n = Leaf(at.file); k.add(L"Edit \"" + n.substr(0, n.size() - 3) + L"\"", [at] { EditAt(at); }); }
    if (!script.empty()) k.add(L"Edit the script it runs", [s = Expand(script)] { EditAt({ s, 0 }); });
}
// The script in the command of a program button, such as "python C:\tools\thing.py {files}".
wstring ScriptIn(const wstring& command) {
    int n = 0;
    wstring r;
    LPWSTR* v = CommandLineToArgvW(command.c_str(), &n);
    for (int i = 0; v && i < n && r.empty(); i++) {
        wstring f = Expand(v[i]);
        for (auto x : { L".py", L".pyw", L".ps1", L".bat", L".cmd", L".js", L".vbs", L".ahk", L".sh" }) if (Lower(Ext(f)) == x && f.find(L'\\') != wstring::npos && Exists(f)) r = f;
    }
    LocalFree(v);
    return r;
}
