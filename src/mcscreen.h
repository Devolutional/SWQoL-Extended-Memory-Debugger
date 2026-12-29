// A monitor: draws what scripts draw, pixel by pixel, for the preview in the microcontroller creator.
#pragma once
#include "mcsim.h"

namespace mc {
// Letters of 4 x 5 pixels, from space to ~. One hex digit for each row.
static const char* const kGlyphs[95] = {"00000", "44404", "AA000", "AEAEA", "7C73E", "91689", "4A4A5", "44000", "24442", "42224", "0A4A0", "04E40", "00048", "00E00", "00004", "12248", "6BD96", "4C44E", "E168F", "E161E", "99F11", "F8E1E", "68E96", "F1244", "69696", "69716", "04040", "04048", "24842", "0E0E0", "84248", "E1604",
    "69B87", "69F99", "E9E9E", "69896", "E999E", "F8E8F", "F8E88", "78B97", "99F99", "E444E", "71196", "9ACA9", "8888F", "9FF99", "9DFB9", "69996", "E9E88", "699B7", "E9EA9", "7861E", "E4444", "99996", "99966", "99FF9", "99699", "99644", "F248F", "64446", "84221", "62226", "4A000", "0000F",
    "84000", "079B5", "88E9E", "07887", "11797", "06BC6", "34E44", "79716", "88E99", "40444", "2022C", "8ACAA", "C4446", "0AF99", "0E999", "06996", "0E9E8", "07971", "0BC88", "07C3E", "4E443", "09997", "099A4", "099F6", "09669", "09716", "0F24F", "24C42", "44444", "84648", "005A0"};

struct Screen : Canvas {
    int w = 96, h = 64; std::vector<uint32_t> px; uint32_t c = 0xFFFFFFFF; float tint[8][4] = {{45, 82, 130, 255}, {70, 120, 160, 255}, {150, 150, 130, 255}, {110, 140, 90, 255}, {200, 190, 150, 255}, {235, 235, 240, 255}, {120, 115, 110, 255}, {135, 130, 125, 255}};
    std::function<int(double, double)> ground;   // what is at a place of the world: 0 deep, 1 shallow, 2 land, 3 grass, 4 sand, 5 snow, 6 rock
    void size(int a, int b) { w = std::max(1, a); h = std::max(1, b); px.assign((size_t)w * h, 0xFF000000); }
    void start() { std::fill(px.begin(), px.end(), 0xFF000000); c = 0xFFFFFFFF; }
    int width() override { return w; } int height() override { return h; }
    static uint32_t rgba(float r, float g, float b, float a) { auto q = [](float v) { return (uint32_t)std::max(0.f, std::min(255.f, v)); }; return q(r) | q(g) << 8 | q(b) << 16 | q(a) << 24; }
    void dot(int x, int y, uint32_t col) { if (x < 0 || y < 0 || x >= w || y >= h) return; uint32_t& d = px[(size_t)y * w + x]; const uint32_t a = col >> 24; if (a == 255) { d = col; return; } uint32_t r = 0; for (int s = 0; s < 24; s += 8) r |= (((col >> s & 255) * a + (d >> s & 255) * (255 - a)) / 255) << s; d = r | 0xFF000000; }
    static int at(float v) { return std::isfinite(v) ? (int)std::floor(std::max(-1e6f, std::min(1e6f, v))) : -1000000; }
    void color(float r, float g, float b, float a) override { c = rgba(r, g, b, a); } void clear() override { for (auto& p : px) { const uint32_t a = c >> 24; if (a == 255) p = c; else { uint32_t r = 0; for (int s = 0; s < 24; s += 8) r |= (((c >> s & 255) * a + (p >> s & 255) * (255 - a)) / 255) << s; p = r | 0xFF000000; } } }
    void path(float x0, float y0, float x1, float y1) {   // the last pixel is left out, as graphics cards do it
        if (!std::isfinite(x0 + y0 + x1 + y1)) return; const float dx = x1 - x0, dy = y1 - y0; const int n = (int)std::ceil(std::max(std::fabs(dx), std::fabs(dy))); if (n <= 0 || n > 200000) return; for (int i = 0; i < n; ++i) dot(at(x0 + dx * i / n + .001f), at(y0 + dy * i / n + .001f), c);
    }
    void line(float x0, float y0, float x1, float y1) override { path(x0, y0, x1, y1); }
    void rect(float x, float y, float a, float b, bool full) override {
        if (full) { const int x0 = at(x + .5f), y0 = at(y + .5f), x1 = at(x + a + .5f), y1 = at(y + b + .5f); for (int j = std::max(0, y0); j < std::min(h, y1); ++j) for (int i = std::max(0, x0); i < std::min(w, x1); ++i) dot(i, j, c); return; }
        path(x, y, x + a, y); path(x + a, y, x + a, y + b); path(x + a, y + b, x, y + b); path(x, y + b, x, y);
    }
    void tri(float x0, float y0, float x1, float y1, float x2, float y2, bool full) override {
        if (!full) { path(x0, y0, x1, y1); path(x1, y1, x2, y2); path(x2, y2, x0, y0); return; } if (!std::isfinite(x0 + y0 + x1 + y1 + x2 + y2)) return;
        const int a = std::max(0, at(std::min({x0, x1, x2}))), b = std::min(w - 1, at(std::max({x0, x1, x2}))), d = std::max(0, at(std::min({y0, y1, y2}))), e = std::min(h - 1, at(std::max({y0, y1, y2}))); auto side = [](float ax, float ay, float bx, float by, float px, float py) { return (bx - ax) * (py - ay) - (by - ay) * (px - ax); };
        for (int j = d; j <= e; ++j) for (int i = a; i <= b; ++i) { const float X = i + .5f, Y = j + .5f, p = side(x0, y0, x1, y1, X, Y), q = side(x1, y1, x2, y2, X, Y), r = side(x2, y2, x0, y0, X, Y); if ((p >= 0 && q >= 0 && r >= 0) || (p <= 0 && q <= 0 && r <= 0)) dot(i, j, c); }
    }
    void circle(float x, float y, float r, bool full) override {
        r = std::fabs(r); if (!std::isfinite(x + y + r) || r > 100000) return; if (full) { for (int j = std::max(0, at(y - r)); j <= std::min(h - 1, at(y + r)); ++j) for (int i = std::max(0, at(x - r)); i <= std::min(w - 1, at(x + r)); ++i) { const float a = i + .5f - x, b = j + .5f - y; if (a * a + b * b <= r * r) dot(i, j, c); } return; }
        const int n = std::max(8, std::min(720, int(r * 7))); int lx = INT32_MIN, ly = 0; for (int i = 0; i < n; ++i) { const float a = i * 6.2831853f / n; const int px_ = at(x + std::cos(a) * r), py = at(y + std::sin(a) * r); if (px_ != lx || py != ly) dot(px_, py, c); lx = px_; ly = py; }
    }
    void glyph(int x, int y, unsigned char k) { if (k < 32 || k > 126) return; const char* g = kGlyphs[k - 32]; for (int j = 0; j < 5; ++j) { const int row = g[j] <= '9' ? g[j] - '0' : g[j] - 'A' + 10; for (int i = 0; i < 4; ++i) if (row >> (3 - i) & 1) dot(x + i, y + j, c); } }
    void text(float x, float y, const std::string& s) override { int a = at(x), b = at(y); const int left = a; for (unsigned char k : s) { if (k == '\n') { a = left; b += 6; continue; } glyph(a, b, k); a += 5; } }
    void box(float x, float y, float a, float b, const std::string& s, int across, int down) override {
        const int most = std::max(1, int((a + 1) / 5)); std::vector<std::string> l(1); auto flush = [&](std::string word) { while (true) { std::string& q = l.back(); if (q.empty() || (int)(q.size() + 1 + word.size()) <= most) { q += (q.empty() ? "" : " ") + word; return; } l.emplace_back(); } };
        std::string word; for (char k : s + "\n") { if (k == ' ' || k == '\n') { if (!word.empty()) flush(word); word.clear(); if (k == '\n') l.emplace_back(); } else word += k; } l.pop_back();
        const float tall = l.size() * 6.f - 1; float yy = down < 0 ? y : down > 0 ? y + b - tall : y + (b - tall) / 2; for (auto& q : l) { const float wide = q.size() * 5.f - 1; text(across < 0 ? x : across > 0 ? x + a - wide : x + (a - wide) / 2, yy, q); yy += 6; }
    }
    void mapColor(int i, float r, float g, float b, float a) override { if (i >= 0 && i < 8) { tint[i][0] = r; tint[i][1] = g; tint[i][2] = b; tint[i][3] = a; } }
    void map(float x, float y, float z) override { const double k = std::max(.1f, std::min(50.f, z)) * 1000. / w; for (int j = 0; j < h; ++j) for (int i = 0; i < w; ++i) { const int g = ground ? ground(x + (i + .5 - w / 2.) * k, y - (j + .5 - h / 2.) * k) : 0; const float* t = tint[g < 0 || g > 7 ? 0 : g]; dot(i, j, rgba(t[0], t[1], t[2], t[3])); } }
};
}  // namespace mc
