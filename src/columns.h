// Column values from Windows metadata, plus sorting and grouping by any column.
#pragma once
#include "files.h"
#include <bcrypt.h>
#include <execution>
#include <propsys.h>
#include <propvarutil.h>
#include <set>

enum { C_NAME = 0, C_DATE = 1, C_TYPE = 2, C_SIZE = 3, C_FOLDER = 5, C_ATTR = 6, C_CREATED = 7, C_FOLDERSIZE = 99, C_ADDON = 100, C_PROP = 1000 };

struct PropDef { const wchar_t *cat, *prop, *title; int w; bool right; };
inline const PropDef kProps[] = {
    { L"Dates", L"System.DateAccessed", L"Last opened", 140, true },
    { L"Dates", L"System.Photo.DateTaken", L"Date taken", 140, true },
    { L"General", L"System.FileOwner", L"Owner", 130, false },
    { L"General", L"System.Comment", L"Comment", 160, false },
    { L"General", L"System.Keywords", L"Tags", 120, false },
    { L"General", L"System.Rating", L"Rating", 84, false },
    { L"Video", L"System.Media.Duration", L"Length", 70, true },
    { L"Video", L"System.Video.FrameWidth", L"Frame width", 80, true },
    { L"Video", L"System.Video.FrameHeight", L"Frame height", 80, true },
    { L"Video", L"System.Video.FrameRate", L"Frame rate", 110, true },
    { L"Video", L"System.Video.TotalBitrate", L"Total bitrate", 90, true },
    { L"Audio", L"System.Music.Artist", L"Artist", 140, false },
    { L"Audio", L"System.Music.AlbumTitle", L"Album", 140, false },
    { L"Audio", L"System.Title", L"Title", 160, false },
    { L"Audio", L"System.Music.TrackNumber", L"Track", 50, true },
    { L"Audio", L"System.Music.Genre", L"Genre", 90, false },
    { L"Audio", L"System.Media.Year", L"Year", 50, true },
    { L"Audio", L"System.Audio.EncodingBitrate", L"Audio bitrate", 90, true },
    { L"Audio", L"System.Audio.SampleRate", L"Sample rate", 80, true },
    { L"Pictures", L"System.Image.Dimensions", L"Dimensions", 100, true },
    { L"Pictures", L"System.Image.BitDepth", L"Bit depth", 65, true },
    { L"Pictures", L"System.Photo.CameraModel", L"Camera", 120, false },
    { L"Pictures", L"System.Photo.ExposureTime", L"Exposure", 80, true },
    { L"Pictures", L"System.Photo.FNumber", L"Aperture", 65, true },
    { L"Pictures", L"System.Photo.ISOSpeed", L"ISO", 65, true },
    { L"Documents", L"System.Author", L"Author", 140, false },
    { L"Documents", L"System.Document.PageCount", L"Pages", 55, true },
    { L"Documents", L"System.Document.WordCount", L"Words", 65, true },
    { L"Programs", L"System.FileVersion", L"File version", 100, false },
    { L"Programs", L"System.Software.ProductName", L"Product", 140, false },
    { L"Programs", L"System.Company", L"Company", 130, false },
    { L"Checksums", L"#MD5", L"MD5", 230, false },
    { L"Checksums", L"#SHA256", L"SHA-256", 440, false },
};
struct Cell { wstring text; double num = 0; bool has = false, ready = false; };

inline wstring HashFile(const wstring& path, LPCWSTR alg, const std::atomic<bool>& stop) {
    BCRYPT_ALG_HANDLE a = nullptr;
    BCRYPT_HASH_HANDLE h = nullptr;
    wstring r;
    HANDLE f = CreateFileW(LongPath(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (f == INVALID_HANDLE_VALUE) return r;
    if (!BCryptOpenAlgorithmProvider(&a, alg, nullptr, 0) && !BCryptCreateHash(a, &h, nullptr, 0, nullptr, 0, 0)) {
        vector<UCHAR> b(1 << 20);
        DWORD n = 0, len = 0, got;
        BOOL ok;
        while ((ok = ReadFile(f, b.data(), (DWORD)b.size(), &n, nullptr)) && n && !stop) BCryptHashData(h, b.data(), n, 0);
        BCryptGetProperty(a, BCRYPT_HASH_LENGTH, (PUCHAR)&len, 4, &got, 0);
        if (ok && !stop && !BCryptFinishHash(h, b.data(), len, 0)) for (DWORD i = 0; i < len; i++) { wchar_t x[3]; swprintf_s(x, L"%02x", b[i]); r += x; }
    }
    if (h) BCryptDestroyHash(h);
    if (a) BCryptCloseAlgorithmProvider(a, 0);
    CloseHandle(f);
    return r;
}
inline wstring (*g_extraProp)(const wstring& path, const wstring& prop) = nullptr;  // tags, ratings and comments Windows doesn't see (meta.h)
inline Cell ReadStored(const wstring& path, const wchar_t* prop, const std::atomic<bool>& stop) {
    Cell c;
    c.ready = true;
    if (*prop == L'#') { if (!IsDir(path)) c.text = HashFile(path, prop[1] == L'M' ? BCRYPT_MD5_ALGORITHM : BCRYPT_SHA256_ALGORITHM, stop); return c; }
    Com<IShellItem2> it;
    PROPERTYKEY k;
    PROPVARIANT v;
    PropVariantInit(&v);
    if (FAILED(PSGetPropertyKeyFromName(prop, &k)) || FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&it))) || FAILED(it->GetProperty(k, &v)) || v.vt == VT_EMPTY) return c;
    LPWSTR s = nullptr;
    if (SUCCEEDED(PSFormatForDisplayAlloc(k, v, PDFF_DEFAULT, &s)) && s) for (wchar_t* p = s; *p; p++) if (*p != 0x200E && *p != 0x200F && *p != 0x202A && *p != 0x202C) c.text += *p;
    CoTaskMemFree(s);
    if (v.vt == VT_FILETIME) { c.num = (double)((uint64_t)v.filetime.dwHighDateTime << 32 | v.filetime.dwLowDateTime); c.has = true; }
    else if (v.vt != VT_LPWSTR && !(v.vt & VT_VECTOR)) c.has = SUCCEEDED(PropVariantToDouble(v, &c.num));
    PropVariantClear(&v);
    return c;
}
inline Cell ReadProp(const wstring& path, const wchar_t* prop, const std::atomic<bool>& stop) {
    Cell c = ReadStored(path, prop, stop);
    bool rating = !wcscmp(prop, L"System.Rating");
    if (g_extraProp && c.text.empty() && (rating || !wcscmp(prop, L"System.Keywords") || !wcscmp(prop, L"System.Comment"))) { c.text = g_extraProp(path, prop); c.has = false; if (rating) { c.num = _wtoi(c.text.c_str()); c.has = c.num > 0; } }
    else if (rating && c.has) c.num = c.num < 1 ? 0 : c.num < 13 ? 1 : c.num < 38 ? 2 : c.num < 63 ? 3 : c.num < 88 ? 4 : 5;
    if (rating) c.text = !c.has || c.num < 1 ? L"" : std::to_wstring((int)c.num) + (c.num == 1 ? L" star" : L" stars");
    return c;
}

// Values already worked out, shared by drawing, sorting and grouping.
class CellCache {
    std::mutex mx;
    std::unordered_map<wstring, Cell> m;
public:
    static wstring Stamp(const Entry& e) { wchar_t b[24]; swprintf_s(b, L"%08x%08x", e.mt.dwHighDateTime, e.mt.dwLowDateTime); return b; }
    static wstring Key(int col, const wstring& path, const wstring& stamp) { return std::to_wstring(col) + L"|" + stamp + L"|" + path; }
    // False when nobody has asked for it yet; asking marks it as wanted.
    bool get(const wstring& key, Cell& c, bool claim) {
        std::lock_guard l(mx);
        auto it = m.find(key);
        if (it != m.end()) { c = it->second; return true; }
        if (claim) m[key];
        return false;
    }
    void put(const wstring& key, Cell c) { std::lock_guard l(mx); if (m.size() > 300000) m.clear(); c.ready = true; m[key] = std::move(c); }
    void drop(const wstring& key) { std::lock_guard l(mx); m.erase(key); }
    void clear() { std::lock_guard l(mx); m.clear(); }
};
inline CellCache g_cells;

inline wstring TypeName(const Entry& e) {
    if (e.set && !e.set->kind.empty()) return e.set->kind;
    static std::mutex mx;
    static std::unordered_map<wstring, wstring> names;
    wstring x = e.isDir() ? L"<dir>" : Ext(e.name);
    std::lock_guard l(mx);
    auto it = names.find(x);
    if (it != names.end()) return it->second;
    SHFILEINFOW fi{};
    SHGetFileInfoW((L"x" + (e.isDir() ? L"" : x)).c_str(), e.isDir() ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL, &fi, sizeof fi, SHGFI_TYPENAME | SHGFI_USEFILEATTRIBUTES);
    return names[x] = fi.szTypeName;
}
inline wstring AttrText(DWORD a) {
    wstring r;
    for (auto& p : { std::pair<DWORD, wchar_t>{ FILE_ATTRIBUTE_READONLY, L'R' }, { FILE_ATTRIBUTE_HIDDEN, L'H' }, { FILE_ATTRIBUTE_SYSTEM, L'S' }, { FILE_ATTRIBUTE_ARCHIVE, L'A' }, { FILE_ATTRIBUTE_COMPRESSED, L'C' }, { FILE_ATTRIBUTE_ENCRYPTED, L'E' }, { FILE_ATTRIBUTE_REPARSE_POINT, L'L' } })
        if (a & p.first) r += p.second;
    return r;
}
inline Cell ValueFor(const Entry& e, const wstring& full, int col, const std::atomic<bool>& stop) {
    Cell c;
    auto date = [&](const FILETIME& f) { c.num = (double)((uint64_t)f.dwHighDateTime << 32 | f.dwLowDateTime); c.has = true; };
    switch (col) {
    case C_NAME: c.text = e.shown(); return c;
    case C_DATE: date(e.mt); return c;
    case C_CREATED: date(e.ct); return c;
    case C_TYPE: c.text = TypeName(e); return c;
    case C_ATTR: c.text = AttrText(e.attr); return c;
    case C_FOLDER: c.text = e.dir; return c;
    case C_SIZE:
        c.num = (double)e.size;
        c.has = !e.isDir();
        if (e.isDir()) g_cells.get(CellCache::Key(C_FOLDERSIZE, full, CellCache::Stamp(e)), c, false);
        return c;
    }
    wstring key = CellCache::Key(col, full, CellCache::Stamp(e));
    if ((!g_cells.get(key, c, false) || !c.ready) && col >= C_PROP && !stop) { c = ReadProp(full, kProps[col - C_PROP].prop, stop); if (!stop) g_cells.put(key, c); }
    return c;
}
inline std::pair<int, wstring> GroupFor(const Entry& e, const Cell& c, int col, const FILETIME& now) {
    if (col == C_DATE || col == C_CREATED) { int g = DateGroup(col == C_DATE ? e.mt : e.ct, now); return { g, kGroups[g] }; }
    if (col == C_NAME) { wchar_t x = e.shown().empty() ? L'#' : (wchar_t)(UINT_PTR)CharUpperW((LPWSTR)(UINT_PTR)e.shown()[0]); return IsCharAlphaW(x) ? std::pair<int, wstring>{ 1, wstring(1, x) } : x >= L'0' && x <= L'9' ? std::pair<int, wstring>{ 0, L"0 - 9" } : std::pair<int, wstring>{ 2, L"Other" }; }
    if (col == C_SIZE) {
        if (!c.has) return { 0, L"Folders" };
        static const std::pair<double, const wchar_t*> b[] = { { 1, L"Empty" }, { 102400, L"Tiny (under 100 KB)" }, { 1048576, L"Small (under 1 MB)" }, { 104857600, L"Medium (under 100 MB)" }, { 1073741824, L"Large (under 1 GB)" } };
        for (int i = 0; i < 5; i++) if (c.num < b[i].first) return { i + 1, b[i].second };
        return { 6, L"Huge (1 GB and up)" };
    }
    if (col == C_TYPE && e.isDir()) return { 0, c.text };
    return c.text.empty() ? std::pair<int, wstring>{ 2, L"No value" } : std::pair<int, wstring>{ 1, c.text };
}
// Sorts, and fills groups when groupBy >= 0. May read metadata, so run it off the UI thread.
inline void Organize(vector<Entry>& v, const wstring& base, int sort, bool desc, int groupBy, vector<wstring>& groups, const std::atomic<bool>& stop, const vector<std::pair<int, bool>>& then = {}) {
    struct K { Cell s; int rank = 0; wstring label; vector<Cell> more; };
    vector<K> k(v.size());
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    for (size_t i = 0; i < v.size() && !stop; i++) {
        wstring full = At(base, v[i]);
        k[i].s = ValueFor(v[i], full, sort, stop);
        for (auto& t : then) k[i].more.push_back(ValueFor(v[i], full, t.first, stop));
        if (groupBy >= 0) std::tie(k[i].rank, k[i].label) = GroupFor(v[i], groupBy == sort ? k[i].s : ValueFor(v[i], full, groupBy, stop), groupBy, now);
    }
    if (stop) return;
    bool dates = groupBy == C_DATE || groupBy == C_CREATED;
    bool gdesc = groupBy == sort && desc != dates;
    vector<int> ix(v.size());
    for (size_t i = 0; i < ix.size(); i++) ix[i] = (int)i;
    auto order = [](const Cell& x, const Cell& y, bool down) {
        bool ea = !x.has && x.text.empty(), eb = !y.has && y.text.empty();
        if (ea != eb) return ea ? 1 : -1;  // blanks always go last
        int c = x.has && y.has ? (x.num < y.num ? -1 : x.num > y.num) : StrCmpLogicalW(x.text.c_str(), y.text.c_str());
        return down ? -c : c;
    };
    auto before = [&](int a, int b) {
        if (groupBy >= 0) {
            int c = k[a].rank - k[b].rank;
            if (!c) c = StrCmpLogicalW(k[a].label.c_str(), k[b].label.c_str());
            if (c) return gdesc ? c > 0 : c < 0;
        }
        if (v[a].isDir() != v[b].isDir()) return v[a].isDir();
        int c = order(k[a].s, k[b].s, desc);
        for (size_t i = 0; !c && i < then.size(); i++) c = order(k[a].more[i], k[b].more[i], then[i].second);
        if (c) return c < 0;
        c = StrCmpLogicalW(v[a].name.c_str(), v[b].name.c_str());
        return c ? c < 0 : a < b;
    };
    if (ix.size() > 3000) std::sort(std::execution::par, ix.begin(), ix.end(), before); else std::sort(ix.begin(), ix.end(), before);
    vector<Entry> r;
    r.reserve(v.size());
    for (int i : ix) {
        if (groupBy >= 0 && (groups.empty() || groups.back() != k[i].label)) groups.push_back(k[i].label);
        v[i].group = (int)groups.size() - 1;
        r.push_back(std::move(v[i]));
    }
    v = std::move(r);
}

// ---------- facts about what is selected ----------
struct Facts { wstring path; vector<std::pair<wstring, wstring>> lines; wstring brief; bool busy = false; };
inline wstring CountText(uint64_t files, uint64_t dirs) { return std::to_wstring(files) + (files == 1 ? L" file, " : L" files, ") + std::to_wstring(dirs) + (dirs == 1 ? L" folder" : L" folders"); }
inline Facts GatherFacts(const wstring& path, bool dir, const std::atomic<bool>& stop) {
    Facts f;
    f.path = path;
    auto add = [&](const wchar_t* k, const wstring& v, bool brief) { if (v.empty()) return; f.lines.push_back({ k, v }); if (brief) f.brief += (f.brief.empty() ? L"" : L"   ") + v; };
    if (dir) {
        uint64_t files = 0, dirs = 0;
        uint64_t n = path.size() <= 3 ? 0 : FolderSize(path, stop, &files, &dirs);
        if (path.size() > 3 && !stop) { add(L"Size", FmtSize(n), true); add(L"Contains", CountText(files, dirs), true); }
        return f;
    }
    auto get = [&](const wchar_t* p) { return stop ? Cell() : ReadProp(path, p, stop); };
    Cell w = get(L"System.Video.FrameWidth"), h = get(L"System.Video.FrameHeight"), d = get(L"System.Image.Dimensions");
    if (!d.text.empty()) add(L"Dimensions", d.text, true);
    else if (w.has && h.has && w.num) add(L"Dimensions", std::to_wstring((int)w.num) + L" x " + std::to_wstring((int)h.num), true);
    struct { const wchar_t *p, *k; bool brief; } more[] = { { L"System.Media.Duration", L"Length", true }, { L"System.Video.FrameRate", L"Frame rate", true }, { L"System.Video.TotalBitrate", L"Bitrate", false }, { L"System.Audio.EncodingBitrate", L"Audio", false }, { L"System.Music.Artist", L"Artist", true }, { L"System.Music.AlbumTitle", L"Album", false },
        { L"System.Title", L"Title", false }, { L"System.Author", L"Author", false }, { L"System.Document.PageCount", L"Pages", true }, { L"System.Photo.CameraModel", L"Camera", false }, { L"System.Photo.DateTaken", L"Taken", false }, { L"System.FileVersion", L"Version", true }, { L"System.Company", L"Company", false } };
    for (auto& m : more) add(m.k, get(m.p).text, m.brief);
    return f;
}
// Several selected items together: their whole size, and what is inside the folders. "size" is that of the files sure to
// be outside those folders. "nested" are files that may be inside one, as in flat view; nothing is counted twice.
inline Facts GatherFacts(const wstring& key, const vector<wstring>& folders, uint64_t size, const vector<std::pair<wstring, uint64_t>>& nested, const std::atomic<bool>& stop) {
    Facts f;
    f.path = key;
    std::set<wstring> tops;
    for (auto& d : folders) tops.insert(Lower(d));
    auto inside = [&](const wstring& path) { for (wstring p = Parent(Lower(path)); !p.empty(); p = Parent(p)) if (tops.count(p)) return true; return false; };
    for (auto& x : nested) { if (stop) return f; if (!inside(x.first)) size += x.second; }
    uint64_t files = 0, dirs = 0;
    for (auto& d : tops) {
        if (stop) return f;
        if (inside(d)) continue;
        uint64_t nf = 0, nd = 0;
        size += FolderSize(d, stop, &nf, &nd);
        files += nf; dirs += nd;
    }
    if (!stop) f.brief = FmtSize(size) + L" in total   " + CountText(files, dirs) + L" inside";
    return f;
}
