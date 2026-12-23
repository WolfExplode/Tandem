// Reading and writing the details stored in files: titles, artists, tags, ratings, covers, dates.
// MP3 and FLAC are written here, because Windows damages custom MP3 tags and can't write FLAC. Other types go through Windows.
// Where a type has no room for tags, a rating or a comment, they are kept beside the file's data in a stream called "tandem".
#pragma once
#include "tools.h"
#include <set>

enum { M_MUSIC = 1, M_VIDEO = 2, M_PICTURE = 4, M_DOC = 8, M_OTHER = 16, M_FOLDER = 32, M_ANY = 63 };
// type: t text, l list, n number, d date, f yes or no, s stars, g tags
struct MetaField { const wchar_t *key, *title, *prop; const char *id3, *flac; wchar_t type; int main, more; };
inline const MetaField kFields[] = {
    { L"title", L"Title", L"System.Title", "TIT2", "TITLE", L't', M_MUSIC | M_VIDEO | M_PICTURE | M_DOC, 0 },
    { L"artist", L"Artist", L"System.Music.Artist", "TPE1", "ARTIST", L'l', M_MUSIC | M_VIDEO, 0 },
    { L"album", L"Album", L"System.Music.AlbumTitle", "TALB", "ALBUM", L't', M_MUSIC, M_VIDEO },
    { L"albumartist", L"Album artist", L"System.Music.AlbumArtist", "TPE2", "ALBUMARTIST", L't', M_MUSIC, M_VIDEO },
    { L"director", L"Director", L"System.Video.Director", nullptr, nullptr, L'l', M_VIDEO, 0 },
    { L"authors", L"Author", L"System.Author", nullptr, nullptr, L'l', M_PICTURE | M_DOC, 0 },
    { L"subject", L"Subject", L"System.Subject", nullptr, nullptr, L't', M_DOC, M_PICTURE },
    { L"genre", L"Genre", L"System.Music.Genre", "TCON", "GENRE", L'l', M_MUSIC, M_VIDEO },
    { L"track", L"Track", L"System.Music.TrackNumber", "TRCK", "TRACKNUMBER", L'n', M_MUSIC, M_VIDEO },
    { L"year", L"Year", L"System.Media.Year", "TYER", "DATE", L'n', M_MUSIC | M_VIDEO, 0 },
    { L"taken", L"Taken", L"System.Photo.DateTaken", nullptr, nullptr, L'd', M_PICTURE, 0 },
    { L"category", L"Category", L"System.Category", nullptr, nullptr, L'l', M_DOC, 0 },
    { L"disc", L"Disc", L"System.Music.PartOfSet", "TPOS", "DISCNUMBER", L'n', 0, M_MUSIC },
    { L"composer", L"Composer", L"System.Music.Composer", "TCOM", "COMPOSER", L'l', 0, M_MUSIC | M_VIDEO },
    { L"conductor", L"Conductor", L"System.Music.Conductor", "TPE3", "CONDUCTOR", L'l', 0, M_MUSIC },
    { L"originalartist", L"Original artist", nullptr, "TOPE", "ORIGINALARTIST", L'l', 0, M_MUSIC },
    { L"writer", L"Writer", L"System.Media.Writer", "TEXT", "LYRICIST", L'l', 0, M_MUSIC | M_VIDEO },
    { L"producer", L"Producer", L"System.Media.Producer", nullptr, "PRODUCER", L'l', 0, M_VIDEO | M_MUSIC },
    { L"bpm", L"BPM", L"System.Music.BeatsPerMinute", "TBPM", "BPM", L't', 0, M_MUSIC },
    { L"key", L"Key", L"System.Music.InitialKey", "TKEY", "INITIALKEY", L't', 0, M_MUSIC },
    { L"mood", L"Mood", L"System.Music.Mood", "TXXX:MOOD", "MOOD", L't', 0, M_MUSIC },
    { L"group", L"Grouping", L"System.Music.ContentGroupDescription", "TIT1", "GROUPING", L't', 0, M_MUSIC },
    { L"subtitle", L"Subtitle", L"System.Media.SubTitle", "TIT3", "SUBTITLE", L't', 0, M_MUSIC | M_VIDEO },
    { L"compilation", L"Compilation", L"System.Music.IsCompilation", "TCMP", "COMPILATION", L'f', 0, M_MUSIC },
    { L"publisher", L"Publisher", L"System.Media.Publisher", "TPUB", "ORGANIZATION", L't', 0, M_MUSIC | M_VIDEO },
    { L"copyright", L"Copyright", L"System.Copyright", "TCOP", "COPYRIGHT", L't', 0, M_MUSIC | M_VIDEO | M_PICTURE },
    { L"encodedby", L"Encoded by", L"System.Media.EncodedBy", "TENC", "ENCODED-BY", L't', 0, M_MUSIC | M_VIDEO },
    { L"website", L"Website", L"System.Media.AuthorUrl", "WOAR", "WEBSITE", L't', 0, M_MUSIC | M_VIDEO },
    { L"cameramaker", L"Camera maker", L"System.Photo.CameraManufacturer", nullptr, nullptr, L't', 0, M_PICTURE },
    { L"camera", L"Camera", L"System.Photo.CameraModel", nullptr, nullptr, L't', 0, M_PICTURE },
    { L"company", L"Company", L"System.Company", nullptr, nullptr, L't', 0, M_DOC },
    { L"manager", L"Manager", L"System.Document.Manager", nullptr, nullptr, L't', 0, M_DOC },
    { L"status", L"Status", L"System.ContentStatus", nullptr, nullptr, L't', 0, M_DOC },
    { L"language", L"Language", L"System.Language", nullptr, nullptr, L't', 0, M_DOC },
    { L"comment", L"Comment", L"System.Comment", "COMM", "COMMENT", L't', M_ANY, 0 },
    { L"tags", L"Tags", L"System.Keywords", "TXXX:Tags", "KEYWORDS", L'g', 0, 0 },
    { L"rating", L"Rating", L"System.Rating", "POPM", "RATING", L's', 0, 0 },
};
inline const MetaField* FieldFor(const wstring& key) { for (auto& f : kFields) if (key == f.key) return &f; return nullptr; }
inline bool SideKey(const wstring& k) { return k == L"tags" || k == L"rating" || k == L"comment"; }
inline int StarsOf(double rating) { return rating < 1 ? 0 : rating < 13 ? 1 : rating < 38 ? 2 : rating < 63 ? 3 : rating < 88 ? 4 : 5; }

inline int KindOf(const wstring& path, bool dir) {
    static const std::map<wstring, int> k = [] {
        std::map<wstring, int> r;
        for (auto x : { L".mp3", L".flac", L".m4a", L".m4b", L".aac", L".wma", L".wav", L".ogg", L".oga", L".opus", L".aif", L".aiff", L".ape", L".wv", L".mid" }) r[x] = M_MUSIC;
        for (auto x : { L".mp4", L".m4v", L".mov", L".avi", L".wmv", L".mkv", L".webm", L".mpg", L".mpeg", L".ts", L".m2ts", L".flv", L".3gp" }) r[x] = M_VIDEO;
        for (auto x : { L".jpg", L".jpeg", L".jfif", L".jxr", L".png", L".gif", L".bmp", L".webp", L".tif", L".tiff", L".heic", L".avif", L".psd", L".cr2", L".nef", L".arw", L".dng" }) r[x] = M_PICTURE;
        for (auto x : { L".doc", L".docx", L".docm", L".dotx", L".xls", L".xlsx", L".xlsm", L".ppt", L".pptx", L".pptm", L".pdf", L".odt", L".ods", L".odp", L".rtf", L".epub" }) r[x] = M_DOC;
        return r;
    }();
    if (dir) return M_FOLDER;
    auto i = k.find(Ext(path));
    return i == k.end() ? M_OTHER : i->second;
}
inline vector<wstring> SplitList(const wstring& s) {
    vector<wstring> r;
    for (size_t a = 0; a <= s.size();) { size_t b = std::min(s.find(L';', a), s.size()); wstring x = Trim(s.substr(a, b - a)); if (!x.empty()) r.push_back(x); a = b + 1; }
    return r;
}
inline wstring JoinList(const vector<wstring>& v) { wstring r; for (auto& x : v) r += (r.empty() ? L"" : L"; ") + x; return r; }

// ---------- dates ----------
inline wstring WhenText(const FILETIME& f) {
    if (!f.dwHighDateTime) return L"";
    SYSTEMTIME u, l;
    wchar_t b[40];
    FileTimeToSystemTime(&f, &u);
    SystemTimeToTzSpecificLocalTime(nullptr, &u, &l);
    swprintf_s(b, L"%04d-%02d-%02d %02d:%02d:%02d", l.wYear, l.wMonth, l.wDay, l.wHour, l.wMinute, l.wSecond);
    return b;
}
inline bool FromLocal(SYSTEMTIME l, FILETIME& f) { SYSTEMTIME u; return TzSpecificLocalTimeToSystemTime(nullptr, &l, &u) && SystemTimeToFileTime(&u, &f); }
// Finds a date written as 2024-05-06, 20240506, 2024.05.06, with or without a time after it.
inline bool FindDate(const wstring& s, FILETIME& f) {
    for (size_t i = 0; i + 8 <= s.size(); i++) {
        if (!iswdigit(s[i]) || (i && iswdigit(s[i - 1]))) continue;
        size_t p = i;
        auto num = [&](int n, int& v) { v = 0; for (int k = 0; k < n; k++, p++) { if (p >= s.size() || !iswdigit(s[p])) return false; v = v * 10 + s[p] - L'0'; } return true; };
        auto gap = [&] { if (p < s.size() && wcschr(L"-_. :/T", s[p])) p++; };
        int y, mo, d, h = 0, m = 0, sec = 0;
        if (!num(4, y)) continue;
        gap(); if (!num(2, mo)) continue;
        gap(); if (!num(2, d)) continue;
        if (y < 1601 || mo < 1 || mo > 12 || d < 1 || d > 31) continue;
        size_t end = p;
        while (p < s.size() && wcschr(L" -_T", s[p])) p++;
        if (num(2, h)) { gap(); if (h < 24 && num(2, m) && m < 60) { gap(); if (!num(2, sec) || sec > 59) sec = 0; } else h = m = 0; } else h = 0;
        (void)end;
        return FromLocal({ (WORD)y, (WORD)mo, 0, (WORD)d, (WORD)h, (WORD)m, (WORD)sec, 0 }, f);
    }
    return false;
}
// Reads a date the way people type one, or a shift such as "+1h 30m" or "-1y" from the date already there. "" or what is wrong.
inline wstring ParseWhen(const wstring& text, const wstring& now, FILETIME& f) {
    wstring s = Lower(Trim(text));
    if (s.empty()) { f = {}; return L""; }
    if (s == L"now") { GetSystemTimeAsFileTime(&f); return L""; }
    if (s[0] == L'+' || s[0] == L'-') {
        FILETIME base;
        if (!FindDate(now, base)) return L"There is no date to shift";
        SYSTEMTIME l{}, u;
        FileTimeToSystemTime(&base, &u);
        SystemTimeToTzSpecificLocalTime(nullptr, &u, &l);
        int sign = 1, months = 0;
        int64_t secs = 0;
        bool any = false;
        for (size_t i = 0; i < s.size();) {
            if (s[i] == L' ' || s[i] == L',') { i++; continue; }
            if (s[i] == L'+' || s[i] == L'-') { sign = s[i++] == L'-' ? -1 : 1; continue; }
            if (!iswdigit(s[i])) return L"Try something like +1h 30m or -1y";
            int64_t n = 0;
            while (i < s.size() && iswdigit(s[i])) n = std::min<int64_t>(n * 10 + s[i++] - L'0', 100000000);
            while (i < s.size() && s[i] == L' ') i++;
            wstring w;
            while (i < s.size() && iswalpha(s[i])) w += s[i++];
            if (w.empty()) return L"Say what to shift by: y, mo, w, d, h, m or s";
            if (w[0] == L'y') months += (int)(sign * n * 12); else if (w.rfind(L"mo", 0) == 0) months += (int)(sign * n);
            else { int64_t k = w[0] == L'w' ? 604800 : w[0] == L'd' ? 86400 : w[0] == L'h' ? 3600 : w[0] == L'm' ? 60 : w[0] == L's' ? 1 : 0; if (!k) return L"Say what to shift by: y, mo, w, d, h, m or s"; secs += sign * n * k; }
            any = true;
        }
        if (!any) return L"Try something like +1h 30m or -1y";
        if (months) {
            int m = l.wYear * 12 + l.wMonth - 1 + months;
            if (m < 1601 * 12 || m > 9999 * 12) return L"That date is out of range";
            l.wYear = (WORD)(m / 12); l.wMonth = (WORD)(m % 12 + 1);
            static const int days[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
            int most = days[l.wMonth - 1] + (l.wMonth == 2 && ((l.wYear % 4 == 0 && l.wYear % 100) || l.wYear % 400 == 0));
            l.wDay = (WORD)std::min<int>(l.wDay, most);
            if (!FromLocal(l, base)) return L"That date is out of range";
        }
        uint64_t v = ((uint64_t)base.dwHighDateTime << 32 | base.dwLowDateTime) + secs * 10000000ll;
        f = { (DWORD)v, (DWORD)(v >> 32) };
        return L"";
    }
    if (iswdigit(s[0]) && FindDate(s, f)) return L"";
    DATE d;
    SYSTEMTIME l;
    if (s.size() > 3 && SUCCEEDED(VarDateFromStr(text.c_str(), LOCALE_USER_DEFAULT, 0, &d)) && VariantTimeToSystemTime(d, &l) && FromLocal(l, f)) return L"";
    return L"\"" + text + L"\" isn't a date. Try 2024-05-06 14:30, or a shift such as +1h";
}

// ---------- replacing the start of a file ----------
inline bool InUse(HRESULT h) { return h == HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION) || h == STG_E_SHAREVIOLATION || h == STG_E_LOCKVIOLATION || h == HRESULT_FROM_WIN32(ERROR_LOCK_VIOLATION); }
inline HANDLE OpenRetry(const wstring& p, DWORD access, DWORD share) {
    HANDLE h = INVALID_HANDLE_VALUE;
    for (int i = 0; i < 8; i++) {  // a thumbnail may be being read from it
        h = CreateFileW(LongPath(p).c_str(), access, share, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h != INVALID_HANDLE_VALUE || GetLastError() != ERROR_SHARING_VIOLATION) break;
        Sleep(120);
    }
    return h;
}
// Puts "head" in place of the first "old" bytes. Same length: written over. Otherwise a new file is built and swapped in whole.
inline wstring SwapHead(const wstring& path, uint64_t old, const string& head) {
    DWORD put = 0;
    if (head.size() == old) {
        HANDLE h = OpenRetry(path, GENERIC_WRITE, FILE_SHARE_READ);
        if (h == INVALID_HANDLE_VALUE) return WinError(GetLastError());
        BOOL ok = WriteFile(h, head.data(), (DWORD)head.size(), &put, nullptr) && put == head.size();
        DWORD e = GetLastError();
        CloseHandle(h);
        return ok ? L"" : WinError(e);
    }
    HANDLE in = OpenRetry(path, GENERIC_READ, FILE_SHARE_READ);
    if (in == INVALID_HANDLE_VALUE) return WinError(GetLastError());
    wstring tmp = path + L".tandem-new", err;
    HANDLE out = CreateFileW(LongPath(tmp).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (out == INVALID_HANDLE_VALUE) { err = WinError(GetLastError()); CloseHandle(in); return err; }
    LARGE_INTEGER at, size, made;
    at.QuadPart = (LONGLONG)old;
    GetFileSizeEx(in, &size);
    if (!SetFilePointerEx(in, at, nullptr, FILE_BEGIN) || !WriteFile(out, head.data(), (DWORD)head.size(), &put, nullptr) || put != head.size()) err = WinError(GetLastError());
    if (err.empty()) err = CopyStream(in, out, ~0ull, std::make_shared<std::atomic<bool>>(false));
    if (err.empty() && (!FlushFileBuffers(out) || !GetFileSizeEx(out, &made) || made.QuadPart != (LONGLONG)head.size() + size.QuadPart - at.QuadPart)) err = L"The new copy came out wrong, so the file was left alone";
    CloseHandle(in);
    CloseHandle(out);
    for (int i = 0; err.empty(); i++) {
        if (ReplaceFileW(LongPath(path).c_str(), LongPath(tmp).c_str(), nullptr, REPLACEFILE_IGNORE_MERGE_ERRORS | REPLACEFILE_IGNORE_ACL_ERRORS, nullptr, nullptr)) return L"";
        DWORD e = GetLastError();
        if (e != ERROR_SHARING_VIOLATION && e != ERROR_UNABLE_TO_REMOVE_REPLACED && e != ERROR_ACCESS_DENIED) err = WinError(e);
        else if (i > 7) err = L"Another program is using it"; else Sleep(120);
    }
    DeleteFileW(LongPath(tmp).c_str());
    return err;
}
inline string PictureType(const string& b) { return b.rfind("\x89PNG", 0) == 0 ? "image/png" : b.rfind("\xFF\xD8", 0) == 0 ? "image/jpeg" : b.rfind("GIF8", 0) == 0 ? "image/gif" : "image/jpeg"; }
inline string Big(uint32_t v, int n = 4) { string r; for (int i = n - 1; i >= 0; i--) r += (char)(v >> (i * 8)); return r; }
inline uint32_t Big(const string& s, size_t p, int n = 4) { uint32_t v = 0; for (int i = 0; i < n; i++) v = v << 8 | (unsigned char)(p + i < s.size() ? s[p + i] : 0); return v; }
inline string ReadHead(const wstring& p, uint64_t at, size_t n, wstring& err) {
    string r;
    HANDLE h = CreateFileW(LongPath(p).c_str(), GENERIC_READ, 7, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) { err = WinError(GetLastError()); return r; }
    LARGE_INTEGER q;
    q.QuadPart = (LONGLONG)at;
    r.resize(n);
    DWORD got = 0;
    if (!SetFilePointerEx(h, q, nullptr, FILE_BEGIN) || !ReadFile(h, r.data(), (DWORD)n, &got, nullptr)) { err = WinError(GetLastError()); got = 0; }
    r.resize(got);
    CloseHandle(h);
    return r;
}

// ---------- MP3 (ID3v2.3 and v2.4) ----------
inline const wchar_t* const kGenres[] = { L"Blues", L"Classic Rock", L"Country", L"Dance", L"Disco", L"Funk", L"Grunge", L"Hip-Hop", L"Jazz", L"Metal", L"New Age", L"Oldies", L"Other", L"Pop", L"R&B", L"Rap", L"Reggae", L"Rock", L"Techno", L"Industrial", L"Alternative", L"Ska", L"Death Metal", L"Pranks", L"Soundtrack", L"Euro-Techno", L"Ambient", L"Trip-Hop", L"Vocal", L"Jazz+Funk", L"Fusion", L"Trance", L"Classical", L"Instrumental", L"Acid", L"House", L"Game", L"Sound Clip", L"Gospel", L"Noise", L"Alternative Rock", L"Bass", L"Soul", L"Punk", L"Space", L"Meditative", L"Instrumental Pop", L"Instrumental Rock", L"Ethnic", L"Gothic", L"Darkwave", L"Techno-Industrial", L"Electronic", L"Pop-Folk", L"Eurodance", L"Dream", L"Southern Rock", L"Comedy", L"Cult", L"Gangsta", L"Top 40", L"Christian Rap", L"Pop/Funk", L"Jungle", L"Native American", L"Cabaret", L"New Wave", L"Psychedelic", L"Rave", L"Showtunes", L"Trailer", L"Lo-Fi", L"Tribal", L"Acid Punk", L"Acid Jazz", L"Polka", L"Retro", L"Musical", L"Rock & Roll", L"Hard Rock" };
struct Id3 {
    struct F { string id; int flags = 0; string d; };
    vector<F> f;
    int ver = 3;
    uint64_t body = 0;  // where the sound starts

    static uint32_t Safe(const string& s, size_t p) { return p + 4 > s.size() ? 0 : (uint32_t)((s[p] & 127) << 21 | (s[p + 1] & 127) << 14 | (s[p + 2] & 127) << 7 | (s[p + 3] & 127)); }
    static string Safe(uint32_t v) { return { (char)(v >> 21 & 127), (char)(v >> 14 & 127), (char)(v >> 7 & 127), (char)(v & 127) }; }
    static string Resync(const string& s) { string r; for (size_t i = 0; i < s.size(); i++) { r += s[i]; if (s[i] == '\xFF' && i + 1 < s.size() && !s[i + 1]) i++; } return r; }
    static bool IsId(const string& s, size_t p) { if (p + 4 > s.size()) return false; for (int i = 0; i < 4; i++) if (!(s[p + i] >= 'A' && s[p + i] <= 'Z') && !(s[p + i] >= '0' && s[p + i] <= '9')) return false; return true; }
    wstring Load(const wstring& path) {
        wstring err;
        string h = ReadHead(path, 0, 10, err);
        if (!err.empty()) return err;
        if (h.size() < 10 || h.rfind("ID3", 0) != 0) return L"";  // no tag yet
        ver = h[3];
        int fl = (unsigned char)h[5];
        uint32_t size = Safe(h, 6);
        if (ver < 2 || ver > 4) return L"Its tag is in a format (ID3v2." + std::to_wstring(ver) + L") that Tandem doesn't know";
        body = 10ull + size + (ver == 4 && (fl & 0x10) ? 10 : 0);
        string s = ReadHead(path, 10, size, err);
        if (!err.empty()) return err;
        if (s.size() != size) return L"Its tag is cut short, so Tandem won't change it";
        if (ver < 4 && (fl & 0x80)) s = Resync(s);
        if (ver == 2) return Upgrade(s, fl);
        size_t p = 0;
        if (fl & 0x40) p = ver == 3 ? 4 + Big(s, 0) : Safe(s, 0);
        while (p + 10 <= s.size() && s[p]) {
            if (!IsId(s, p)) return L"Its tag is damaged, so Tandem won't change it";
            uint32_t n = ver == 3 ? Big(s, p + 4) : Safe(s, p + 4), plain = Big(s, p + 4);
            auto fits = [&](uint64_t z) { uint64_t q = p + 10 + z; return q <= s.size() && (q + 10 > s.size() || !s[(size_t)q] || IsId(s, (size_t)q)); };
            if (ver == 4 && !fits(n) && fits(plain)) n = plain;  // some programs write v2.4 sizes the old way
            if (p + 10 + (uint64_t)n > s.size()) return L"Its tag is damaged, so Tandem won't change it";
            F x{ s.substr(p, 4), (int)Big(s, p + 8, 2), s.substr(p + 10, n) };
            if (ver == 4 && !(x.flags & 0x0C)) {
                if (x.flags & 0x01) x.d.erase(0, 4);
                if ((x.flags & 0x02) || (fl & 0x80)) x.d = Resync(x.d);
                x.flags &= ~0x03;
            }
            f.push_back(std::move(x));
            p += 10 + n;
        }
        return L"";
    }
    // v2.2 had short names for the same frames, so it is read as v2.3 and saved that way.
    wstring Upgrade(const string& s, int fl) {
        static const std::map<string, string> to = [] {
            std::map<string, string> r;
            const char* t = "BUF RBUF CNT PCNT COM COMM CRA AENC ETC ETCO GEO GEOB IPL IPLS MCI MCDI MLL MLLT POP POPM REV RVRB SLT SYLT STC SYTC TAL TALB TBP TBPM TCM TCOM TCO TCON TCP TCMP TCR TCOP TDA TDAT TDY TDLY TEN TENC TFT TFLT TIM TIME TKE TKEY TLA TLAN TLE TLEN TMT TMED TOA TOPE TOF TOFN TOL TOLY TOR TORY TOT TOAL TP1 TPE1 TP2 TPE2 TP3 TPE3 TP4 TPE4 TPA TPOS TPB TPUB TRC TSRC TRD TRDA TRK TRCK TS2 TSO2 TSA TSOA TSC TSOC TSI TSIZ TSP TSOP TSS TSSE TST TSOT TT1 TIT1 TT2 TIT2 TT3 TIT3 TXT TEXT TXX TXXX TYE TYER UFI UFID ULT USLT WAF WOAF WAR WOAR WAS WOAS WCM WCOM WCP WCOP WPB WPUB WXX WXXX ";
            for (; *t; t += 9) r[string(t, 3)] = string(t + 4, 4);
            return r;
        }();
        if (fl & 0x40) return L"Its tag is packed in a way Tandem can't change";
        for (size_t p = 0; p + 6 <= s.size() && s[p];) {
            string id = s.substr(p, 3), d = s.substr(p + 6, Big(s, p + 3, 3));
            if (d.size() != Big(s, p + 3, 3)) return L"Its tag is damaged, so Tandem won't change it";
            p += 6 + d.size();
            if (id == "PIC" && d.size() > 5) { string x = d.substr(1, 3); id = "APIC"; d = d[0] + (x == "PNG" ? string("image/png") : x == "-->" ? x : string("image/jpeg")) + '\0' + d.substr(4); }
            else if (auto i = to.find(id); i != to.end()) id = i->second;
            else return L"Its tag has a part (" + W(id, 1252) + L") that Tandem doesn't know, so it won't change it";
            f.push_back({ id, 0, d });
        }
        ver = 3;
        return L"";
    }
    static bool Opaque(const F& x, int ver) { return ver == 4 ? x.flags & 0x0C : x.flags & 0xC0; }  // packed or encrypted
    // One string starting at p; p moves past its end.
    static wstring Str(const string& d, size_t& p, int enc) {
        wstring r;
        if (enc == 1 || enc == 2) {
            bool be = enc == 2;
            if (p + 1 < d.size() && d[p] == '\xFF' && d[p + 1] == '\xFE') p += 2; else if (p + 1 < d.size() && d[p] == '\xFE' && d[p + 1] == '\xFF') { be = true; p += 2; }
            for (; p + 1 < d.size(); p += 2) { wchar_t c = be ? (wchar_t)((unsigned char)d[p] << 8 | (unsigned char)d[p + 1]) : (wchar_t)((unsigned char)d[p + 1] << 8 | (unsigned char)d[p]); if (!c) { p += 2; return r; } r += c; }
            p = d.size();
            return r;
        }
        size_t e = std::min(d.find('\0', p), d.size());
        r = W(d.substr(std::min(p, d.size()), e - std::min(p, d.size())), enc == 3 ? CP_UTF8 : 1252);
        p = e + 1;
        return r;
    }
    static wstring Texts(const string& d, size_t p, int enc) { vector<wstring> v; while (p < d.size()) { wstring s = Trim(Str(d, p, enc)); if (!s.empty()) v.push_back(s); } return JoinList(v); }
    string Enc(const wstring& s, char& enc) const {
        bool plain = std::all_of(s.begin(), s.end(), [](wchar_t c) { return c && c < 127; });
        enc = plain ? 0 : ver == 4 ? 3 : 1;
        return enc == 1 ? "\xFF\xFE" + string((const char*)s.data(), s.size() * 2) : U8(s);
    }
    F* Find(const string& id, const wstring& desc = L"") {
        for (auto& x : f) if (x.id == id && !Opaque(x, ver) && !x.d.empty()) {
            size_t p = 1;
            if (id == "TXXX" && !SameText(Str(x.d, p, x.d[0]), desc)) continue;
            return &x;
        }
        return nullptr;
    }
    F* Comment() {  // the plain one, not notes programs leave for themselves
        for (auto& x : f) if (x.id == "COMM" && !Opaque(x, ver) && x.d.size() > 4) { size_t p = 4; if (Str(x.d, p, x.d[0]).empty()) return &x; }
        return nullptr;
    }
    wstring Get(const MetaField& m) {
        string id = m.id3;
        if (id == "COMM") { F* x = Comment(); if (!x) return L""; size_t p = 4; Str(x->d, p, x->d[0]); return Trim(Str(x->d, p, x->d[0])); }
        if (id == "POPM") { int best = 0; for (auto& x : f) if (x.id == "POPM") { size_t z = x.d.find('\0'); if (z + 1 < x.d.size() && z != string::npos) best = std::max<int>(best, (unsigned char)x.d[z + 1]); } return best ? std::to_wstring(best < 32 ? 1 : best < 96 ? 2 : best < 160 ? 3 : best < 224 ? 4 : 5) : L""; }
        if (id == "WOAR") { F* x = Find(id); return x ? W(x->d.substr(0, x->d.find('\0')), 1252) : L""; }
        if (id.rfind("TXXX:", 0) == 0) {
            if (F* x = Find("TXXX", W(id.substr(5)))) { size_t p = 1; Str(x->d, p, x->d[0]); return Texts(x->d, p, x->d[0]); }
            if (m.key != wstring(L"mood")) return L"";
            if (F* x = Find("TMOO")) return Texts(x->d, 1, x->d[0]);
            for (auto& x : f) if (x.id == "PRIV" && x.d.rfind(string("WM/Mood\0", 8), 0) == 0) return Trim(wstring((const wchar_t*)(x.d.data() + 8), (x.d.size() - 8) / 2).c_str());
            return L"";
        }
        if (id == "TYER") { F* x = ver == 4 ? Find("TDRC") : nullptr; if (!x) x = Find("TYER"); if (!x) x = Find("TDRC"); return x ? Texts(x->d, 1, x->d[0]).substr(0, 4) : L""; }
        F* x = Find(id);
        if (!x) return L"";
        wstring s = Texts(x->d, 1, x->d[0]);
        if (id == "TCMP") return s == L"1" ? L"Yes" : L"";
        if (id == "TCON") {  // numbers from the days of short tags
            vector<wstring> out;
            auto name = [](const wstring& n) { int i = _wtoi(n.c_str()); return i < (int)std::size(kGenres) ? wstring(kGenres[i]) : n; };
            auto number = [](const wstring& n) { return !n.empty() && n.find_first_not_of(L"0123456789") == wstring::npos; };
            for (auto g : SplitList(s)) {
                bool had = false;
                while (g.size() > 2 && g[0] == L'(') { size_t e = g.find(L')'); if (e == wstring::npos || !number(g.substr(1, e - 1))) break; if (e + 1 == g.size() || g[e + 1] == L'(') out.push_back(name(g.substr(1, e - 1))); had = true; g = Trim(g.substr(e + 1)); }
                if (!g.empty() || !had) out.push_back(number(g) ? name(g) : g);
            }
            s = JoinList(out);
        }
        return s;
    }
    void Drop(const string& id, const wstring& desc = L"") {
        std::erase_if(f, [&](const F& x) { if (x.id != id || Opaque(x, ver)) return false; size_t p = 1; return id != "TXXX" || (!x.d.empty() && SameText(Str(x.d, p, x.d[0]), desc)); });
    }
    void Set(const MetaField& m, const wstring& v) {
        string id = m.id3;
        char enc = 0;
        if (id == "COMM") {
            string old = "eng";
            if (F* x = Comment()) { old = x->d.substr(1, 3); f.erase(f.begin() + (x - f.data())); }
            if (v.empty()) return;
            string t = Enc(v, enc);
            f.push_back({ id, 0, string(1, enc) + old + (enc == 1 ? string("\xFF\xFE\0\0", 4) : string(1, '\0')) + t });
        } else if (id == "POPM") {
            static const unsigned char to[] = { 0, 1, 64, 128, 196, 255 };
            int n = std::clamp(_wtoi(v.c_str()), 0, 5);
            bool had = false;
            for (auto& x : f) if (x.id == id) { size_t z = x.d.find('\0'); if (z != string::npos && z + 1 < x.d.size()) { x.d[z + 1] = (char)to[n]; had = true; } }
            if (!n) std::erase_if(f, [](const F& x) { if (x.id != "POPM") return false; size_t z = x.d.find('\0'); return z == string::npos || std::all_of(x.d.begin() + std::min(z + 2, x.d.size()), x.d.end(), [](char c) { return !c; }); });  // unless it also counts plays
            else if (!had) f.push_back({ id, 0, string("Windows Media Player 9 Series\0", 30) + (char)to[n] + string(4, '\0') });
        } else if (id == "WOAR") { Drop(id); if (!v.empty()) f.push_back({ id, 0, U8(v) }); }
        else if (id.rfind("TXXX:", 0) == 0) {
            wstring desc = W(id.substr(5));
            Drop("TXXX", desc);
            if (m.key == wstring(L"mood")) { Drop("TMOO"); std::erase_if(f, [](const F& x) { return x.id == "PRIV" && x.d.rfind(string("WM/Mood\0", 8), 0) == 0; }); }
            if (v.empty()) return;
            string t = Enc(v, enc);
            char e2;
            f.push_back({ "TXXX", 0, string(1, enc) + (enc == 1 ? "\xFF\xFE" + string((const char*)desc.data(), desc.size() * 2) + string(2, '\0') : Enc(desc, e2) + '\0') + t });
        } else {
            if (id == "TYER") { if (ver == 4) { Drop("TYER"); id = "TDRC"; } else Drop("TDAT"), Drop("TIME"), Drop("TDRC"); }
            Drop(id);
            if (v.empty()) return;
            wstring s = m.type == L'f' ? L"1" : v;
            if (ver == 4 && m.type == L'l') { s.clear(); for (auto& x : SplitList(v)) s += (s.empty() ? L"" : wstring(1, L'\0')) + x; }
            bool plain = std::all_of(s.begin(), s.end(), [](wchar_t c) { return c < 127; });
            string t = plain ? U8(s) : Enc(s, enc);
            f.push_back({ id, 0, string(1, plain ? '\0' : enc) + t });
        }
    }
    static size_t PicAt(const string& d, int& type) { size_t p = d.find('\0', 1); if (d.empty() || p == string::npos || p + 2 > d.size()) return string::npos; type = (unsigned char)d[p + 1]; p += 2; Str(d, p, d[0]); return p; }
    F* Cover() {
        F* any = nullptr;
        for (auto& x : f) if (x.id == "APIC" && !Opaque(x, ver)) { int t = 0; if (PicAt(x.d, t) == string::npos) continue; if (t == 3) return &x; if (!any) any = &x; }
        return any;
    }
    string GetCover() { F* x = Cover(); int t; return x ? x->d.substr(std::min(PicAt(x->d, t), x->d.size())) : ""; }
    void SetCover(const string& b) {
        if (F* x = Cover()) f.erase(f.begin() + (x - f.data()));
        if (!b.empty()) f.push_back({ "APIC", 0, string(1, '\0') + PictureType(b) + '\0' + '\3' + '\0' + b });
    }
    wstring Save(const wstring& path) {
        string s;
        for (auto& x : f) if (!x.d.empty()) s += x.id + (ver == 3 ? Big((uint32_t)x.d.size()) : Safe((uint32_t)x.d.size())) + Big(x.flags, 2) + x.d;
        uint64_t room = body > 10 ? body - 10 : 0;
        size_t total = s.size() <= room && room - s.size() < (512 << 10) ? (size_t)room : s.size() + 2048;
        if (total >= 1u << 28) return L"The tag would be too large";
        s.resize(total);
        wstring e = SwapHead(path, body, string("ID3") + (char)ver + '\0' + '\0' + Safe((uint32_t)total) + s);
        return e.empty() ? Tail(path) : e;
    }
    // Keeps the short tag some files also have at their end in step.
    wstring Tail(const wstring& path) {
        HANDLE h = OpenRetry(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ);
        if (h == INVALID_HANDLE_VALUE) return L"";
        LARGE_INTEGER at;
        char b[128];
        DWORD n = 0;
        at.QuadPart = -128;
        if (SetFilePointerEx(h, at, nullptr, FILE_END) && ReadFile(h, b, 128, &n, nullptr) && n == 128 && !memcmp(b, "TAG", 3)) {
            auto put = [&](const wchar_t* key, int p, int len) { wstring s = Get(*FieldFor(key)); string t(len, '\0'); WideCharToMultiByte(1252, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr); string full(s.size() + 1, 0); int k = s.empty() ? 0 : WideCharToMultiByte(1252, 0, s.c_str(), (int)s.size(), full.data(), (int)full.size(), nullptr, nullptr); memset(b + p, 0, len); memcpy(b + p, full.data(), std::min(k, len)); };
            put(L"title", 3, 30); put(L"artist", 33, 30); put(L"album", 63, 30); put(L"year", 93, 4); put(L"comment", 97, 28);
            b[125] = 0; b[126] = (char)std::clamp(_wtoi(Get(*FieldFor(L"track")).c_str()), 0, 255);
            wstring g = Get(*FieldFor(L"genre"));
            b[127] = '\xFF';
            for (int i = 0; i < (int)std::size(kGenres); i++) if (SameText(g, kGenres[i])) b[127] = (char)i;
            if (SetFilePointerEx(h, at, nullptr, FILE_END)) WriteFile(h, b, 128, &n, nullptr);
        }
        CloseHandle(h);
        return L"";
    }
};

// ---------- FLAC ----------
struct Flac {
    struct B { int type; string d; };
    vector<B> b;
    string vendor = "Tandem";
    vector<std::pair<string, wstring>> v;
    uint64_t body = 0;
    static uint32_t Le(const string& s, size_t p) { uint32_t r = 0; for (int i = 3; i >= 0; i--) r = r << 8 | (unsigned char)(p + i < s.size() ? s[p + i] : 0); return r; }
    static string Le(uint32_t n) { return { (char)n, (char)(n >> 8), (char)(n >> 16), (char)(n >> 24) }; }
    wstring Load(const wstring& path) {
        wstring err;
        if (ReadHead(path, 0, 4, err) != "fLaC") return err.empty() ? L"This isn't a plain FLAC file, so Tandem won't change it" : err;
        body = 4;
        for (bool last = false; !last;) {
            string h = ReadHead(path, body, 4, err);
            if (h.size() < 4) return L"This FLAC file is damaged";
            last = h[0] & 0x80;
            uint32_t n = Big(h, 1, 3);
            B x{ h[0] & 0x7F, ReadHead(path, body + 4, n, err) };
            if (x.d.size() != n || x.type == 127) return L"This FLAC file is damaged";
            body += 4ull + n;
            if (x.type == 4) {
                size_t p = 4 + (size_t)Le(x.d, 0);
                vendor = x.d.substr(4, Le(x.d, 0));
                uint32_t count = Le(x.d, p);
                p += 4;
                for (uint32_t i = 0; i < count && p + 4 <= x.d.size(); i++) {
                    uint32_t z = Le(x.d, p);
                    p += 4;
                    if (z > x.d.size() - p) return L"This FLAC file is damaged";
                    string s = x.d.substr(p, z);
                    p += z;
                    size_t q = s.find('=');
                    v.push_back({ s.substr(0, q), q == string::npos ? L"" : W(s.substr(q + 1)) });
                }
            } else if (x.type != 1) b.push_back(std::move(x));
        }
        return L"";
    }
    static bool Is(const string& a, const string& k) { return !_stricmp(a.c_str(), k.c_str()); }
    wstring Get(const MetaField& m) {
        vector<wstring> r;
        for (auto& x : v) if (Is(x.first, m.flac)) r.push_back(x.second);
        if (r.empty() && !strcmp(m.flac, "COMMENT")) for (auto& x : v) if (Is(x.first, "DESCRIPTION")) r.push_back(x.second);
        wstring s = JoinList(r);
        if (m.type == L'f') return s == L"1" ? L"Yes" : L"";
        if (m.type == L's') { double n = _wtof(s.c_str()); return n <= 0 ? L"" : std::to_wstring(n <= 5 ? (int)(n + .5) : n > 100 ? 5 : StarsOf(n)); }
        return !strcmp(m.flac, "DATE") ? s.substr(0, 4) : s;
    }
    void Set(const MetaField& m, const wstring& s) {
        std::erase_if(v, [&](auto& x) { return Is(x.first, m.flac) || (!strcmp(m.flac, "COMMENT") && Is(x.first, "DESCRIPTION")); });
        if (s.empty()) return;
        if (m.type == L'l' || m.type == L'g') for (auto& x : SplitList(s)) v.push_back({ m.flac, x });
        else v.push_back({ m.flac, m.type == L'f' ? L"1" : s });
    }
    B* Cover() { B* any = nullptr; for (auto& x : b) if (x.type == 6) { if (Big(x.d, 0) == 3) return &x; if (!any) any = &x; } return any; }
    string GetCover() {
        B* x = Cover();
        if (!x) return "";
        size_t p = 4;
        p += 4 + (size_t)Big(x->d, p); p += 4 + (size_t)Big(x->d, p); p += 16;
        return p + 4 > x->d.size() ? "" : x->d.substr(p + 4, Big(x->d, p));
    }
    void SetCover(const string& pic) {
        if (B* x = Cover()) b.erase(b.begin() + (x - b.data()));
        if (!pic.empty()) { string t = PictureType(pic); b.push_back({ 6, Big(3) + Big((uint32_t)t.size()) + t + Big(0) + Big(0) + Big(0) + Big(0) + Big(0) + Big((uint32_t)pic.size()) + pic }); }
    }
    wstring Save(const wstring& path) {
        string c = Le((uint32_t)vendor.size()) + vendor + Le((uint32_t)v.size());
        for (auto& x : v) { string s = x.first + "=" + U8(x.second); c += Le((uint32_t)s.size()) + s; }
        string h = "fLaC";
        vector<B> all = b;
        all.insert(all.begin() + (all.empty() ? 0 : 1), B{ 4, c });  // the stream description must stay first
        for (auto& x : all) { if (x.d.size() >= 1u << 24) return L"The cover is too large for a FLAC file (16 MB at most)"; h += (char)x.type + Big((uint32_t)x.d.size(), 3) + x.d; }
        size_t pad = h.size() + 4 <= body && body - h.size() < (512 << 10) ? (size_t)(body - h.size() - 4) : 4096;
        h += '\x81' + Big((uint32_t)pad, 3) + string(pad, '\0');
        return SwapHead(path, body, h);
    }
};

// ---------- notes kept beside files that can't hold them ----------
inline J ReadSide(const wstring& path) { string s; return ReadAll(LongPath(path) + L":tandem", s) ? Parse(W(s)) : J(); }
inline wstring SideGet(const J& j, const wstring& key) { const J& v = j[key.c_str()]; return key == L"tags" ? JoinList(v.list()) : key == L"rating" ? (v.i() ? std::to_wstring(v.i()) : L"") : v.str(); }
inline wstring SideSet(const wstring& path, const wstring& key, const wstring& text) {
    J j = ReadSide(path);
    if (text.empty()) std::erase_if(j.o, [&](auto& x) { return x.first == key; });
    else j.set(key.c_str(), key == L"tags" ? ToJ(SplitList(text)) : key == L"rating" ? J(_wtoi(text.c_str())) : J(text));
    wstring f = LongPath(path) + L":tandem";
    if (j.o.empty()) return DeleteFileW(f.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND ? L"" : WinError(GetLastError());
    string s = U8(Dump(j));
    HANDLE h = CreateFileW(f.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) { DWORD e = GetLastError(); return e == ERROR_INVALID_NAME || e == ERROR_FILE_NOT_FOUND ? L"This file can't hold it, and neither can this drive" : WinError(e); }
    DWORD put = 0;
    BOOL ok = WriteFile(h, s.data(), (DWORD)s.size(), &put, nullptr);
    CloseHandle(h);
    return ok ? L"" : L"There wasn't room to save it";
}

// ---------- everything about one file ----------
enum { W_WINDOWS, W_ID3, W_FLAC };
inline int WriterFor(const wstring& path) { wstring x = Ext(path); return x == L".mp3" ? W_ID3 : x == L".flac" ? W_FLAC : W_WINDOWS; }
struct Meta {
    wstring path, problem;
    int kind = M_OTHER;
    bool dir = false, cover = false;
    DWORD attr = 0;
    FILETIME created{}, modified{};
    std::map<wstring, wstring> v;    // value as it is typed
    std::set<wstring> can, side;     // what can be changed, and which of that is kept beside the file
    vector<std::pair<wstring, wstring>> facts;
    double lat = 0, lon = 0;
    bool place = false;
};
inline wstring PropText(const PROPVARIANT& v, wchar_t type) {
    if (v.vt == VT_EMPTY) return L"";
    if (type == L'd') { FILETIME f; return SUCCEEDED(PropVariantToFileTime(v, PSTF_UTC, &f)) ? WhenText(f) : L""; }
    if (type == L'f') { BOOL b = FALSE; PropVariantToBoolean(v, &b); return b ? L"Yes" : L""; }
    if (type == L's') { ULONG n = 0; PropVariantToUInt32(v, &n); int s = StarsOf(n); return s ? std::to_wstring(s) : L""; }
    if (v.vt == (VT_VECTOR | VT_LPWSTR)) { vector<wstring> l; for (ULONG i = 0; i < v.calpwstr.cElems; i++) l.push_back(Trim(v.calpwstr.pElems[i])); return JoinList(l); }
    LPWSTR s = nullptr;
    wstring r;
    if (SUCCEEDED(PropVariantToStringAlloc(v, &s)) && s) r = Trim(s);
    CoTaskMemFree(s);
    return r;
}
// Which fields Windows can write, asked once for each file type.
inline std::set<wstring> Writable(const wstring& path, int kind, wstring& problem) {
    static std::mutex mx;
    static std::map<wstring, std::set<wstring>> known;
    wstring x = Ext(path);
    { std::lock_guard l(mx); auto i = known.find(x); if (i != known.end()) return i->second; }
    std::set<wstring> r;
    Com<IPropertyStore> st;
    Com<IPropertyStoreCapabilities> cap;
    HRESULT h = E_FAIL;
    for (int i = 0; i < 6; i++) { h = SHGetPropertyStoreFromParsingName(path.c_str(), nullptr, GPS_READWRITE, IID_PPV_ARGS(&st)); if (!InUse(h)) break; Sleep(80); }
    if (h == E_ACCESSDENIED || h == STG_E_ACCESSDENIED || InUse(h)) { problem = InUse(h) ? L"Another program is using this file" : L"Windows won't let this file be changed"; return r; }
    if (SUCCEEDED(h) && SUCCEEDED(st.As(&cap))) {
        PROPERTYKEY k;
        for (auto& f : kFields) if (f.prop && SUCCEEDED(PSGetPropertyKeyFromName(f.prop, &k)) && cap->IsPropertyWritable(k) == S_OK) r.insert(f.key);
        if ((kind & (M_MUSIC | M_VIDEO)) && cap->IsPropertyWritable(PKEY_ThumbnailStream) == S_OK) r.insert(L"cover");
    }
    std::lock_guard l(mx);
    return known[x] = r;
}
inline bool Online(DWORD attr) { return attr & (FILE_ATTRIBUTE_OFFLINE | 0x400000 | 0x40000); }  // reading it would download it
inline string StreamBytes(IStream* s) {
    string r;
    char b[65536];
    ULONG n = 0;
    LARGE_INTEGER z{};
    s->Seek(z, STREAM_SEEK_SET, nullptr);
    while (SUCCEEDED(s->Read(b, sizeof b, &n)) && n && r.size() < (64u << 20)) r.append(b, n);
    return r;
}
inline Meta ReadMeta(const wstring& path) {
    Meta m;
    m.path = path;
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExW(LongPath(path).c_str(), GetFileExInfoStandard, &d)) { m.problem = WinError(GetLastError()); return m; }
    m.attr = d.dwFileAttributes; m.created = d.ftCreationTime; m.modified = d.ftLastWriteTime;
    m.dir = m.attr & FILE_ATTRIBUTE_DIRECTORY;
    m.kind = KindOf(path, m.dir);
    if (path.size() <= 3) { m.problem = L" "; return m; }
    if (!m.dir && Online(m.attr)) { m.problem = L"This file is only online. Open it once to edit its details."; return m; }
    int w = m.dir ? W_WINDOWS : WriterFor(path);
    if (w == W_ID3) {
        Id3 t;
        m.problem = t.Load(path);
        for (auto& f : kFields) if (f.id3) { wstring s = t.Get(f); if (!s.empty()) m.v[f.key] = s; if (m.problem.empty()) m.can.insert(f.key); }
        if (m.problem.empty()) m.can.insert(L"cover");
        m.cover = t.Cover() != nullptr;
    } else if (w == W_FLAC) {
        Flac t;
        m.problem = t.Load(path);
        for (auto& f : kFields) if (f.flac) { wstring s = t.Get(f); if (!s.empty()) m.v[f.key] = s; if (m.problem.empty()) m.can.insert(f.key); }
        if (m.problem.empty()) m.can.insert(L"cover");
        m.cover = t.Cover() != nullptr;
    } else if (!m.dir) {
        Com<IPropertyStore> st;
        if (SUCCEEDED(SHGetPropertyStoreFromParsingName(path.c_str(), nullptr, GPS_BESTEFFORT, IID_PPV_ARGS(&st)))) {
            PROPVARIANT v;
            PropVariantInit(&v);
            for (auto& f : kFields) {
                PROPERTYKEY k;
                if (!f.prop || (!((f.main | f.more) & m.kind) && !SideKey(f.key)) || FAILED(PSGetPropertyKeyFromName(f.prop, &k)) || FAILED(st->GetValue(k, &v))) continue;
                wstring s = PropText(v, f.type);
                if (!s.empty()) m.v[f.key] = s;
                PropVariantClear(&v);
            }
            if (m.kind & (M_MUSIC | M_VIDEO)) { m.cover = SUCCEEDED(st->GetValue(PKEY_ThumbnailStream, &v)) && v.vt == VT_STREAM && v.pStream; PropVariantClear(&v); }
            if (m.kind == M_PICTURE) {
                auto show = [&](REFPROPERTYKEY k) { wstring r; LPWSTR s = nullptr; if (SUCCEEDED(st->GetValue(k, &v)) && v.vt != VT_EMPTY && SUCCEEDED(PSFormatForDisplayAlloc(k, v, PDFF_DEFAULT, &s)) && s) for (wchar_t* p = s; *p; p++) if (*p < 0x2000 || *p > 0x202F) r += *p; CoTaskMemFree(s); PropVariantClear(&v); return r; };
                wstring shot;
                for (auto s : { show(PKEY_Photo_FNumber), show(PKEY_Photo_ExposureTime), show(PKEY_Photo_ISOSpeed), show(PKEY_Photo_FocalLength) }) if (!s.empty()) shot += (shot.empty() ? L"" : L"  ") + s;
                if (!shot.empty()) m.facts.push_back({ L"Shot at", shot });
                PROPVARIANT a, b;
                PropVariantInit(&a); PropVariantInit(&b);
                if (SUCCEEDED(st->GetValue(PKEY_GPS_LatitudeDecimal, &a)) && SUCCEEDED(st->GetValue(PKEY_GPS_LongitudeDecimal, &b)) && a.vt == VT_R8 && b.vt == VT_R8) { m.place = true; m.lat = a.dblVal; m.lon = b.dblVal; }
                PropVariantClear(&a); PropVariantClear(&b);
            }
        }
        st.Reset();
        m.can = Writable(path, m.kind, m.problem);
    }
    J side = ReadSide(path);
    if (m.problem.empty()) for (auto k : { L"tags", L"comment", L"rating" }) if (!m.can.count(k)) {
        m.can.insert(k);
        m.side.insert(k);
    }
    for (auto k : { L"tags", L"comment", L"rating" }) if (!m.v.count(k)) { wstring s = SideGet(side, k); if (!s.empty()) { m.v[k] = s; if (m.can.count(k)) m.side.insert(k); } }
    return m;
}
inline string ReadCover(const wstring& path) {
    int w = WriterFor(path);
    if (w == W_ID3) { Id3 t; t.Load(path); return t.GetCover(); }
    if (w == W_FLAC) { Flac t; t.Load(path); return t.GetCover(); }
    Com<IPropertyStore> st;
    PROPVARIANT v;
    PropVariantInit(&v);
    string r;
    if (SUCCEEDED(SHGetPropertyStoreFromParsingName(path.c_str(), nullptr, GPS_DEFAULT, IID_PPV_ARGS(&st))) && SUCCEEDED(st->GetValue(PKEY_ThumbnailStream, &v)) && v.vt == VT_STREAM && v.pStream) r = StreamBytes(v.pStream);
    PropVariantClear(&v);
    return r;
}

inline wstring ExtraProp(const wstring& path, const wstring& prop) {
    for (auto& f : kFields) if (f.prop && prop == f.prop) {
        DWORD a = GetFileAttributesW(LongPath(path).c_str());
        if (a == INVALID_FILE_ATTRIBUTES || path.size() <= 3) return L"";
        wstring s;
        if (!(a & FILE_ATTRIBUTE_DIRECTORY)) {
            if (Online(a)) return L"";
            int w = WriterFor(path);
            if (w == W_ID3) { Id3 t; t.Load(path); s = t.Get(f); }
            if (w == W_FLAC) { Flac t; t.Load(path); s = t.Get(f); }
        }
        return s.empty() ? SideGet(ReadSide(path), f.key) : s;
    }
    return L"";
}

// ---------- changing files ----------
// Keys are field names, "cover" (picture bytes in raw), "#modified", "#created", "#readonly", "#hidden" and "#place" (can only be removed).
struct Change { wstring key, text; string raw; bool exact = false; };  // exact: raw is a stored Windows value to put back
struct Edit { wstring path; vector<Change> set; };

inline wstring WriteWindows(const wstring& path, const vector<Change>& cs, Edit& old) {
    static const wchar_t* gps[] = { L"System.GPS.LatitudeNumerator", L"System.GPS.LatitudeDenominator", L"System.GPS.LongitudeNumerator", L"System.GPS.LongitudeDenominator", L"System.GPS.AltitudeNumerator", L"System.GPS.AltitudeDenominator", L"System.GPS.DestLatitudeNumerator", L"System.GPS.DestLatitudeDenominator", L"System.GPS.DestLongitudeNumerator", L"System.GPS.DestLongitudeDenominator", L"System.GPS.DestBearingNumerator", L"System.GPS.DestBearingDenominator", L"System.GPS.DestDistanceNumerator", L"System.GPS.DestDistanceDenominator", L"System.GPS.ImgDirectionNumerator", L"System.GPS.ImgDirectionDenominator", L"System.GPS.SpeedNumerator", L"System.GPS.SpeedDenominator", L"System.GPS.TrackNumerator", L"System.GPS.TrackDenominator", L"System.GPS.DOPNumerator", L"System.GPS.DOPDenominator", L"System.GPS.LatitudeRef", L"System.GPS.LongitudeRef", L"System.GPS.AltitudeRef", L"System.GPS.DestLatitudeRef", L"System.GPS.DestLongitudeRef", L"System.GPS.DestBearingRef", L"System.GPS.DestDistanceRef", L"System.GPS.ImgDirectionRef", L"System.GPS.SpeedRef", L"System.GPS.TrackRef", L"System.GPS.Date", L"System.GPS.ProcessingMethod", L"System.GPS.AreaInformation", L"System.GPS.MapDatum", L"System.GPS.Satellites" };  // the plain values can't be written back, these can
    HRESULT h = E_FAIL;
    for (int tries = 0; tries < 10; tries++) {
        if (tries) Sleep(150);
        Com<IPropertyStore> st;
        Edit was{ path };
        h = SHGetPropertyStoreFromParsingName(path.c_str(), nullptr, GPS_READWRITE, IID_PPV_ARGS(&st));
        if (InUse(h)) continue;
        if (FAILED(h)) return h == E_ACCESSDENIED || h == STG_E_ACCESSDENIED ? L"Windows won't let this file be changed" : L"Windows can't edit the details of this kind of file";
        auto put = [&](const wstring& key, REFPROPERTYKEY k, const PROPVARIANT& v) {
            PROPVARIANT o;
            PropVariantInit(&o);
            st->GetValue(k, &o);
            Change c{ key };
            c.exact = true;
            if (o.vt == VT_STREAM && o.pStream) { c.exact = false; c.raw = StreamBytes(o.pStream); }
            else if (o.vt == VT_EMPTY && key == L"cover") c.exact = false;
            else if (o.vt != VT_EMPTY) { SERIALIZEDPROPERTYVALUE* s = nullptr; ULONG n = 0; if (SUCCEEDED(StgSerializePropVariant(&o, &s, &n))) c.raw.assign((char*)s, n); CoTaskMemFree(s); }
            PropVariantClear(&o);
            was.set.push_back(std::move(c));
            return st->SetValue(k, v);
        };
        for (auto& c : cs) {
            PROPVARIANT v;
            PropVariantInit(&v);
            if (c.key == L"#place") {
                for (auto g : gps) { PROPERTYKEY k; PROPVARIANT o; PropVariantInit(&o); if (SUCCEEDED(PSGetPropertyKeyFromName(g, &k)) && SUCCEEDED(st->GetValue(k, &o)) && o.vt != VT_EMPTY) { h = put(wstring(L"=") + g, k, v); PropVariantClear(&o); if (FAILED(h)) return L"The location couldn't be removed"; } }
                continue;
            }
            const MetaField* f = c.key[0] == L'=' ? nullptr : FieldFor(c.key);
            wstring name = c.key == L"cover" ? L"" : f ? f->prop ? f->prop : L"" : c.key.substr(1);
            PROPERTYKEY k = PKEY_ThumbnailStream;
            if (c.key != L"cover" && FAILED(PSGetPropertyKeyFromName(name.c_str(), &k))) return L"Unknown field " + c.key;
            if (c.key == L"cover") { if (!c.raw.empty()) { v.vt = VT_STREAM; v.pStream = SHCreateMemStream((const BYTE*)c.raw.data(), (UINT)c.raw.size()); } }
            else if (c.exact) { if (!c.raw.empty()) StgDeserializePropVariant((const SERIALIZEDPROPERTYVALUE*)c.raw.data(), (ULONG)c.raw.size(), &v); }
            else if (!c.text.empty()) {
                wstring t = c.text, x = Ext(path);
                h = S_OK;
                if (f->type == L'd') { FILETIME ft; if (!FindDate(t, ft)) return L"\"" + t + L"\" isn't a date"; InitPropVariantFromFileTime(&ft, &v); }
                else if (f->type == L'f') InitPropVariantFromBoolean(TRUE, &v);
                else if (f->type == L's') { static const wchar_t* r[] = { L"", L"1", L"25", L"50", L"75", L"99" }; InitPropVariantFromString(r[std::clamp(_wtoi(t.c_str()), 1, 5)], &v); h = PSCoerceToCanonicalValue(k, &v); }
                else if (f->type == L'l' && c.key == L"genre" && x.rfind(L".m", 0) == 0) { PCWSTR one = t.c_str(); h = InitPropVariantFromStringVector(&one, 1, &v); }  // MP4 holds just one
                else { if (f->type == L'n') t = t.substr(0, t.find(L'/')); InitPropVariantFromString(t.c_str(), &v); h = PSCoerceToCanonicalValue(k, &v); }
                if (FAILED(h)) { PropVariantClear(&v); return L"\"" + c.text + L"\" isn't valid here"; }
            }
            h = put(c.key, k, v);
            PropVariantClear(&v);
            if (FAILED(h)) return (f ? wstring(f->title) : c.key == L"cover" ? L"Cover" : L"That detail") + L" can't be stored in this kind of file";
        }
        h = st->Commit();
        if (SUCCEEDED(h)) { for (auto& c : was.set) old.set.push_back(std::move(c)); return L""; }
        if (!InUse(h) && h != E_ACCESSDENIED) break;
    }
    return InUse(h) || h == E_ACCESSDENIED ? L"Another program is using it" : L"Windows couldn't save it";
}
template <class T> wstring WriteTags(const wstring& path, const vector<Change>& cs, Edit& old) {
    T t;
    wstring e = t.Load(path);
    if (!e.empty()) return e;
    Edit was{ path };
    for (auto& c : cs) {
        if (c.key == L"cover") { was.set.push_back({ c.key, L"", t.GetCover() }); t.SetCover(c.raw); continue; }
        const MetaField* f = FieldFor(c.key);
        if (!f || !(std::is_same_v<T, Id3> ? f->id3 : f->flac)) return L"This kind of file has no place for " + (f ? wstring(f->title) : c.key);
        was.set.push_back({ c.key, t.Get(*f) });
        t.Set(*f, c.text);
    }
    e = t.Save(path);
    if (e.empty()) old.set.insert(old.set.end(), was.set.begin(), was.set.end());
    return e;
}
// Applies one file's changes and says how to put them back. The modified time moves by a second unless "touch":
// lists stay in order, while backup programs and picture caches still notice.
inline wstring ApplyEdit(const Edit& e, bool touch, Edit& old) {
    old.path = e.path;
    old.set.clear();
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExW(LongPath(e.path).c_str(), GetFileExInfoStandard, &d)) return WinError(GetLastError());
    bool dir = d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY;
    vector<Change> inside, beside, about;
    int w = dir ? W_WINDOWS : WriterFor(e.path);
    wstring none, err;
    std::set<wstring> can;
    if (!dir && w == W_WINDOWS) can = Writable(e.path, KindOf(e.path, dir), none);
    for (auto& c : e.set) {
        if (c.key[0] == L'#' && c.key != L"#place") about.push_back(c);
        else if (SideKey(c.key) && (dir || (w == W_WINDOWS && !can.count(c.key)))) beside.push_back(c);
        else inside.push_back(c);
    }
    if (!inside.empty() || !beside.empty()) {
        if (!dir && Online(d.dwFileAttributes)) return L"The file is only online";
        if (!dir && (d.dwFileAttributes & FILE_ATTRIBUTE_READONLY)) return L"It is read-only";
        if (dir && !inside.empty()) return L"Folders can't hold that";
        if (!inside.empty()) err = w == W_ID3 ? WriteTags<Id3>(e.path, inside, old) : w == W_FLAC ? WriteTags<Flac>(e.path, inside, old) : WriteWindows(e.path, inside, old);
        if (err.empty()) for (auto& c : beside) {
            Change o{ c.key, SideGet(ReadSide(e.path), c.key) };
            err = SideSet(e.path, c.key, c.text);
            if (!err.empty()) break;
            old.set.push_back(o);
        }
        if (!touch && !old.set.empty()) {
            uint64_t t = ((uint64_t)d.ftLastWriteTime.dwHighDateTime << 32 | d.ftLastWriteTime.dwLowDateTime) + 10000000;
            FILETIME f{ (DWORD)t, (DWORD)(t >> 32) };
            HANDLE h = CreateFileW(LongPath(e.path).c_str(), FILE_WRITE_ATTRIBUTES, 7, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
            if (h != INVALID_HANDLE_VALUE) { SetFileTime(h, &d.ftCreationTime, nullptr, &f); CloseHandle(h); }
        }
        if (!err.empty()) return err;
    }
    for (auto& c : about) {
        J j;
        FILETIME f;
        if (c.key == L"#modified" || c.key == L"#created") {
            bool mod = c.key == L"#modified";
            if (!FindDate(c.text, f)) return L"\"" + c.text + L"\" isn't a date";
            old.set.push_back({ c.key, WhenText(mod ? d.ftLastWriteTime : d.ftCreationTime) });
            j.set(c.key.c_str() + 1, ToMs(f));
        } else {
            DWORD bit = c.key == L"#hidden" ? FILE_ATTRIBUTE_HIDDEN : FILE_ATTRIBUTE_READONLY;
            old.set.push_back({ c.key, d.dwFileAttributes & bit ? L"Yes" : L"" });
            j.set(c.key.c_str() + 1, J(!c.text.empty()));
        }
        err = SetAttributes(e.path, j);
        if (!err.empty()) { old.set.pop_back(); return err; }
    }
    return L"";
}
// Turns any picture file into bytes that players accept as a cover.
inline string CoverBytes(const wstring& file, wstring& err) {
    string s;
    if (!ReadAll(file, s) || s.empty()) { err = L"Couldn't read " + Leaf(file); return ""; }
    if (s.rfind("\x89PNG", 0) == 0 || s.rfind("\xFF\xD8", 0) == 0) return s;
    wchar_t d[MAX_PATH];
    GetTempPathW(MAX_PATH, d);
    wstring t = Join(d, L"tandem-cover-" + std::to_wstring(GetCurrentProcessId()) + L".jpg");
    J o;
    err = ConvertImage(file, t, o.set(L"replace", J(true)).set(L"quality", 92));
    s.clear();
    if (err.empty()) ReadAll(t, s);
    DeleteFileW(t.c_str());
    return s;
}
