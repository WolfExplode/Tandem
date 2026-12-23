// Heavier jobs that addons start and that run on background threads.
#pragma once
#include "columns.h"
#include <propkey.h>
#include <wincodec.h>
using Stop = std::shared_ptr<std::atomic<bool>>;

inline double ToMs(const FILETIME& f) { return (double)(((uint64_t)f.dwHighDateTime << 32 | f.dwLowDateTime) / 10000) - 11644473600000.0; }
inline FILETIME FromMs(double ms) { uint64_t v = (uint64_t)((ms + 11644473600000.0) * 10000); return { (DWORD)v, (DWORD)(v >> 32) }; }

inline bool FileContains(const wstring& path, const wstring& what, bool exact) {
    string raw;
    if (!ReadAll(path, raw)) return false;
    wstring text;
    if (raw.size() >= 2 && (raw[0] == '\xFF' && raw[1] == '\xFE')) text.assign((const wchar_t*)(raw.data() + 2), (raw.size() - 2) / 2);
    else text = W(raw, MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, raw.data(), (int)raw.size(), nullptr, 0) ? CP_UTF8 : CP_ACP);
    for (auto& c : text) if (!c) c = L' ';
    return exact ? text.find(what) != wstring::npos : StrStrIW(text.c_str(), what.c_str()) != nullptr;
}
// Walks folders and returns the items that pass every test in the options.
inline J FindFiles(const J& o, const Stop& stop) {
    J r = J::Array();
    wstring names = o[L"names"].str(), skip = o[L"skip"].str(), text = o[L"contains"].str(), kind = o[L"kind"].str(L"files");
    double lo = o[L"minSize"].num(-1), hi = o[L"maxSize"].num(-1), after = o[L"after"].num(0), before = o[L"before"].num(0);
    bool deep = o[L"deep"].b(true), hid = o[L"hidden"].b(false), exact = o[L"matchCase"].b(false);
    size_t limit = (size_t)o[L"limit"].num(100000);
    for (auto& root : o[L"dirs"].list()) {
        wstring base = CleanPath(root);
        vector<wstring> todo{ base };
        while (!todo.empty() && !*stop && r.a.size() < limit) {
            wstring d = std::move(todo.back());
            todo.pop_back();
            vector<Entry> v;
            DWORD err = 0;
            ListFolder(d, hid, v, err);
            for (auto& e : v) {
                if (*stop) break;
                if (!skip.empty() && PathMatchSpecExW(e.name.c_str(), skip.c_str(), PMSF_MULTIPLE) == S_OK) continue;
                wstring full = Join(d, e.name);
                if (e.isDir() && deep && !(e.attr & FILE_ATTRIBUTE_REPARSE_POINT)) todo.push_back(full);
                if (e.isDir() ? kind == L"files" : kind == L"folders") continue;
                if (!names.empty() && PathMatchSpecExW(e.name.c_str(), names.c_str(), PMSF_MULTIPLE) != S_OK) continue;
                if (!e.isDir() && ((lo >= 0 && (double)e.size < lo) || (hi >= 0 && (double)e.size > hi))) continue;
                double ms = ToMs(e.mt);
                if ((after && ms < after) || (before && ms > before)) continue;
                if (!text.empty() && (e.isDir() || !FileContains(full, text, exact))) continue;
                J j;
                j.set(L"path", full).set(L"name", e.name).set(L"rel", full.substr(base.size() + (base.back() != L'\\'))).set(L"isDir", J(e.isDir())).set(L"size", (double)e.size).set(L"modified", ms).set(L"ext", e.isDir() ? L"" : Ext(e.name));
                r.push(j);
            }
        }
    }
    return r;
}

// Converts, resizes and rotates with the codecs built into Windows. Returns "" or what went wrong.
inline wstring ConvertImage(const wstring& from, const wstring& to, const J& o) {
    if (Exists(to) && !o[L"replace"].b()) return L"Already exists: " + Leaf(to);
    Com<IWICImagingFactory> f; Com<IWICBitmapDecoder> de; Com<IWICBitmapFrameDecode> fr; Com<IWICBitmapSource> src;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&f))) || FAILED(f->CreateDecoderFromFilename(from.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &de)) || FAILED(de->GetFrame(0, &fr))) return L"Can't read " + Leaf(from);
    src = fr;
    UINT w, h;
    src->GetSize(&w, &h);
    int turn = ((o[L"rotate"].i() % 360) + 360) % 360, orient = 1;
    Com<IWICMetadataQueryReader> mq;
    if (SUCCEEDED(fr->GetMetadataQueryReader(&mq))) { PROPVARIANT v; PropVariantInit(&v); if (SUCCEEDED(mq->GetMetadataByName(L"/app1/ifd/{ushort=274}", &v)) && v.vt == VT_UI2) orient = v.uiVal; PropVariantClear(&v); }
    if (orient == 3) turn += 180; else if (orient == 6) turn += 90; else if (orient == 8) turn += 270;
    turn %= 360;
    if (turn) {
        Com<IWICBitmapFlipRotator> ro; Com<IWICBitmap> held;
        f->CreateBitmapFromSource(src.Get(), WICBitmapCacheOnLoad, &held);
        f->CreateBitmapFlipRotator(&ro);
        if (!held || FAILED(ro->Initialize(held.Get(), turn == 90 ? WICBitmapTransformRotate90 : turn == 180 ? WICBitmapTransformRotate180 : WICBitmapTransformRotate270))) return L"Can't rotate " + Leaf(from);
        src = ro;
        src->GetSize(&w, &h);
    }
    double mw = o[L"width"].num(), mh = o[L"height"].num(), k = std::min(mw > 0 ? mw / w : 1e9, mh > 0 ? mh / h : 1e9);
    if (k < 1e9 && (k < 1 || o[L"enlarge"].b())) {
        Com<IWICBitmapScaler> sc;
        f->CreateBitmapScaler(&sc);
        if (FAILED(sc->Initialize(src.Get(), std::max(1u, (UINT)(w * k + .5)), std::max(1u, (UINT)(h * k + .5)), WICBitmapInterpolationModeFant))) return L"Can't resize " + Leaf(from);
        src = sc;
        src->GetSize(&w, &h);
    }
    wstring x = Ext(to);
    GUID fmt = x == L".png" ? GUID_ContainerFormatPng : x == L".jpg" || x == L".jpeg" ? GUID_ContainerFormatJpeg : x == L".bmp" ? GUID_ContainerFormatBmp : x == L".gif" ? GUID_ContainerFormatGif : x == L".tif" || x == L".tiff" ? GUID_ContainerFormatTiff : GUID{};
    if (fmt == GUID{}) return L"Can't write " + x + L" files";
    WICPixelFormatGUID pf = x[1] == L'j' || x[1] == L'b' ? GUID_WICPixelFormat24bppBGR : GUID_WICPixelFormat32bppBGRA;
    wstring tmp = to + L".new";
    HRESULT hr;
    {
        Com<IWICStream> st; Com<IWICBitmapEncoder> en; Com<IWICBitmapFrameEncode> fe; Com<IPropertyBag2> bag; Com<IWICFormatConverter> cv;
        f->CreateStream(&st);
        hr = st->InitializeFromFilename(tmp.c_str(), GENERIC_WRITE);
        if (SUCCEEDED(hr)) hr = f->CreateEncoder(fmt, nullptr, &en);
        if (SUCCEEDED(hr)) hr = en->Initialize(st.Get(), WICBitmapEncoderNoCache);
        if (SUCCEEDED(hr)) hr = en->CreateNewFrame(&fe, &bag);
        if (SUCCEEDED(hr) && x[1] == L'j') { PROPBAG2 p{}; p.pstrName = (LPOLESTR)L"ImageQuality"; VARIANT v; VariantInit(&v); v.vt = VT_R4; v.fltVal = (float)std::clamp(o[L"quality"].num(90) / 100, .05, 1.); bag->Write(1, &p, &v); }
        if (SUCCEEDED(hr)) hr = fe->Initialize(bag.Get());
        if (SUCCEEDED(hr)) hr = fe->SetSize(w, h);
        WICPixelFormatGUID got = pf;
        if (SUCCEEDED(hr)) hr = fe->SetPixelFormat(&got);
        f->CreateFormatConverter(&cv);
        if (SUCCEEDED(hr)) hr = cv->Initialize(src.Get(), got, WICBitmapDitherTypeErrorDiffusion, nullptr, 0, WICBitmapPaletteTypeMedianCut);
        if (SUCCEEDED(hr)) hr = fe->WriteSource(cv.Get(), nullptr);
        if (SUCCEEDED(hr)) hr = fe->Commit();
        if (SUCCEEDED(hr)) hr = en->Commit();
    }
    src.Reset(); fr.Reset(); mq.Reset(); de.Reset();  // let go of the source, which may also be the target
    if (SUCCEEDED(hr) && MoveFileExW(LongPath(tmp).c_str(), LongPath(to).c_str(), MOVEFILE_REPLACE_EXISTING)) return L"";
    DeleteFileW(LongPath(tmp).c_str());
    return L"Can't write " + Leaf(to);
}

inline wstring CopyStream(HANDLE in, HANDLE out, uint64_t n, const Stop& stop) {
    vector<char> b(1 << 20);
    while (n && !*stop) {
        DWORD got = 0, put = 0;
        if (!ReadFile(in, b.data(), (DWORD)std::min<uint64_t>(n, b.size()), &got, nullptr)) return WinError(GetLastError());
        if (!got) break;
        if (!WriteFile(out, b.data(), got, &put, nullptr) || put != got) return WinError(GetLastError());
        n -= got;
    }
    return *stop ? L"Stopped" : L"";
}
inline wstring JoinFiles(const vector<wstring>& parts, const wstring& to, const Stop& stop) {
    HANDLE o = CreateFileW(LongPath(to).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
    if (o == INVALID_HANDLE_VALUE) return Leaf(to) + L": " + WinError(GetLastError());
    wstring e;
    for (auto& p : parts) {
        HANDLE i = CreateFileW(LongPath(p).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (i == INVALID_HANDLE_VALUE) { e = Leaf(p) + L": " + WinError(GetLastError()); break; }
        e = CopyStream(i, o, ~0ull, stop);
        CloseHandle(i);
        if (!e.empty()) break;
    }
    CloseHandle(o);
    if (!e.empty()) DeleteFileW(LongPath(to).c_str());
    return e;
}
inline wstring SplitFile(const wstring& from, uint64_t size, const wstring& dir, const Stop& stop) {
    HANDLE i = CreateFileW(LongPath(from).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (i == INVALID_HANDLE_VALUE) return WinError(GetLastError());
    LARGE_INTEGER total;
    GetFileSizeEx(i, &total);
    uint64_t n = size ? (total.QuadPart + size - 1) / size : 0;
    wstring e = n < 2 ? L"The file is already smaller than one part" : n > 999 ? L"That would make more than 999 parts" : L"";
    vector<wstring> made;
    for (uint64_t k = 1; k <= n && e.empty(); k++) {
        wchar_t num[8];
        swprintf_s(num, L".%03d", (int)k);
        wstring to = Join(dir, Leaf(from) + num);
        HANDLE o = CreateFileW(LongPath(to).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
        if (o == INVALID_HANDLE_VALUE) { e = Leaf(to) + L": " + WinError(GetLastError()); break; }
        made.push_back(to);
        e = CopyStream(i, o, size, stop);
        CloseHandle(o);
    }
    CloseHandle(i);
    if (!e.empty()) for (auto& m : made) DeleteFileW(LongPath(m).c_str());
    return e;
}

inline wstring SetAttributes(const wstring& p, const J& o) {
    DWORD a = GetFileAttributesW(LongPath(p).c_str());
    if (a == INVALID_FILE_ATTRIBUTES) return WinError(GetLastError());
    if (o[L"modified"].t == J::Num || o[L"created"].t == J::Num) {
        if (a & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(LongPath(p).c_str(), a & ~FILE_ATTRIBUTE_READONLY);
        HANDLE h = CreateFileW(LongPath(p).c_str(), FILE_WRITE_ATTRIBUTES, 7, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
        if (h == INVALID_HANDLE_VALUE) return WinError(GetLastError());
        FILETIME m = FromMs(o[L"modified"].num()), c = FromMs(o[L"created"].num());
        BOOL ok = SetFileTime(h, o[L"created"].t == J::Num ? &c : nullptr, nullptr, o[L"modified"].t == J::Num ? &m : nullptr);
        DWORD e = GetLastError();
        CloseHandle(h);
        if (!ok) return WinError(e);
    }
    DWORD want = a & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_ARCHIVE);
    for (auto& x : { std::pair<const wchar_t*, DWORD>{ L"readonly", FILE_ATTRIBUTE_READONLY }, { L"hidden", FILE_ATTRIBUTE_HIDDEN }, { L"system", FILE_ATTRIBUTE_SYSTEM }, { L"archive", FILE_ATTRIBUTE_ARCHIVE } })
        if (o[x.first].t == J::Bool) want = o[x.first].b() ? want | x.second : want & ~x.second;
    return SetFileAttributesW(LongPath(p).c_str(), want ? want : FILE_ATTRIBUTE_NORMAL) ? L"" : WinError(GetLastError());
}
inline wstring SetProperty(const wstring& p, const wstring& name, const wstring& value) {
    PROPERTYKEY k;
    Com<IPropertyStore> st;
    if (FAILED(PSGetPropertyKeyFromName(name.c_str(), &k))) return L"Unknown property " + name;
    if (FAILED(SHGetPropertyStoreFromParsingName(p.c_str(), nullptr, GPS_READWRITE, IID_PPV_ARGS(&st)))) return L"Windows can't edit details of " + Leaf(p);
    PROPVARIANT v;
    PropVariantInit(&v);
    if (!value.empty()) { InitPropVariantFromString(value.c_str(), &v); if (FAILED(PSCoerceToCanonicalValue(k, &v))) { PropVariantClear(&v); return L"\"" + value + L"\" isn't valid here"; } }
    HRESULT hr = st->SetValue(k, v);
    if (SUCCEEDED(hr)) hr = st->Commit();
    PropVariantClear(&v);
    return SUCCEEDED(hr) ? L"" : L"Couldn't save the change to " + Leaf(p);
}
inline wstring MakeLink(const wstring& target, const wstring& at, const wstring& kind) {
    if (Exists(at)) return L"Already exists: " + Leaf(at);
    if (kind == L"hard") return CreateHardLinkW(LongPath(at).c_str(), LongPath(target).c_str(), nullptr) ? L"" : WinError(GetLastError());
    if (kind == L"symbolic") return CreateSymbolicLinkW(at.c_str(), target.c_str(), (IsDir(target) ? 1 : 0) | 2) ? L"" : WinError(GetLastError());
    Com<IShellLinkW> sl;
    Com<IPersistFile> pf;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&sl)))) return L"Couldn't create a shortcut";
    sl->SetPath(target.c_str());
    sl->SetWorkingDirectory(Parent(target).c_str());
    return SUCCEEDED(sl.As(&pf)) && SUCCEEDED(pf->Save(at.c_str(), TRUE)) ? L"" : L"Couldn't create " + Leaf(at);
}
// Renames a whole set. Works out swaps (a to b while b goes to a) through temporary names.
inline vector<std::pair<wstring, wstring>> RenameAll(const vector<std::pair<wstring, wstring>>& jobs, wstring& problem) {
    std::unordered_set<wstring> from;
    std::map<wstring, int> to;
    for (auto& j : jobs) { from.insert(Lower(j.first)); if (++to[Lower(j.second)] > 1) { problem = L"Two files would be called \"" + Leaf(j.second) + L"\""; return {}; } }
    vector<std::pair<wstring, wstring>> done;
    vector<std::pair<wstring, std::pair<wstring, wstring>>> held;
    int n = 0;
    auto go = [&](const wstring& a, const wstring& b, const wstring& orig) { wstring e = RenamePath(a, b); if (e.empty()) done.push_back({ orig, b }); else if (problem.empty()) problem = e; return e.empty(); };
    for (auto& j : jobs) {
        if (j.first == j.second) continue;
        if (!SameText(j.first, j.second) && from.count(Lower(j.second))) {
            wstring tmp = Join(Parent(j.first), L"~tandem-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(n++));
            if (RenamePath(j.first, tmp).empty()) held.push_back({ tmp, j }); else if (problem.empty()) problem = L"Couldn't rename " + Leaf(j.first);
        } else go(j.first, j.second, j.first);
    }
    for (auto& h : held) if (!go(h.first, h.second.second, h.second.first)) RenamePath(h.first, h.second.first);
    return done;
}
