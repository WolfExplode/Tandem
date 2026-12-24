// HDRIs for the light in the 3D view: the one it starts with, and copies of the others that are all about as bright. They are kept in TEMP. Included by view3d.cpp.
#pragma once
struct Sky { int w = 0, h = 0; vector<float> p; };  // rows from the top, three numbers per pixel
const fs::path& Skies() { static fs::path p = fs::temp_directory_path() / L"tandem-skies"; return p; }
void TidySkies() {  // the ones used last stay; those of F3D are 25 MB each, and quick to make
    for (int k : { 0, 1 }) {
        fs::path dir = k ? Skies() / L"f3d" : Skies();
        vector<std::pair<fs::file_time_type, fs::path>> all;
        std::error_code c;
        for (auto& x : fs::directory_iterator(dir, c)) if (x.path().filename() != L"f3d" && x.path().extension() != L".vti") all.push_back({ x.last_write_time(c), x.path() });
        std::sort(all.rbegin(), all.rend());
        for (size_t i = k ? 5 : 60; i < all.size(); i++) fs::remove_all(all[i].second, c);
    }
}
// Brings a sky to the brightness where white, turned to the light, is just white. A sun is thousands of times as bright as the rest, and F3D's
// simple way of lighting makes colored shadows of that, so it is dimmed until it gives no more than its share.
void Level(Sky& s) {
    constexpr int W = 64, H = 32;
    auto bright = [](const float* q) { return q[0] * .2126f + q[1] * .7152f + q[2] * .0722f; };
    vector<float> all((size_t)s.w * s.h);
    float cap = 0, best = 0, mean = 0;
    for (size_t i = 0; i < all.size(); i++) cap = std::max(cap, all[i] = bright(&s.p[i * 3]));
    if (!(cap > 0)) return;
    for (int tries = 0;; tries++, cap *= .7f) {
        vector<double> tiny(W * H);
        for (int y = 0; y < s.h; y++) for (int x = 0; x < s.w; x++) tiny[(size_t)(y * H / s.h) * W + x * W / s.w] += std::min(cap, all[(size_t)y * s.w + x]);
        double sum = 0, most = 0, part = (double)W * H / ((double)s.w * s.h), each = 2 * 3.14159265 / W * 3.14159265 / H;
        for (int a = -1; a <= 1; a++) for (int b = -1; b <= 1; b++) for (int c = -1; c <= 1; c++) if (a || b || c) {
            double got = 0, len = std::sqrt(a * a + b * b + c * c);
            for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
                double t = 3.14159265 * (y + .5) / H, f = 2 * 3.14159265 * (x + .5) / W, z = (a * std::sin(t) * std::cos(f) + b * std::cos(t) + c * std::sin(t) * std::sin(f)) / len;
                if (z > 0) got += tiny[(size_t)y * W + x] * part * z * std::sin(t) * each / 3.14159265;
            }
            most = std::max(most, got);
            sum += got / 26;
        }
        best = (float)most; mean = (float)sum;
        if (most < 2.6 * sum || tries > 50) break;
    }
    if (!(best > 0)) return;
    float k = 1.05f / best;
    for (size_t i = 0; i < all.size(); i++) { float m = all[i] > cap ? k * cap / all[i] : k; for (int j = 0; j < 3; j++) s.p[i * 3 + j] *= m; }
}
bool WriteSky(const fs::path& to, const Sky& s) {
    std::error_code c;
    fs::create_directories(to.parent_path(), c);
    fs::path part = to;
    part += L"." + std::to_wstring(GetCurrentProcessId());  // two views may be at it
    {
        std::ofstream f(part, std::ios::binary);
        f << "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y " << s.h << " +X " << s.w << "\n";
        string row;
        for (int y = 0; y < s.h; y++) {
            vector<uint8_t> line((size_t)s.w * 4);
            for (int x = 0; x < s.w; x++) {
                const float* q = &s.p[((size_t)y * s.w + x) * 3];
                float top = std::max({ q[0], q[1], q[2] });
                int e = 0;
                if (top < 1e-32f) continue;
                float k = std::frexp(top, &e) * 256 / top;
                for (int i = 0; i < 3; i++) line[(size_t)i * s.w + x] = (uint8_t)std::clamp(q[i] * k, 0.f, 255.f);
                line[(size_t)3 * s.w + x] = (uint8_t)(e + 128);
            }
            row.assign({ 2, 2, (char)(s.w >> 8), (char)(s.w & 255) });
            for (size_t i = 0; i < line.size();) { size_t n = std::min({ (size_t)128, line.size() - i, s.w - i % s.w }); row += (char)n; row.append((char*)&line[i], n); i += n; }
            f.write(row.data(), row.size());
        }
        if (!f) { f.close(); fs::remove(part, c); return false; }
    }
    fs::rename(part, to, c);
    if (c) fs::remove(part, c);
    return fs::exists(to, c);
}
// Also makes large ones smaller: at 16K one takes 1.6 GB, and lights no better. Kinds it can't read are left as they are.
fs::path Leveled(const fs::path& from) {
    constexpr int WIDE = 2048;
    std::ifstream f(from, std::ios::binary);
    string l;
    if (!std::getline(f, l) || l.rfind("#?", 0)) return from;
    while (std::getline(f, l) && !l.empty() && l != "\r") {}
    int w = 0, h = 0;
    if (!std::getline(f, l) || sscanf_s(l.c_str(), "-Y %d +X %d", &h, &w) != 2 || w < 8 || w > 32767 || h < 16 || h > 32767) return from;
    std::error_code c;
    auto key = std::hash<wstring>()(from.wstring() + L"|" + std::to_wstring(fs::file_size(from, c)) + L"|" + std::to_wstring(fs::last_write_time(from, c).time_since_epoch().count()));
    fs::path to = Skies() / (std::to_wstring(key) + L".hdr");
    if (fs::exists(to, c)) { fs::last_write_time(to, fs::file_time_type::clock::now(), c); return to; }
    const int k = std::max(1, w / WIDE);
    Sky s{ w / k, h / k };
    s.p.resize((size_t)s.w * s.h * 3);
    vector<char> buf(1 << 20);
    size_t at = 0, have = 0;
    bool bad = false;
    auto next = [&]() -> uint8_t { if (at == have) { f.read(buf.data(), buf.size()); have = (size_t)f.gcount(); at = 0; if (!have) { bad = true; return 0; } } return (uint8_t)buf[at++]; };
    vector<uint8_t> line((size_t)w * 4);
    for (int y = 0; y < s.h * k; y++) {
        int a = next(), b = next(), n = next() << 8;
        n |= next();
        if (a != 2 || b != 2 || n != w) {
            if (bad || (a == 1 && b == 1 && n >> 8 == 1)) return from;  // an old way of packing
            uint8_t first[4]{ (uint8_t)a, (uint8_t)b, (uint8_t)(n >> 8), (uint8_t)n };
            for (int x = 0; x < w; x++) for (int i = 0; i < 4; i++) line[(size_t)i * w + x] = x ? next() : first[i];
            if (bad) return from;
        } else for (int i = 0; i < 4; i++) for (int x = 0; x < w;) {
            int run = next();
            bool same = run > 128;
            if (same) run -= 128;
            if (!run || bad || x + run > w) return from;
            uint8_t v = same ? next() : 0;
            for (int j = 0; j < run; j++) line[(size_t)i * w + x++] = same ? v : next();
        }
        for (int x = 0; x < s.w * k; x++) if (int e = line[(size_t)3 * w + x]) {
            float m = std::ldexp(1.f / (k * k), e - 136), *q = &s.p[((size_t)(y / k) * s.w + x / k) * 3];
            for (int i = 0; i < 3; i++) q[i] += line[(size_t)i * w + x] * m;
        }
    }
    Level(s);
    return WriteSky(to, s) ? to : from;
}
// A studio: a big soft light high at one side, a narrow one behind the other, a weak one across and one overhead, in a gray room.
fs::path Studio() {
    fs::path to = Skies() / L"studio.hdr";
    std::error_code c;
    if (fs::exists(to, c)) return to;
    Sky s{ 1024, 512 };
    s.p.resize((size_t)s.w * s.h * 3);
    struct Lamp { float az, el, w, h, power, r, g, b; };  // degrees
    constexpr Lamp lamps[]{ { -48, 38, 44, 36, 9, 1, .97f, .93f }, { 128, 22, 14, 74, 9, .93f, .97f, 1 }, { 62, 12, 40, 50, 1.3f, .95f, .98f, 1 }, { -150, 30, 30, 40, 2, 1, 1, 1 } };
    auto soft = [](float d, float half) { float t = std::clamp((half + 2.5f - d) / 5, 0.f, 1.f); return t * t * (3 - 2 * t); };
    for (int y = 0; y < s.h; y++) for (int x = 0; x < s.w; x++) {
        float az = (x + .5f) / s.w * 360 - 180, el = 90 - (y + .5f) / s.h * 180, *q = &s.p[((size_t)y * s.w + x) * 3];
        float room = el > 0 ? .26f + .22f * el / 90 : .26f - .13f * std::min(1.f, -el / 35), top = soft(90 - el, 24) * 3;
        q[0] = q[1] = q[2] = room + top;
        for (auto& l : lamps) { float d = std::fabs(std::remainder(az - l.az, 360.f)), k = soft(d, l.w / 2) * soft(std::fabs(el - l.el), l.h / 2) * l.power; q[0] += k * l.r; q[1] += k * l.g; q[2] += k * l.b; }
    }
    Level(s);
    return WriteSky(to, s) ? to : fs::path();
}
