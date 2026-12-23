// What "This PC" shows: every drive with its kind, space and file system, plus network places Windows knows about.
#pragma once
#include "columns.h"
#include <winioctl.h>
#include <winnetwk.h>
#include <propkey.h>
#pragma comment(lib, "mpr.lib")

enum { C_DTOTAL = 20, C_DTYPE, C_DFREE, C_DFULL, C_DFS };
inline bool DriveCol(int id) { return id >= C_DTOTAL && id <= C_DFS; }
enum { D_SSD, D_HARD, D_REMOVABLE, D_NETWORK, D_KINDS };
inline const wchar_t* const kDriveKinds[] = { L"Solid state drives", L"Hard drives", L"Removable drives", L"Network locations" };
struct DriveFacts { wstring name, type, fs; int kind = D_HARD; uint64_t total = 0, free = 0; bool known = false, away = false; };
inline std::map<wstring, DriveFacts> g_drives;  // by path; only the UI thread touches it

inline DriveFacts QuickFacts(const wstring& root) {  // what can be told without touching the drive
    DriveFacts f;
    switch (GetDriveTypeW(root.c_str())) {
    case DRIVE_REMOTE: f.kind = D_NETWORK; f.type = L"Network drive"; break;
    case DRIVE_REMOVABLE: f.kind = D_REMOVABLE; f.type = L"Removable drive"; break;
    case DRIVE_CDROM: f.kind = D_REMOVABLE; f.type = L"Disc drive"; break;
    case DRIVE_RAMDISK: f.kind = D_SSD; f.type = L"RAM disk"; break;
    default: f.type = L"Local drive";
    }
    return f;
}
// Asks the drive itself, which can take a while for one that is asleep or on the network.
inline DriveFacts ReadDrive(const wstring& root) {
    DriveFacts f = QuickFacts(root);
    UINT type = GetDriveTypeW(root.c_str());
    if (type == DRIVE_REMOTE) {
        wchar_t share[1024];
        DWORD n = 1024;
        if (!WNetGetConnectionW(root.substr(0, 2).c_str(), share, &n)) { wstring s = share; size_t cut = s.find(L'\\', 2); f.name = cut == wstring::npos ? s : s.substr(cut + 1) + L" on " + s.substr(2, cut - 2); }
    }
    HANDLE h = type == DRIVE_REMOTE || type == DRIVE_CDROM ? INVALID_HANDLE_VALUE : CreateFileW((L"\\\\.\\" + root.substr(0, 2)).c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD got = 0;
        STORAGE_PROPERTY_QUERY q{ StorageDeviceSeekPenaltyProperty, PropertyStandardQuery };
        DEVICE_SEEK_PENALTY_DESCRIPTOR seek{};
        if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, &seek, sizeof seek, &got, nullptr) && got >= sizeof seek && type == DRIVE_FIXED) { f.kind = seek.IncursSeekPenalty ? D_HARD : D_SSD; f.type = seek.IncursSeekPenalty ? L"Local drive (hard disk)" : L"Local drive (SSD)"; }
        q.PropertyId = StorageDeviceProperty;
        STORAGE_DEVICE_DESCRIPTOR dev{};
        if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, &dev, sizeof dev, &got, nullptr) && dev.BusType == BusTypeUsb) { f.kind = D_REMOVABLE; f.type = L"USB drive"; }
        CloseHandle(h);
    }
    wchar_t label[MAX_PATH]{}, fs[64]{};
    if (GetVolumeInformationW(root.c_str(), label, MAX_PATH, nullptr, nullptr, nullptr, fs, 64)) { if (*label) f.name = label; f.fs = fs; }
    ULARGE_INTEGER fr{}, to{};
    if (GetDiskFreeSpaceExW(root.c_str(), &fr, &to, nullptr)) { f.free = fr.QuadPart; f.total = to.QuadPart; } else f.away = true;
    f.known = true;
    return f;
}
// Media servers and saved network places, as Windows lists them. Their names start with "::".
inline vector<std::pair<wstring, DriveFacts>> NetworkPlaces() {
    vector<std::pair<wstring, DriveFacts>> r;
    Com<IShellItem> pc;
    Com<IEnumShellItems> list;
    if (FAILED(SHGetKnownFolderItem(FOLDERID_ComputerFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&pc))) || FAILED(pc->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&list)))) return r;
    for (Com<IShellItem> it; list->Next(1, it.ReleaseAndGetAddressOf(), nullptr) == S_OK;) {
        LPWSTR s = nullptr;
        wstring path, name, type;
        if (SUCCEEDED(it->GetDisplayName(SIGDN_DESKTOPABSOLUTEPARSING, &s))) path = s;
        CoTaskMemFree(s); s = nullptr;
        if (path.size() <= 3) continue;
        SFGAOF at = 0;
        it->GetAttributes(SFGAO_FILESYSTEM | SFGAO_FOLDER, &at);
        if (SUCCEEDED(it->GetDisplayName(SIGDN_NORMALDISPLAY, &s))) name = s;
        CoTaskMemFree(s); s = nullptr;
        if (Com<IShellItem2> i2; SUCCEEDED(it.As(&i2)) && SUCCEEDED(i2->GetString(PKEY_ItemTypeText, &s))) type = s;
        CoTaskMemFree(s);
        if (at & SFGAO_FILESYSTEM) {  // the user's own folders live here too; keep just what points at another computer
            bool net = path.rfind(L"\\\\", 0) == 0;
            LPWSTR hood = nullptr;
            if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_NetHood, 0, nullptr, &hood)) && !net) net = Lower(path).rfind(Lower(hood), 0) == 0;
            CoTaskMemFree(hood);
            if (!net) continue;
        }
        DriveFacts f;
        f.kind = D_NETWORK; f.known = true; f.name = name; f.type = type.empty() ? L"Network location" : type;
        r.push_back({ path, f });
    }
    return r;
}
inline const DriveFacts& FactsOf(const Entry& e) { auto it = g_drives.find(e.name); if (it == g_drives.end()) it = g_drives.emplace(e.name, QuickFacts(e.name)).first; return it->second; }
inline double DriveUsed(const DriveFacts& f) { return f.total ? 1 - (double)f.free / f.total : 0; }
inline wstring DriveText(const Entry& e, int id) {
    const DriveFacts& f = FactsOf(e);
    switch (id) {
    case C_DTOTAL: return f.total ? FmtSize(f.total) : L"";
    case C_DFREE: return f.total ? FmtSize(f.free) : L"";
    case C_DTYPE: return f.type + (f.away && f.kind == D_NETWORK ? L", not connected" : f.away && f.kind == D_REMOVABLE ? L", empty" : L"");
    case C_DFULL: return f.total ? std::to_wstring((int)(DriveUsed(f) * 100 + .5)) + L"%" : L"";
    case C_DFS: return f.fs;
    }
    return L"";
}
// Names, orders and groups the entries of This PC from what is known so far.
inline void ArrangeDrives(vector<Entry>& v, int sort, bool desc, bool grouped, vector<wstring>& groups) {
    groups.clear();
    for (auto& e : v) {
        const DriveFacts& f = FactsOf(e);
        e.label = e.name.size() > 3 ? f.name : (f.name.empty() ? f.type.substr(0, f.type.find(L" (")) : f.name) + L" (" + e.name.substr(0, 2) + L")";
    }
    std::stable_sort(v.begin(), v.end(), [&](const Entry& a, const Entry& b) {
        const DriveFacts &x = FactsOf(a), &y = FactsOf(b);
        if (grouped && x.kind != y.kind) return x.kind < y.kind;
        auto by = [&](double p, double q) { return desc ? p > q : p < q; };
        if (sort == C_DTOTAL && x.total != y.total) return by((double)x.total, (double)y.total);
        if (sort == C_DFREE && x.free != y.free) return by((double)x.free, (double)y.free);
        if (sort == C_DFULL && DriveUsed(x) != DriveUsed(y)) return by(DriveUsed(x), DriveUsed(y));
        if (sort == C_DTYPE || sort == C_DFS) if (int c = StrCmpLogicalW(DriveText(a, sort).c_str(), DriveText(b, sort).c_str())) return desc ? c > 0 : c < 0;
        if ((a.name.size() > 3) != (b.name.size() > 3)) return a.name.size() < b.name.size();
        int c = a.name.size() > 3 ? StrCmpLogicalW(a.label.c_str(), b.label.c_str()) : StrCmpLogicalW(a.name.c_str(), b.name.c_str());
        return sort == C_NAME && desc ? c > 0 : c < 0;
    });
    if (grouped) for (auto& e : v) { const wchar_t* g = kDriveKinds[FactsOf(e).kind]; if (groups.empty() || groups.back() != g) groups.push_back(g); e.group = (int)groups.size() - 1; }
}
