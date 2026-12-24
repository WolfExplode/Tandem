// A picture for a material: its maps on a ball in studio light. The maps are read as the small thumbnails Windows makes of them,
// so big textures cost little the second time. Included by main.cpp.
#pragma once
#include <cmath>

struct V3 { float x = 0, y = 0, z = 0; };
inline V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline V3 operator*(V3 a, V3 b) { return { a.x * b.x, a.y * b.y, a.z * b.z }; }
inline V3 operator*(V3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
inline float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 Unit(V3 a) { float n = std::sqrt(Dot(a, a)); return n > 1e-6f ? a * (1 / n) : V3{ 0, 0, 1 }; }
inline float Ramp(float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.f, 1.f); return x * x * (3 - 2 * x); }

struct Texels {
    int w = 0, h = 0;
    vector<uint32_t> p;  // top row first
    double clear = 0;    // how much of it is see-through
    explicit operator bool() const { return w > 1 && h > 1; }
    V3 at(float u, float v) const {  // repeats; each part 0 to 1
        u = (u - std::floor(u)) * w - .5f; v = (v - std::floor(v)) * h - .5f;
        int x = (int)std::floor(u), y = (int)std::floor(v);
        float fx = u - x, fy = v - y;
        auto px = [&](int a, int b) { uint32_t c = p[(size_t)((b % h + h) % h) * w + (a % w + w) % w]; return V3{ (c >> 16 & 255) / 255.f, (c >> 8 & 255) / 255.f, (c & 255) / 255.f }; };
        return (px(x, y) * (1 - fx) + px(x + 1, y) * fx) * (1 - fy) + (px(x, y + 1) * (1 - fx) + px(x + 1, y + 1) * fx) * fy;
    }
};
inline Texels ReadTexels(const wstring& path, int px) {
    Texels t;
    if (path.empty()) return t;
    Thumb b = LoadThumb(path, px, SIIGBF_RESIZETOFIT | SIIGBF_THUMBNAILONLY);
    if (!b.bmp) return t;
    t.p.resize((size_t)b.w * b.h);
    BITMAPINFO bi{};
    bi.bmiHeader = { sizeof(BITMAPINFOHEADER), b.w, -b.h, 1, 32, BI_RGB };
    HDC dc = CreateCompatibleDC(nullptr);
    if (GetDIBits(dc, b.bmp, 0, b.h, t.p.data(), &bi, DIB_RGB_COLORS)) { t.w = b.w; t.h = b.h; }
    DeleteDC(dc);
    DeleteObject(b.bmp);
    size_t clear = 0;
    for (auto& c : t.p) if (uint32_t a = c >> 24; a < 255) {  // colors come multiplied by how solid they are
        clear += a < 128;
        if (a) { auto k = [&](int s) { return std::min(255u, (c >> s & 255) * 255 / a) << s; }; c = a << 24 | k(16) | k(8) | k(0); }
    }
    t.clear = t.p.empty() ? 0 : (double)clear / t.p.size();
    return t;
}
// Whether a texture is made to repeat. One unwrapped from a model, or a sheet of parts, would only be a jumble on a ball: its opposite
// edges don't meet, or much of it is the one color around the parts.
inline bool Repeats(const Texels& t) {
    if (t.clear > .08) return false;
    if (std::max(t.w, t.h) > 4 * std::min(t.w, t.h)) return false;
    auto gap = [&](int x0, int y0, int x1, int y1) { uint32_t a = t.p[(size_t)y0 * t.w + x0], b = t.p[(size_t)y1 * t.w + x1]; int n = 0; for (int s : { 0, 8, 16 }) n += std::abs((int)(a >> s & 255) - (int)(b >> s & 255)); return n; };
    double seam = 0, in = 0, seam2 = 0, in2 = 0;
    for (int y = 0; y < t.h; y++) { seam += gap(0, y, t.w - 1, y); for (int k = 1; k < 8; k++) in += gap(t.w * k / 8, y, t.w * k / 8 - 1, y) / 7.; }
    for (int x = 0; x < t.w; x++) { seam2 += gap(x, 0, x, t.h - 1); for (int k = 1; k < 8; k++) in2 += gap(x, t.h * k / 8, x, t.h * k / 8 - 1) / 7.; }
    if (seam / t.h > 2.2 * in / t.h + 14 || seam2 / t.w > 2.2 * in2 / t.w + 14) return false;
    std::unordered_map<uint32_t, int> edge;
    for (int x = 0; x < t.w; x++) edge[t.p[x] & 0xF8F8F8]++, edge[t.p[(size_t)(t.h - 1) * t.w + x] & 0xF8F8F8]++;
    for (int y = 0; y < t.h; y++) edge[t.p[(size_t)y * t.w] & 0xF8F8F8]++, edge[t.p[(size_t)y * t.w + t.w - 1] & 0xF8F8F8]++;
    auto most = std::max_element(edge.begin(), edge.end(), [](auto& a, auto& b) { return a.second < b.second; });
    size_t same = std::count_if(t.p.begin(), t.p.end(), [&](uint32_t c) { return (c & 0xF8F8F8) == most->first; });
    return !(most->second > (t.w + t.h) && same > t.p.size() / 6 && same < t.p.size() * 97 / 100);  // a plain color all over is fine
}
// The room the ball stands in: a gray one with a large soft light at the upper left and a dimmer one at the right.
inline float Studio(V3 d, float rough) {
    static const V3 a = Unit({ -.55f, .62f, .56f }), b = Unit({ .85f, .15f, .35f });
    float w = .05f + rough * rough * .9f, e = .10f + .42f * Ramp(-.5f - rough, .8f + rough, d.y);
    auto lamp = [&](V3 at, float size, float power) { return power * Ramp(1 - size - w, 1 - size + w * .3f, Dot(d, at)) / (1 + 5 * rough * rough); };
    return e + lamp(a, .10f, 2.6f) + lamp(b, .05f, .9f);
}
struct BallMaps { wstring color, normal, rough, metal, dark; int roughAt = 0, metalAt = 0, darkAt = 0; bool gloss = false, directX = false; };  // At: the channel, 0 to 2 for red, green and blue. dark: ambient occlusion
inline Thumb LoadBall(const BallMaps& m, int px) {
    int res = std::clamp(px, 96, 512);
    Texels color = ReadTexels(m.color, res);
    if (!m.color.empty() && (!color || !Repeats(color))) return {};
    Texels normal = ReadTexels(m.normal, res);
    if (!color && (!normal || !Repeats(normal))) return {};
    Texels rough = ReadTexels(m.rough, res), metal = m.metal == m.rough ? Texels{} : ReadTexels(m.metal, res), dark = m.dark == m.rough ? Texels{} : ReadTexels(m.dark, res);
    const Texels &metals = m.metal == m.rough ? rough : metal, &darks = m.dark == m.rough ? rough : dark, &size = color ? color : normal;
    float tall = (float)size.h / size.w;
    uint32_t* to = nullptr;
    Thumb t{ Canvas(px, px, &to), px, px };
    if (!t.bmp) return {};
    static const vector<float> line = [] { vector<float> v(1025); for (int i = 0; i <= 1024; i++) v[i] = std::pow(i / 1024.f, 2.2f); return v; }();
    auto part = [](V3 c, int i) { return i == 0 ? c.x : i == 1 ? c.y : c.z; };
    auto lin = [&](float x) { return line[(int)(std::clamp(x, 0.f, 1.f) * 1024)]; };
    auto film = [](float x) { x *= .92f; x = x * (2.51f * x + .03f) / (x * (2.43f * x + .59f) + .14f); return std::pow(std::clamp(x, 0.f, 1.f), 1 / 2.2f); };
    static const V3 key = Unit({ -.5f, .65f, .62f });
    const V3 half = Unit(key + V3{ 0, 0, 1 });
    float R = px * .47f, mid = px * .5f;
    for (int y = 0; y < px; y++) for (int x = 0; x < px; x++) {
        V3 sum;
        int in = 0;
        for (int s = 0; s < 4; s++) {
            float nx = (x + .25f + (s & 1) * .5f - mid) / R, ny = (mid - y - .25f - (s >> 1) * .5f) / R, rr = nx * nx + ny * ny;
            if (rr >= 1) continue;
            in++;
            V3 N{ nx, ny, std::sqrt(1 - rr) };
            float r = std::sqrt(rr), k = r > 1e-4f ? std::asin(r) / r / 3.14159f : 1 / 3.14159f;  // the texture runs once across the ball, evenly from its middle
            float u = .5f + nx * k, v = .5f - ny * k / tall;
            V3 T = Unit(V3{ 1, 0, 0 } + N * -nx), B = Unit(V3{ N.y * T.z - N.z * T.y, N.z * T.x - N.x * T.z, N.x * T.y - N.y * T.x }), n = N;
            if (normal) { V3 c = normal.at(u, v); float a = c.x * 2 - 1, b = (c.y * 2 - 1) * (m.directX ? -1 : 1); n = Unit(T * a + B * b + N * std::max(.15f, std::sqrt(std::max(0.f, 1 - a * a - b * b)))); }  // some keep only two of the parts
            V3 c = color ? color.at(u, v) : V3{ .62f, .62f, .62f };
            c = { lin(c.x), lin(c.y), lin(c.z) };
            float ro = rough ? part(rough.at(u, v), m.roughAt) : .55f, me = metals ? part(metals.at(u, v), m.metalAt) : 0, ao = darks ? part(darks.at(u, v), m.darkAt) : 1;
            if (rough && m.gloss) ro = 1 - ro;
            ro = std::clamp(ro, .05f, 1.f);
            float nv = std::max(.02f, n.z), nl = std::max(0.f, Dot(n, key)), nh = std::max(0.f, Dot(n, half)), a2 = ro * ro * ro * ro, d = nh * nh * (a2 - 1) + 1;
            V3 F0 = V3{ .04f, .04f, .04f } * (1 - me) + c * me;
            float shine = std::min(6.f, a2 / (3.14159f * d * d) / (4 * std::max(.1f, nv * .5f + nl * .5f))) * nl * .8f;
            float g = ro * -1.f + 1, g2 = std::min(g * g, std::exp2(-9.28f * nv)) * g + ro * -.0275f + .0425f, A = -1.04f * g2 + ro * -.572f + 1.04f, E = 1.04f * g2 + ro * .022f - .04f;  // how much of the room it mirrors at this angle (Karis)
            V3 mirror = Unit(n * (2 * n.z) + V3{ 0, 0, -1 });
            float room = Studio(mirror, ro) * (.4f + .6f * ao), soft = (.34f + .3f * n.y) * ao + nl * 1.75f;
            sum = sum + c * ((1 - me) * soft) + F0 * (shine + room * A) + V3{ 1, 1, 1 } * (room * std::max(0.f, E));
        }
        if (!in) continue;
        sum = sum * (1.f / in);
        uint32_t a = in * 255 / 4;
        auto put = [&](float f, int s) { return (uint32_t)(film(f) * a + .5f) << s; };
        to[(size_t)y * px + x] = a << 24 | put(sum.x, 16) | put(sum.y, 8) | put(sum.z, 0);
    }
    return t;
}
// Nothing to see in it: one color throughout.
inline bool Blank(const Thumb& t) {
    vector<uint32_t> p((size_t)std::max(0, t.w) * std::max(0, t.h));
    BITMAPINFO bi{};
    bi.bmiHeader = { sizeof(BITMAPINFOHEADER), t.w, -t.h, 1, 32, BI_RGB };
    HDC dc = CreateCompatibleDC(nullptr);
    bool ok = !p.empty() && GetDIBits(dc, t.bmp, 0, t.h, p.data(), &bi, DIB_RGB_COLORS);
    DeleteDC(dc);
    return ok && std::all_of(p.begin(), p.end(), [&](uint32_t c) { return c == p[0]; });
}
