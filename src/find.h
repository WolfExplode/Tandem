// Finding files by rules. A rule is {what, ...} with a test, or {match, rules} for a group; see Rule below and ADDONS.md.
#pragma once
#include "columns.h"
#include <filter.h>
#include <filterr.h>
#include <msopc.h>
#include <propsys.h>
#include <array>
#include <cmath>
#include <semaphore>
#include <set>
using Stop = std::shared_ptr<std::atomic<bool>>;

inline double ToMs(const FILETIME& f) { return (double)(((uint64_t)f.dwHighDateTime << 32 | f.dwLowDateTime) / 10000) - 11644473600000.0; }
inline FILETIME FromMs(double ms) { uint64_t v = (uint64_t)((ms + 11644473600000.0) * 10000); return { (DWORD)v, (DWORD)(v >> 32) }; }

// ---------- text inside files ----------
inline wstring RegText(const wstring& key) { wchar_t b[260]{}; DWORD n = sizeof b; RegGetValueW(HKEY_CLASSES_ROOT, key.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, b, &n); return b; }
// Asks the reader that Windows Search would use. LoadIFilter refuses the PDF one, so it is created directly.
inline bool FilterText(const wstring& path, const wstring& ext, wstring& out, const std::atomic<bool>& stop) {
    wstring handler = RegText(ext + L"\\PersistentHandler"), id = handler.empty() ? L"" : RegText(L"CLSID\\" + handler + L"\\PersistentAddinsRegistered\\{89BCB740-6119-101A-BCB7-00DD010655AF}");
    CLSID c;
    Com<IFilter> f; Com<IStream> st; Com<IInitializeWithStream> is; Com<IPersistStream> ps; Com<IPersistFile> pf;
    if (id.empty() || FAILED(CLSIDFromString(id.c_str(), &c)) || FAILED(CoCreateInstance(c, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IFilter), (void**)f.GetAddressOf()))) return false;
    if (FAILED(SHCreateStreamOnFileEx(LongPath(path).c_str(), STGM_READ | STGM_SHARE_DENY_NONE, 0, FALSE, nullptr, &st))) return false;
    HRESULT hr = E_FAIL;
    if (SUCCEEDED(f.As(&is))) hr = is->Initialize(st.Get(), STGM_READ);
    if (FAILED(hr) && SUCCEEDED(f.As(&ps))) hr = ps->Load(st.Get());
    if (FAILED(hr) && SUCCEEDED(f.As(&pf))) hr = pf->Load(path.c_str(), STGM_READ | STGM_SHARE_DENY_NONE);
    ULONG flags = 0;
    if (FAILED(hr) || FAILED(f->Init(IFILTER_INIT_CANON_PARAGRAPHS | IFILTER_INIT_HARD_LINE_BREAKS | IFILTER_INIT_CANON_HYPHENS | IFILTER_INIT_CANON_SPACES | IFILTER_INIT_APPLY_INDEX_ATTRIBUTES, 0, nullptr, &flags))) return false;
    vector<wchar_t> b(8193);
    for (int n = 0; n < 1000000 && !stop; n++) {
        STAT_CHUNK k;
        hr = f->GetChunk(&k);
        if (hr == FILTER_E_EMBEDDING_UNAVAILABLE || hr == FILTER_E_LINK_UNAVAILABLE) continue;
        if (FAILED(hr)) return hr == FILTER_E_END_OF_CHUNKS || !out.empty();
        if (!(k.flags & CHUNK_TEXT)) continue;
        if (k.breakType != CHUNK_NO_BREAK || out.empty() || out.back() != L' ') out += k.breakType == CHUNK_EOP ? L'\n' : L' ';
        for (;;) {
            ULONG got = 8192;
            HRESULT t = f->GetText(&got, b.data());
            if (FAILED(t) || (!got && t != S_OK) || stop) break;
            out.append(b.data(), got);
            if (t == FILTER_S_LAST_TEXT) break;
        }
    }
    return !stop;
}
// The words in the XML of an Office file.
inline void XmlWords(const string& x, string& out) {
    for (size_t i = 0; i < x.size();) {
        if (x[i] == '<') {
            size_t e = x.find('>', i);
            if (e == string::npos) return;
            string t = x.substr(i + 1, std::min<size_t>(e - i - 1, 6));
            if (!t.rfind("/w:p", 0) || !t.rfind("/a:p", 0) || !t.rfind("/si", 0) || !t.rfind("w:br", 0) || !t.rfind("w:cr", 0) || !t.rfind("a:br", 0)) { if (t != "/w:pPr" && t != "/a:pPr") out += '\n'; }
            else if (t == "w:tab/" || t == "w:tab ") out += ' ';
            i = e + 1;
        } else if (x[i] == '&') {
            size_t e = x.find(';', i);
            if (e == string::npos || e - i > 8) { out += x[i++]; continue; }
            string t = x.substr(i + 1, e - i - 1);
            if (t[0] == '#') { unsigned v = t[1] == 'x' ? strtoul(t.c_str() + 2, nullptr, 16) : strtoul(t.c_str() + 1, nullptr, 10); out += U8(v > 0xFFFF ? wstring{ (wchar_t)(0xD7C0 + (v >> 10)), (wchar_t)(0xDC00 | (v & 0x3FF)) } : wstring(1, (wchar_t)v)); }
            else out += t == "amp" ? '&' : t == "lt" ? '<' : t == "gt" ? '>' : t == "quot" ? '"' : '\'';
            i = e + 1;
        } else out += x[i++];
    }
}
// Word, Excel and PowerPoint files, without needing Office or its readers.
inline bool OfficeText(const wstring& path, wstring& out, const std::atomic<bool>& stop) {
    Com<IOpcFactory> f; Com<IStream> st; Com<IOpcPackage> pk; Com<IOpcPartSet> set; Com<IOpcPartEnumerator> en;
    if (FAILED(CoCreateInstance(__uuidof(OpcFactory), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) || FAILED(SHCreateStreamOnFileEx(LongPath(path).c_str(), STGM_READ | STGM_SHARE_DENY_NONE, 0, FALSE, nullptr, &st))) return false;
    if (FAILED(f->ReadPackageFromStream(st.Get(), OPC_CACHE_ON_ACCESS, &pk)) || FAILED(pk->GetPartSet(&set)) || FAILED(set->GetEnumerator(&en))) return false;
    string words;
    BOOL more = FALSE;
    while (!stop && SUCCEEDED(en->MoveNext(&more)) && more) {
        Com<IOpcPart> part; Com<IOpcPartUri> uri; Com<IStream> s;
        BSTR u = nullptr;
        if (FAILED(en->GetCurrent(&part)) || FAILED(part->GetName(&uri)) || FAILED(uri->GetRawUri(&u))) continue;
        wstring n = Lower(u ? u : L"");
        SysFreeString(u);
        if (Ext(n) != L".xml" || !(n.rfind(L"/word/", 0) == 0 || n.rfind(L"/ppt/slides/", 0) == 0 || n.rfind(L"/ppt/notesslides/", 0) == 0 || n == L"/xl/sharedstrings.xml") || n == L"/word/styles.xml" || n == L"/word/settings.xml") continue;
        if (FAILED(part->GetContentStream(&s))) continue;
        string x;
        char b[65536];
        ULONG got = 0;
        while (!stop && x.size() < (256u << 20) && SUCCEEDED(s->Read(b, sizeof b, &got)) && got) x.append(b, got);
        XmlWords(x, words);
        words += '\n';
    }
    out = W(words);
    return !stop;
}
// Text as it was in the file, one byte for each character. Most files are like this, and are searched without being converted first.
struct Bytes {
    string raw;
    static const std::array<wchar_t, 256>& Letters() {  // what each byte stands for
        static const auto t = [] { std::array<wchar_t, 256> t{}; for (int i = 1; i < 256; i++) { char c = (char)i; if (MultiByteToWideChar(CP_ACP, 0, &c, 1, &t[i], 1) != 1) t[i] = (wchar_t)i; } t[0] = L' '; return t; }();
        return t;
    }
    static bool Plain(const string& s) {  // nothing beyond ASCII
        size_t i = 0;
        for (uint64_t w; i + 8 <= s.size(); i += 8) { memcpy(&w, s.data() + i, 8); if (w & 0x8080808080808080ull) return false; }
        for (; i < s.size(); i++) if (s[i] & 0x80) return false;
        return true;
    }
    wstring Text() const { wstring r(raw.size(), 0); auto& t = Letters(); for (size_t i = 0; i < r.size(); i++) r[i] = t[(unsigned char)raw[i]]; return r; }
};
// False when the file can't be read as text. The text is in "text", or in "bytes" if that will do.
inline bool ReadWords(const wstring& path, wstring& text, Bytes& bytes, const std::atomic<bool>& stop) {
    wstring x = Ext(path);
    static const std::set<wstring> office{ L".docx", L".docm", L".dotx", L".xlsx", L".xlsm", L".xltx", L".pptx", L".pptm", L".ppsx" }, other{ L".pdf", L".doc", L".xls", L".ppt", L".dot", L".pps", L".rtf", L".msg", L".odt", L".ods", L".odp", L".one", L".vsdx", L".epub", L".xps", L".oxps" };
    if (office.count(x)) return OfficeText(path, text, stop) || FilterText(path, x, text, stop);
    if (other.count(x)) { if (FilterText(path, x, text, stop)) return true; if (x != L".rtf") return false; }
    string raw;
    if (!ReadAll(path, raw)) return false;
    if (raw.size() >= 2 && raw[0] == '\xFF' && raw[1] == '\xFE') text.assign((const wchar_t*)(raw.data() + 2), (raw.size() - 2) / 2);
    else if (raw.size() >= 2 && raw[0] == '\xFE' && raw[1] == '\xFF') { text.resize((raw.size() - 2) / 2); for (size_t i = 0; i < text.size(); i++) text[i] = (wchar_t)((unsigned char)raw[2 + i * 2] << 8 | (unsigned char)raw[3 + i * 2]); }
    else {
        static const bool single = [] { CPINFO i{}; return GetCPInfo(CP_ACP, &i) && i.MaxCharSize == 1; }();
        bool plain = Bytes::Plain(raw), utf8 = !plain && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, raw.data(), (int)raw.size(), nullptr, 0);
        if (plain || (!utf8 && single)) { bytes.raw = std::move(raw); return true; }
        text = W(raw, utf8 ? CP_UTF8 : CP_ACP);
    }
    for (auto& c : text) if (!c) c = L' ';
    return true;
}

// ---------- comparing text ----------
inline wstring NoAccents(const wstring& s) {
    if (std::all_of(s.begin(), s.end(), [](wchar_t c) { return c < 0xC0; })) return s;
    int n = NormalizeString(NormalizationD, s.data(), (int)s.size(), nullptr, 0);
    wstring r;
    for (int tries = 0; n > 0 && tries < 8; tries++) {  // the length is only a guess, and may turn out too short
        r.resize(n);
        n = NormalizeString(NormalizationD, s.data(), (int)s.size(), r.data(), (int)r.size());
        if (n > 0 || GetLastError() != ERROR_INSUFFICIENT_BUFFER) break;
        n = -n;
    }
    if (n <= 0) return s;  // broken text can't be taken apart
    r.resize(n);
    std::erase_if(r, [](wchar_t c) { return c >= 0x300 && c <= 0x36F; });
    return r;
}
// Runs of spaces and line breaks become one space, so a sentence is found however it was wrapped.
inline wstring OneLine(const wstring& s) {
    wstring r;
    r.reserve(s.size());
    for (wchar_t c : s) { if (c == L'\r' || c == L'\n' || c == L'\t' || c == 0xA0) c = L' '; if (c == 0xAD || (c == L' ' && !r.empty() && r.back() == L' ')) continue; r += c; }
    return r;
}
// * and ? against the whole of the text.
inline bool Wild(const wstring& s, const wstring& p) {
    size_t i = 0, j = 0, star = wstring::npos, back = 0;
    while (i < s.size()) {
        if (j < p.size() && p[j] == L'*') { star = j++; back = i; }
        else if (j < p.size() && (p[j] == L'?' || p[j] == s[i])) { i++; j++; }
        else if (star != wstring::npos) { j = star + 1; i = ++back; }
        else return false;
    }
    while (j < p.size() && p[j] == L'*') j++;
    return j == p.size();
}
inline vector<wstring> SplitBy(const wstring& s, wchar_t by) {
    vector<wstring> r;
    for (size_t i = 0; i <= s.size();) { size_t e = std::min(s.find(by, i), s.size()); wstring t = Trim(s.substr(i, e - i)); if (!t.empty()) r.push_back(t); i = e + 1; }
    return r;
}
// Regular expressions from the ICU library in Windows 10 and later. std::wregex runs out of stack on long text.
class Regex {
    using Open = void* (*)(const wchar_t*, int, unsigned, void*, int*); using Text = void (*)(void*, const wchar_t*, int, int*); using Find = signed char (*)(void*, int, int*); using Close = void (*)(void*); using Limit = void (*)(void*, int, int*);
    struct Api { Open open; Text text; Find find; Close close; Limit limit; };
    static const Api& api() {
        static const Api a = [] { HMODULE m = LoadLibraryExW(L"icu.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); auto g = [&](const char* n) { return m ? GetProcAddress(m, n) : nullptr; }; return Api{ (Open)g("uregex_open"), (Text)g("uregex_setText"), (Find)g("uregex_find"), (Close)g("uregex_close"), (Limit)g("uregex_setTimeLimit") }; }();
        return a;
    }
    void* re = nullptr;
public:
    Regex() {}
    Regex(const Regex&) = delete;
    ~Regex() { if (re) api().close(re); }
    bool set(const wstring& p, bool exact) {
        int e = 0;
        if (!api().open || !api().text || !api().find || !api().close || !api().limit) return false;
        re = api().open(p.c_str(), (int)p.size(), (exact ? 0 : 2) | 8, nullptr, &e);  // 2 ignores case, 8 lets ^ and $ match at each line
        if (e > 0) { if (re) api().close(re); re = nullptr; return false; }
        api().limit(re, 5000, &e);
        return true;
    }
    int test(const wstring& s) { int e = 0; if (!re) return 0; api().text(re, s.c_str(), (int)s.size(), &e); bool hit = api().find(re, 0, &e); return e > 0 ? -1 : hit; }  // -1: it took too long
};

// ---------- rules ----------
// Text:    {what, is: contains|equals|starts|ends|like|regex|any|all|empty, value, matchCase, wholeWords, matchAccents}
//          what: name stem ext path folder contents type target label, or Windows properties such as "System.Title" (or a list of them)
// Numbers: {what, min, max}, either may be left out. what: size folderSize items pathLength modified created opened timeOfDay, or a property. date: true if the property is a date
// Flags:   {what: 'is', value: file|folder|link|readonly|hidden|system|archive|compressed|encrypted|offline|pinned|notIndexed}
// Groups:  {match: all|any|none, rules}, or {match, rules, inside: true} for a folder with such an item directly in it
// "not: true" turns any of them around. A file that can't be tested (no such number, unreadable contents) never passes.
struct Subject {
    const Entry& e;
    const wstring& full;
    const std::atomic<bool>& stop;
    const std::unordered_map<wstring, wstring>& labels;
    std::atomic<int>& unread;
    bool hidden;
    int read = 0;  // 1: contents are in "text", -1: they can't be read
    wstring text;
    Bytes bytes;            // instead of text, when not empty
    wstring folded;         // the contents made ready for comparing, for rules that agree on how
    int foldedFor = -1;
    // Only a few large files are held in memory at once.
    static std::counting_semaphore<>& Room() { static std::counting_semaphore<> s{ 4 }; return s; }
    bool large = false;
    ~Subject() { if (large) Room().release(); }
};
struct Rule {
    bool group = false, inside = false, flip = false, exact = false, whole = false, accents = false, number = false, date = false;
    int cost = 0;
    wchar_t match = L'a';
    vector<std::unique_ptr<Rule>> kids;
    wstring what, is, value;
    vector<wstring> words, props;  // for any, all and like
    double lo = -HUGE_VAL, hi = HUGE_VAL;
    Regex re;

    wstring Fold(const wstring& s) const { wstring r = accents ? s : NoAccents(s); return exact ? r : Lower(std::move(r)); }
    // Returns what is wrong with the rule, or "".
    wstring Set(const J& j, int depth = 0) {
        flip = j[L"not"].b();
        if (j[L"rules"].t == J::Arr) {
            group = true;
            inside = j[L"inside"].b();
            match = (j[L"match"].str(L"all") + L" ")[1];  // the second letter: a[l]l, a[n]y, n[o]ne
            if (depth > 50) return L"The groups are too deep";
            for (auto& k : j[L"rules"].a) { kids.push_back(std::make_unique<Rule>()); if (auto e = kids.back()->Set(k, depth + 1); !e.empty()) return e; cost = std::max(cost, kids.back()->cost); }
            if (inside) cost = std::max(cost, 2);
            std::stable_sort(kids.begin(), kids.end(), [](auto& a, auto& b) { return a->cost < b->cost; });  // slow tests only see what the quick ones let through
            return L"";
        }
        props = j[L"what"].t == J::Arr ? j[L"what"].list() : vector<wstring>{ j[L"what"].str() };
        what = props.empty() ? L"" : props[0];
        exact = j[L"matchCase"].b(); whole = j[L"wholeWords"].b(); accents = j[L"matchAccents"].b(); date = j[L"date"].b();
        is = j[L"is"].str(L"contains");
        static const std::set<wstring> flags{ L"is" }, texts{ L"name", L"stem", L"ext", L"path", L"folder", L"contents", L"type", L"target", L"label" }, nums{ L"size", L"folderSize", L"items", L"pathLength", L"modified", L"created", L"opened", L"timeOfDay" };
        bool prop = what.rfind(L"System.", 0) == 0;
        cost = what == L"contents" ? 4 : what == L"folderSize" || what == L"items" ? 3 : prop || what == L"target" ? 2 : 0;
        number = nums.count(what) || (prop && (j[L"min"].t == J::Num || j[L"max"].t == J::Num));
        if (number) { lo = j[L"min"].num(-HUGE_VAL); hi = j[L"max"].num(HUGE_VAL); return L""; }
        if (what == L"is") { value = j[L"value"].str(); return L""; }
        if (!prop && !texts.count(what)) return L"Rules can't look at \"" + what + L"\"";
        wstring v = j[L"value"].str();
        if (is == L"regex") return re.set(accents ? v : NoAccents(v), exact) ? L"" : L"\"" + v + L"\" isn't a finished regular expression";
        if (is != L"like" && is != L"contains" && is != L"equals" && is != L"starts" && is != L"ends" && is != L"any" && is != L"all" && is != L"empty") return L"Rules don't know \"" + is + L"\"";
        value = Fold(OneLine(v));
        if (is == L"like") { words = SplitBy(value, L';'); for (auto& w : words) if (w == L"*.*") w = L"*"; }
        if (is == L"any" || is == L"all") {  // words, or "several words"
            for (size_t i = 0; i < value.size();) {
                if (value[i] == L' ') { i++; continue; }
                wstring sign = value[i] == L'+' || value[i] == L'-' ? wstring(1, value[i++]) : is == L"all" ? L"+" : L" ";
                bool q = i < value.size() && value[i] == L'"';
                size_t e = std::min(value.find(q ? L'"' : L' ', i + q), value.size());
                wstring w = value.substr(i + q, e - i - q);
                if (!w.empty()) words.push_back(sign + w);
                i = e + 1;
            }
        }
        return L"";
    }
    bool Has(const wstring& s, const wstring& w) const {
        if (!whole) return s.find(w) != wstring::npos;
        auto letter = [](wchar_t c) { return c == L'_' || IsCharAlphaNumericW(c); };
        for (size_t i = 0; !w.empty() && (i = s.find(w, i)) != wstring::npos; i++)
            if ((!i || !letter(s[i - 1]) || !letter(w[0])) && (i + w.size() >= s.size() || !letter(s[i + w.size()]) || !letter(w.back()))) return true;
        return w.empty();
    }
    int TestText(const wstring& raw, bool contents) {
        if (is == L"empty") return Trim(raw).empty();
        if (is == L"regex") return re.test(accents ? raw : NoAccents(raw));
        return Compare(Fold(OneLine(raw)), contents);
    }
    int TestContents(Subject& s) {
        if (!s.bytes.raw.empty() && (is == L"empty" || is == L"regex")) { s.text = s.bytes.Text(); s.bytes.raw.clear(); }
        if (is == L"empty" || is == L"regex") return TestText(s.text, true);
        if (int how = accents * 2 + exact; s.foldedFor != how) {
            s.folded = s.bytes.raw.empty() ? Fold(OneLine(s.text)) : FoldBytes(s.bytes.raw);
            s.foldedFor = how;
        }
        return Compare(s.folded, true);
    }
    // The same as Fold(OneLine(text)), a letter at a time.
    wstring FoldBytes(const string& raw) const {
        std::array<wchar_t, 256> to;  // 0 leaves it out
        for (int i = 0; i < 256; i++) { wstring c = OneLine(wstring(1, Bytes::Letters()[i])); c = Fold(c); to[i] = c.empty() ? 0 : c[0]; }
        wstring r(raw.size(), 0);
        size_t n = 0;
        wchar_t last = 0;
        for (unsigned char b : raw) { wchar_t c = to[b]; if (!c || (c == L' ' && last == L' ')) continue; r[n++] = last = c; }
        r.resize(n);
        return r;
    }
    int Compare(const wstring& s, bool contents) const {
        if (is == L"contains") return Has(s, value);
        if (is == L"equals") return s == value;
        if (is == L"starts") return s.rfind(value, 0) == 0;
        if (is == L"ends") return s.size() >= value.size() && !s.compare(s.size() - value.size(), wstring::npos, value);
        if (is == L"like") return std::any_of(words.begin(), words.end(), [&](const wstring& w) { return Wild(s, contents ? L"*" + w + L"*" : w); });
        bool some = false, wanted = false;
        for (auto& w : words) {
            bool hit = Has(s, w.substr(1));
            if (w[0] == L'+' ? !hit : w[0] == L'-' && hit) return false;
            if (w[0] == L' ') { wanted = true; some |= hit; }
        }
        return some || !wanted;
    }
    // A search for Everything that finds at least all that can pass, or "" if there is none. "narrow" is set if it leaves much out.
    // Only plain letters are used, since the two may not agree on others.
    wstring Hint(bool& narrow) const {
        if (flip || inside) return L"";
        if (group) {
            wstring r;
            if (match == L'o') return L"";
            bool all = match == L'l', some = false;
            for (auto& k : kids) {
                bool n = false;
                wstring h = k->Hint(n);
                if (h.empty()) { if (all) continue; return L""; }
                r += (r.empty() ? L"" : all ? L" " : L"|") + h;
                some |= n;
            }
            narrow = some;
            return r.empty() ? r : L"<" + r + L">";
        }
        if (what == L"is") return value == L"file" ? L"<file:>" : value == L"folder" ? L"<folder:>" : L"";
        if (what == L"size" && (lo > 0 || hi < 1e18)) {
            wstring r = L"file:";
            if (lo > 0) r += L" size:>=" + std::to_wstring((uint64_t)std::min(lo, 1e18));
            if (hi < 1e18) r += L" size:<=" + std::to_wstring((uint64_t)std::max(hi, 0.0));
            narrow = true;
            return L"<<" + r + L">|<file: size:unknown>>";
        }
        if (what == L"modified") {  // to the day, with room for time zones
            wstring r;
            for (bool from : { true, false }) if (double ms = from ? lo - 2 * 864e5 : hi + 2 * 864e5; ms > 0 && ms < 4e12) {
                FILETIME f = FromMs(ms);
                SYSTEMTIME t;
                FileTimeToSystemTime(&f, &t);
                wchar_t b[40];
                swprintf_s(b, L"%sdm:%s%04d-%02d-%02d", r.empty() ? L"" : L" ", from ? L">=" : L"<=", t.wYear, t.wMonth, t.wDay);
                r += b;
            }
            narrow = !r.empty();
            return r.empty() ? r : L"<" + r + L">";
        }
        if (what != L"name" && what != L"stem" && what != L"path" && what != L"folder" && what != L"ext") return L"";
        auto pieces = [&](const wstring& s) {
            wstring r, p;
            for (size_t i = 0; i <= s.size(); i++) {
                wchar_t c = i < s.size() ? s[i] : L' ';
                if (c > L' ' && c < 0x7F && !wcschr(L"\"*?:/<>|", c)) { p += c; continue; }
                if (p.size() > 1) r += (r.empty() ? L"\"" : L" \"") + p + L"\"";
                p.clear();
            }
            return r;
        };
        wstring r;
        if (is == L"like") {
            for (auto& w : words) { wstring p = pieces(what == L"ext" && !w.empty() && w[0] != L'*' ? L"." + w : w); if (p.empty()) return L""; r += (r.empty() ? L"<" : L"|<") + p + L">"; }
        } else if (is == L"any" || is == L"all") {
            for (auto& w : words) if (w[0] == L'+') if (wstring p = pieces(w.substr(1)); !p.empty()) r += (r.empty() ? L"" : L" ") + p;
        } else if (is == L"contains" || is == L"equals" || is == L"starts" || is == L"ends") r = pieces(what == L"ext" && !value.empty() && (is == L"equals" || is == L"starts") ? L"." + value : value);
        narrow = !r.empty();
        return r.empty() ? r : L"<" + r + L">";
    }
    static wstring Target(const Subject& s) {
        if (!(s.e.attr & FILE_ATTRIBUTE_REPARSE_POINT)) return Ext(s.e.name) == L".lnk" ? ReadProp(s.full, L"System.Link.TargetParsingPath", s.stop).text : L"";
        HANDLE h = CreateFileW(LongPath(s.full).c_str(), 0, 7, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
        if (h == INVALID_HANDLE_VALUE) return L"";
        wchar_t b[4096];
        DWORD n = GetFinalPathNameByHandleW(h, b, 4096, 0);
        CloseHandle(h);
        wstring r = n && n < 4096 ? b : L"";
        if (r.rfind(L"\\\\?\\UNC\\", 0) == 0) return L"\\" + r.substr(7);
        return r.rfind(L"\\\\?\\", 0) == 0 ? r.substr(4) : r;
    }
    static bool IsLink(const Subject& s) {
        if (!(s.e.attr & FILE_ATTRIBUTE_REPARSE_POINT)) { wstring x = Ext(s.e.name); return !s.e.isDir() && (x == L".lnk" || x == L".url"); }
        WIN32_FIND_DATAW f;  // files kept in the cloud are reparse points too
        HANDLE h = FindFirstFileW(LongPath(s.full).c_str(), &f);
        if (h == INVALID_HANDLE_VALUE) return false;
        FindClose(h);
        return f.dwReserved0 == IO_REPARSE_TAG_SYMLINK || f.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT;
    }
    // 1 yes, 0 no, -1 can't tell
    int Ask(Subject& s) {
        const Entry& e = s.e;
        if (what == L"is") {
            if (value == L"file") return !e.isDir();
            if (value == L"folder") return e.isDir();
            if (value == L"link") return IsLink(s);
            static const std::map<wstring, DWORD> m{ { L"readonly", 1 }, { L"hidden", 2 }, { L"system", 4 }, { L"archive", 0x20 }, { L"compressed", 0x800 }, { L"encrypted", 0x4000 }, { L"offline", 0x1000 | 0x400000 }, { L"pinned", 0x80000 }, { L"notIndexed", 0x2000 } };
            auto it = m.find(value);
            return it == m.end() ? -1 : (e.attr & it->second) != 0;
        }
        if (number) {
            double v = 0;
            if (what == L"size") { if (e.isDir()) return -1; v = (double)e.size; }
            else if (what == L"folderSize") { if (!e.isDir()) return -1; v = (double)FolderSize(s.full, s.stop); }
            else if (what == L"items") { if (!e.isDir()) return -1; vector<Entry> in; DWORD err = 0; if (!ListFolder(s.full, true, in, err)) return -1; v = (double)in.size(); }
            else if (what == L"pathLength") v = (double)s.full.size();
            else if (what == L"modified") v = ToMs(e.mt);
            else if (what == L"created") v = ToMs(e.ct);
            else if (what == L"timeOfDay") { SYSTEMTIME u, l; FileTimeToSystemTime(&e.mt, &u); SystemTimeToTzSpecificLocalTime(nullptr, &u, &l); v = l.wHour * 60 + l.wMinute; }
            else if (what == L"opened") { WIN32_FILE_ATTRIBUTE_DATA d; if (!GetFileAttributesExW(LongPath(s.full).c_str(), GetFileExInfoStandard, &d)) return -1; v = ToMs(d.ftLastAccessTime); }
            else {
                Cell c;
                for (auto& p : props) if (c = ReadProp(s.full, p.c_str(), s.stop); c.has) break;
                if (!c.has && what != L"System.Rating") return -1;
                v = !c.has ? 0 : date ? c.num / 10000 - 11644473600000.0 : c.num;
            }
            return v >= lo && v <= hi;
        }
        if (what == L"contents") {
            if (e.isDir()) return -1;
            if (!s.read) {
                if (e.size > (8u << 20) && !s.large) { Subject::Room().acquire(); s.large = true; }
                s.read = ReadWords(s.full, s.text, s.bytes, s.stop) ? 1 : -1;
                if (s.read < 0 && !s.stop) s.unread++;
            }
            return s.read < 0 ? -1 : TestContents(s);
        }
        if (what == L"name") return TestText(e.name, false);
        if (what == L"path") return TestText(s.full, false);
        if (what == L"folder") return TestText(Parent(s.full), false);
        if (what == L"type") return TestText(TypeName(e), false);
        if (what == L"target") return TestText(Target(s), false);
        if (what == L"ext" || what == L"stem") { wstring x = e.isDir() ? L"" : Ext(e.name); return TestText(what == L"ext" ? (x.empty() ? x : x.substr(1)) : e.name.substr(0, e.name.size() - x.size()), false); }
        if (what == L"label") { auto it = s.labels.find(Lower(s.full)); return TestText(it == s.labels.end() ? L"" : it->second, false); }
        bool hit = false;
        for (auto& p : props) {
            wstring t = ReadProp(s.full, p.c_str(), s.stop).text;
            bool list = p == L"System.Keywords" || p == L"System.Music.Artist" || p == L"System.Author" || p == L"System.Music.Genre";
            int r = TestText(t, false);
            if (r != 1 && list && is != L"empty") for (auto& x : SplitBy(t, L';')) if ((r = TestText(x, false)) == 1) break;  // each tag by itself
            if (is == L"empty" ? r != 1 : r == 1) { hit = true; break; }
        }
        return is == L"empty" ? !hit : hit;
    }
    bool Pass(Subject& s) {
        if (s.stop) return false;
        if (!group) { int r = Ask(s); return r >= 0 && (r == 1) != flip; }
        if (!inside) return All(s) != flip;
        vector<Entry> in;
        DWORD err = 0;
        if (!s.e.isDir() || !ListFolder(s.full, s.hidden, in, err)) return false;
        bool hit = false;
        for (auto& x : in) { wstring p = Join(s.full, x.name); Subject k{ x, p, s.stop, s.labels, s.unread, s.hidden }; if (All(k)) { hit = true; break; } }
        return hit != flip;
    }
    bool All(Subject& s) {
        if (kids.empty()) return true;
        bool all = match == L'l';
        for (auto& k : kids) if (k->Pass(s) != all) return match == L'n';
        return match != L'n';
    }
};
// What to leave out: names, wildcards, or paths. "node_modules\*" keeps the folder and skips what is in it.
struct Skips {
    struct One { wstring p; bool path, within; };
    vector<One> v;
    explicit Skips(const wstring& s) {
        for (auto& x : SplitBy(Lower(s), L';')) {
            One o{ x, false, x.size() > 2 && !x.compare(x.size() - 2, 2, L"\\*") };
            if (o.within) o.p.resize(x.size() - 2);
            while (o.p.size() > 3 && o.p.back() == L'\\') o.p.pop_back();
            o.path = o.p.find(L'\\') != wstring::npos || (o.p.size() > 1 && o.p[1] == L':');
            if (o.path && o.p[0] != L'*' && !Rooted(o.p)) o.p = L"*\\" + (o.p[0] == L'\\' ? o.p.substr(1) : o.p);
            v.push_back(o);
        }
    }
    // 0 keep, 1 don't look inside, 2 leave out
    int test(const wstring& name, const wstring& full) const {
        if (v.empty()) return 0;
        int r = 0;
        wstring n = Lower(name), f = Lower(full);
        for (auto& o : v) if (Wild(o.path ? f : n, o.p)) r = std::max(r, o.within ? 1 : 2);
        return r;
    }
};

// ---------- looking through folders ----------
struct FindNews { int looked = 0, found = 0, unread = 0; };
inline J FindFiles(const J& o, const Stop& stop, const std::unordered_map<wstring, wstring>& labels, const std::function<void(const FindNews&)>& news, wstring& problem) {
    J rules = J::Array(), top = J::Object();
    auto add = [&](std::initializer_list<std::pair<const wchar_t*, J>> x) { J r = J::Object(); for (auto& p : x) r.set(p.first, p.second); rules.push(r); };
    wstring kind = o[L"kind"].str(o[L"where"].t == J::Obj ? L"both" : L"files"), names = o[L"names"].str(), text = o[L"contains"].str();
    if (kind == L"files" || kind == L"folders") add({ { L"what", L"is" }, { L"value", kind == L"files" ? L"file" : L"folder" } });
    if (!names.empty()) add({ { L"what", L"name" }, { L"is", L"like" }, { L"value", names }, { L"matchAccents", J(true) } });
    auto range = [&](const wchar_t* what, double lo, double hi) { J r = J::Object(); r.set(L"what", what); if (lo > -HUGE_VAL) r.set(L"min", lo); if (hi < HUGE_VAL) r.set(L"max", hi); return r; };
    double lo = o[L"minSize"].num(-1), hi = o[L"maxSize"].num(-1), after = o[L"after"].num(0), before = o[L"before"].num(0);
    if (lo >= 0 || hi >= 0) {  // sizes say nothing about folders
        J g = J::Array(), any = J::Object(), dir = J::Object();
        g.push(dir.set(L"what", L"is").set(L"value", L"folder")).push(range(L"size", lo >= 0 ? lo : -HUGE_VAL, hi >= 0 ? hi : HUGE_VAL));
        rules.push(any.set(L"match", L"any").set(L"rules", g));
    }
    if (after || before) rules.push(range(L"modified", after ? after : -HUGE_VAL, before ? before : HUGE_VAL));
    if (o[L"stars"].i()) rules.push(range(L"System.Rating", o[L"stars"].i(), HUGE_VAL));
    for (auto& t : o[L"tags"].list()) add({ { L"what", L"System.Keywords" }, { L"is", L"equals" }, { L"value", t }, { L"matchAccents", J(true) } });
    if (!text.empty()) add({ { L"what", L"contents" }, { L"value", text }, { L"matchCase", o[L"matchCase"] }, { L"matchAccents", J(true) } });
    if (o[L"where"].t == J::Obj) rules.push(o[L"where"]);
    top.set(L"match", L"all").set(L"rules", rules);

    Rule first;
    problem = first.Set(top);
    if (!problem.empty()) return J();
    Skips skip(o[L"skip"].str());
    bool deep = o[L"deep"].b(true), hid = o[L"hidden"].b(false);
    size_t limit = (size_t)o[L"limit"].num(100000);
    std::atomic<int> looked{ 0 }, unread{ 0 };
    std::atomic<size_t> found{ 0 };
    std::mutex mx, talk;
    std::condition_variable room, work;
    struct Job { Entry e; wstring full; size_t base, n; };  // n: its place in a list that was given, or which folder to look in
    std::deque<Job> q;
    bool done = false;
    struct Hit { size_t n; wstring order; J item; };
    vector<Hit> hits;
    ULONGLONG told = GetTickCount64();
    auto tell = [&](bool now) { std::unique_lock l(talk, std::try_to_lock); if (!l || !news || (!now && GetTickCount64() - told < 250)) return; told = GetTickCount64(); news({ looked, (int)std::min(found.load(), limit), unread }); };
    auto test = [&](Rule& rule, const Job& j) {
        Subject s{ j.e, j.full, *stop, labels, unread, hid };
        bool ok = found < limit && rule.Pass(s);
        looked++;
        if (ok && !*stop && found++ < limit) {
            J r;
            r.set(L"path", j.full).set(L"name", j.e.name).set(L"rel", j.full.substr(std::min(j.base, j.full.size()))).set(L"isDir", J(j.e.isDir())).set(L"size", (double)j.e.size).set(L"modified", ToMs(j.e.mt)).set(L"ext", j.e.isDir() ? L"" : Ext(j.e.name));
            // By folder, whichever thread was first. A folder's own files come before those further in.
            wstring dir = Parent(j.full) + L"\\", order;
            std::replace(dir.begin(), dir.end(), L'\\', L'\x1');
            order = Lower(dir + L'\x1' + j.e.name);
            std::lock_guard l(mx);
            hits.push_back({ j.n, std::move(order), std::move(r) });
        }
        tell(false);
    };
    // Tests that open files are shared out. The rest are quicker than handing them over.
    vector<std::thread> crew;
    if (first.cost >= 2) for (unsigned i = std::clamp(std::thread::hardware_concurrency() / 2, 1u, 12u); i; i--) crew.emplace_back([&] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        {
            Rule mine;  // a regular expression can't be shared
            mine.Set(top);
            for (;;) {
                std::unique_lock l(mx);
                work.wait(l, [&] { return done || !q.empty(); });
                if (q.empty()) break;
                Job j = std::move(q.front());
                q.pop_front();
                l.unlock();
                room.notify_one();
                if (!*stop) test(mine, j);
            }
        }
        CoUninitialize();
    });
    auto give = [&](Rule& rule, Entry e, wstring full, size_t base, size_t n) {
        Job j{ std::move(e), std::move(full), base, n };
        if (crew.empty()) return test(rule, j);
        std::unique_lock l(mx);
        room.wait(l, [&] { return q.size() < 2000; });
        q.push_back(std::move(j));
        l.unlock();
        work.notify_one();
    };
    std::unordered_set<wstring> seen;
    vector<wstring> roots;
    for (auto& r : o[L"dirs"].list()) if (auto d = CleanPath(r); !d.empty()) roots.push_back(d);
    auto cut = [](const wstring& base) { return base.size() + (base.back() != L'\\'); };
    size_t count = 0;
    if (o[L"from"].t == J::Arr) {  // only these, and only those inside the folders if there are any
        for (auto& p : o[L"from"].list()) {
            if (*stop || found >= limit) break;
            auto in = std::find_if(roots.begin(), roots.end(), [&](const wstring& r) { return !SameText(p, r) && Under(p, r); });
            if ((!roots.empty() && in == roots.end()) || (in != roots.end() && !deep && !SameText(Parent(p), *in)) || !seen.insert(Lower(p)).second) continue;
            bool out = skip.test(Leaf(p), p) == 2;
            for (wstring up = Parent(p); !out && !skip.v.empty() && up.size() > (in == roots.end() ? 3 : in->size()); up = Parent(up)) out = skip.test(Leaf(up), up) > 0;
            WIN32_FILE_ATTRIBUTE_DATA d;
            if (out || !GetFileAttributesExW(LongPath(p).c_str(), GetFileExInfoStandard, &d) || (!hid && (d.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN))) continue;
            Entry e;
            e.name = Leaf(p); e.attr = d.dwFileAttributes; e.mt = d.ftLastWriteTime; e.ct = d.ftCreationTime; e.size = (uint64_t)d.nFileSizeHigh << 32 | d.nFileSizeLow;
            give(first, std::move(e), p, in == roots.end() ? 0 : cut(*in), count++);
        }
    } else {
        struct Dir { wstring path; size_t root; };
        vector<Dir> todo;
        for (size_t i = roots.size(); i; i--) todo.push_back({ roots[i - 1], i - 1 });
        std::unordered_set<wstring> read;  // folders the walk has dealt with
        std::mutex rm;
        std::condition_variable walked;
        std::atomic<bool> halt{ false };
        std::atomic<uint64_t> files{ 0 };
        bool finished = false;
        auto visitor = [&] {
            auto mine = std::make_shared<Rule>();
            mine->Set(top);
            return [&, mine](const Dir& d, vector<Dir>& into) {
                { std::lock_guard l(rm); if (!read.insert(Lower(d.path)).second) return; }  // one folder inside another
                vector<Entry> v;
                DWORD err = 0;
                ListFolder(d.path, hid, v, err);
                for (auto& e : v) {
                    if (*stop) break;
                    if (!e.isDir()) files++;
                    wstring full = Join(d.path, e.name);
                    int s = skip.test(e.name, full);
                    if (s == 2) continue;
                    if (ReadAhead::Into(e) && deep && !s) into.push_back({ full, d.root });
                    give(*mine, std::move(e), std::move(full), cut(roots[d.root]), d.root);
                }
            };
        };
        auto look = [&] { EachFolder(std::move(todo), [&] { return halt || *stop || found >= limit; }, visitor); };
        // A small tree is done in no time. In a large one Everything may know what is worth a look, if the rules have something to go by.
        bool narrow = false;
        wstring hint = deep ? first.Hint(narrow) : L"";
        std::thread walk;
        if (narrow) walk = std::thread([&] {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            look();
            CoUninitialize();
            { std::lock_guard l(rm); finished = true; }
            walked.notify_all();
        });
        else look();
        std::unique_lock l(rm);
        if (narrow && !walked.wait_for(l, std::chrono::milliseconds(100), [&] { return finished; })) {
            l.unlock();
            vector<Entry> likely;
            const uint64_t counted = files;
            uint64_t known = 0;
            bool ok = true;
            for (auto& r : roots) {
                // Does it know the folder, with sizes and dates, and at least as much as has been seen by now?
                ok = ok && EverythingWait(L"file: " + EverythingUnder(r), 50, 4 | 16, 0x1 | 0x10 | 0x40, *stop, [&](const COPYDATASTRUCT* cd) {
                    known += ((const EvList*)cd->lpData)->total;
                    auto v = EverythingParse(cd);
                    return std::any_of(v.begin(), v.end(), [](const Entry& e) { return e.size != UINT64_MAX && e.mt.dwHighDateTime && e.mt.dwHighDateTime != MAXDWORD; });
                }) && EverythingWait(EverythingUnder(r) + L" " + hint, 20000, 4, 0x1 | 0x2 | 0x100, *stop, [&](const COPYDATASTRUCT* cd) {
                    auto* list = (const EvList*)cd->lpData;
                    if (list->count != list->total) return false;  // so many that the walk is as good
                    auto v = EverythingParse(cd);
                    if (v.size() != list->count) return false;
                    for (auto& e : v) likely.push_back(std::move(e));
                    return true;
                });
            }
            if (ok && known >= counted) {
                halt = true;
                walk.join();
                std::unordered_map<wstring, bool> open;  // would the walk have gone into this folder?
                std::function<bool(const wstring&, const wstring&)> enters = [&](const wstring& d, const wstring& root) {
                    if (SameText(d, root)) return true;
                    if (d.size() <= root.size()) return false;
                    auto [it, fresh] = open.try_emplace(Lower(d), false);
                    if (!fresh) return it->second;
                    DWORD a = GetFileAttributesW(LongPath(d).c_str());
                    bool yes = a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_REPARSE_POINT) && (hid || !Unseen(a, Leaf(d))) && !skip.test(Leaf(d), d) && enters(Parent(d), root);
                    return open[Lower(d)] = yes;
                };
                for (auto& e : likely) {
                    if (*stop || found >= limit) break;
                    wstring p = Join(e.dir, e.name), up = Parent(p);
                    if (read.count(Lower(up)) || !seen.insert(Lower(p)).second) continue;
                    auto in = std::find_if(roots.begin(), roots.end(), [&](const wstring& r) { return !SameText(p, r) && Under(p, r) && enters(up, r); });
                    WIN32_FILE_ATTRIBUTE_DATA d;
                    if (in == roots.end() || skip.test(e.name, p) == 2 || !GetFileAttributesExW(LongPath(p).c_str(), GetFileExInfoStandard, &d) || (!hid && Unseen(d.dwFileAttributes, e.name))) continue;
                    Entry x;
                    x.name = e.name; x.attr = d.dwFileAttributes; x.mt = d.ftLastWriteTime; x.ct = d.ftCreationTime;
                    if (!x.isDir()) x.size = (uint64_t)d.nFileSizeHigh << 32 | d.nFileSizeLow;
                    give(first, std::move(x), p, cut(*in), in - roots.begin());
                }
            }
        } else l.unlock();
        if (walk.joinable()) walk.join();
    }
    { std::lock_guard l(mx); done = true; }
    work.notify_all();
    for (auto& t : crew) t.join();
    std::sort(hits.begin(), hits.end(), [](auto& a, auto& b) { return a.n != b.n ? a.n < b.n : a.order < b.order; });
    tell(true);
    J r = J::Array();
    for (auto& h : hits) r.push(std::move(h.item));
    return r;
}
