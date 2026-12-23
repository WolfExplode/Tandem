// Strings, paths, JSON and cross-thread helpers. No app logic here.
#pragma once
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <commctrl.h>
#include <commoncontrols.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <wrl/client.h>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

using std::string;
using std::vector;
using std::wstring;
template <class T> using Com = Microsoft::WRL::ComPtr<T>;

// ---------- strings ----------
// The text on the clipboard, which must be open.
inline std::wstring ClipText() {
    std::wstring s;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) if (auto* q = (const wchar_t*)GlobalLock(h)) { s.assign(q, wcsnlen(q, GlobalSize(h) / 2)); GlobalUnlock(h); }
    return s;
}
inline string U8(const wstring& s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    string r(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), r.data(), n, nullptr, nullptr);
    return r;
}
inline wstring W(const string& s, UINT cp = CP_UTF8) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(cp, 0, s.data(), (int)s.size(), nullptr, 0);
    wstring r(n, 0);
    MultiByteToWideChar(cp, 0, s.data(), (int)s.size(), r.data(), n);
    return r;
}
inline wstring Lower(wstring s) {
    if (!s.empty()) CharLowerBuffW(s.data(), (DWORD)s.size());
    return s;
}
inline wstring Trim(const wstring& s) {
    size_t a = s.find_first_not_of(L" \t\r\n"), b = s.find_last_not_of(L" \t\r\n");
    return a == wstring::npos ? L"" : s.substr(a, b - a + 1);
}
inline bool SameText(const wstring& a, const wstring& b) {
    return CompareStringOrdinal(a.data(), (int)a.size(), b.data(), (int)b.size(), TRUE) == CSTR_EQUAL;
}

// ---------- paths ----------
inline wstring Join(const wstring& d, const wstring& n) {
    if (d.empty()) return n;
    return d.back() == L'\\' ? d + n : d + L"\\" + n;
}
inline wstring Leaf(const wstring& p) {
    size_t i = p.find_last_of(L'\\');
    return i == wstring::npos || i + 1 == p.size() ? p : p.substr(i + 1);
}
// Parent folder; "" means the drive list.
inline wstring Parent(const wstring& p) {
    if (p.size() <= 3) return L"";
    size_t i = p.find_last_of(L'\\');
    if (i == wstring::npos) return L"";
    if (p.rfind(L"\\\\", 0) == 0 && p.find(L'\\', 2) == i) return L"";
    return i == 2 ? p.substr(0, 3) : p.substr(0, i);
}
inline wstring Ext(const wstring& n) {
    size_t i = n.find_last_of(L'.');
    return i == wstring::npos || i == 0 ? L"" : Lower(n.substr(i));
}
inline wstring LongPath(const wstring& p) {
    if (p.size() < 240 || p.rfind(L"\\\\?\\", 0) == 0) return p;
    return p.rfind(L"\\\\", 0) == 0 ? L"\\\\?\\UNC\\" + p.substr(2) : L"\\\\?\\" + p;
}
inline bool Exists(const wstring& p) { return GetFileAttributesW(LongPath(p).c_str()) != INVALID_FILE_ATTRIBUTES; }
inline bool IsDir(const wstring& p) {
    DWORD a = GetFileAttributesW(LongPath(p).c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
inline wstring Expand(const wstring& p) {
    wchar_t b[4096];
    DWORD n = ExpandEnvironmentStringsW(p.c_str(), b, 4096);
    return n && n < 4096 ? b : p;
}
// Trims quotes, expands %VARS%, makes absolute and drops a trailing slash.
inline wstring CleanPath(wstring p) {
    p = Trim(p);
    if (p.size() > 1 && p.front() == L'"' && p.back() == L'"') p = p.substr(1, p.size() - 2);
    p = Expand(p);
    if (p.empty()) return p;
    std::replace(p.begin(), p.end(), L'/', L'\\');
    if (p.size() == 2 && p[1] == L':') p += L'\\';
    wchar_t b[4096];
    DWORD n = GetFullPathNameW(p.c_str(), 4096, b, nullptr);
    if (n && n < 4096) p = b;
    while (p.size() > 3 && p.back() == L'\\') p.pop_back();
    return p;
}
inline wstring ExeDir() {
    wchar_t b[4096];
    GetModuleFileNameW(nullptr, b, 4096);
    return Parent(b);
}

// ---------- files ----------
inline bool ReadAll(const wstring& p, string& out) {
    HANDLE h = CreateFileW(LongPath(p).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    GetFileSizeEx(h, &sz);
    bool ok = sz.QuadPart < (64 << 20);
    if (ok) {
        out.resize((size_t)sz.QuadPart);
        DWORD got = 0;
        ok = out.empty() || ReadFile(h, out.data(), (DWORD)out.size(), &got, nullptr);
        out.resize(got);
    }
    CloseHandle(h);
    if (out.rfind("\xEF\xBB\xBF", 0) == 0) out.erase(0, 3);
    return ok;
}
// Writes beside the target and swaps it in, so a crash never leaves half a file.
inline bool WriteAll(const wstring& p, const string& data) {
    wstring tmp = p + L".new";
    HANDLE h = CreateFileW(LongPath(tmp).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD put = 0;
    bool ok = data.empty() || (WriteFile(h, data.data(), (DWORD)data.size(), &put, nullptr) && put == data.size());
    CloseHandle(h);
    ok = ok && MoveFileExW(LongPath(tmp).c_str(), LongPath(p).c_str(), MOVEFILE_REPLACE_EXISTING);
    if (!ok) DeleteFileW(LongPath(tmp).c_str());
    return ok;
}

// ---------- formatting ----------
inline wstring FmtSize(uint64_t n) {
    wchar_t b[64];
    StrFormatByteSizeW((LONGLONG)n, b, 64);
    return b;
}
inline bool g_friendlyDates = true;
inline wstring FmtDate(const FILETIME& f) {
    if (!f.dwHighDateTime) return L"";
    SYSTEMTIME u, l;
    FileTimeToSystemTime(&f, &u);
    SystemTimeToTzSpecificLocalTime(nullptr, &u, &l);
    wchar_t d[64], t[64];
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &l, nullptr, d, 64, nullptr);
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &l, nullptr, t, 64);
    if (g_friendlyDates) {
        SYSTEMTIME n;
        GetLocalTime(&n);
        FILETIME a, b;
        SYSTEMTIME x = l, y = n;
        x.wHour = x.wMinute = x.wSecond = x.wMilliseconds = y.wHour = y.wMinute = y.wSecond = y.wMilliseconds = 0;
        SystemTimeToFileTime(&x, &a);
        SystemTimeToFileTime(&y, &b);
        int64_t days = ((int64_t)((uint64_t)b.dwHighDateTime << 32 | b.dwLowDateTime) - (int64_t)((uint64_t)a.dwHighDateTime << 32 | a.dwLowDateTime)) / 864000000000ll;
        if (days == 0 || days == 1) return wstring(days ? L"Yesterday" : L"Today") + L"  " + t;
    }
    return wstring(d) + L"  " + t;
}
inline wstring WinError(DWORD e) {
    wchar_t b[512]{};
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, e, 0, b, 512, nullptr);
    return Trim(b);
}
// Quotes one argument so CommandLineToArgvW / the C runtime reads it back unchanged.
inline wstring QuoteArg(const wstring& a) {
    if (!a.empty() && a.find_first_of(L" \t\n\v\"") == wstring::npos) return a;
    wstring r = L"\"";
    size_t bs = 0;
    for (wchar_t c : a) {
        if (c == L'\\') { bs++; continue; }
        r.append(c == L'"' ? bs * 2 + 1 : bs, L'\\');
        bs = 0;
        r += c;
    }
    r.append(bs * 2, L'\\');
    return r + L"\"";
}

// ---------- JSON ----------
struct J {
    enum T { Null, Bool, Num, Str, Arr, Obj } t = Null;
    double n = 0;
    wstring s;
    vector<J> a;
    vector<std::pair<wstring, J>> o;
    J() {}
    J(bool b) : t(Bool), n(b) {}
    J(int v) : t(Num), n(v) {}
    J(double v) : t(Num), n(v) {}
    J(const wchar_t* v) : t(Str), s(v) {}
    J(const wstring& v) : t(Str), s(v) {}
    static J Array() { J j; j.t = Arr; return j; }
    static J Object() { J j; j.t = Obj; return j; }
    const J& operator[](const wchar_t* k) const {
        static const J none;
        for (auto& p : o) if (p.first == k) return p.second;
        return none;
    }
    const J& at(size_t i) const {
        static const J none;
        return i < a.size() ? a[i] : none;
    }
    J& set(const wchar_t* k, J v) {
        t = Obj;
        for (auto& p : o) if (p.first == k) { p.second = std::move(v); return *this; }
        o.emplace_back(k, std::move(v));
        return *this;
    }
    J& push(J v) { t = Arr; a.push_back(std::move(v)); return *this; }
    wstring str(const wstring& d = L"") const { return t == Str ? s : d; }
    double num(double d = 0) const { return t == Num || t == Bool ? n : d; }
    int i(int d = 0) const { return (int)num(d); }
    bool b(bool d = false) const { return t == Bool || t == Num ? n != 0 : d; }
    vector<wstring> list() const {
        vector<wstring> r;
        for (auto& x : a) if (x.t == Str) r.push_back(x.s);
        return r;
    }
};
inline J ToJ(const vector<wstring>& v) {
    J j = J::Array();
    for (auto& s : v) j.push(s);
    return j;
}
inline void Dump(const J& j, wstring& r, int ind = -1) {
    auto nl = [&](int d) { if (ind >= 0) { r += L'\n'; r.append((size_t)d * 2, L' '); } };
    auto str = [&](const wstring& s) {
        r += L'"';
        for (wchar_t c : s) {
            if (c == L'"' || c == L'\\') { r += L'\\'; r += c; }
            else if (c == L'\n') r += L"\\n";
            else if (c < 32 || (c >= 0xD800 && c < 0xE000) || c == 0x2028 || c == 0x2029) { wchar_t b[8]; swprintf_s(b, L"\\u%04x", c); r += b; }
            else r += c;
        }
        r += L'"';
    };
    int in = ind < 0 ? -1 : ind + 1;
    switch (j.t) {
    case J::Null: r += L"null"; break;
    case J::Bool: r += j.n ? L"true" : L"false"; break;
    case J::Num: { wchar_t b[40]; swprintf_s(b, j.n == (double)(long long)j.n ? L"%.0f" : L"%.17g", j.n); r += b; break; }
    case J::Str: str(j.s); break;
    case J::Arr:
        r += L'[';
        for (size_t i = 0; i < j.a.size(); i++) { if (i) r += L','; nl(ind + 1); Dump(j.a[i], r, in); }
        if (!j.a.empty()) nl(ind);
        r += L']';
        break;
    case J::Obj:
        r += L'{';
        for (size_t i = 0; i < j.o.size(); i++) { if (i) r += L','; nl(ind + 1); str(j.o[i].first); r += ind < 0 ? L":" : L": "; Dump(j.o[i].second, r, in); }
        if (!j.o.empty()) nl(ind);
        r += L'}';
        break;
    }
}
inline wstring Dump(const J& j, bool pretty = false) { wstring r; Dump(j, r, pretty ? 0 : -1); return r; }

struct JParser {
    const wchar_t *p, *e;
    bool ok = true;
    int depth = 0;
    void ws() { while (p < e && (*p == L' ' || *p == L'\t' || *p == L'\r' || *p == L'\n')) p++; }
    wstring str() {
        wstring r;
        for (p++; p < e && *p != L'"'; p++) {
            if (*p != L'\\') { r += *p; continue; }
            if (++p >= e) break;
            switch (*p) {
            case L'n': r += L'\n'; break;
            case L't': r += L'\t'; break;
            case L'r': r += L'\r'; break;
            case L'b': r += L'\b'; break;
            case L'f': r += L'\f'; break;
            case L'u': if (e - p > 4) { r += (wchar_t)wcstoul(wstring(p + 1, 4).c_str(), nullptr, 16); p += 4; } break;
            default: r += *p;
            }
        }
        if (p < e) p++; else ok = false;
        return r;
    }
    J val() {
        ws();
        J j;
        if (p >= e || ++depth > 200) { ok = false; return j; }
        if (*p == L'"') j = J(str());
        else if (*p == L'{' || *p == L'[') {
            bool obj = *p++ == L'{';
            wchar_t end = obj ? L'}' : L']';
            j.t = obj ? J::Obj : J::Arr;
            for (ws(); ok && p < e && *p != end; ws()) {
                if (obj) {
                    if (*p != L'"') { ok = false; break; }
                    wstring k = str();
                    ws();
                    if (p >= e || *p++ != L':') { ok = false; break; }
                    j.o.emplace_back(std::move(k), val());
                } else j.a.push_back(val());
                ws();
                if (p < e && *p == L',') p++;
                else if (p >= e || *p != end) ok = false;
            }
            if (p < e) p++; else ok = false;
        } else if (e - p >= 4 && !wcsncmp(p, L"true", 4)) { j = J(true); p += 4; }
        else if (e - p >= 5 && !wcsncmp(p, L"false", 5)) { j = J(false); p += 5; }
        else if (e - p >= 4 && !wcsncmp(p, L"null", 4)) p += 4;
        else {
            wchar_t* q;
            double d = wcstod(p, &q);
            if (q == p) ok = false; else { j = J(d); p = q; }
        }
        depth--;
        return j;
    }
};
inline J Parse(const wstring& s, bool* ok = nullptr) {
    JParser q{ s.c_str(), s.c_str() + s.size() };
    J j = q.val();
    if (ok) *ok = q.ok;
    return q.ok ? j : J();
}

// ---------- threads ----------
// Runs a function on the UI thread. Everything that touches app state goes through here.
constexpr UINT WM_UICALL = WM_APP + 1;
inline HWND g_ui = nullptr;
inline std::mutex g_callMx;
inline std::deque<std::function<void()>> g_calls;
inline void PostUI(std::function<void()> f) {
    bool first;
    { std::lock_guard l(g_callMx); first = g_calls.empty(); g_calls.push_back(std::move(f)); }
    if (first) PostMessageW(g_ui, WM_UICALL, 0, 0);
}
inline void DrainUI() {
    std::deque<std::function<void()>> q;
    { std::lock_guard l(g_callMx); q.swap(g_calls); }
    for (auto& f : q) f();
}

// Small worker pool. Newest jobs run first, so what is on screen now loads first; "inOrder" keeps them in line.
class Pool {
    std::mutex mx;
    std::condition_variable cv;
    std::deque<std::function<void()>> q;
    int want, running = 0;
    bool fifo;
public:
    explicit Pool(int n, bool inOrder = false) : want(n), fifo(inOrder) {}
    void add(std::function<void()> f) {
        std::lock_guard l(mx);
        q.push_back(std::move(f));
        if (running < want) {
            running++;
            std::thread([this] {
                CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
                SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
                for (;;) {
                    std::function<void()> job;
                    {
                        std::unique_lock l(mx);
                        cv.wait(l, [&] { return !q.empty(); });
                        if (fifo) { job = std::move(q.front()); q.pop_front(); } else { job = std::move(q.back()); q.pop_back(); }
                    }
                    job();
                }
            }).detach();
        }
        cv.notify_one();
    }
};
