// Whether a vehicle floats, and how. The game closes the "buoyancy surfaces" of all blocks to an outer skin; what is inside that skin
// carries. The same rules as in the overlay (flight.rs), which is checked against a running server.
#pragma once
#include <deque>
#include <map>
#include <unordered_map>
#include "flight.h"
#include "blockart.h"
#include "hullfaces.h"

struct HullArt {
    struct At { int x, y, z; bool operator==(const At& o) const { return x == o.x && y == o.y && z == o.z; } };
    struct Hash { size_t operator()(const At& a) const { return (size_t)((u64)(u32)a.x * 73856093ull ^ (u64)(u32)a.y * 19349663ull ^ (u64)(u32)a.z * 83492791ull); } };
    typedef std::unordered_map<At, u64, Hash> Shell;
    static constexpr float VOXEL = 1.5625f;    // mass of the water in one block's space
    struct Cell { int x, z, body; float carries; };
    std::map<int, std::vector<Cell>> layers;   // by height
    std::vector<std::array<double, 58>> area;  // per body, square metres of each kind of face
    std::vector<int> group;                    // bodies with the same number hold together. Body 0 is in group 0
    bool ok = false;

    static At add(At a, At b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    static At dir(int f) { return {kFaceDir[f][0], kFaceDir[f][1], kFaceDir[f][2]}; }
    static int opposite(int f) {
        if (f == 10) return 23; if (f == 11) return 22; if (f == 12 || f == 13) return 37 - f; if (f == 14 || f == 15) return 41 - f; if (f == 22) return 11; if (f == 23) return 10;
        if (f == 24 || f == 25) return 37 - f; if (f == 26 || f == 27) return 41 - f; if (f < 30) return f ^ 1; if (f < 36) return f + 6; if (f < 42) return f - 6; return f < 50 ? f + 8 : f - 8;
    }
    static double areaOf(int f) { return f < 6 ? .0625 : f < 30 ? .015625 : f < 42 ? .125 : .25 * .3535533905932738; }

    struct Skin {
        Shell cells; std::vector<std::pair<At, const HullEdge*>> diagonal; std::unordered_map<At, u8, Hash> pipes; At seed{}; bool seeded = false;
        static At step(At c, int s) { return {c.x + s / 9 - 1, c.y + s / 3 % 3 - 1, c.z + s % 3 - 1}; }
        void split(At c, int f) {   // a square that shares its cell with a half square on the same side becomes four quarters
            if (f >= 30) return; auto i = cells.find(c); if (i == cells.end()) return; const int s = f % 6; const u64 four = 1ull << (6 + s) | 1ull << (12 + s) | 1ull << (18 + s) | 1ull << (24 + s);
            if (f < 6 ? (i->second & four) != 0 : (i->second >> s & 1) != 0) i->second = (i->second & ~(1ull << s)) | four;
        }
        void put(At c, int f) { cells[c] |= 1ull << f; split(c, f); for (int e = 0; e < kHullEdges[f]; ++e) if (kHullEdge[f][e].diagonal) diagonal.push_back({c, &kHullEdge[f][e]}); if (!seeded && kFaceDir[f][2] < 0) { seed = c; seeded = true; } }
        void insert(At c, int f) { put(c, f); put(f < 30 ? add(c, dir(f)) : c, opposite(f)); }
        void finish() { for (auto& d : diagonal) for (int i = 0; i < d.second->n; ++i) if (const int f = d.second->next[i][1]; f >= 6 && f < 30) split(step(d.first, d.second->next[i][0]), f); diagonal.clear(); }
        bool has(At c, int f) const { auto i = cells.find(c); return i != cells.end() && i->second >> f & 1; }
        std::vector<std::pair<At, int>> beyond(At cell, int face) const {   // at the far ends of the pipes that start in front of a face
            std::vector<std::pair<At, int>> r; if (face >= 30 || pipes.empty()) return r;
            struct Go { At c, way; bool inside; }; std::vector<At> seen{add(cell, dir(face))}; std::deque<Go> open{{seen[0], dir(face), false}};
            while (!open.empty()) {
                const Go g = open.front(); open.pop_front(); int back = -1; for (int s = 0; s < 6; ++s) if (dir(opposite(s)) == g.way) { back = s; break; } if (back < 0) break;
                if (g.inside) { bool hit = false; for (int i = 0; i < 5 && !hit; ++i) if (has(g.c, back + i * 6)) { r.push_back({g.c, back + i * 6}); hit = true; } if (hit) continue; }
                auto p = pipes.find(g.c); if (p == pipes.end() || !(p->second >> back & 1)) continue;
                for (int s = 0; s < 6; ++s) if (s != back && p->second >> s & 1) { const At n = add(g.c, dir(s)); if (std::find(seen.begin(), seen.end(), n) == seen.end()) { seen.push_back(n); open.push_back({n, dir(s), true}); } }
            }
            return r;
        }
        Shell trace(At cell, int face) const {
            Shell shell; shell[cell] = 1ull << face; std::vector<std::pair<At, int>> open{{cell, face}};
            auto take = [&](At c, int f) { u64& m = shell[c]; if (!(m >> f & 1)) { m |= 1ull << f; open.push_back({c, f}); } };
            while (!open.empty()) {
                const auto [c, f] = open.back(); open.pop_back(); for (auto& b : beyond(c, f)) take(b.first, b.second);
                for (int e = 0; e < kHullEdges[f]; ++e) for (int i = 0; i < kHullEdge[f][e].n; ++i) { const At n = step(c, kHullEdge[f][e].next[i][0]); const int g = kHullEdge[f][e].next[i][1]; if (has(n, g)) { take(n, g); break; } }
            }
            return shell;
        }
        Shell outside() const {   // the skin the air touches: found by looking along +Z at the first surface placed
            if (!seeded) return {}; int lo = INT_MAX, hi = INT_MIN; for (auto& c : cells) { lo = std::min(lo, c.first.z); hi = std::max(hi, c.first.z); }
            for (int z = lo; z <= hi; ++z) { auto i = cells.find({seed.x, seed.y, z}); if (i == cells.end()) continue; for (int f = 0; f < 58; ++f) if (i->second >> f & 1 && kFaceDir[f][2] < 0) return trace(i->first, f); }
            return {};
        }
    };

    static std::vector<int> facesOf(const int m[9], int shape, At n) {
        auto find = [&](int a, int b) { for (int f = a; f < b; ++f) if (dir(f) == n) return f; return -1; }; auto one = [](int f) { return f < 0 ? std::vector<int>{} : std::vector<int>{f}; };
        if (shape == 1 || shape == 4 || shape == 5) return one(find(0, 6)); if (shape == 6) return one(find(30, 42)); if (shape == 7) return one(find(42, 50)); if (shape == 8) return one(find(50, 58)); if (shape != 2) return {};
        const int s = find(0, 6); if (s < 0) return {}; static const int H[6][3] = {{0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 1, 0}, {0, -1, 0}};
        auto along = [&](int r) { int q = 0; for (int i = 0; i < 3; ++i) q += H[s][i] * m[r * 3 + i]; return q; }; const int a = along(2), b = along(0);
        if (a == -1) return {6 + s, 12 + s}; if (a == 1) return {18 + s, 24 + s}; if (b == 1) return {12 + s, 18 + s}; return {24 + s, 6 + s};
    }
    template <class F> static void fill(const Shell& skin, F visit) {   // the cells of a body, blocks included, from its outer skin
        u64 back = 0, front = 0, fs = 0, bs = 0; for (int f = 0; f < 58; ++f) { if (f < 30) { if (f % 6 == 4) back |= 1ull << f; if (f % 6 == 5) front |= 1ull << f; } else (kFaceDir[f][2] < 0 ? fs : bs) |= 1ull << f; }
        std::map<std::pair<int, int>, std::vector<std::pair<int, u64>>> col; for (auto& c : skin) col[{c.first.x, c.first.y}].push_back({c.first.z, c.second});
        for (auto& c : col) {
            auto& w = c.second; std::sort(w.begin(), w.end()); bool in = false; int next = INT_MAX;
            for (auto& [z, m] : w) {
                if (in) for (int q = next; q < z; ++q) visit(c.first.first, c.first.second, q, 1.f);
                in |= (m & front) != 0; float part = in ? .5f : 0; in = (in || m & fs) && !(m & bs); if (in) part += .5f; in &= !(m & back); if (part > 0) visit(c.first.first, c.first.second, z, part); next = z + 1;
            }
        }
    }

    struct Shape { std::vector<BlockArt::RawSide> faces; std::vector<std::pair<At, u32>> open; bool door = false; int d[14] = {}; int mir[3] = {1, 1, 1}; };   // d: normal, side, up, how far to the side and up, base
    static Shape shapeOf(const Proc& P, const Def& d, const std::string& cls, u32 cellsAt, u32 stride) {
        Shape s; const bool file = d.shape != nullptr; const int flags = file ? d.mirror : P.rd<int>(d.addr + 0x40); for (int i = 0; i < 3; ++i) s.mir[i] = flags >> i & 1 ? -1 : 1;
        if (file) {
            const XNode* x = d.shape->xml.get(); if (!x) return s;
            auto pos = [](const XNode* n) { V3i v; if (n) v = {n->integer("x"), n->integer("y"), n->integer("z")}; return v; };
            if (auto* l = x->child("buoyancy_surfaces")) for (auto& v : l->kids) if (v->tag == "surface") { BlockArt::RawSide q{pos(v->child("position")), v->integer("orientation"), v->integer("rotation"), {}, v->integer("shape")}; BlockArt::sideMatrix(q); s.faces.push_back(q); }
            if (auto* l = x->child("voxels")) for (auto& v : l->kids) if (v->tag == "voxel") if (const int b = v->integer("buoy_pipes") & 63) { const V3i p = pos(v->child("position")); s.open.push_back({{p.x, p.y, p.z}, (u32)b}); }
            // The definition is as written, the flipped variant follows from it.
            const int* f = s.mir; const bool odd = f[0] * f[1] * f[2] < 0;
            for (auto& q : s.faces) { q.cell = {q.cell.x * f[0], q.cell.y * f[1], q.cell.z * f[2]}; if (q.side >= 0 && q.side < 6 && f[q.side / 2] < 0) q.side ^= 1; for (int k = 0; k < 9; ++k) q.m[k] *= f[k % 3]; if (odd && q.shape == 2) for (int k = 0; k < 3; ++k) std::swap(q.m[k], q.m[6 + k]); }
            for (auto& o : s.open) { u32 b = o.second; for (int a = 0; a < 3; ++a) if (f[a] < 0) b = (b & ~(1u << a | 8u << a)) | (b >> a & 1) << (a + 3) | (b >> (a + 3) & 1) << a; o.first = {o.first.x * f[0], o.first.y * f[1], o.first.z * f[2]}; o.second = b; }
            if (d.key.find("door") != std::string::npos && x->child("door_normal")) { s.door = true; int k = 0; for (const char* n : {"door_normal", "door_side", "door_up", "", "door_base_pos"}) if (*n) { const V3i p = pos(x->child(n)); s.d[k++] = p.x; s.d[k++] = p.y; s.d[k++] = p.z; } else { s.d[k++] = x->integer("door_side_dist"); s.d[k++] = x->integer("door_up_dist"); } }
            return s;
        }
        struct Ring { u64 p; u32 cap, head, n; } r;
        if (P.read(d.addr + 0x60, &r, 20) && Proc::isPtr(r.p) && r.n && r.n <= 4096 && r.cap <= 65536 && r.n <= r.cap) { std::vector<u64> l(r.cap); if (P.read(r.p, l.data(), r.cap * 8ull)) for (u32 i = 0; i < r.n; ++i) { BlockArt::RawSide q{}; if (P.read(l[(r.head + i) % r.cap], &q, sizeof q)) s.faces.push_back(q); } }
        if (stride > 0x38 && P.read(d.addr + cellsAt, &r, 20) && Proc::isPtr(r.p) && r.n && r.n <= 65536 && r.cap <= 1 << 20 && r.n <= r.cap) for (u32 i = 0; i < r.n; ++i) { const u64 a = r.p + (u64)((r.head + i) % r.cap) * stride; const u32 q = P.rd<u32>(a + 0x38) & 63; if (q) { At c; if (P.read(a, &c, 12)) s.open.push_back({c, q}); } }
        if (cls == "door" || cls == "door_manual" || cls == "door_manual_sliding" || cls == "door_dock") s.door = P.read(d.addr + 0xE0C, s.d, 56);
        return s;
    }
    // mass: what each body weighs for the physics (the game shifts some of it between joined bodies)
    void read(const Proc& P, const Vehicle& v, const std::vector<float>& mass) {
        layers.clear(); area.assign(v.bodies.size(), {}); ok = false; std::unordered_map<const Def*, Shape> shapes; std::vector<Skin> skin(v.bodies.size()); const u32 stride = L::D_VOXSTRIDE;
        auto place = [](const Comp& c, At p) { const V3i w = c.world({p.x, p.y, p.z}); return At{w.x, w.y, w.z}; }; auto way = [](const Comp& c, At p) { const int* r = c.rot; return At{r[0] * p.x + r[3] * p.y + r[6] * p.z, r[1] * p.x + r[4] * p.y + r[7] * p.z, r[2] * p.x + r[5] * p.y + r[8] * p.z}; };
        for (int pass = 0; pass < 2; ++pass) for (auto& c : v.comps) {
            if (!c.def || c.body < 0 || c.body >= (int)skin.size()) continue; auto& k = skin[c.body];
            auto f = shapes.find(c.def.get()); if (f == shapes.end()) f = shapes.emplace(c.def.get(), shapeOf(P, *c.def, c.cls, L::D_VOXELS, stride)).first; const Shape& s = f->second;
            if (pass) {   // the panel that closes a door frame
                if (!s.door) continue; At e[4]; const int from[4] = {0, 3, 6, 11}; const bool file = c.def->shape != nullptr; (void)file; for (int i = 0; i < 4; ++i) e[i] = way(c, {s.d[from[i]] * s.mir[0], s.d[from[i] + 1] * s.mir[1], s.d[from[i] + 2] * s.mir[2]});
                int face = -1; for (int i = 0; i < 6; ++i) if (dir(i) == e[0]) face = i; if (face < 0) continue;
                for (int i = 0; i <= std::min(255, s.d[9]); ++i) for (int j = 0; j <= std::min(255, s.d[10]); ++j) k.insert({c.pos.x + e[3].x + e[1].x * i + e[2].x * j, c.pos.y + e[3].y + e[1].y * i + e[2].y * j, c.pos.z + e[3].z + e[1].z * i + e[2].z * j}, face);
                continue;
            }
            bool turned = true; for (int i = 0; i < 3; ++i) { turned &= abs(c.rot[i * 3]) + abs(c.rot[i * 3 + 1]) + abs(c.rot[i * 3 + 2]) == 1; turned &= abs(c.rot[i]) + abs(c.rot[3 + i]) + abs(c.rot[6 + i]) == 1; } if (!turned) continue;   // the game ignores stretched blocks
            for (auto& q : s.faces) {
                if (q.shape < 0 || q.shape > 20) continue; At n; if (q.shape == 6 || q.shape == 7 || q.shape == 8) { const int x = q.shape == 6 ? 0 : -1; n = {q.m[0] * x + q.m[3] + q.m[6], q.m[1] * x + q.m[4] + q.m[7], q.m[2] * x + q.m[5] + q.m[8]}; } else n = dir(q.side >= 0 && q.side < 6 ? q.side : 0);
                int m[9]; for (int i = 0; i < 3; ++i) { const At w = way(c, {q.m[i * 3], q.m[i * 3 + 1], q.m[i * 3 + 2]}); m[i * 3] = w.x; m[i * 3 + 1] = w.y; m[i * 3 + 2] = w.z; }
                for (int face : facesOf(m, q.shape, way(c, n))) k.insert(place(c, {q.cell.x, q.cell.y, q.cell.z}), face);
            }
            static const At side[6] = {{-1, 0, 0}, {0, -1, 0}, {0, 0, -1}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
            for (auto& o : s.open) for (int b = 0; b < 6; ++b) if (o.second >> b & 1) { const At w = way(c, side[b]); for (int i = 0; i < 6; ++i) if (dir(i) == w) k.pipes[place(c, o.first)] |= 1 << i; }
        }
        for (int b = 0; b < (int)skin.size(); ++b) {
            skin[b].finish(); const Shell out = skin[b].outside(); for (auto& c : out) for (int f = 0; f < 58; ++f) if (c.second >> f & 1) area[b][f] += areaOf(f);
            const float heavy = Flight::clamp(((b < (int)mass.size() ? mass[b] : 0) - 2000) / 23000, 0, 1);   // water carries less under a heavy body, and fluids weigh less in it
            fill(out, [&](int x, int y, int z, float part) { layers[y].push_back({x, z, b, part * VOXEL / (1 + heavy)}); });
        }
        ok = true;
    }

    struct Float { bool floats = false, upright = true; float weighs = 0, carries = 0, line = 0, low = 0, high = 0, lean = 0, trim = 0, steady = 0, under = 0; V3 center; };   // line: height of the water when level, low and high: of the hull. In blocks. lean: to the right, trim: nose up, degrees, where it comes to rest. steady: metacentric height in metres, below 0 it won't stay level
    // How far it turns until the water holds it: to the right, or with `nose` down at the front. Degrees, 180 when nothing holds it.
    template <class F> float rest(float weight, V3 at, F counts, bool nose) const {
        struct P { float a, y, w; }; std::vector<P> p; for (auto& l : layers) for (auto& c : l.second) if (counts(c.body)) p.push_back({(nose ? c.z : c.x) - (nose ? at.z : at.x), l.first - at.y, c.carries}); if (p.empty()) return 0;
        float reach = 1; for (auto& q : p) reach = std::max(reach, sqrtf(q.a * q.a + q.y * q.y)); const float step = std::max(.25f, reach / 2000); const int n = int(reach * 2 / step) + 4; std::vector<std::pair<double, double>> bin(n);
        auto pull = [&](float deg) {   // sideways distance from the middle of the water it pushes away to the weight: above 0 turns it further
            const float s = sinf(deg * .0174533f), c = cosf(deg * .0174533f); std::fill(bin.begin(), bin.end(), std::pair<double, double>()); for (auto& q : p) { auto& b = bin[std::max(0, std::min(n - 1, int((q.y * c - q.a * s + reach) / step) + 1))]; b.first += q.w; b.second += q.w * (q.a * c + q.y * s); }
            double left = weight, side = 0; for (auto& b : bin) { if (b.first <= 0) continue; const double k = std::min(1.0, left / b.first); side += b.second * k; left -= b.first * k; if (left <= 0) break; } return float(-side / weight);
        };
        const float right = pull(.5f), left = -pull(-.5f); if (right <= 0 && left <= 0) return 0; const float way = right > left ? 1.f : -1.f; float a = .5f; while (a < 180 && pull(a * way) * way > 0) a += a < 10 ? .5f : 1; if (a >= 180) return 180 * way;
        float lo = a - 1, hi = a; for (int i = 0; i < 6; ++i) { const float m = (lo + hi) / 2; (pull(m * way) * way > 0 ? lo : hi) = m; } return hi * way;
    }
    // at: center of mass in blocks. counts: which bodies.
    template <class F> Float swim(float weight, V3 at, F counts) const {
        Float r; r.weighs = weight; bool any = false; for (auto& l : layers) for (auto& c : l.second) if (counts(c.body)) { r.carries += c.carries; if (!any) { r.low = l.first - .5f; any = true; } r.high = l.first + .5f; }
        double left = weight, m = 0, mx = 0, my = 0, mz = 0; if (!(weight > 0) || r.carries < weight) return r; r.floats = true; r.under = weight / r.carries;
        for (auto& l : layers) {
            double all = 0; for (auto& c : l.second) if (counts(c.body)) all += c.carries; if (all <= 0) continue; const double k = std::min(1.0, left / all);
            for (auto& c : l.second) if (counts(c.body)) { const double w = c.carries * k; m += w; mx += w * c.x; my += w * (l.first - .5 + k / 2); mz += w * c.z; } left -= all * k;
            if (left > 1e-6 * weight) continue;
            r.line = float(l.first - .5 + k); r.center = {float(mx / m), float(my / m), float(mz / m)}; double sx = 0, sz = 0, sxx = 0, szz = 0; for (auto& c : l.second) if (counts(c.body)) { sx += c.carries * c.x; sz += c.carries * c.z; }
            sx /= all; sz /= all; for (auto& c : l.second) if (counts(c.body)) { sxx += c.carries * ((c.x - sx) * (c.x - sx) + 1 / 12.); szz += c.carries * ((c.z - sz) * (c.z - sz) + 1 / 12.); }
            const float up = r.center.y - at.y; r.steady = std::min(float(sxx / m), float(szz / m)) * .25f + up * .25f;
            r.lean = rest(weight, at, counts, false); r.trim = -rest(weight, at, counts, true); r.upright = fabsf(r.lean) < 60 && fabsf(r.trim) < 60; return r;
        }
        return r;
    }
};
