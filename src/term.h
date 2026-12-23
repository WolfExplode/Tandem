// A terminal's memory: takes what a program writes, colors and cursor moves included, and keeps the lines it leaves behind. No windows here.
#pragma once
#include "util.h"

struct TermStyle {
    enum { Bold = 1, Dim = 2, Italic = 4, Under = 8, Swap = 16, Hide = 32, Strike = 64 };
    static constexpr int None = -1, Rgb = 0x1000000;  // a color is None, 0 to 255 from the palette, or Rgb plus red, green and blue
    int fg = None, bg = None, flags = 0;
    bool operator==(const TermStyle&) const = default;
};
struct TermCell { uint32_t c = L' '; uint16_t style = 0; uint16_t wide = 0; };  // wide: 1 starts a character two cells wide, 2 is its second half
struct TermLine { vector<TermCell> c; bool wrapped = false; };                   // wrapped: goes on in the next line
struct TermPos { int64_t line = 0; int col = 0; auto operator<=>(const TermPos&) const = default; };

inline bool WideChar(uint32_t c) {
    return c >= 0x1100 && (c <= 0x115F || (c >= 0x2E80 && c <= 0x303E) || (c >= 0x3041 && c <= 0x4DBF) || (c >= 0x4E00 && c <= 0xA4CF) || (c >= 0xAC00 && c <= 0xD7A3) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFE30 && c <= 0xFE6F)
        || (c >= 0xFF00 && c <= 0xFF60) || (c >= 0xFFE0 && c <= 0xFFE6) || (c >= 0x1F300 && c <= 0x1F64F) || (c >= 0x1F680 && c <= 0x1F6FF) || (c >= 0x1F900 && c <= 0x1FAFF) || (c >= 0x20000 && c <= 0x3FFFD));
}
inline bool JoinsPrevious(uint32_t c) { return (c >= 0x300 && c <= 0x36F) || (c >= 0x200B && c <= 0x200F) || (c >= 0x20D0 && c <= 0x20FF) || (c >= 0xFE00 && c <= 0xFE0F) || c == 0x3099 || c == 0x309A || c == 0xFEFF; }
inline void AddChar(wstring& s, uint32_t c) { if (c > 0xFFFF) { s += (wchar_t)(0xD800 + ((c - 0x10000) >> 10)); s += (wchar_t)(0xDC00 + ((c - 0x10000) & 0x3FF)); } else s += (wchar_t)c; }

class Term {
    vector<TermLine> screen, kept;  // kept: the main screen while a full-screen program borrows the window
    TermStyle now;
    uint16_t style = 0;
    int top = 0, bottom = 0, savedX = 0, savedY = 0, keptX = 0, keptY = 0;
    bool wrapNext = false, fresh = false, full = false, marksWraps = false;
    enum { Plain, Esc, Csi, Osc, OscEsc, Skip } at = Plain;
    wstring args;
    wchar_t high = 0;
    static constexpr size_t MAX_BACK = 10000;

    void trim() { while (back.size() > MAX_BACK) { back.pop_front(); gone++; } }
    void useStyle() {
        for (size_t i = styles.size(); i-- > 0;) if (styles[i] == now) { style = (uint16_t)i; return; }
        if (styles.size() < 4096) { styles.push_back(now); style = (uint16_t)(styles.size() - 1); } else style = 0;
    }
    vector<TermCell>& row(int r) { return screen[r].c; }
    // Makes cells a to b of a row blank, in the current background.
    void blank(int r, int a, int b) {
        auto& l = row(r);
        a = std::max(a, 0); b = std::min(b, cols);
        if (a >= b) return;
        if (b >= (int)l.size() && now.bg == TermStyle::None) { if ((int)l.size() > a) l.resize(a); }
        else { if ((int)l.size() < b) l.resize(b); for (int i = a; i < b; i++) l[i] = { L' ', now.bg == TermStyle::None ? (uint16_t)0 : style, 0 }; }
        if (b >= cols) screen[r].wrapped = false;
    }
    void up(int n, int from) {  // lines leave at "from" and blank ones arrive at the bottom of the scrolling part
        for (n = std::min(n, bottom - from + 1); n > 0; n--) {
            if (from == 0 && !alt) { back.push_back(std::move(screen[0])); trim(); }
            screen.erase(screen.begin() + from);
            screen.insert(screen.begin() + bottom, TermLine{});
            blank(bottom, 0, cols);
        }
    }
    void down(int n, int from) {
        for (n = std::min(n, bottom - from + 1); n > 0; n--) { screen.erase(screen.begin() + bottom); screen.insert(screen.begin() + from, TermLine{}); blank(from, 0, cols); }
    }
    // Windows 10 sends a long line as several, with nothing to tell them from separate ones. One that fills the last column most likely goes on, unless it is padding or a ruled line.
    static bool goesOn(const vector<TermCell>& l) {
        size_t n = l.size();
        return n > 1 && l[n - 1].c != L' ' && !(l[n - 1].c == l[n - 2].c && (wcschr(L"-=_*#", (wchar_t)l[n - 1].c) || (l[n - 1].c >= 0x2500 && l[n - 1].c < 0x25A0)));
    }
    void feed() { if (y == bottom) up(1, top); else if (y < rows - 1) y++; }
    void put(uint32_t c) {
        if (JoinsPrevious(c)) {
            if (x > 0 && (int)row(y).size() >= x) {  // an accent of its own: use the combined letter if there is one
                auto& p = row(y)[x - 1];
                wchar_t two[3]{ (wchar_t)p.c, (wchar_t)c, 0 }, one[4]{};
                if (p.c < 0x10000 && FoldStringW(MAP_PRECOMPOSED, two, 2, one, 4) == 1) p.c = one[0];
            }
            return;
        }
        if (fresh) { fresh = false; blank(y, 0, cols); }
        int w = WideChar(c) ? 2 : 1;
        if (wrapNext || x + w > cols) { screen[y].wrapped = marksWraps = true; x = 0; feed(); }
        wrapNext = false;
        auto& l = row(y);
        if ((int)l.size() < x + w) l.resize(x + w);
        if (l[x].wide == 2 && x) l[x - 1] = {};
        if (x + w < (int)l.size() && l[x + w].wide == 2) l[x + w] = {};
        l[x] = { c, style, (uint16_t)(w == 2) };
        if (w == 2) l[x + 1] = { L' ', style, 2 };
        x += w;
        if (x >= cols) { x = cols - 1; wrapNext = true; }
    }
    void color(const vector<int>& v) {
        for (size_t i = 0; i < v.size(); i++) {
            int n = std::max(0, v[i]);
            auto set = [&](int f, bool on) { now.flags = on ? now.flags | f : now.flags & ~f; };
            if (!n) now = {};
            else if (n == 1) set(TermStyle::Bold, true); else if (n == 2) set(TermStyle::Dim, true); else if (n == 3) set(TermStyle::Italic, true); else if (n == 4) set(TermStyle::Under, true); else if (n == 7) set(TermStyle::Swap, true); else if (n == 8) set(TermStyle::Hide, true); else if (n == 9) set(TermStyle::Strike, true);
            else if (n == 22) set(TermStyle::Bold | TermStyle::Dim, false); else if (n == 23) set(TermStyle::Italic, false); else if (n == 24) set(TermStyle::Under, false); else if (n == 27) set(TermStyle::Swap, false); else if (n == 28) set(TermStyle::Hide, false); else if (n == 29) set(TermStyle::Strike, false);
            else if (n >= 30 && n <= 37) now.fg = n - 30; else if (n >= 90 && n <= 97) now.fg = n - 82; else if (n == 39) now.fg = TermStyle::None;
            else if (n >= 40 && n <= 47) now.bg = n - 40; else if (n >= 100 && n <= 107) now.bg = n - 92; else if (n == 49) now.bg = TermStyle::None;
            else if (n == 38 || n == 48) {
                int c = TermStyle::None;
                auto b = [&](size_t k) { return k < v.size() ? std::clamp(v[k], 0, 255) : 0; };
                if (i + 1 < v.size() && v[i + 1] == 5) { c = b(i + 2); i += 2; }
                else if (i + 1 < v.size() && v[i + 1] == 2) { c = TermStyle::Rgb | b(i + 2) << 16 | b(i + 3) << 8 | b(i + 4); i += 4; }
                (n == 38 ? now.fg : now.bg) = c;
            }
        }
        useStyle();
    }
    void swap(bool on) {
        if (on == alt) return;
        if (on) { kept = std::move(screen); keptX = x; keptY = y; screen.assign(rows, {}); x = y = 0; }
        else { screen = std::move(kept); screen.resize(rows); x = std::min(keptX, cols - 1); y = std::min(keptY, rows - 1); }
        alt = on; top = 0; bottom = rows - 1; wrapNext = false;
    }
    void control(wchar_t f) {
        bool ask = !args.empty() && args[0] == L'?';
        if (f == L'c' && (args.empty() || args == L"0")) { reply += L"\x1b[?61;6c"; return; }  // what kind of terminal is this?
        if (f == L'n' && args == L"6") { reply += L"\x1b[" + std::to_wstring(y + 1) + L";" + std::to_wstring(x + 1) + L"R"; return; }
        if (!args.empty() && (args[0] == L'>' || args[0] == L'=' || args[0] == L'<')) return;
        vector<int> v;
        for (size_t i = ask; i <= args.size();) {
            size_t e = args.find_first_of(L";:", i);
            if (e == wstring::npos) e = args.size();
            v.push_back(e == i ? -1 : std::min(_wtoi(args.substr(i, std::min<size_t>(e - i, 6)).c_str()), 99999));
            i = e + 1;
        }
        auto n = [&](size_t i, int d) { return i < v.size() && v[i] > 0 ? v[i] : d; };
        int k = n(0, 1), mode = n(0, 0);
        if (f != L'm' && f != L'h' && f != L'l' && f != L'n' && f != L'c') wrapNext = false;
        switch (f) {
        case L'A': y = std::max(y - k, y >= top ? top : 0); break;
        case L'B': case L'e': y = std::min(y + k, y <= bottom ? bottom : rows - 1); break;
        case L'C': case L'a': x = std::min(x + k, cols - 1); break;
        case L'D': x = std::max(x - k, 0); break;
        case L'E': y = std::min(y + k, rows - 1); x = 0; break;
        case L'F': y = std::max(y - k, 0); x = 0; break;
        case L'G': case L'`': x = std::min(k, cols) - 1; break;
        case L'd': y = std::min(k, rows) - 1; break;
        case L'H': case L'f': y = std::min(k, rows) - 1; x = std::min(n(1, 1), cols) - 1; break;
        case L'J':
            if (mode == 3) { gone += back.size(); back.clear(); break; }
            if (mode == 0) { blank(y, x, cols); for (int r = y + 1; r < rows; r++) blank(r, 0, cols); }
            if (mode == 1) { blank(y, 0, x + 1); for (int r = 0; r < y; r++) blank(r, 0, cols); }
            if (mode == 2) for (int r = 0; r < rows; r++) blank(r, 0, cols);
            break;
        case L'K': blank(y, mode ? 0 : x, mode == 1 ? x + 1 : cols); break;
        case L'X': blank(y, x, x + k); break;
        case L'P': { auto& l = row(y); if (x < (int)l.size()) l.erase(l.begin() + x, l.begin() + std::min<int>(x + k, (int)l.size())); break; }
        case L'@': { auto& l = row(y); if (x < (int)l.size()) { l.insert(l.begin() + x, std::min(k, cols), TermCell{}); if ((int)l.size() > cols) l.resize(cols); } break; }
        case L'L': if (y >= top && y <= bottom) down(k, y); break;
        case L'M': if (y >= top && y <= bottom) { if (y) up(k, y); else { bool was = alt; alt = true; up(k, 0); alt = was; } } break;  // deleted lines are not kept
        case L'S': up(k, top); break;
        case L'T': down(k, top); break;
        case L'm': color(v); break;
        case L'r': top = std::min(k, rows) - 1; bottom = std::min(n(1, rows), rows) - 1; if (top >= bottom) { top = 0; bottom = rows - 1; } x = y = 0; break;
        case L's': savedX = x; savedY = y; break;
        case L'u': x = std::min(savedX, cols - 1); y = std::min(savedY, rows - 1); break;
        case L'h': case L'l': if (ask) for (int m : v) { bool on = f == L'h'; if (m == 25) cursor = on; else if (m == 1) appKeys = on; else if (m == 47 || m == 1047 || m == 1049) swap(on); else if (m == 2004) bracket = on; } break;
        }
    }
    // Cuts joined-up lines again for another width.
    void rewrap() {
        std::deque<TermLine> all;
        all.swap(back);
        vector<TermCell> one;
        auto cut = [&](bool more) {
            size_t a = 0;
            do {
                size_t b = std::min(a + cols, one.size());
                if (b < one.size() && one[b].wide == 2 && b > a + 1) b--;
                back.push_back({ vector<TermCell>(one.begin() + a, one.begin() + b), b < one.size() || more });
                a = b;
            } while (a < one.size());
            one.clear();
        };
        for (auto& l : all) { one.insert(one.end(), l.c.begin(), l.c.end()); if (!l.wrapped) cut(false); }
        if (!one.empty()) cut(true);
        trim();
    }
public:
    int cols, rows, x = 0, y = 0;
    std::deque<TermLine> back;      // lines that have scrolled off
    int64_t gone = 0;               // how many of the oldest have been dropped, so that line numbers stay the same
    vector<TermStyle> styles{ {} };
    wstring title, reply;           // reply: answers the program is waiting for
    bool raw, cursor = true, appKeys = false, bracket = false, alt = false;

    // raw: output straight from a pipe, where a line feed also returns to the left and a lone CR starts the line afresh, as progress bars expect.
    Term(int c, int r, bool raw) : cols(std::max(c, 2)), rows(std::max(r, 1)), raw(raw) { screen.resize(rows); bottom = rows - 1; }

    void write(const wstring& s) {
        for (wchar_t c : s) switch (at) {
        case Plain:
            if (c == 27) { at = Esc; high = 0; }
            else if (c == L'\n') { if (full && !raw && !marksWraps && goesOn(row(y))) screen[y].wrapped = true; if (raw) x = 0; fresh = wrapNext = false; feed(); }
            else if (c == L'\r') { full = wrapNext; x = 0; wrapNext = false; fresh = raw; }
            else if (c == L'\b') { if (x) x--; wrapNext = false; }
            else if (c == L'\t') { if (raw) do put(L' '); while (x % 8 && !wrapNext); else x = std::min((x / 8 + 1) * 8, cols - 1); }
            else if (c < 32 || c == 127) {}
            else if (c >= 0xD800 && c < 0xDC00) high = c;
            else if (c >= 0xDC00 && c < 0xE000) { if (high) put(0x10000 + ((high - 0xD800) << 10) + (c - 0xDC00)); high = 0; }
            else put(c);
            break;
        case Esc:
            at = Plain;
            if (c == L'[') { at = Csi; args.clear(); }
            else if (c == L']' || c == L'P' || c == L'_' || c == L'^') { at = Osc; args.clear(); if (c != L']') args = L"-"; }
            else if (c == L'(' || c == L')' || c == L'#' || c == L' ') at = Skip;
            else if (c == L'7') { savedX = x; savedY = y; }
            else if (c == L'8') { x = std::min(savedX, cols - 1); y = std::min(savedY, rows - 1); wrapNext = false; }
            else if (c == L'M') { if (y == top) down(1, top); else if (y) y--; }
            else if (c == L'D') feed();
            else if (c == L'E') { x = 0; feed(); }
            else if (c == L'c') { swap(false); now = {}; style = 0; for (int r = 0; r < rows; r++) blank(r, 0, cols); x = y = top = 0; bottom = rows - 1; cursor = true; }
            break;
        case Csi:
            if (c == 27) at = Esc;
            else if (c >= 0x40 && c <= 0x7E) { at = Plain; control(c); }
            else if (c >= 32 && args.size() < 200) args += c;
            break;
        case Osc: case OscEsc:
            if (c == 7 || (at == OscEsc && c == L'\\')) { at = Plain; if (args.rfind(L"0;", 0) == 0 || args.rfind(L"2;", 0) == 0) title = args.substr(2); }
            else if (c == 27) at = OscEsc;
            else { at = Osc; if (args.size() < 1000) args += c; }
            break;
        case Skip: at = Plain; break;
        }
    }
    int64_t first() const { return gone; }
    // One past the last line worth showing: blank ones below the cursor don't count.
    int64_t end() const {
        int r = rows;
        while (r > 0 && r - 1 > (cursor || x ? y : -1) && screen[r - 1].c.empty()) r--;
        return gone + (int64_t)back.size() + (alt ? rows : r);
    }
    const TermLine& line(int64_t n) const {
        static const TermLine none;
        n -= gone;
        if (n < 0) return none;
        if (n < (int64_t)back.size()) return back[(size_t)n];
        n -= (int64_t)back.size();
        return n < rows ? screen[(size_t)n] : none;
    }
    int64_t cursorLine() const { return gone + (int64_t)back.size() + y; }
    void resize(int c, int r) {
        c = std::max(c, 2); r = std::max(r, 1);
        if (c == cols && r == rows) return;
        bool wider = c != cols;
        cols = c;
        for (auto* s : { &screen, &kept }) {
            if (s == &kept && !alt) continue;
            int& cy = s == &screen ? y : keptY;
            while ((int)s->size() > r) {  // drop blank lines below the cursor first, then let the top scroll off
                if ((int)s->size() - 1 > cy) s->pop_back();
                else { if (s == &kept || !alt) back.push_back(std::move(s->front())); s->erase(s->begin()); cy = std::max(0, cy - 1); }
            }
            s->resize(r);
        }
        rows = r; top = 0; bottom = rows - 1; wrapNext = false;
        x = std::min(x, cols - 1);
        if (wider) rewrap(); else trim();
    }
    // The program is gone: what is on the screen joins the lines above, so it can be cut to any width.
    void finish() {
        if (alt) swap(false);
        int n = (int)screen.size();
        while (n > 0 && screen[n - 1].c.empty()) n--;
        for (int i = 0; i < n; i++) back.push_back(std::move(screen[i]));
        trim();
        screen.assign(rows, {});
        x = y = 0;
        cursor = false;
    }
    void clear() { gone += back.size(); back.clear(); if (!alt && y > 0) { screen.erase(screen.begin(), screen.begin() + y); screen.resize(rows); y = 0; } }
    wstring text(TermPos a, TermPos b) const {
        wstring r;
        for (int64_t n = std::max(a.line, first()); n <= b.line && n < end(); n++) {
            const TermLine& l = line(n);
            size_t from = n == a.line ? a.col : 0, to = n == b.line ? std::min<size_t>(b.col, l.c.size()) : l.c.size();
            wstring s;
            for (size_t i = from; i < to; i++) if (l.c[i].wide != 2) AddChar(s, l.c[i].c);
            if (!l.wrapped) while (!s.empty() && s.back() == L' ') s.pop_back();
            r += s;
            if (n < b.line && !l.wrapped && n + 1 < end()) r += L"\r\n";
        }
        return r;
    }
    wstring all() const { return text({ first(), 0 }, { end(), 0 }); }
};
