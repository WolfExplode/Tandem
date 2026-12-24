// Draws a 3D model for Tandem with F3D's library (https://f3d.app). A program of its own, so that a broken model can't take Tandem with it.
// It has no window: pictures go into memory shared with Tandem, whose name it is started with. Lines of text, with tabs between the parts:
//   in    size W H | drag BUTTON DX DY | wheel N | next (the picture was taken) | reset [light] | set NAME VALUE | background R G B
//         read PATH                                 opens a model, and answers with its materials
//         map MATERIAL ROLE PATH CHANNEL INVERT     a texture for one of them; roles are those of kRoles
//         show, ball, sheet or light                draws the model, the maps of material 0 on a ball or side by side, or two plain balls
//         set hdri PATH                             what lights it; without a path a studio. sky 1 shows it behind the model, turn N turns it
//         save PATH W H                             writes one picture
//   out   material N NAME [ROLE PATH]... | ready | info TEXT | frame W H | turn DEGREES | failed TEXT | saved PATH
// FBX and OBJ are read by ufbx and handed on as glTF, with the maps packed the way PBR wants them. F3D reads the others itself.
#include <f3d/camera.h>
#include <f3d/engine.h>
#include <f3d/image.h>
#include <f3d/interactor.h>
#include <f3d/log.h>
#include <f3d/options.h>
#include <f3d/scene.h>
#include <f3d/window.h>
#define NOMINMAX
#include <windows.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <fstream>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "ufbx/ufbx.h"
using std::string, std::vector, std::wstring;
namespace fs = std::filesystem;
template <class T> using Com = Microsoft::WRL::ComPtr<T>;
constexpr int MAX_W = 3840, MAX_H = 2160;
#include "sky.h"

wstring W(const string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); wstring r(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), r.data(), n); return r; }
void Say(const string& s) { static std::mutex m; std::lock_guard l(m); string t = s + "\n"; DWORD n; WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), t.data(), (DWORD)t.size(), &n, nullptr); }
string Clean(string s) { for (char& c : s) if (c == '\t' || c == '\n' || c == '\r') c = ' '; return s; }

// ---------- pictures ----------
struct Pic { int w = 0, h = 0; vector<uint32_t> p; explicit operator bool() const { return w > 0; } };  // 0xAARRGGBB
IWICImagingFactory* Wic() { static Com<IWICImagingFactory> f = [] { Com<IWICImagingFactory> x; CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&x)); return x; }(); return f.Get(); }
Pic Decode(IWICBitmapDecoder* d, int cap) {
    Pic r;
    Com<IWICBitmapFrameDecode> f; Com<IWICFormatConverter> c; Com<IWICBitmapScaler> s;
    UINT w = 0, h = 0;
    if (!d || FAILED(d->GetFrame(0, &f)) || FAILED(f->GetSize(&w, &h)) || !w || !h || FAILED(Wic()->CreateFormatConverter(&c))) return r;
    Com<IWICBitmapSource> from = f;
    if (std::max(w, h) > (UINT)cap && SUCCEEDED(Wic()->CreateBitmapScaler(&s))) {
        double k = (double)cap / std::max(w, h);
        w = std::max(1u, (UINT)(w * k)); h = std::max(1u, (UINT)(h * k));
        if (SUCCEEDED(s->Initialize(f.Get(), w, h, WICBitmapInterpolationModeFant))) from = s;
    }
    if (FAILED(c->Initialize(from.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return r;
    if (FAILED(from->GetSize(&w, &h))) return r;
    r.p.resize((size_t)w * h);
    if (FAILED(c->CopyPixels(nullptr, w * 4, (UINT)(r.p.size() * 4), (BYTE*)r.p.data()))) return {};
    r.w = w; r.h = h;
    return r;
}
// Formats Windows can't read itself, such as TGA and EXR, come from whatever makes their thumbnails.
Pic FromThumb(const wstring& path, int px) {
    Pic r;
    Com<IShellItemImageFactory> f;
    HBITMAP b = nullptr;
    if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&f))) || FAILED(f->GetImage({ px, px }, SIIGBF_RESIZETOFIT | SIIGBF_THUMBNAILONLY, &b))) return r;
    BITMAP m{};
    GetObjectW(b, sizeof m, &m);
    BITMAPINFO bi{};
    bi.bmiHeader = { sizeof(BITMAPINFOHEADER), m.bmWidth, -m.bmHeight, 1, 32, BI_RGB };
    r.p.resize((size_t)m.bmWidth * m.bmHeight);
    HDC dc = CreateCompatibleDC(nullptr);
    if (GetDIBits(dc, b, 0, m.bmHeight, r.p.data(), &bi, DIB_RGB_COLORS)) { r.w = m.bmWidth; r.h = m.bmHeight; }
    DeleteDC(dc);
    DeleteObject(b);
    if (std::none_of(r.p.begin(), r.p.end(), [](uint32_t c) { return c >> 24; })) for (auto& c : r.p) c |= 0xFF000000;
    else for (auto& c : r.p) if (uint32_t a = c >> 24; a && a < 255) { auto k = [&](int s) { return std::min(255u, (c >> s & 255) * 255 / a) << s; }; c = a << 24 | k(16) | k(8) | k(0); }
    return r;
}
// A plain TGA, with or without run lengths: common beside game models, and Windows only makes small thumbnails of them, if any.
Pic ReadTga(const wstring& path, int cap) {
    Pic r;
    std::ifstream f(fs::path(path), std::ios::binary);
    vector<uint8_t> b((std::istreambuf_iterator<char>(f)), {});
    if (b.size() < 18) return r;
    int kind = b[2], w = b[12] | b[13] << 8, h = b[14] | b[15] << 8, n = b[16] / 8;
    if (b[1] || (kind != 2 && kind != 3 && kind != 10 && kind != 11) || (n != 1 && n != 3 && n != 4) || !w || !h) return r;
    size_t at = 18 + b[0], i = 0, all = (size_t)w * h;
    int step = std::max(1, (std::max(w, h) + cap - 1) / cap);
    r.w = w / step; r.h = h / step;
    if (!r.w || !r.h) return {};
    r.p.assign((size_t)r.w * r.h, 0);
    vector<uint32_t> sum((size_t)r.w * r.h * 4);
    bool top = b[17] & 32;
    auto px = [&](size_t a) { uint32_t g = b[a]; return n == 1 ? 0xFF000000 | g << 16 | g << 8 | g : (n == 4 ? (uint32_t)b[a + 3] << 24 : 0xFF000000) | b[a + 2] << 16 | b[a + 1] << 8 | b[a]; };
    auto put = [&](uint32_t c) { int x = (int)(i % w) / step, y = (int)(i / w); if (!top) y = h - 1 - y; y /= step; if (x < r.w && y < r.h) { auto* s = &sum[((size_t)y * r.w + x) * 4]; for (int k = 0; k < 4; k++) s[k] += c >> (k * 8) & 255; } i++; };
    if (kind < 9) { if (b.size() < at + all * n) return {}; for (; i < all; at += n) put(px(at)); }
    else while (i < all && at < b.size()) {
        int c = (b[at] & 127) + 1;
        bool run = b[at++] & 128;
        if (at + (size_t)n * (run ? 1 : c) > b.size()) return {};
        for (int k = 0; k < c && i < all; k++) { put(px(at)); if (!run) at += n; }
        if (run) at += n;
    }
    for (size_t k = 0; k < r.p.size(); k++) for (int c = 0; c < 4; c++) r.p[k] |= (sum[k * 4 + c] / (step * step)) << (c * 8);
    return r;
}
Pic Load(const string& path, int cap) {
    if (path.empty()) return {};
    wstring p = W(path);
    Com<IWICBitmapDecoder> d;
    if (SUCCEEDED(Wic()->CreateDecoderFromFilename(p.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &d))) if (Pic r = Decode(d.Get(), cap)) return r;
    if (p.size() > 4 && !_wcsicmp(p.c_str() + p.size() - 4, L".tga")) if (Pic r = ReadTga(p, cap)) return r;
    return FromThumb(p, std::min(cap, 1024));
}
Pic Load(const void* data, size_t n, int cap) {
    Com<IWICStream> s; Com<IWICBitmapDecoder> d;
    if (!n || FAILED(Wic()->CreateStream(&s)) || FAILED(s->InitializeFromMemory((BYTE*)data, (DWORD)n)) || FAILED(Wic()->CreateDecoderFromStream(s.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &d))) return {};
    return Decode(d.Get(), cap);
}
vector<uint8_t> Encode(const Pic& p, bool alpha) {
    vector<uint8_t> r;
    Com<IStream> s; Com<IWICBitmapEncoder> e; Com<IWICBitmapFrameEncode> f; Com<IPropertyBag2> o; Com<IWICBitmap> b; Com<IWICFormatConverter> c;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &s)) || FAILED(Wic()->CreateEncoder(alpha ? GUID_ContainerFormatPng : GUID_ContainerFormatJpeg, nullptr, &e)) || FAILED(e->Initialize(s.Get(), WICBitmapEncoderNoCache)) || FAILED(e->CreateNewFrame(&f, &o))) return r;
    if (!alpha) { PROPBAG2 k{}; k.pstrName = (LPOLESTR)L"ImageQuality"; VARIANT v; VariantInit(&v); v.vt = VT_R4; v.fltVal = .95f; o->Write(1, &k, &v); }
    WICPixelFormatGUID pf = alpha ? GUID_WICPixelFormat32bppBGRA : GUID_WICPixelFormat24bppBGR;
    if (FAILED(f->Initialize(o.Get())) || FAILED(f->SetSize(p.w, p.h)) || FAILED(f->SetPixelFormat(&pf)) || FAILED(Wic()->CreateBitmapFromMemory(p.w, p.h, GUID_WICPixelFormat32bppBGRA, p.w * 4, (UINT)(p.p.size() * 4), (BYTE*)p.p.data(), &b)) || FAILED(Wic()->CreateFormatConverter(&c)) ||
        FAILED(c->Initialize(b.Get(), pf, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) || FAILED(f->WriteSource(c.Get(), nullptr)) || FAILED(f->Commit()) || FAILED(e->Commit())) return r;
    HGLOBAL g;
    STATSTG st{};
    s->Stat(&st, STATFLAG_NONAME);
    if (SUCCEEDED(GetHGlobalFromStream(s.Get(), &g))) { auto* a = (uint8_t*)GlobalLock(g); r.assign(a, a + st.cbSize.QuadPart); GlobalUnlock(g); }
    return r;
}
// The color of a place given in parts of the whole, for joining pictures of different sizes.
uint32_t At(const Pic& p, int x, int y, int w, int h) { return p.p[(size_t)((long long)y * p.h / h) * p.w + (size_t)((long long)x * p.w / w)]; }

// ---------- materials ----------
enum Role { COLOR, NORMAL, ROUGH, METAL, DARK, GLOW, SEE, ROLES };
constexpr const char* kRoles[ROLES] = { "color", "normal", "rough", "metal", "dark", "glow", "see" };
struct MapOf { string path; const void* data = nullptr; size_t size = 0; int channel = 0; bool invert = false; explicit operator bool() const { return !path.empty() || size; } };
struct Material {
    string name;
    std::array<MapOf, ROLES> maps;
    float color[3]{ .8f, .8f, .8f }, rough = .55f, metal = 0, glow[3]{};
};
struct Images { vector<uint8_t> color, normal, orm, glow; bool alpha = false, dark = false; };
Images Prepare(const Material& m, int cap) {
    Images r;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    auto load = [&](int k) { auto& x = m.maps[k]; return x.path.empty() ? Load(x.data, x.size, cap) : Load(x.path, cap); };
    auto part = [&](const Pic& p, int k, int x, int y, int w, int h) { uint32_t v = At(p, x, y, w, h) >> (16 - 8 * m.maps[k].channel) & 255; return m.maps[k].invert ? 255 - v : v; };
    Pic c = load(COLOR), see = load(SEE);
    if (c) {
        size_t clear = 0, solid = 0;
        for (uint32_t x : c.p) { clear += x >> 24 < 16; solid += x >> 24 > 239; }
        // Games keep other things in there as well, so the color's own see-through part only counts when it looks like a cut-out.
        r.alpha = clear > c.p.size() / 30 && solid > c.p.size() / 30 && clear + solid > c.p.size() * 8 / 10;
        if (see) { for (int y = 0; y < c.h; y++) for (int x = 0; x < c.w; x++) { auto& v = c.p[(size_t)y * c.w + x]; v = (v & 0xFFFFFF) | part(see, SEE, x, y, c.w, c.h) << 24; } r.alpha = std::any_of(c.p.begin(), c.p.end(), [](uint32_t x) { return x >> 24 < 128; }) && std::any_of(c.p.begin(), c.p.end(), [](uint32_t x) { return x >> 24 >= 128; }); }
        if (!r.alpha) for (auto& x : c.p) x |= 0xFF000000;
        r.color = Encode(c, r.alpha);
    }
    if (Pic n = load(NORMAL)) {
        size_t blue = 0;
        for (auto& x : n.p) blue += (x & 255) > 100;
        for (auto& x : n.p) {
            int a = x >> 16 & 255, b = x >> 8 & 255;
            if (m.maps[NORMAL].invert) b = 255 - b;
            int z = x & 255;
            if (blue < n.p.size() / 2) { double u = a / 127.5 - 1, v = b / 127.5 - 1; z = (int)(127.5 + 127.5 * std::sqrt(std::max(0., 1 - u * u - v * v))); }  // only two of the three parts are kept
            x = 0xFF000000 | a << 16 | b << 8 | z;
        }
        r.normal = Encode(n, false);
    }
    Pic ro = load(ROUGH), me = load(METAL), da = load(DARK);
    if (ro || me || da) {
        Pic o;
        for (auto* p : { &ro, &me, &da }) if (p->w > o.w) { o.w = p->w; o.h = p->h; }
        o.p.resize((size_t)o.w * o.h);
        uint32_t plain = (uint32_t)(m.rough * 255), none = (uint32_t)(m.metal * 255);
        for (int y = 0; y < o.h; y++) for (int x = 0; x < o.w; x++) o.p[(size_t)y * o.w + x] = 0xFF000000 | (da ? part(da, DARK, x, y, o.w, o.h) : 255) << 16 | (ro ? part(ro, ROUGH, x, y, o.w, o.h) : plain) << 8 | (me ? part(me, METAL, x, y, o.w, o.h) : none);
        r.orm = Encode(o, false);
        r.dark = (bool)da;
    }
    if (Pic g = load(GLOW)) { for (auto& x : g.p) x |= 0xFF000000; r.glow = Encode(g, false); }
    CoUninitialize();
    return r;
}

// ---------- the model as glTF ----------
struct Vert { float p[3], n[3], u[2]; };
struct Part { int material = 0; vector<Vert> v; vector<uint32_t> i; vector<std::array<float, 4>> t; };
void Tangents(Part& a) {
    vector<std::array<double, 6>> s(a.v.size());
    for (size_t k = 0; k + 2 < a.i.size(); k += 3) {
        const Vert &x = a.v[a.i[k]], &y = a.v[a.i[k + 1]], &z = a.v[a.i[k + 2]];
        double u1 = y.u[0] - x.u[0], u2 = z.u[0] - x.u[0], v1 = y.u[1] - x.u[1], v2 = z.u[1] - x.u[1], d = u1 * v2 - u2 * v1;
        if (std::abs(d) < 1e-14) continue;
        for (int c = 0; c < 3; c++) {
            double e1 = y.p[c] - x.p[c], e2 = z.p[c] - x.p[c], t = (e1 * v2 - e2 * v1) / d, b = (e2 * u1 - e1 * u2) / d;
            for (int j = 0; j < 3; j++) { s[a.i[k + j]][c] += t; s[a.i[k + j]][c + 3] += b; }
        }
    }
    a.t.resize(a.v.size());
    for (size_t k = 0; k < a.v.size(); k++) {
        auto& n = a.v[k].n;
        auto& q = s[k];
        double d = n[0] * q[0] + n[1] * q[1] + n[2] * q[2], t[3]{ q[0] - n[0] * d, q[1] - n[1] * d, q[2] - n[2] * d }, l = std::sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
        if (l < 1e-12) { double ax = std::abs(n[0]) < .9 ? 1 : 0; t[0] = ax - n[0] * ax * n[0]; t[1] = (1 - ax) - n[1] * (ax * n[0] + (1 - ax) * n[1]); t[2] = -n[2] * (ax * n[0] + (1 - ax) * n[1]); if (ax) { t[1] = -n[1] * n[0]; t[2] = -n[2] * n[0]; } else t[0] = -n[0] * n[1]; l = std::sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]); }
        if (l < 1e-12) { t[0] = l = 1; t[1] = t[2] = 0; }
        for (double& c : t) c /= l;
        // glTF looks at v from the top down, so the third axis is the other way around.
        double h = (n[1] * t[2] - n[2] * t[1]) * q[3] + (n[2] * t[0] - n[0] * t[2]) * q[4] + (n[0] * t[1] - n[1] * t[0]) * q[5];
        a.t[k] = { (float)t[0], (float)t[1], (float)t[2], h > 0 ? -1.f : 1.f };
    }
}
string Num(double x) { char b[40]; snprintf(b, sizeof b, "%.7g", std::isfinite(x) ? x : 0); return b; }
bool WriteGlb(const fs::path& to, vector<Part>& parts, const vector<Material>& mats, bool textures) {
    vector<Images> im(mats.size());
    // Materials with the same maps share them: some models have a hundred, all with the same few pictures.
    vector<size_t> as(mats.size());
    std::map<string, size_t> first;
    for (size_t k = 0; k < mats.size(); k++) {
        string key = Num(mats[k].rough) + " " + Num(mats[k].metal);
        for (auto& m : mats[k].maps) key += "\t" + m.path + "\t" + std::to_string((uintptr_t)m.data) + "\t" + std::to_string(m.channel) + (m.invert ? "-" : "");
        as[k] = first.emplace(key, k).first->second;
    }
    if (textures) {
        vector<bool> used(mats.size());
        for (auto& p : parts) if (p.material < (int)mats.size()) used[as[p.material]] = true;
        int many = (int)std::count(used.begin(), used.end(), true), cap = many <= 4 ? 2048 : many <= 16 ? 1024 : 512;
        vector<std::future<void>> jobs;
        std::atomic<size_t> next = 0;
        for (unsigned k = 0; k < std::clamp(std::thread::hardware_concurrency() / 2, 1u, 6u); k++) jobs.push_back(std::async(std::launch::async, [&] { for (size_t m; (m = next++) < mats.size();) if (used[m]) im[m] = Prepare(mats[m], cap); }));
        for (auto& j : jobs) j.get();
    }
    string views, access, images, tex, matsJ, prims;
    vector<std::pair<const void*, size_t>> blobs;
    size_t at = 0;
    int nv = 0, na = 0, ni = 0;
    auto view = [&](const void* d, size_t n, int target) { views += (nv ? "," : "") + string("{\"buffer\":0,\"byteOffset\":") + std::to_string(at) + ",\"byteLength\":" + std::to_string(n) + (target ? ",\"target\":" + std::to_string(target) : "") + "}"; blobs.push_back({ d, n }); at += (n + 3) & ~(size_t)3; return nv++; };
    auto image = [&](const vector<uint8_t>& d, bool png) { int v = view(d.data(), d.size(), 0); images += (ni ? "," : "") + string("{\"mimeType\":\"image/") + (png ? "png" : "jpeg") + "\",\"bufferView\":" + std::to_string(v) + "}"; tex += (ni ? "," : "") + string("{\"sampler\":0,\"source\":") + std::to_string(ni) + "}"; return ni++; };
    vector<std::array<int, 4>> at4(mats.size(), { -1, -1, -1, -1 });  // where the pictures of each went
    for (size_t k = 0; k < mats.size(); k++) {
        const Material& m = mats[k];
        Images& x = im[as[k]];
        auto picture = [&](int n, const vector<uint8_t>& d, bool png) { int& i = at4[as[k]][n]; if (i < 0) i = image(d, png); return i; };
        string pbr, more;
        if (!x.color.empty()) pbr = "\"baseColorTexture\":{\"index\":" + std::to_string(picture(0, x.color, x.alpha)) + "}";
        else pbr = "\"baseColorFactor\":[" + Num(m.color[0]) + "," + Num(m.color[1]) + "," + Num(m.color[2]) + ",1]";
        if (!x.orm.empty()) { int o = picture(1, x.orm, false); pbr += ",\"metallicFactor\":1,\"roughnessFactor\":1,\"metallicRoughnessTexture\":{\"index\":" + std::to_string(o) + "}"; if (x.dark) more += ",\"occlusionTexture\":{\"index\":" + std::to_string(o) + "}"; }
        else pbr += ",\"metallicFactor\":" + Num(m.metal) + ",\"roughnessFactor\":" + Num(m.rough);
        if (!x.normal.empty()) more += ",\"normalTexture\":{\"index\":" + std::to_string(picture(2, x.normal, false)) + "}";
        if (!x.glow.empty()) more += ",\"emissiveFactor\":[1,1,1],\"emissiveTexture\":{\"index\":" + std::to_string(picture(3, x.glow, false)) + "}";
        else if (m.glow[0] + m.glow[1] + m.glow[2] > 0) more += ",\"emissiveFactor\":[" + Num(m.glow[0]) + "," + Num(m.glow[1]) + "," + Num(m.glow[2]) + "]";
        if (x.alpha) more += ",\"alphaMode\":\"MASK\",\"alphaCutoff\":0.4";
        matsJ += (k ? "," : "") + string("{\"doubleSided\":true,\"pbrMetallicRoughness\":{") + pbr + "}" + more + "}";
    }
    auto accessor = [&](int v, size_t off, int type, size_t n, const char* kind, const string& more = "") { access += (na ? "," : "") + string("{\"bufferView\":") + std::to_string(v) + ",\"byteOffset\":" + std::to_string(off) + ",\"componentType\":" + std::to_string(type) + ",\"count\":" + std::to_string(n) + ",\"type\":\"" + kind + "\"" + more + "}"; return na++; };
    for (auto& p : parts) {
        if (p.i.empty()) continue;
        bool bumps = p.material < (int)im.size() && !im[as[p.material]].normal.empty();
        if (bumps) Tangents(p);
        float lo[3]{ 1e30f, 1e30f, 1e30f }, hi[3]{ -1e30f, -1e30f, -1e30f };
        for (auto& v : p.v) for (int c = 0; c < 3; c++) { lo[c] = std::min(lo[c], v.p[c]); hi[c] = std::max(hi[c], v.p[c]); }
        int v = view(p.v.data(), p.v.size() * sizeof(Vert), 34962);
        views.insert(views.size() - 1, ",\"byteStride\":" + std::to_string(sizeof(Vert)));
        string box = ",\"min\":[" + Num(lo[0]) + "," + Num(lo[1]) + "," + Num(lo[2]) + "],\"max\":[" + Num(hi[0]) + "," + Num(hi[1]) + "," + Num(hi[2]) + "]";
        string a = "\"POSITION\":" + std::to_string(accessor(v, 0, 5126, p.v.size(), "VEC3", box));
        a += ",\"NORMAL\":" + std::to_string(accessor(v, 12, 5126, p.v.size(), "VEC3"));
        a += ",\"TEXCOORD_0\":" + std::to_string(accessor(v, 24, 5126, p.v.size(), "VEC2"));
        if (bumps) a += ",\"TANGENT\":" + std::to_string(accessor(view(p.t.data(), p.t.size() * 16, 34962), 0, 5126, p.t.size(), "VEC4"));
        int i = accessor(view(p.i.data(), p.i.size() * 4, 34963), 0, 5125, p.i.size(), "SCALAR");
        prims += (prims.empty() ? "" : ",") + string("{\"attributes\":{") + a + "},\"indices\":" + std::to_string(i) + (mats.empty() ? "" : ",\"material\":" + std::to_string(p.material)) + "}";
    }
    if (prims.empty() || at > 0xF0000000) return false;
    string j = "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"mesh\":0}],\"meshes\":[{\"primitives\":[" + prims + "]}]" + (mats.empty() ? "" : ",\"materials\":[" + matsJ + "]") +
        (ni ? ",\"samplers\":[{\"wrapS\":10497,\"wrapT\":10497,\"magFilter\":9729,\"minFilter\":9987}],\"images\":[" + images + "],\"textures\":[" + tex + "]" : "") + ",\"accessors\":[" + access + "],\"bufferViews\":[" + views + "],\"buffers\":[{\"byteLength\":" + std::to_string(at) + "}]}";
    while (j.size() % 4) j += ' ';
    std::ofstream f(to, std::ios::binary);
    auto word = [&](uint32_t x) { f.write((char*)&x, 4); };
    word(0x46546C67); word(2); word((uint32_t)(12 + 8 + j.size() + 8 + at)); word((uint32_t)j.size()); word(0x4E4F534A); f << j; word((uint32_t)at); word(0x004E4942);
    for (auto& b : blobs) { f.write((const char*)b.first, b.second); f.write("\0\0\0", (4 - b.second % 4) % 4); }
    return (bool)f.flush();
}

// ---------- reading ----------
struct Model {
    string path;
    ufbx_scene* scene = nullptr;
    vector<Material> mats;
    ~Model() { if (scene) ufbx_free_scene(scene); }
};
string Str(ufbx_string s) { return { s.data, s.length }; }
bool IsFile(const string& p) { std::error_code e; return !p.empty() && fs::is_regular_file(fs::path(W(p)), e); }
// Where a texture the model names is: in the file itself, at its place, or beside the model.
MapOf Find(const ufbx_texture* t, const string& dir) {
    MapOf m;
    if (!t) return m;
    if (t->content.size) { m.data = t->content.data; m.size = t->content.size; return m; }
    for (string p : { Str(t->filename), Str(t->absolute_filename), Str(t->relative_filename) }) {
        std::replace(p.begin(), p.end(), '\\', '/');
        string leaf = p.substr(p.rfind('/') + 1);
        for (const string& q : { p, dir + "/" + p, dir + "/" + leaf }) if (!leaf.empty() && IsFile(q)) { m.path = q; return m; }
    }
    return m;
}
std::unique_ptr<Model> Read(const string& path) {
    auto m = std::make_unique<Model>();
    m->path = path;
    string x = path.substr(std::min(path.size(), path.rfind('.')));
    for (char& c : x) c = (char)tolower(c);
    if (x != ".fbx" && x != ".obj") return m;
    ufbx_load_opts o{};
    o.target_axes = ufbx_axes_right_handed_y_up; o.target_unit_meters = 1; o.space_conversion = UFBX_SPACE_CONVERSION_MODIFY_GEOMETRY;
    o.generate_missing_normals = o.load_external_files = o.ignore_missing_external_files = o.obj_search_mtl_by_filename = true;
    ufbx_error e;
    m->scene = ufbx_load_file_len(path.data(), path.size(), &o, &e);
    if (!m->scene) return m;
    string dir = path.substr(0, path.find_last_of("\\/"));
    for (ufbx_material* k : m->scene->materials) {
        Material a;
        a.name = Str(k->name);
        auto& p = k->pbr;
        auto& f = k->fbx;
        auto pick = [&](Role r, std::initializer_list<const ufbx_material_map*> from) { for (auto* x : from) if (x->texture && !a.maps[r]) a.maps[r] = Find(x->texture, dir); };
        pick(COLOR, { &p.base_color, &f.diffuse_color }); pick(NORMAL, { &p.normal_map, &f.normal_map, &f.bump }); pick(ROUGH, { &p.roughness }); pick(METAL, { &p.metalness }); pick(DARK, { &p.ambient_occlusion }); pick(GLOW, { &p.emission_color, &f.emission_color }); pick(SEE, { &p.opacity, &f.transparency_color });
        auto& c = p.base_color.has_value ? p.base_color : f.diffuse_color;
        if (c.has_value) { double s = p.base_factor.has_value ? p.base_factor.value_real : 1; a.color[0] = (float)std::clamp(c.value_vec3.x * s, 0., 1.); a.color[1] = (float)std::clamp(c.value_vec3.y * s, 0., 1.); a.color[2] = (float)std::clamp(c.value_vec3.z * s, 0., 1.); }
        if (p.roughness.has_value) a.rough = (float)std::clamp(p.roughness.value_real, .05, 1.);
        if (p.metalness.has_value) a.metal = (float)std::clamp(p.metalness.value_real, 0., 1.);
        if (p.emission_color.has_value) { double s = p.emission_factor.has_value ? p.emission_factor.value_real : 1; a.glow[0] = (float)std::clamp(p.emission_color.value_vec3.x * s, 0., 1.); a.glow[1] = (float)std::clamp(p.emission_color.value_vec3.y * s, 0., 1.); a.glow[2] = (float)std::clamp(p.emission_color.value_vec3.z * s, 0., 1.); }
        // The same picture for its height and its color: old programs did that, and it is no normal map.
        if (a.maps[NORMAL].path == a.maps[COLOR].path && !a.maps[NORMAL].size) a.maps[NORMAL] = {};
        m->mats.push_back(a);
    }
    if (m->mats.empty()) m->mats.push_back({});
    return m;
}
vector<Part> Build(const Model& m, size_t& triangles) {
    vector<Part> parts;
    int none = m.scene->materials.count ? (int)m.mats.size() : 0;
    for (ufbx_node* n : m.scene->nodes) {
        ufbx_mesh* g = n->mesh;
        if (!g || !n->visible || !g->num_triangles) continue;
        ufbx_matrix normals = ufbx_matrix_for_normals(&n->geometry_to_world);
        bool mirrored = ufbx_matrix_determinant(&n->geometry_to_world) < 0;
        vector<uint32_t> tri(g->max_face_triangles * 3);
        for (ufbx_mesh_part& part : g->material_parts) {
            if (!part.num_triangles) continue;
            Part a;
            a.material = none;
            auto& list = n->materials.count ? n->materials : g->materials;
            if (part.index < list.count && list[part.index]) a.material = (int)list[part.index]->typed_id;
            a.v.reserve(part.num_triangles * 3);
            for (uint32_t fi : part.face_indices) {
                uint32_t c = ufbx_triangulate_face(tri.data(), tri.size(), g, g->faces[fi]) * 3;
                for (uint32_t k = 0; k < c; k++) {
                    uint32_t at = tri[mirrored ? k / 3 * 3 + 2 - k % 3 : k];
                    ufbx_vec3 p = ufbx_transform_position(&n->geometry_to_world, ufbx_get_vertex_vec3(&g->vertex_position, at)), q = g->vertex_normal.exists ? ufbx_vec3_normalize(ufbx_transform_direction(&normals, ufbx_get_vertex_vec3(&g->vertex_normal, at))) : ufbx_vec3{ 0, 1, 0 };
                    ufbx_vec2 u = g->vertex_uv.exists ? ufbx_get_vertex_vec2(&g->vertex_uv, at) : ufbx_vec2{};
                    a.v.push_back({ { (float)p.x, (float)p.y, (float)p.z }, { (float)q.x, (float)q.y, (float)q.z }, { (float)u.x, (float)(1 - u.y) } });
                }
            }
            a.i.resize(a.v.size());
            ufbx_vertex_stream s{ a.v.data(), a.v.size(), sizeof(Vert) };
            size_t many = ufbx_generate_indices(&s, 1, a.i.data(), a.i.size(), nullptr, nullptr);
            if (!many) continue;
            a.v.resize(many);
            triangles += a.i.size() / 3;
            parts.push_back(std::move(a));
        }
    }
    return parts;
}
Part Ball(float at = 0, float size = 1, int material = 0) {
    Part a;
    constexpr int N = 96, M = 192;
    a.material = material;
    for (int i = 0; i <= N; i++) for (int j = 0; j <= M; j++) {
        float s = 3.14159265f * i / N, t = 6.2831853f * j / M, x = std::sin(s) * std::sin(t), y = std::cos(s), z = std::sin(s) * std::cos(t);
        a.v.push_back({ { x * size + at, y * size, z * size }, { x, y, z }, { 2.f * j / M + .5f, 1.f * i / N } });
    }
    for (uint32_t i = 0; i < N; i++) for (uint32_t j = 0; j < M; j++) { uint32_t p = i * (M + 1) + j, q = p + M + 1; for (uint32_t k : { p, q, p + 1, p + 1, q, q + 1 }) a.i.push_back(k); }
    return a;
}
Part Sheet(float n, float tall) {  // the maps side by side; tall: the height of one for its width
    Part a;
    for (int k = 0; k < 4; k++) { float x = (float)(k & 1), y = (float)(k >> 1); a.v.push_back({ { x * 2 - 1, (1 - y * 2) * tall, 0 }, { 0, 0, 1 }, { x * n, y * n } }); }
    a.i = { 0, 2, 1, 1, 2, 3 };
    return a;
}
string Number(size_t n) { string s = std::to_string(n); for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert(i, ","); return s; }

// ---------- the program ----------
std::mutex mx;
std::condition_variable cv;
std::deque<string> lines;
bool ended = false;
fs::path temp;  // the model on its way to F3D
[[noreturn]] void End() { std::error_code e; fs::remove(temp, e); TerminateProcess(GetCurrentProcess(), 0); throw 0; }  // F3D can take a while to tidy up
void Listen() {
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    string rest;
    char b[4096];
    for (DWORD n; ReadFile(in, b, sizeof b, &n, nullptr) && n;) {
        rest.append(b, n);
        std::lock_guard l(mx);
        for (size_t at; (at = rest.find('\n')) != string::npos; rest.erase(0, at + 1)) { string s = rest.substr(0, at); if (!s.empty() && s.back() == '\r') s.pop_back(); lines.push_back(s); }
        cv.notify_all();
    }
    { std::lock_guard l(mx); ended = true; }
    cv.notify_all();
    Sleep(1000);
    End();  // in the middle of a big model
}
vector<string> Split(const string& s) { vector<string> r; for (size_t a = 0;;) { size_t b = s.find('\t', a); r.push_back(s.substr(a, b - a)); if (b == string::npos) return r; a = b + 1; } }

int wmain(int argc, wchar_t** argv) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    uint32_t* shared = nullptr;
    if (argc > 1) if (HANDLE h = OpenFileMappingW(FILE_MAP_WRITE, FALSE, argv[1])) shared = (uint32_t*)MapViewOfFile(h, FILE_MAP_WRITE, 0, 0, 0);
    std::thread(Listen).detach();
    try {
        f3d::log::setVerboseLevel(f3d::log::VerboseLevel::QUIET);
        f3d::engine::autoloadPlugins();
        for (auto p : { "assimp", "alembic", "draco", "occt", "usd", "vdb" }) try { f3d::engine::loadPlugin(p); } catch (const std::exception&) {}
        TidySkies();
        _wputenv_s(L"LOCALAPPDATA", Skies().c_str());  // where F3D keeps what it works out for each HDRI
        f3d::engine e = f3d::engine::create(true);
        auto& o = e.getOptions();
        auto& cam = e.getWindow().getCamera();
        o.render.effect.antialiasing.enable = o.render.hdri.ambient = o.render.effect.translucency_support = true;
        o.render.light.intensity = 0;  // all light is from the HDRI, or turning it would show little
        o.render.background.blur.enable = true;
        o.render.background.blur.coc = 8;
        o.render.hdri.file = Studio();
        o.ui.loader_progress = false;
        e.getWindow().setSize(800, 600);
        temp = fs::temp_directory_path() / (L"tandem-view-" + std::to_wstring(GetCurrentProcessId()) + L".glb");
        std::unique_ptr<Model> model;
        bool drawn = false, dirty = false, taken = true, textures = true, loaded = false;
        string kind;
        f3d::camera_state_t home;
        vector<f3d::point3_t> spots;  // some of the model's points, to make it fill the view
        int up = 1;  // the axis that points up
        bool moved = false;  // by hand; until then it keeps filling the view when that changes size
        auto fit = [&] {
            cam.setState(home);
            if (spots.empty()) return;
            auto p = cam.getPosition(), f = cam.getFocalPoint();
            auto u = cam.getViewUp();
            using D3 = std::array<double, 3>;
            auto unit = [](D3 v) { double l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); for (double& c : v) c /= l > 0 ? l : 1; return v; };
            auto cross = [](D3 a, D3 b) { return D3{ a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] }; };
            D3 z = unit({ f[0] - p[0], f[1] - p[1], f[2] - p[2] }), x = unit(cross(z, { u[0], u[1], u[2] })), y = cross(x, z);
            double ty = std::tan(cam.getViewAngle() * .5 / 57.29578), tx = ty * e.getWindow().getWidth() / e.getWindow().getHeight();
            // Each side of the view is a plane through the camera; the nearest place where every point is inside all four:
            double l = -1e300, r = -1e300, b = -1e300, t = -1e300;
            for (auto& s : spots) {
                double q[3]{ s[0] - f[0], s[1] - f[1], s[2] - f[2] }, a = q[0] * x[0] + q[1] * x[1] + q[2] * x[2], c = q[0] * y[0] + q[1] * y[1] + q[2] * y[2], d = q[0] * z[0] + q[1] * z[1] + q[2] * z[2];
                r = std::max(r, a - d * tx); l = std::max(l, -a - d * tx); t = std::max(t, c - d * ty); b = std::max(b, -c - d * ty);
            }
            double cx = (r - l) / 2, cy = (t - b) / 2, away = std::max((r + l) / 2 / tx, (t + b) / 2 / ty) * 1.08;
            if (!(away > 0) || !std::isfinite(away)) return;
            for (int i = 0; i < 3; i++) { f[i] += x[i] * cx + y[i] * cy; p[i] = f[i] - z[i] * away; }
            cam.setFocalPoint(f).setPosition(p);
        };
        double turn = 0, turned = 0;  // the lighting around the model in degrees: as wanted, and as F3D has it
        fs::path moves = temp;
        moves.replace_extension(".log");
        // F3D turns its HDRI only for the mouse, so this plays it a recording of one: Shift and the right button, where 200 degrees are the width of the view.
        auto light = [&] {
            int wide = std::max(1, e.getWindow().getWidth()), n = (int)std::lround(std::remainder(turn - turned, 360.) * wide / 200);
            if (!n) return;
            { std::ofstream f(moves); f << "# StreamVersion 1.1\nRightButtonPressEvent 0 0 1 0 0 0\nMouseMoveEvent " << n << " 0 1 0 0 0\nRightButtonReleaseEvent " << n << " 0 1 0 0 0\n"; }
            e.getInteractor().playInteraction(moves, 1);
            std::error_code c;
            fs::remove(moves, c);
            turned += n * 200. / wide;
        };
        auto show = [&](const string& what, bool keep) {
            kind = what;
            loaded = false;
            size_t triangles = 0, maps = 0;
            f3d::camera_state_t was;
            if (keep) cam.getState(was);
            e.getScene().clear();
            bool made = false;
            spots.clear();
            if (what != "show" || (model && model->scene)) {
                vector<Part> parts;
                vector<Material> mats = model ? model->mats : vector<Material>(1);
                if (what == "light") {  // one shows what is around it, the other what light it gives
                    mats.assign(2, Material());
                    mats[0].rough = .04f; mats[0].metal = 1; mats[1].rough = .9f;
                    for (float& c : mats[0].color) c = .95f;
                    parts.push_back(Ball(-1.08f)); parts.push_back(Ball(1.08f, 1, 1));
                } else if (what == "ball") parts.push_back(Ball()); else if (what == "sheet") { Pic p; for (auto& x : mats[0].maps) if (!p) p = Load(x.path, 64); parts.push_back(Sheet(3, p ? (float)p.h / p.w : 1)); } else parts = Build(*model, triangles);
                size_t all = 0, n = 0;
                for (auto& a : parts) all += a.v.size();
                for (auto& a : parts) for (auto& v : a.v) if (n++ % (all / 20000 + 1) == 0) spots.push_back({ v.p[0], v.p[1], v.p[2] });
                mats.push_back({});  // for parts without one
                for (auto& m : mats) maps += std::any_of(m.maps.begin(), m.maps.end(), [](auto& x) { return (bool)x; });
                made = WriteGlb(temp, parts, mats, textures);
                if (made) e.getScene().add(temp);
                std::error_code c;
                fs::remove(temp, c);
            }
            up = 1;
            if (!made && model && what == "show") {  // these kinds are made with z pointing up
                string x = model->path.substr(std::min(model->path.size(), model->path.rfind('.')));
                for (char& c : x) c = (char)tolower(c);
                for (auto z : { ".stl", ".3ds", ".off", ".3mf", ".step", ".stp", ".iges", ".igs" }) if (x == z) up = 2;
            }
            o.scene.up_direction = up == 2 ? f3d::direction_t(0, 0, 1) : f3d::direction_t(0, 1, 0);
            if (!made && model && what == "show") e.getScene().add(fs::path(W(model->path)));  // F3D reads it by itself
            if (!made) spots.clear();
            if (keep) cam.setState(was);
            else {
                cam.resetToBounds(.9);
                if (what == "show") { cam.azimuth(28).elevation(14); cam.resetToBounds(.95); }
                cam.getState(home);
                moved = false;
                fit();
            }
            if (made && what == "show") Say("info\t" + Number(triangles) + (triangles == 1 ? " triangle" : " triangles") + "\t" + std::to_string(model->mats.size()) + "\t" + std::to_string(maps));
            turned = 0;
            loaded = drawn = dirty = true;
        };
        for (;;) {
            std::deque<string> now;
            {
                std::unique_lock l(mx);
                cv.wait(l, [&] { return ended || !lines.empty() || (dirty && taken); });
                if (ended) break;
                now.swap(lines);
            }
            double dx[3]{}, dy[3]{}, wheel = 0;
            for (size_t k = 0; k < now.size(); k++) {
                auto a = Split(now[k]);
                auto num = [&](size_t i) { return i < a.size() ? atof(a[i].c_str()) : 0; };
                const string& c = a[0];
                try {
                    if (c == "size") { e.getWindow().setSize(std::clamp((int)num(1), 16, MAX_W), std::clamp((int)num(2), 16, MAX_H)); if (loaded && !moved) fit(); dirty = drawn; }
                    else if (c == "drag") { int b = std::clamp((int)num(1), 0, 2); dx[b] += num(2); dy[b] += num(3); }
                    else if (c == "wheel") wheel += num(1);
                    else if (c == "next") taken = true;
                    else if (c == "background") { o.render.background.color = f3d::color_t(num(1) / 255, num(2) / 255, num(3) / 255); dirty = drawn; }
                    else if (c == "reset" && a.size() > 1) { turn = 0; Say("turn\t0"); dirty = drawn; }
                    else if (c == "reset" && loaded) { moved = false; fit(); dirty = true; }
                    else if (c == "set" && a.size() > 2) { if (a[1] == "hdri") { o.render.hdri.file = a[2].empty() ? Studio() : Leveled(W(a[2])); dirty = drawn; } if (a[1] == "sky") { o.render.background.skybox = num(2) != 0; dirty = drawn; } if (a[1] == "turn") { turn = num(2); dirty = drawn; } if (a[1] == "edges") { o.render.show_edges = num(2) != 0; dirty = drawn; } if (a[1] == "textures") { textures = num(2) != 0; if (loaded) show(kind, true); } }
                    else if (c == "read" && a.size() > 1) {
                        if (std::any_of(now.begin() + k + 1, now.end(), [](auto& s) { return !s.rfind("read\t", 0); })) continue;  // another one is wanted already
                        model = nullptr;
                        model = a[1].empty() ? std::make_unique<Model>() : Read(a[1]);
                        if (a[1].empty()) model->mats.resize(1);
                        for (size_t i = 0; i < model->mats.size(); i++) {
                            string s = "material\t" + std::to_string(i) + "\t" + Clean(model->mats[i].name);
                            for (int r = 0; r < ROLES; r++) if (auto& m = model->mats[i].maps[r]) s += string("\t") + kRoles[r] + "\t" + Clean(m.path);
                            // Also the names it has for pictures that aren't there: they tell which ones to look for.
                            if (model->scene && i < model->scene->materials.count) for (auto& t : model->scene->materials[i]->textures) if (t.texture) s += "\tname\t" + Clean(Str(t.texture->relative_filename.length ? t.texture->relative_filename : t.texture->filename));
                            Say(s);
                        }
                        Say("ready\t" + Clean(a[1]));
                    } else if (c == "map" && a.size() > 5 && model && (size_t)num(1) < model->mats.size()) {
                        for (int r = 0; r < ROLES; r++) if (a[2] == kRoles[r]) model->mats[(size_t)num(1)].maps[r] = { a[3], nullptr, 0, std::clamp((int)num(4), 0, 2), num(5) != 0 };
                    } else if (c == "show" || c == "ball" || c == "sheet" || c == "light") show(c, false);
                    else if (c == "save" && a.size() > 3) { auto& w = e.getWindow(); int ow = w.getWidth(), oh = w.getHeight(); w.setSize((int)num(2), (int)num(3)); light(); w.renderToImage(true).save(fs::path(W(a[1]))); w.setSize(ow, oh); Say("saved\t" + a[1]); }
                } catch (const std::exception& x) { loaded = drawn = false; Say("failed\t" + Clean(x.what())); }
            }
            if (!loaded) continue;
            if (dx[0] || dy[0] || dx[1] || dy[1] || wheel) {
                double tall = std::max(1, e.getWindow().getHeight());
                if (dx[0]) cam.azimuth(-dx[0] / tall * 270);
                if (dy[0]) {  // stops short of straight up and down, where it would flip over
                    auto p = cam.getPosition(), f = cam.getFocalPoint();
                    double d[3]{ p[0] - f[0], p[1] - f[1], p[2] - f[2] }, high = std::asin(std::clamp(d[up] / std::max(1e-9, std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2])), -1., 1.)) * 57.29578;
                    cam.elevation(std::clamp(high + dy[0] / tall * 200, -88., 88.) - high);
                    cam.setViewUp({ 0., up == 1 ? 1. : 0., up == 2 ? 1. : 0. });
                }
                if (dx[1] || dy[1]) {
                    auto p = cam.getPosition(), f = cam.getFocalPoint();
                    double away = std::sqrt(std::pow(p[0] - f[0], 2) + std::pow(p[1] - f[1], 2) + std::pow(p[2] - f[2], 2)), k = 2 * away * std::tan(cam.getViewAngle() * .5 / 57.29578) / tall;
                    cam.pan(-dx[1] * k, dy[1] * k);
                }
                if (wheel) cam.dolly(std::pow(1.15, wheel));
                dirty = moved = true;
            }
            if (dx[2]) { turn = std::remainder(turn - dx[2] / std::max(1, e.getWindow().getHeight()) * 200, 360.); Say("turn\t" + std::to_string(turn)); dirty = true; }  // highlights go with the mouse
            if (!dirty || !taken || !shared) continue;
            light();
            f3d::image im = e.getWindow().renderToImage();
            int w = im.getWidth(), h = im.getHeight(), n = im.getChannelCount();
            auto* s = (const uint8_t*)im.getContent();
            for (int y = 0; y < h; y++) { auto* q = s + (size_t)(h - 1 - y) * w * n; auto* t = shared + (size_t)y * w; for (int x = 0; x < w; x++, q += n) t[x] = 0xFF000000 | q[0] << 16 | q[1] << 8 | q[2]; }
            dirty = taken = false;
            Say("frame\t" + std::to_string(w) + "\t" + std::to_string(h));
        }
    } catch (const std::exception& x) { Say("failed\t" + Clean(x.what())); }
    End();
}
