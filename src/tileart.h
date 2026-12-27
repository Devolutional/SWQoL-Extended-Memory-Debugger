// Pictures of the map tiles, painted from the shapes the game itself uses for its map (rom\data\tiles\*_map_geometry.bin).
#pragma once
#include <d3d11.h>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <unordered_map>
#include "mem.h"

class TileArt {
public:
    enum { LO = 64, HI = 512 };
    struct Pic { ID3D11ShaderResourceView *lo = nullptr, *hi = nullptr; bool asked = false, askedHi = false, missing = false; u32 used = 0; };

    bool anyFound = false;

    void start() { if (!th.joinable()) th = std::thread([this] { run(); }); }
    void stop() {
        { std::lock_guard<std::mutex> g(mu); quit = true; jobs.clear(); }
        cv.notify_all();
        if (th.joinable()) th.join();
        clear();
    }
    void setFolder(const std::string& f) {
        std::lock_guard<std::mutex> g(mu);
        if (f == folder) return;
        folder = f; jobs.clear(); done.clear(); epoch++; anyFound = false;
        clear();
    }
    void frame(ID3D11Device* dev) {
        ++now;
        std::vector<Job> d;
        { std::lock_guard<std::mutex> g(mu); for (int i = 0; i < 24 && !done.empty(); ++i) { d.push_back(std::move(done.front())); done.pop_front(); } }
        for (auto& j : d) {
            if (j.epoch != epoch) continue;
            Pic& p = pics[j.name];
            anyFound |= !j.px.empty();
            if (j.px.empty()) { p.missing = true; continue; }
            D3D11_TEXTURE2D_DESC td{};
            td.Width = td.Height = j.size; td.MipLevels = td.ArraySize = 1; td.Format = DXGI_FORMAT_R8G8B8A8_UNORM; td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_IMMUTABLE; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            D3D11_SUBRESOURCE_DATA sd{j.px.data(), (UINT)j.size * 4, 0};
            ID3D11Texture2D* t = nullptr;
            ID3D11ShaderResourceView* v = nullptr;
            if (SUCCEEDED(dev->CreateTexture2D(&td, &sd, &t))) { dev->CreateShaderResourceView(t, nullptr, &v); t->Release(); }
            auto*& slot = j.size == LO ? p.lo : p.hi;
            if (slot) slot->Release();
            slot = v;
        }
        // Keep at most 80 sharp pictures.
        std::vector<Pic*> h;
        for (auto& p : pics) if (p.second.hi) h.push_back(&p.second);
        if (h.size() > 80) {
            std::sort(h.begin(), h.end(), [](Pic* a, Pic* b) { return a->used < b->used; });
            for (size_t i = 0; i + 80 < h.size() && h[i]->used + 2 < now; ++i) { h[i]->hi->Release(); h[i]->hi = nullptr; h[i]->askedHi = false; }
        }
    }
    const Pic& get(const std::string& name, bool sharp) {
        Pic& p = pics[name];
        p.used = now;
        if (!p.asked) { p.asked = true; push(name, LO); }
        if (sharp && !p.askedHi && !p.missing) { p.askedHi = true; push(name, HI); }
        return p;
    }

private:
    struct Job { std::string name; int size; int epoch; std::vector<u32> px; };
    std::mutex mu;
    std::condition_variable cv;
    std::deque<Job> jobs, done;
    std::thread th;
    std::string folder;
    std::unordered_map<std::string, Pic> pics;
    int epoch = 0;
    u32 now = 0;
    bool quit = false;

    void clear() { for (auto& p : pics) { if (p.second.lo) p.second.lo->Release(); if (p.second.hi) p.second.hi->Release(); } pics.clear(); }
    void push(const std::string& n, int size) {
        { std::lock_guard<std::mutex> g(mu); if (size == HI) jobs.push_front({n, size, epoch, {}}); else jobs.push_back({n, size, epoch, {}}); }
        cv.notify_one();
    }
    void run() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        for (;;) {
            Job j; std::string dir;
            {
                std::unique_lock<std::mutex> l(mu);
                cv.wait(l, [&] { return quit || !jobs.empty(); });
                if (quit) return;
                j = std::move(jobs.front()); jobs.pop_front(); dir = folder;
            }
            paint(dir + "\\rom\\data\\tiles\\" + j.name + "_map_geometry.bin", j.size, j.px);
            std::lock_guard<std::mutex> g(mu);
            done.push_back(std::move(j));
        }
    }
    struct P2 { float x, y; };
    static bool load(const std::string& path, std::vector<u8>& d) {
        std::wstring w(path.size() + 1, 0);
        w.resize(MultiByteToWideChar(CP_UTF8, 0, path.c_str(), (int)path.size(), &w[0], (int)w.size()));
        FILE* f = _wfopen(w.c_str(), L"rb");
        if (!f) return false;
        fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
        d.resize(n > 0 && n < (64 << 20) ? n : 0);
        size_t got = fread(d.data(), 1, d.size(), f);
        fclose(f);
        d.resize(got);
        return !d.empty();
    }
    static void tri(std::vector<u32>& px, int N, P2 a, P2 b, P2 c, u32 col) {
        float y0 = std::max(0.f, ceilf(std::min({a.y, b.y, c.y}) - .5f)), y1 = std::min(N - 1.f, floorf(std::max({a.y, b.y, c.y}) - .5f));
        for (int y = (int)y0; y <= (int)y1; ++y) {
            float yc = y + .5f, lo = 1e9f, hi = -1e9f;
            auto edge = [&](P2 p, P2 q) {
                if ((p.y <= yc) == (q.y <= yc)) return;
                float x = p.x + (q.x - p.x) * (yc - p.y) / (q.y - p.y);
                lo = std::min(lo, x); hi = std::max(hi, x);
            };
            edge(a, b); edge(b, c); edge(c, a);
            int x0 = std::max(0, (int)ceilf(lo - .5f)), x1 = std::min(N - 1, (int)ceilf(hi - .5f) - 1);
            for (int x = x0; x <= x1; ++x) px[(size_t)y * N + x] = col;
        }
    }
    static void paint(const std::string& path, int size, std::vector<u32>& out) {
        std::vector<u8> d;
        if (!load(path, d)) return;
        const int K = size == LO ? 4 : 2, N = size * K;
        // land, grass, sand, snow, ice, rock, gravel, then four steps of shallow water. The first colors are the game's own map colors.
        static const u32 col[11] = {0xFFC6D0D0, 0xFF75B8A4, 0xFF8DD0E3, 0xFFF4F0EC, 0xFFF2ECE0, 0xFF9A9C9E, 0xFFAAB0B4, 0xFFD1B953, 0xFFB8A242, 0xFFA08A35, 0xFF87762D};
        std::vector<P2> v[11];
        std::vector<uint16_t> t[11];
        size_t o = 0;
        auto u16 = [&](size_t a) { uint16_t x = 0; if (a + 2 <= d.size()) memcpy(&x, &d[a], 2); return x; };
        for (int k = 0; k < 11; ++k) {
            size_t n = u16(o); o += 2;
            if (o + n * 12 + 2 > d.size()) return;
            for (size_t i = 0; i < n; ++i) { float p[3]; memcpy(p, &d[o + i * 12], 12); v[k].push_back({(p[0] + 500) * N / 1000.f, (500 - p[2]) * N / 1000.f}); }
            o += n * 12;
            size_t m = u16(o); o += 2;
            if (o + m * 2 > d.size()) return;
            t[k].resize(m); if (m) memcpy(t[k].data(), &d[o], m * 2);
            o += m * 2;
        }
        std::vector<u32> px((size_t)N * N, 0);
        for (int k : {10, 9, 8, 7, 0, 1, 2, 3, 4, 5, 6})
            for (size_t i = 0; i + 2 < t[k].size(); i += 3) {
                auto a = t[k][i], b = t[k][i + 1], c = t[k][i + 2];
                if (a < v[k].size() && b < v[k].size() && c < v[k].size()) tri(px, N, v[k][a], v[k][b], v[k][c], col[k]);
            }
        if (size == HI)  // height lines: strips of four corners each
            while (o + 2 <= d.size()) {
                size_t n = u16(o); o += 2;
                if (o + n * 20 > d.size()) break;
                for (size_t i = 0; i + 3 < n; i += 4) {
                    P2 q[4]; bool ok = true;
                    for (int j = 0; j < 4; ++j) {
                        float p[3]; memcpy(p, &d[o + (i + j) * 20], 12);
                        ok &= fabsf(p[0]) < 600 && fabsf(p[2]) < 600;
                        q[j] = {(p[0] + 500) * N / 1000.f, (500 - p[2]) * N / 1000.f};
                    }
                    if (!ok) continue;
                    P2 a{(q[0].x + q[1].x) / 2, (q[0].y + q[1].y) / 2}, b{(q[2].x + q[3].x) / 2, (q[2].y + q[3].y) / 2};
                    float l = std::max(fabsf(b.x - a.x), fabsf(b.y - a.y));
                    if (l > N / 6.f) continue;
                    for (int s = 0, e = (int)l + 1; s <= e; ++s) {
                        int x = (int)(a.x + (b.x - a.x) * s / e), y = (int)(a.y + (b.y - a.y) * s / e);
                        for (int f = 0; f < 2; ++f) if (x + f >= 0 && x + f < N && y >= 0 && y < N) {
                            u32& c = px[(size_t)y * N + x + f];
                            if (c >> 24 == 0xFF) { u32 r = c & 255, g = c >> 8 & 255, bl = c >> 16 & 255; c = 0xFE000000 | bl * 70 / 100 << 16 | g * 70 / 100 << 8 | r * 70 / 100; }
                        }
                    }
                }
                o += n * 20;
            }
        out.resize((size_t)size * size);
        for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) {
            u32 r = 0, g = 0, b = 0, a = 0;
            for (int j = 0; j < K; ++j) for (int i = 0; i < K; ++i) { u32 c = px[(size_t)(y * K + j) * N + x * K + i]; if (c >> 24) { a++; r += c & 255; g += c >> 8 & 255; b += c >> 16 & 255; } }
            out[(size_t)y * size + x] = a ? (a * 255 / (K * K)) << 24 | b / a << 16 | g / a << 8 | r / a : 0;
        }
    }
};
