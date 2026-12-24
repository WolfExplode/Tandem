// The console: where programs started from Tandem run, each in a tab of the bottom panel with a view of its own. Included by main.cpp.
#pragma once

int conW = 7, conH = 15;  // size of a character

bool ConLive(const Run& r) { return !r.done && r.in; }
TermPos ConFrom(const Run& r) { return std::min(r.cv.a, r.cv.b); }
TermPos ConTo(const Run& r) { return std::max(r.cv.a, r.cv.b); }
// How many characters fit, worked out from the window around it so that it is right before the console has been opened.
SIZE ConSize(HWND frame = nullptr) {
    RECT r;
    GetClientRect(frame ? frame : wnd, &r);
    return { std::clamp<LONG>((r.right - S(12) - GetSystemMetricsForDpi(SM_CXVSCROLL, dpi)) / conW, 20, 500), std::clamp<LONG>(((frame ? r.bottom : DockHeight(r.bottom, dockH)) - S(DOCK_BAR + 6)) / conH, 2, 200) };
}
int ConPage(const Run& r) { RECT c; GetClientRect(r.cv.h, &c); return std::max(1, (int)(c.bottom - S(6)) / conH); }
int64_t ConTop(const Run& r) {
    auto& t = *r.term;
    int64_t last = std::max(t.first(), t.end() - ConPage(r));
    return r.cv.follow ? last : std::clamp(r.cv.top, t.first(), last);
}
void ConSync(const Run& r) {  // after anything that changes what there is to see
    if (!r.cv.h) return;
    auto& t = *r.term;
    SCROLLINFO s{ sizeof s, SIF_RANGE | SIF_PAGE | SIF_POS };
    s.nMax = (int)std::max<int64_t>(0, t.end() - t.first() - 1); s.nPage = ConPage(r); s.nPos = (int)(ConTop(r) - t.first());
    SetScrollInfo(r.cv.h, SB_VERT, &s, TRUE);
    InvalidateRect(r.cv.h, nullptr, FALSE);
}
void ConScroll(Run& r, int64_t to) {
    r.cv.top = to;
    r.cv.follow = to >= r.term->end() - ConPage(r);
    ConSync(r);
}
void ConFit(Run& r) {  // tells the program how much room it has
    if (!r.term || (r.cv.frame && IsIconic(r.cv.frame))) return;
    SIZE z = ConSize(r.cv.frame);
    auto& t = *r.term;
    int rows = t.raw ? 1 : z.cy;
    if (t.cols != z.cx || t.rows != rows) {
        t.resize(z.cx, rows);
        r.cv.a = r.cv.b = {};
        std::lock_guard l(r.ptyMx);
        if (r.pty) ResizePseudoConsole(r.pty, { (SHORT)z.cx, (SHORT)z.cy });
    }
    ConSync(r);
}
wstring RunLabel(const Run& r) { return r.title + (!r.done ? r.stopped ? L"  \u2022 stopping" : L"  \u2022 running" : r.stopped ? L"  \u2022 stopped" : r.code ? L"  \u2022 failed (" + std::to_wstring((int)r.code) + L")" : L"  \u2022 done"); }
void RunChanged(const Run& r) {  // whether it is running, which the bar or its own window says
    InvalidateRect(wnd, &dockBar, FALSE);
    if (r.cv.frame) { SetWindowTextW(r.cv.frame, RunLabel(r).c_str()); InvalidateRect(r.cv.frame, nullptr, FALSE); }
}
// The program the console shows, out of those in the panel.
void SetShown(std::shared_ptr<Run> r) {
    bool keys = GetFocus() == ConWnd();
    shown = r;
    Layout();
    if (r) ConFit(*r);
    if (keys) SetFocus(ConWnd());
}
std::shared_ptr<Run> NextRun(const std::shared_ptr<Run>& r) {  // the one beside it on the bar
    std::shared_ptr<Run> n;
    size_t at = std::find(runs.begin(), runs.end(), r) - runs.begin();
    for (size_t i = 0; i < runs.size(); i++) if (i != at && runs[i]->term && !runs[i]->cv.frame && (!n || i <= at + 1)) n = runs[i];
    return n;
}
void ShowRun(std::shared_ptr<Run> r) {
    if (r->cv.frame) { RaiseFrame(r->cv.frame); return; }
    SetShown(r);
    ShowDock(nullptr);
    ConFit(*r);
}
// Ctrl+C first, so that a program can finish its file. It is ended if it is still there a little later, or if asked again.
void StopRun(std::shared_ptr<Run> r) {
    if (!r || r->done) return;
    if (r->in && !r->stopped) {
        TypeInto(r, L"\x03");
        std::thread([r] { if (WaitForSingleObject(r->proc, 3000) == WAIT_TIMEOUT) TerminateJobObject(r->job, 1); }).detach();
    } else TerminateJobObject(r->job, 1);
    r->stopped = true;
    RunChanged(*r);
}
void DropRun(std::shared_ptr<Run> r) {
    if (std::find(runs.begin(), runs.end(), r) == runs.end()) return;
    if (r == shown) SetShown(NextRun(r));
    if (r->cv.h) DestroyWindow(std::exchange(r->cv.h, nullptr));
    DropFrame(r->cv);
    std::erase(runs, r);
    InvalidateRect(wnd, &dockBar, FALSE);
}
void CloseRun(std::shared_ptr<Run> r) {
    if (!r->done && r->how != How::App) { StopRun(r); return; }  // a program with a window of its own just leaves the list
    DropRun(r);
}
bool Finished(const std::shared_ptr<Run>& r) { return r->done && !r->cv.frame; }  // and in the panel
bool AnyFinished() { return std::any_of(runs.begin(), runs.end(), [](auto& r) { return Finished(r) && r->term; }); }
void CloseFinished() { for (auto& r : vector<std::shared_ptr<Run>>(runs)) if (Finished(r)) DropRun(r); }
void PullLog(std::shared_ptr<Run> r) {
    wstring in;
    { std::lock_guard l(r->mx); in.swap(r->incoming); r->posted = false; }
    if (in.empty()) return;
    if (auto f = r->listen; f && f(in)) r->listen = nullptr;
    if (!r->term) {
        AppendLog(r->log, r->line, in);
        if (r->log.size() > 8000000) { size_t c = r->log.find(L'\n', 4000000); c = c == wstring::npos ? 4000000 : c + 1; r->log.erase(0, c); r->line = r->line > c ? r->line - c : 0; }
        return;
    }
    r->term->write(in);
    if (!r->term->reply.empty()) TypeInto(r, std::exchange(r->term->reply, L""));
    if (r->quiet && !Trim(in).empty()) {
        r->quiet = false;
        if (!DockUp() || (!front && (!shown || shown->done))) ShowRun(r);  // don't push aside a tool, or something that is still going
    }
    if (r->cv.b.line && ConTo(*r).line >= r->term->end()) r->cv.a = r->cv.b = {};
    ConSync(*r);
}
HWND MakeConView() { return CreateWindowExW(0, L"TandemConsole", L"", WS_CHILD | WS_VSCROLL, 0, 0, 10, 10, wnd, nullptr, hInst, nullptr); }
void Themed(HWND h, const wchar_t* dark);
// Starts a program with its output in the console. "then" runs when it ends.
std::shared_ptr<Run> Launch(RunOpts o, wstring& err, std::function<void(std::shared_ptr<Run>)> then = nullptr, DWORD* code = nullptr) {
    SIZE z = ConSize();
    o.cols = z.cx; o.rows = z.cy;
    if (o.cwd.empty()) o.cwd = A().t().path;
    if (o.title.empty() && !o.args.empty()) o.title = Leaf(o.args[0]);
    o.env.push_back({ L"TANDEM_PATH", A().t().path });
    o.env.push_back({ L"TANDEM_OTHER", P[1 - act].t().path });
    auto r = StartProgram(o, err, PullLog, [then](std::shared_ptr<Run> r) {
        PullLog(r);
        if (r->term) {
            r->term->finish();
            if (r->quiet && r->code && !r->stopped) Toast(r->title + L" ended with code " + std::to_wstring((int)r->code));
            ConSync(*r);
        }
        InvalidateRect(wnd, nullptr, FALSE);
        RunChanged(*r);
        if (then) then(r);
        if (r->cv.leaving) CloseRun(r);
    }, code);
    if (!r || r->done) return r;
    r->id = nextRun++;
    if (r->term) { r->cv.h = MakeConView(); Themed(r->cv.h, L"DarkMode_Explorer"); }
    runs.push_back(r);
    if (runs.size() > 30) for (auto& o : vector<std::shared_ptr<Run>>(runs)) if (Finished(o) && o != shown) { DropRun(o); break; }
    if (r->term && !r->quiet) ShowRun(r);
    InvalidateRect(wnd, nullptr, FALSE);
    return r;
}
// Windows warns before it runs something from the internet or another PC. Leave those to Windows.
bool FromOutside(const wstring& p) {
    string s;
    if (p.rfind(L"\\\\", 0) == 0) return true;
    if (!ReadAll(p + L":Zone.Identifier", s)) return false;
    size_t i = s.find("ZoneId=");
    return i != string::npos && atoi(s.c_str() + i + 7) >= 3;
}
bool RunsInConsole(const wstring& exe) { wstring x = Ext(exe); return x == L".bat" || x == L".cmd" || (x == L".exe" && Subsystem(exe) == IMAGE_SUBSYSTEM_WINDOWS_CUI); }
// The command Windows would open this file with, if that is a console program: a script with its interpreter, or the program itself.
bool ConsoleCommand(const wstring& file, vector<wstring>& args) {
    wstring x = Ext(file);
    if (x == L".exe" || x == L".bat" || x == L".cmd") { args = { file }; return RunsInConsole(file); }
    if (x.empty()) return false;
    wchar_t exe[2048], cmd[4096];
    DWORD n = 2048, m = 4096;
    if (FAILED(AssocQueryStringW(ASSOCF_NOTRUNCATE, ASSOCSTR_EXECUTABLE, x.c_str(), nullptr, exe, &n)) || FAILED(AssocQueryStringW(ASSOCF_NOTRUNCATE, ASSOCSTR_COMMAND, x.c_str(), nullptr, cmd, &m))) return false;
    if (Ext(exe) != L".exe" || SameText(Leaf(exe), L"cmd.exe") || !RunsInConsole(exe)) return false;
    wstring c = Trim(cmd), rest;
    if (c[0] == L'"') { size_t e = c.find(L'"', 1); if (e == wstring::npos) return false; rest = c.substr(e + 1); }
    else if (c.size() >= wcslen(exe) && SameText(c.substr(0, wcslen(exe)), exe)) rest = c.substr(wcslen(exe));
    else { size_t e = c.find(L' '); rest = e == wstring::npos ? L"" : c.substr(e); }
    args = { exe };
    int k = 0;
    LPWSTR* v = CommandLineToArgvW((L"x " + rest).c_str(), &k);
    bool named = false, ok = v != nullptr;
    for (int i = 1; ok && i < k; i++) {
        wstring a = v[i];
        if (a == L"%*") continue;
        if (a.size() == 2 && a[0] == L'%' && wcschr(L"1LlVv", a[1])) { args.push_back(file); named = true; }
        else if (a.find(L'%') != wstring::npos) ok = false;
        else args.push_back(a);
    }
    if (v) LocalFree(v);
    return ok && named;
}
// True if it now runs in the console, or can't be started at all. Otherwise Windows should open it.
bool OpenInConsole(const wstring& file, const vector<wstring>& more, const wstring& cwd) {
    vector<wstring> args;
    if (!setJ[L"console"].b(true) || FromOutside(file) || !ConsoleCommand(file, args)) return false;
    args.insert(args.end(), more.begin(), more.end());
    RunOpts o;
    o.args = args; o.cwd = cwd; o.title = Leaf(file);
    wstring err;
    DWORD code = 0;
    if (Launch(o, err, nullptr, &code)) return true;
    if (code) return false;  // it may need an administrator, say, which Windows asks about
    Toast(err);
    return true;
}
wstring ShellCommand() { return setJ[L"shell"].str(L"powershell.exe -NoLogo"); }
wstring ShellTitle() {  // what menus call the usual shell
    int n = 0;
    LPWSTR* v = CommandLineToArgvW(ShellCommand().c_str(), &n);
    wstring s = v && n ? Lower(Leaf(v[0])) : L"";
    LocalFree(v);
    if (s.size() > 4 && Ext(s) == L".exe") s.resize(s.size() - 4);
    return s == L"powershell" || s == L"pwsh" ? L"PowerShell" : s == L"cmd" ? L"Command Prompt" : s;
}
bool testCtrl = false;
bool CtrlHeld() { return testCtrl || GetKeyState(VK_CONTROL) < 0; }
void OpenAdminShell(const wstring& dir, const wstring& command);
// In the console, or as administrator in a window of its own: Windows keeps those apart from programs with fewer rights.
void OpenShell(const wstring& dir = L"", const wstring& with = L"", bool admin = false) {
    wstring sh = with.empty() ? ShellCommand() : with, err;
    if (admin && !Elevated()) { OpenAdminShell(dir.empty() ? A().t().path : dir, sh); return; }
    RunOpts o;
    o.cwd = dir;
    int n = 0;
    if (LPWSTR* v = CommandLineToArgvW(sh.c_str(), &n)) { o.args.assign(v, v + n); LocalFree(v); }
    if (!o.args.empty()) o.title = Leaf(o.args[0]);
    if (o.title.size() > 4 && Ext(o.title) == L".exe") o.title.resize(o.title.size() - 4);
    auto r = Launch(o, err);
    if (!r) { Toast(err); return; }
    if (r == shown) SetFocus(r->cv.h);
}

// ---------- drawing ----------
COLORREF ConColor(int c, bool back) {
    static constexpr COLORREF dark[16]{ RGB(110, 117, 128), RGB(224, 108, 108), RGB(125, 187, 106), RGB(217, 180, 91), RGB(91, 157, 240), RGB(197, 139, 224), RGB(77, 184, 168), RGB(206, 211, 218), RGB(146, 153, 163), RGB(255, 138, 138), RGB(155, 219, 134), RGB(242, 210, 122), RGB(130, 184, 255), RGB(221, 170, 245), RGB(116, 214, 199), RGB(255, 255, 255) };
    static constexpr COLORREF pale[16]{ RGB(28, 31, 36), RGB(179, 38, 30), RGB(46, 125, 50), RGB(138, 97, 0), RGB(31, 95, 191), RGB(142, 63, 176), RGB(0, 121, 107), RGB(80, 87, 97), RGB(98, 105, 115), RGB(201, 58, 48), RGB(47, 133, 53), RGB(150, 104, 0), RGB(47, 111, 208), RGB(160, 79, 196), RGB(0, 130, 116), RGB(28, 31, 36) };
    if (c == TermStyle::None || (back && !c)) return back ? C::field : C::text;
    if (c >= TermStyle::Rgb) return RGB(c >> 16 & 255, c >> 8 & 255, c & 255);
    if (c >= 232) { int g = 8 + (c - 232) * 10; return RGB(g, g, g); }
    if (c >= 16) { c -= 16; auto k = [](int v) { return v ? 55 + v * 40 : 0; }; return RGB(k(c / 36), k(c / 6 % 6), k(c % 6)); }
    if (back && (c == 7 || c == 15)) return RGB(205, 210, 216);
    return back ? Mix(C::field, light ? pale[c] : dark[c], .55) : light ? pale[c] : dark[c];
}
void PaintConsole(HDC dc, RECT rc, const Run* r) {
    Fill(dc, rc, C::field);
    if (!r) { Text(dc, L"Programs and scripts you start from Tandem show their output here.", { S(12), S(8), rc.right, S(32) }, fUi, C::dim); return; }
    auto& t = *r->term;
    int64_t at = ConTop(*r);
    TermPos from = ConFrom(*r), to = ConTo(*r);
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ old = SelectObject(dc, fMono);
    wstring s;
    vector<int> dx;
    for (int row = 0; row <= ConPage(*r); row++) {
        int64_t n = at + row;
        if (n >= t.end()) break;
        auto& c = t.line(n).c;
        int y = S(4) + row * conH, len = (int)c.size();
        auto picked = [&](int i) { TermPos p{ n, i }; return p >= from && p < to; };
        for (int i = 0; i < len;) {
            int e = i + 1;
            bool sel = picked(i);
            while (e < len && c[e].style == c[i].style && picked(e) == sel) e++;
            TermStyle k = t.styles[c[i].style];
            COLORREF fg = k.fg == 0 && k.bg > 0 ? RGB(16, 18, 22) : ConColor(k.fg, false), bg = ConColor(k.bg, true);
            if (k.flags & TermStyle::Swap) std::swap(fg, bg);
            if (k.flags & TermStyle::Dim) fg = Mix(fg, bg, .4);
            if (k.flags & TermStyle::Hide) fg = bg;
            if (sel) { bg = C::sel; if (k.flags & TermStyle::Swap) fg = C::text; }
            RECT q{ S(6) + i * conW, y, S(6) + e * conW, y + conH };
            if (bg != C::field) Fill(dc, q, bg);
            s.clear(); dx.clear();
            for (int j = i; j < e; j++) {
                if (c[j].wide == 2) continue;
                AddChar(s, c[j].c);
                dx.push_back(c[j].wide ? conW * 2 : conW);
                if (c[j].c > 0xFFFF) dx.push_back(0);
            }
            SetTextColor(dc, fg);
            SelectObject(dc, k.flags & TermStyle::Bold ? fMonoBold : fMono);
            ExtTextOutW(dc, q.left, y, 0, nullptr, s.c_str(), (UINT)s.size(), dx.data());
            if (k.flags & TermStyle::Under) Fill(dc, { q.left, q.bottom - S(1), q.right, q.bottom }, fg);
            if (k.flags & TermStyle::Strike) Fill(dc, { q.left, y + conH / 2, q.right, y + conH / 2 + S(1) }, fg);
            i = e;
        }
        if (n >= from.line && n < to.line && len < 1) Fill(dc, { S(6), y, S(6) + conW / 2, y + conH }, C::sel);
        if (ConLive(*r) && t.cursor && n == t.cursorLine()) {
            RECT q{ S(6) + t.x * conW, y, S(6) + (t.x + 1) * conW, y + conH };
            if (GetFocus() == r->cv.h) { InvertRect(dc, &q); } else { HBRUSH b = CreateSolidBrush(C::dim); FrameRect(dc, &q, b); DeleteObject(b); }
        }
    }
    SelectObject(dc, old);
}
wstring RunTime(const Run& r) {
    ULONGLONG s = ((r.done ? r.t1 : GetTickCount64()) - r.t0) / 100;
    wchar_t b[40];
    if (s < 600) swprintf_s(b, L"%llu.%llu s", s / 10, s % 10); else swprintf_s(b, L"%llu:%02llu:%02llu", s / 36000, s / 600 % 60, s / 10 % 60);
    return b;
}
void ConMenu(POINT at, std::shared_ptr<Run> r);
void DockMenu(POINT q);
void ToolMenu(int id, POINT q);
void FocusTool() { SetFocus(!front ? ConWnd() : GetNextDlgTabItem(front->h, nullptr, FALSE)); }
void PaintDockBar(HDC dc, const std::function<bool(const RECT&)>& isHot) {
    Fill(dc, dockBar, C::bar);
    Fill(dc, { dockBar.left, dockBar.top, dockBar.right, dockBar.top + S(1) }, C::line);
    int ex = dockBar.right - S(4);
    auto word = [&](const wstring& s, const wstring& tip, COLORREF c, std::function<void(bool)> f) {
        int w = TextW(dc, s, fSmall) + S(18);
        ex -= w;
        RECT q{ ex, dockBar.top + S(3), ex + w, dockBar.bottom - S(2) };
        if (isHot(q)) Fill(dc, q, C::hot);
        Text(dc, s, q, fSmall, c, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        AddZone(q, tip, f, DockMenu);
    };
    word(L"Hide", L"Ctrl+J opens it again. Tools stay open and programs keep running", C::dim, [](bool) { HideDock(); });
    if (!front && shown && !shown->done) word(shown->stopped && shown->in ? L"Stop now" : L"Stop", shown->stopped ? L"End it without waiting" : shown->in ? L"Presses Ctrl+C, and ends the program if it is still there after 3 seconds" : L"Ends the program", C::warn, [](bool) { StopRun(shown); });
    if (AnyFinished()) word(L"Close finished", L"", C::dim, [](bool) { CloseFinished(); });
    word(ShellTitle(), L"Opens in this folder. Ctrl+click for administrator", C::dim, [](bool ctrl) { OpenShell(L"", L"", ctrl); });
    int ox = dockBar.left + S(6);
    auto chip = [&](const wstring& s, int w, bool on, COLORREF ink) {
        RECT q{ ox, dockBar.top + S(4), ox + w, dockBar.bottom - S(3) }, x{ q.right - S(20), q.top, q.right, q.bottom };
        Round(dc, q, S(4), on ? C::sel : isHot(q) ? C::hot : C::bar);
        Text(dc, s, { q.left + S(8), q.top, x.left, q.bottom }, fSmall, ink);
        if (isHot(x)) Round(dc, x, S(4), C::hot);
        Text(dc, L"\uE711", x, fTiny, C::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        ox += w + S(4);
        return std::pair{ q, x };
    };
    for (auto& t : tools) {
        if (t->frame) continue;
        int left = ex - ox - S(4), w = std::min({ TextW(dc, t->title, fSmall) + S(34), S(240), left });
        if (left < S(50)) break;
        auto [q, x] = chip(t->title, w, t.get() == front, t.get() == front ? C::text : C::dim);
        AddZone(q, t->status, [id = t->id](bool) { if (auto* t = ToolById(id)) { ShowDock(t); FocusTool(); } }, [id = t->id](POINT q) { ToolMenu(id, q); }, [id = t->id] { CloseTool(id); });
        zones.back().pull = [id = t->id](POINT p) { if (auto* t = ToolById(id)) Undock({ t }, &p); };
        AddZone(x, L"Close", [id = t->id](bool) { CloseTool(id); }, [id = t->id](POINT q) { ToolMenu(id, q); });
    }
    // The newest programs that fit, plus the one on show.
    struct Chip { std::shared_ptr<Run> r; wstring s; int w; };
    vector<Chip> chips;
    int room = ex - ox - S(6);
    for (size_t i = runs.size(); i-- > 0;) {
        auto r = runs[i];
        if (!r->term || r->cv.frame) continue;
        wstring s = RunLabel(*r);
        int w = std::min(TextW(dc, s, fSmall) + S(34), S(240));
        if (room < w + S(4)) { if (r != shown) continue; while (!chips.empty() && room < w + S(4)) { room += chips.back().w + S(4); chips.pop_back(); } }
        room -= w + S(4);
        chips.push_back({ r, s, w });
    }
    for (auto c = chips.rbegin(); c != chips.rend(); ++c) {
        auto r = c->r;
        auto [q, x] = chip(c->s, c->w, r == shown && !front, r->done && r->code && !r->stopped ? C::warn : r->done ? C::dim : C::accent);
        AddZone(q, r->command.substr(0, 600) + (r->cwd.empty() ? L"" : L"\nin " + r->cwd) + L"\n" + RunTime(*r), [r](bool) { ShowRun(r); SetFocus(r->cv.h); }, [r](POINT p) { ShowRun(r); ConMenu(p, r); }, [r] { CloseRun(r); });
        zones.back().pull = [r](POINT p) { Undock({ nullptr, r }, &p); };
        AddZone(x, r->done || r->how == How::App ? L"Close" : L"Stop", [r](bool) { CloseRun(r); }, [r](POINT p) { ShowRun(r); ConMenu(p, r); });
    }
}

// ---------- typing and the mouse ----------
void SetClip(const wstring& s) {
    if (!OpenClipboard(wnd)) return;
    EmptyClipboard();
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (s.size() + 1) * 2);
    memcpy(GlobalLock(h), s.c_str(), (s.size() + 1) * 2);
    GlobalUnlock(h);
    SetClipboardData(CF_UNICODETEXT, h);
    CloseClipboard();
}
void ConSend(const std::shared_ptr<Run>& r, const wstring& s) { if (!ConLive(*r)) return; TypeInto(r, s); r->cv.a = r->cv.b = {}; r->cv.follow = true; ConSync(*r); }
void ConCopy(Run& r) { if (r.cv.a != r.cv.b) { SetClip(r.term->text(ConFrom(r), ConTo(r))); r.cv.a = r.cv.b = {}; ConSync(r); } }
void ConPaste(const std::shared_ptr<Run>& to) {
    wstring s, r;
    if (!ConLive(*to) || !OpenClipboard(wnd)) return;
    s = ClipText();
    CloseClipboard();
    for (size_t i = 0; i < s.size(); i++) if (s[i] == L'\n') { if (!i || s[i - 1] != L'\r') r += L'\r'; } else if (s[i] == L'\r' || s[i] == L'\t' || s[i] >= 32) r += s[i];
    if (to->term->bracket) r = L"\x1b[200~" + r + L"\x1b[201~";
    ConSend(to, r);
}
void ConAll(Run& r) { r.cv.a = { r.term->first(), 0 }; r.cv.b = { r.term->end(), 0 }; ConSync(r); }
void ConMenu(POINT at, std::shared_ptr<Run> r) {
    if (!r) { DockMenu(at); return; }
    HMENU m = CreatePopupMenu();
    auto add = [&](int id, const wchar_t* s, bool on = true) { AppendMenuW(m, on ? 0 : MF_GRAYED, id, s); };
    bool out = r->cv.frame;
    add(1, L"Copy\tCtrl+C", r->cv.a != r->cv.b); add(2, L"Copy everything"); add(3, L"Copy the command"); add(4, L"Paste\tCtrl+V", ConLive(*r)); add(5, L"Select all");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    add(13, out ? L"Move to the bottom panel" : L"Move to its own window"); add(6, L"Clear"); add(7, L"Stop", !r->done); add(8, L"Close", r->done || r->how == How::App);
    if (!out) { AppendMenuW(m, MF_SEPARATOR, 0, nullptr); add(9, ShellTitle().c_str()); if (ShellTitle() != L"Command Prompt") add(12, L"Command Prompt"); add(10, L"Close finished programs", AnyFinished()); add(11, L"Hide the bottom panel\tCtrl+J"); }
    int c = ShowMenu(m, at, true);
    DestroyMenu(m);
    if (!r->cv.h) return;  // it has been closed
    if (c == 1) ConCopy(*r); else if (c == 2) SetClip(r->term->all()); else if (c == 3) SetClip(r->command); else if (c == 4) ConPaste(r); else if (c == 5) ConAll(*r);
    else if (c == 6) { r->term->clear(); r->cv.a = r->cv.b = {}; ConSync(*r); } else if (c == 7) StopRun(r); else if (c == 8) CloseRun(r); else if (c == 9) OpenShell(L"", L"", CtrlHeld()); else if (c == 12) OpenShell(L"", L"cmd.exe", CtrlHeld()); else if (c == 10) CloseFinished(); else if (c == 11) HideDock();
    else if (c == 13) { if (r->cv.frame) Redock({ nullptr, r }); else Undock({ nullptr, r }); }
}
TermPos ConAt(const Run& r, int x, int y, bool round) {
    auto& t = *r.term;
    int64_t n = ConTop(r) + (y < S(4) ? -1 : (y - S(4)) / conH);
    if (n < t.first()) return { t.first(), 0 };
    if (n >= t.end()) return { t.end(), 0 };
    int c = std::clamp((x - S(6) + (round ? conW / 2 : 0)) / conW, 0, t.cols);
    if (c < (int)t.line(n).c.size() && t.line(n).c[c].wide == 2) c--;
    return { n, c };
}
// The special keys, as terminals send them.
wstring ConKey(const Run& r, int k) {
    int mod = 1 + (GetKeyState(VK_SHIFT) < 0) + (GetKeyState(VK_MENU) < 0) * 2 + (GetKeyState(VK_CONTROL) < 0) * 4;
    wstring m = std::to_wstring(mod);
    auto letter = [&](wchar_t c, bool app) { return mod > 1 ? L"\x1b[1;" + m + c : (app ? L"\x1bO" : L"\x1b[") + wstring(1, c); };
    auto number = [&](int n) { return L"\x1b[" + std::to_wstring(n) + (mod > 1 ? L";" + m : L"") + L"~"; };
    bool app = r.term->appKeys;
    switch (k) {
    case VK_UP: return letter(L'A', app); case VK_DOWN: return letter(L'B', app); case VK_RIGHT: return letter(L'C', app); case VK_LEFT: return letter(L'D', app);
    case VK_HOME: return letter(L'H', app); case VK_END: return letter(L'F', app);
    case VK_INSERT: return number(2); case VK_DELETE: return number(3); case VK_PRIOR: return number(5); case VK_NEXT: return number(6);
    case VK_F1: case VK_F2: case VK_F3: case VK_F4: return letter((wchar_t)(L'P' + k - VK_F1), true);
    }
    static constexpr int f[]{ 15, 17, 18, 19, 20, 21, 23, 24 };
    return k >= VK_F5 && k <= VK_F12 ? number(f[k - VK_F5]) : L"";
}
LRESULT CALLBACK ConProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
    auto run = RunAt(h);  // none in the empty console
    bool on = run != nullptr, shift = GetKeyState(VK_SHIFT) < 0;
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); Buffered(h, dc, [&](HDC d, RECT r) { PaintConsole(d, r, run.get()); }); EndPaint(h, &ps); return 0; }
    case WM_PRINTCLIENT: { RECT r; GetClientRect(h, &r); PaintConsole((HDC)w, r, run.get()); return 0; }
    case WM_SIZE: if (on) { SetTimer(h, 1, 150, nullptr); ConSync(*run); } return 0;  // programs redraw everything when their window changes, so wait for the last of it
    case WM_TIMER: KillTimer(h, 1); if (on && (run->cv.frame || (run == shown && ConsoleUp()))) ConFit(*run); return 0;
    case WM_SETFOCUS: case WM_KILLFOCUS: InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_VSCROLL: {
        SCROLLINFO s{ sizeof s, SIF_ALL };
        GetScrollInfo(h, SB_VERT, &s);
        if (!on) return 0;
        int64_t base = run->term->first(), t = ConTop(*run);
        switch (LOWORD(w)) { case SB_LINEUP: t--; break; case SB_LINEDOWN: t++; break; case SB_PAGEUP: t -= ConPage(*run); break; case SB_PAGEDOWN: t += ConPage(*run); break; case SB_THUMBTRACK: case SB_THUMBPOSITION: t = base + s.nTrackPos; break; case SB_TOP: t = base; break; case SB_BOTTOM: t = run->term->end(); break; default: return 0; }
        ConScroll(*run, std::max(t, base));
        return 0;
    }
    case WM_MOUSEWHEEL: {
        static int rest = 0;
        if (!on) return 0;
        rest += GET_WHEEL_DELTA_WPARAM(w);
        int n = rest * 3 / WHEEL_DELTA;
        rest -= n * WHEEL_DELTA / 3;
        if (run->term->alt && ConLive(*run)) { wstring s; for (int i = 0; i < abs(n); i++) s += n > 0 ? L"\x1b[A" : L"\x1b[B"; TypeInto(run, s); }
        else if (n) ConScroll(*run, std::max(ConTop(*run) - n, run->term->first()));
        return 0;
    }
    case WM_LBUTTONDOWN: {
        SetFocus(h);
        if (!on) return 0;
        auto& CV = run->cv;
        CV.b = ConAt(*run, x, y, true);
        if (!shift || CV.a == TermPos{}) CV.a = CV.b;
        CV.drag = true;
        SetCapture(h);
        ConSync(*run);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (!on || !run->cv.drag) return 0;
        if (y < 0) ConScroll(*run, std::max(ConTop(*run) - 1, run->term->first()));
        else { RECT r; GetClientRect(h, &r); if (y > r.bottom) ConScroll(*run, ConTop(*run) + 1); }
        run->cv.b = ConAt(*run, x, y, true);
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    case WM_LBUTTONUP: case WM_CAPTURECHANGED: if (on && run->cv.drag) { run->cv.drag = false; if (m == WM_LBUTTONUP) ReleaseCapture(); } return 0;
    case WM_LBUTTONDBLCLK: {  // a word, or a whole path
        if (!on) return 0;
        TermPos p = ConAt(*run, x, y, false);
        auto& c = run->term->line(p.line).c;
        auto word = [&](int i) { return i >= 0 && i < (int)c.size() && c[i].c != L' ' && c[i].c != L'"' && c[i].c != L'\''; };
        int a = p.col, b = p.col;
        while (word(a - 1)) a--;
        while (word(b)) b++;
        run->cv.a = { p.line, a }; run->cv.b = { p.line, b };
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    }
    case WM_RBUTTONUP: { POINT p{ x, y }; ClientToScreen(h, &p); ConMenu(p, run); return 0; }
    case WM_SETCURSOR: if (LOWORD(l) == HTCLIENT) { SetCursor(LoadCursor(nullptr, on ? IDC_IBEAM : IDC_ARROW)); return TRUE; } break;
    case WM_KEYDOWN: case WM_SYSKEYDOWN: {
        int k = (int)w;
        bool alt = GetKeyState(VK_MENU) < 0;
        if (!on || (alt && k == VK_F4)) break;
        if ((k == VK_PRIOR || k == VK_NEXT) && (shift || !ConLive(*run))) { ConScroll(*run, std::max(ConTop(*run) + (k == VK_PRIOR ? -1 : 1) * ConPage(*run), run->term->first())); return 0; }
        if (k == VK_INSERT && shift) { ConPaste(run); return 0; }
        if (!ConLive(*run)) {
            if (k == VK_ESCAPE) { if (run->cv.frame) CloseRun(run); else SetFocus(A().list); return 0; }
            if (k == VK_HOME) ConScroll(*run, run->term->first()); else if (k == VK_END) ConScroll(*run, run->term->end());
            else if (k == VK_UP || k == VK_DOWN) ConScroll(*run, std::max(ConTop(*run) + (k == VK_UP ? -1 : 1), run->term->first()));
            break;
        }
        if (k == VK_TAB && shift) { ConSend(run, L"\x1b[Z"); return 0; }
        if (wstring s = ConKey(*run, k); !s.empty()) { ConSend(run, s); return 0; }
        break;
    }
    case WM_CHAR: case WM_SYSCHAR: {
        wchar_t c = (wchar_t)w;
        if (!on || (m == WM_SYSCHAR && c == L' ')) break;
        if (c == 3 && run->cv.a != run->cv.b) { ConCopy(*run); return 0; }
        if (c == 22) { ConPaste(run); return 0; }
        if (c == 1 && !ConLive(*run)) { ConAll(*run); return 0; }
        if (c == 9 && shift) return 0;  // sent already
        if (c >= 0xD800 && c < 0xDC00) { run->cv.high = c; return 0; }
        wstring s(1, c == 8 ? (wchar_t)127 : c == 127 ? (wchar_t)8 : c);
        if (c >= 0xDC00 && c < 0xE000) { s.insert(0, 1, run->cv.high); run->cv.high = 0; }
        ConSend(run, (m == WM_SYSCHAR ? L"\x1b" : L"") + s);
        return 0;
    }
    }
    return DefWindowProcW(h, m, w, l);
}
void ConFonts() {
    HDC dc = GetDC(con);
    auto o = SelectObject(dc, fMono);
    TEXTMETRICW t;
    SIZE z;
    GetTextMetricsW(dc, &t);
    GetTextExtentPoint32W(dc, L"MMMMMMMMMM", 10, &z);
    conW = std::max(1L, z.cx / 10);
    conH = t.tmHeight + S(1);
    SelectObject(dc, o);
    ReleaseDC(con, dc);
}
void MakeConsole() {
    WNDCLASSEXW wc{ sizeof wc, CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW, ConProc, 0, 0, hInst, nullptr, nullptr, nullptr, nullptr, L"TandemConsole" };
    RegisterClassExW(&wc);
    con = MakeConView();
    ShowScrollBar(con, SB_VERT, FALSE);
}
