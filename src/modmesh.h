// Models of component mods: reads .obj and .ply files into the game's .mesh format and writes a mesh back as .obj.
// A .mesh: "mesh", u16 7, 1, vertices, 19, 0; per vertex 3 floats place in metres, 4 bytes color, 3 floats normal; u32 count and u16 corners;
// u16 parts, each: u32 first corner, u32 corners, u16 0, u16 look (0 solid, 1 glass, 2 lit), bounds, u16 0, name, 3 floats 1; u16 0.
#pragma once
#include <array>
inline V3 Cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
struct ModMesh {
    struct Vert { V3 p; u32 color; V3 n; }; struct Part { std::string name; int look = 0; std::vector<u32> i; };
    struct Material { std::string name; u32 color = 0xFFCCCCCC; int use = 0; };   // use: 0 its color, 1..3 the paint of the block, 4 glass, 5 lit when on
    std::vector<Vert> v; std::vector<Part> parts;
    static u32 paint(int k) { return 0xFF007D00u | (k == 0 ? 0xFF : k == 1 ? 0x9B : 0x37); }   // (255,125,0), (155,125,0), (55,125,0)
    size_t corners() const { size_t n = 0; for (auto& p : parts) n += p.i.size(); return n; }
    void bounds(V3& lo, V3& hi) const { lo = {1e9f, 1e9f, 1e9f}; hi = {-1e9f, -1e9f, -1e9f}; for (auto& q : v) for (int a = 0; a < 3; ++a) { (&lo.x)[a] = std::min((&lo.x)[a], (&q.p.x)[a]); (&hi.x)[a] = std::max((&hi.x)[a], (&q.p.x)[a]); } if (v.empty()) lo = hi = {0, 0, 0}; }

    std::string write() const {
        std::string d = "mesh"; auto u2 = [&](int x) { const u16 q = (u16)x; d.append((const char*)&q, 2); }; auto u4 = [&](u32 x) { d.append((const char*)&x, 4); }; auto f = [&](float x) { d.append((const char*)&x, 4); };
        u2(7); u2(1); u2((int)v.size()); u2(19); u2(0); for (auto& q : v) { f(q.p.x); f(q.p.y); f(q.p.z); u4(q.color); f(q.n.x); f(q.n.y); f(q.n.z); }
        u4((u32)corners()); for (auto& p : parts) for (u32 i : p.i) u2((int)i); u2((int)parts.size()); u32 at = 0;
        for (auto& p : parts) { u4(at); u4((u32)p.i.size()); at += (u32)p.i.size(); u2(0); u2(p.look); V3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}; for (u32 i : p.i) for (int a = 0; a < 3; ++a) { (&lo.x)[a] = std::min((&lo.x)[a], (&v[i].p.x)[a]); (&hi.x)[a] = std::max((&hi.x)[a], (&v[i].p.x)[a]); } if (p.i.empty()) lo = hi = {0, 0, 0}; for (float x : {lo.x, lo.y, lo.z, hi.x, hi.y, hi.z}) f(x); u2(0); u2((int)p.name.size()); d += p.name; f(1); f(1); f(1); }
        u2(0); return d;
    }
    static std::string read(const std::string& s, ModMesh& m) {
        m = ModMesh(); if (s.size() < 18 || s.compare(0, 4, "mesh")) return "it is not a .mesh"; u16 n; memcpy(&n, &s[8], 2); size_t o = 14; if (s.size() < o + n * (size_t)28 + 4) return "it is cut off"; for (int i = 0; i < n; ++i, o += 28) { Vert q; memcpy(&q.p, &s[o], 12); memcpy(&q.color, &s[o + 12], 4); memcpy(&q.n, &s[o + 16], 12); m.v.push_back(q); }
        u32 c; memcpy(&c, &s[o], 4); o += 4; if (c > 3000000 || s.size() < o + c * (size_t)2) return "it is cut off"; std::vector<u32> ix(c); for (u32 i = 0; i < c; ++i) { u16 q; memcpy(&q, &s[o + i * (size_t)2], 2); if (q >= n) return "a corner points nowhere"; ix[i] = q; } o += c * (size_t)2; u16 parts = 0; if (s.size() >= o + 2) memcpy(&parts, &s[o], 2); o += 2;
        for (int k = 0; k < parts && s.size() >= o + 40; ++k) { u32 a, b; u16 look, name; memcpy(&a, &s[o], 4); memcpy(&b, &s[o + 4], 4); memcpy(&look, &s[o + 10], 2); memcpy(&name, &s[o + 38], 2); Part p; p.look = look; if (o + 40 + name <= s.size()) p.name = s.substr(o + 40, name); for (u64 i = a; i < std::min<u64>(c, (u64)a + b); ++i) p.i.push_back(ix[i]); m.parts.push_back(std::move(p)); o += 40 + name + 12; }
        if (m.parts.empty()) { Part p; p.name = "model"; p.i = ix; m.parts.push_back(p); } return {};
    }

    // What a file holds before it becomes a mesh: triangles with a material each.
    struct Raw { std::vector<V3> p, n; std::vector<u32> color; struct Tri { int p[3], n[3], mat; }; std::vector<Tri> t; std::vector<Material> mats; };
    static std::string load(const std::string& path, Raw& r) { std::string s; if (!ReadAll(path, s)) return "The file can't be read"; return EndsWith(Lower(path), ".ply") ? ply(s, r) : obj(s, FolderOf(path), r); }
    static std::string obj(const std::string& s, const std::string& dir, Raw& r) {
        r = Raw(); std::map<std::string, int> known; int mat = -1; auto use = [&](const std::string& n) { auto i = known.find(n); if (i != known.end()) return i->second; Material m; m.name = n; const std::string low = Lower(n); if (low.find("glass") != std::string::npos) m.use = 4; else if (low.find("paint1") != std::string::npos || low == "paint") m.use = 1; else if (low.find("paint2") != std::string::npos) m.use = 2; else if (low.find("paint3") != std::string::npos) m.use = 3; r.mats.push_back(m); return known[n] = (int)r.mats.size() - 1; };
        size_t i = 0; bool colored = false; while (i < s.size()) {
            size_t e = s.find('\n', i); if (e == std::string::npos) e = s.size(); std::string l = s.substr(i, e - i); i = e + 1; while (!l.empty() && (u8)l.back() <= ' ') l.pop_back(); const char* c = l.c_str(); while (*c == ' ' || *c == '\t') ++c;
            if (!strncmp(c, "v ", 2)) { V3 p; float k[3] = {-1, -1, -1}; sscanf(c + 2, "%f %f %f %f %f %f", &p.x, &p.y, &p.z, k, k + 1, k + 2); r.p.push_back(p); if (k[2] >= 0) { colored = true; r.color.resize(r.p.size(), 0xFFCCCCCC); r.color.back() = pack(k[0], k[1], k[2]); } else if (colored) r.color.push_back(0xFFCCCCCC); }
            else if (!strncmp(c, "vn ", 3)) { V3 p; sscanf(c + 3, "%f %f %f", &p.x, &p.y, &p.z); r.n.push_back(p); }
            else if (!strncmp(c, "usemtl ", 7)) mat = use(c + 7);
            else if (!strncmp(c, "mtllib ", 7)) { std::string m; if (ReadAll(dir + "\\" + (c + 7), m)) { int at = -1; size_t q = 0; while (q < m.size()) { size_t z = m.find('\n', q); if (z == std::string::npos) z = m.size(); std::string k = m.substr(q, z - q); q = z + 1; while (!k.empty() && (u8)k.back() <= ' ') k.pop_back(); size_t w = k.find_first_not_of(" \t"); if (w) k.erase(0, w == std::string::npos ? k.size() : w); if (!k.compare(0, 7, "newmtl ")) at = use(k.substr(7)); float a, b, g; if (at >= 0 && sscanf(k.c_str(), "Kd %f %f %f", &a, &b, &g) == 3) r.mats[at].color = pack(srgb(a), srgb(b), srgb(g)); if (at >= 0 && sscanf(k.c_str(), "d %f", &a) == 1 && a < .95f && !r.mats[at].use) r.mats[at].use = 4; } } }
            else if (!strncmp(c, "f ", 2)) { std::vector<std::array<int, 2>> f; const char* q = c + 2; while (*q) { while (*q == ' ' || *q == '\t') ++q; if (!*q) break; char* z; long p = strtol(q, &z, 10), n = 0; if (z == q) break; if (*z == '/') { ++z; if (*z != '/') strtol(z, &z, 10); if (*z == '/') n = strtol(z + 1, &z, 10); } q = z; while (*q && *q != ' ' && *q != '\t') ++q; const int np = p < 0 ? (int)r.p.size() + p : p - 1, nn = n < 0 ? (int)r.n.size() + n : n - 1; if (np < 0 || np >= (int)r.p.size()) return "A face points to a corner that isn't there"; f.push_back({np, nn < (int)r.n.size() ? nn : -1}); } if (mat < 0) mat = use("default"); for (size_t k = 2; k < f.size(); ++k) r.t.push_back({{f[0][0], f[k - 1][0], f[k][0]}, {f[0][1], f[k - 1][1], f[k][1]}, mat}); }
        }
        return r.t.empty() ? "There are no faces in it" : "";
    }
    static std::string ply(const std::string& s, Raw& r) {   // the text kind and the little-endian one
        r = Raw(); r.mats.push_back({"default"}); size_t h = s.find("end_header"); if (s.compare(0, 3, "ply") || h == std::string::npos) return "It is not a .ply"; const std::string head = s.substr(0, h); const bool text = head.find("format ascii") != std::string::npos; if (!text && head.find("binary_little_endian") == std::string::npos) return "Only text and little-endian .ply files work"; size_t o = s.find('\n', h) + 1;
        struct Prop { std::string name, type, count; }; struct El { std::string name; int n; std::vector<Prop> p; }; std::vector<El> els; size_t i = 0; while (i < head.size()) { size_t e = head.find('\n', i); if (e == std::string::npos) e = head.size(); std::string l = head.substr(i, e - i); i = e + 1; char a[64] = "", b[64] = "", c[64] = "", d[64] = ""; int n; if (sscanf(l.c_str(), "element %63s %d", a, &n) == 2) els.push_back({a, n, {}}); else if (!els.empty() && sscanf(l.c_str(), "property list %63s %63s %63s", a, b, c) == 3) els.back().p.push_back({c, b, a}); else if (!els.empty() && sscanf(l.c_str(), "property %63s %63s", a, b) == 2) els.back().p.push_back({b, a, ""}); (void)d; }
        bool bad = false; auto num = [&](const std::string& t) -> double { if (text) { while (o < s.size() && (u8)s[o] <= ' ') ++o; if (o >= s.size()) { bad = true; return 0; } char* e; const double v = strtod(s.c_str() + o, &e); o = e - s.c_str(); return v; } auto get = [&](auto x) { if (o + sizeof x > s.size()) { bad = true; return 0.0; } memcpy(&x, &s[o], sizeof x); o += sizeof x; return (double)x; }; if (t == "float" || t == "float32") return get(0.f); if (t == "double" || t == "float64") return get(0.0); if (t == "uchar" || t == "uint8") return get((u8)0); if (t == "char" || t == "int8") return get((signed char)0); if (t == "ushort" || t == "uint16") return get((u16)0); if (t == "short" || t == "int16") return get((short)0); return get((int)0); };
        for (auto& el : els) for (int k = 0; k < el.n && !bad; ++k) { V3 p, n; float c[3] = {.8f, .8f, .8f}; bool hasN = false; for (auto& q : el.p) { if (!q.count.empty()) { const int m = (int)num(q.count); std::vector<int> f; for (int z = 0; z < m && !bad; ++z) f.push_back((int)num(q.type)); if (q.name.find("vert") != std::string::npos) for (size_t z = 2; z < f.size(); ++z) { for (int w : {f[0], f[z - 1], f[z]}) if (w < 0 || w >= (int)r.p.size()) return "A face points to a corner that isn't there"; ModMesh::Raw::Tri t{{f[0], f[z - 1], f[z]}, {f[0], f[z - 1], f[z]}, 0}; if (r.n.empty()) t.n[0] = t.n[1] = t.n[2] = -1; r.t.push_back(t); } continue; }
            const float x = (float)num(q.type), y = q.type[0] == 'u' ? x / 255 : x; if (q.name == "x") p.x = x; else if (q.name == "y") p.y = x; else if (q.name == "z") p.z = x; else if (q.name == "nx") n.x = x, hasN = true; else if (q.name == "ny") n.y = x; else if (q.name == "nz") n.z = x; else if (q.name == "red") c[0] = y; else if (q.name == "green") c[1] = y; else if (q.name == "blue") c[2] = y; } if (el.name == "vertex") { r.p.push_back(p); if (hasN) r.n.push_back(n); r.color.push_back(pack(c[0], c[1], c[2])); } }
        return bad ? "The file is cut off" : r.t.empty() ? "There are no faces in it" : "";
    }
    struct Place { float scale = 1; int up = 0; bool flip = false, smooth = true; V3 move; int turn = 0; };   // up: 0 as it is, 1 z is up (Blender). flip: turns the faces inside out. move: in blocks
    // Most programs use a right-handed system, the game a left-handed one: x is mirrored, which also turns the corners round.
    static std::string make(const Raw& r, const Place& w, ModMesh& m) {
        m = ModMesh(); std::map<std::array<float, 10>, u32> seen; auto way = [&](V3 p) { if (w.up) p = {p.x, p.z, -p.y}; p.x = -p.x; for (int k = 0; k < w.turn; ++k) p = {p.z, p.y, -p.x}; return p; };
        std::map<int, int> byLook; for (auto& t : r.t) {
            const Material& mt = r.mats[t.mat]; const int look = mt.use == 4 ? 1 : mt.use == 5 ? 2 : 0; if (!byLook.count(look)) { byLook[look] = (int)m.parts.size(); Part p; p.look = look; p.name = look == 1 ? "glass" : look == 2 ? "lit" : "solid"; m.parts.push_back(p); } Part& part = m.parts[byLook[look]];
            V3 q[3]; for (int k = 0; k < 3; ++k) q[k] = way(r.p[t.p[k]]) * w.scale + w.move * .25f; V3 face = Cross(q[2] - q[0], q[1] - q[0]); const float l = sqrtf(Dot(face, face)); if (l < 1e-12f) continue; face = face * (1 / l); if (w.flip) face = face * -1.f; u32 id[3];
            for (int k = 0; k < 3; ++k) { V3 n = face; if (w.smooth && t.n[k] >= 0 && !r.n.empty()) { n = way(r.n[t.n[k]]); const float z = sqrtf(Dot(n, n)); n = z > 1e-6f ? n * (1 / z) : face; if (w.flip) n = n * -1.f; } const u32 c = mt.use >= 1 && mt.use <= 3 ? paint(mt.use - 1) : (int)r.color.size() > t.p[k] && mt.color == 0xFFCCCCCC ? r.color[t.p[k]] : mt.color; float cf; memcpy(&cf, &c, 4); const std::array<float, 10> key{q[k].x, q[k].y, q[k].z, n.x, n.y, n.z, (float)(c & 0xFFFF), (float)(c >> 16), 0, 0}; auto f = seen.find(key); if (f == seen.end()) { f = seen.emplace(key, (u32)m.v.size()).first; m.v.push_back({q[k], c, n}); } id[k] = f->second; }
            if (w.flip) std::swap(id[1], id[2]); for (u32 k : id) part.i.push_back(k);
        }
        if (m.v.size() > 65535) return Fmt("It has %d corners. The game takes 65535 in one model, so make it simpler or split it.", (int)m.v.size()); return m.corners() ? "" : "Nothing is left of it";
    }
    std::string toObj(const std::string& name, std::string& mtl) const {
        std::string o = "# " + name + ", from Stormworks\nmtllib " + name + ".mtl\n"; std::map<u64, std::string> mats; mtl.clear(); for (auto& q : v) o += Fmt("v %g %g %g\n", -q.p.x, q.p.y, q.p.z); for (auto& q : v) o += Fmt("vn %.4g %.4g %.4g\n", -q.n.x, q.n.y, q.n.z); std::string now;
        for (auto& p : parts) for (size_t k = 0; k + 2 < p.i.size(); k += 3) { const u32 c = v[p.i[k]].color; auto& n = mats[(u64)p.look << 32 | c]; if (n.empty()) { const u32 q = c & 0xFFFFFF; const int pt = q == (paint(0) & 0xFFFFFF) ? 1 : q == (paint(1) & 0xFFFFFF) ? 2 : q == (paint(2) & 0xFFFFFF) ? 3 : 0; n = pt ? Fmt("paint%d", pt) : Fmt("%s_%02X%02X%02X", p.look == 1 ? "glass" : p.look == 2 ? "lit" : "color", c & 255, c >> 8 & 255, c >> 16 & 255); mtl += "newmtl " + n + Fmt("\nKd %.4f %.4f %.4f\nd %g\n\n", lin((c & 255) / 255.f), lin((c >> 8 & 255) / 255.f), lin((c >> 16 & 255) / 255.f), p.look == 1 ? .4 : 1.); } if (n != now) { now = n; o += "usemtl " + n + "\n"; } o += Fmt("f %u//%u %u//%u %u//%u\n", p.i[k] + 1, p.i[k] + 1, p.i[k + 1] + 1, p.i[k + 1] + 1, p.i[k + 2] + 1, p.i[k + 2] + 1); }
        return o;
    }
private:
    static u32 pack(float r, float g, float b) { auto q = [](float x) { return (u32)std::max(0.f, std::min(255.f, x * 255 + .5f)); }; return 0xFF000000u | q(b) << 16 | q(g) << 8 | q(r); }
    static float srgb(float x) { return x <= .0031308f ? x * 12.92f : 1.055f * powf(x, 1 / 2.4f) - .055f; }   // material files hold light, the game's meshes hold screen colors
    static float lin(float x) { return x <= .04045f ? x / 12.92f : powf((x + .055f) / 1.055f, 2.4f); }
};
