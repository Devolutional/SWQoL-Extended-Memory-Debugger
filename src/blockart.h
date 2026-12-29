// What blocks look like. Hull blocks are drawn from the surfaces in the game's memory, everything else from the .mesh files in
// the game's own folder (rom\meshes) or from the mod the block comes with, found through the definition of the block.
#pragma once
#include <atomic>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "map3d.h"
#include "defs.h"

struct BlockArt {
    enum { TYPE_FORCE = 2, TYPE_WHEEL = 4, TYPE_WHEEL_ADV = 41, DEF_MIRROR = 0x40, DEF_SURFACES = 0x48, C_COLORS = 0x60, C_FACES = 0x70, C_BLADES = 0x264, C_BLADES_LEFT = 0x304, MOST_VERTICES = 7000000 };
    struct Point { V3 p, n; u32 color; };                        // voxels of the block; color FFFFFFFx: paint slot x
    struct Mesh { std::vector<Point> v; std::vector<u32> i, glass; };
    struct Face { std::vector<V3> p; V3 n; V3i cell; int side = -1, slot = 0; };  // side 0..5: a whole square, can be covered by a neighbour
    struct Look { Mesh mesh, blade; std::vector<Face> faces; std::map<std::string, std::string> attr; bool known = false; bool flat = false; };

    std::string rom;                                             // game folder
    Library* lib = nullptr;                                      // all blocks, once it has read them
    int missing = 0;

    static u32 paintSlot(int k) { return 0xFFFFFFF0u + k; }
    static bool isSlot(u32 c) { return (c & 0xFFFFFFF0u) == 0xFFFFFFF0u && (c & 15) < 3; }

    std::shared_ptr<const Look> look(const Proc& P, const Def& d) {
        auto it = looks.find(d.addr);
        if (it != looks.end()) return it->second;
        auto k = std::make_shared<Look>();
        const int flags = d.shape ? d.mirror : P.rd<int>(d.addr + DEF_MIRROR);
        std::shared_ptr<const BlockShape> own = d.shape; if (!own && lib && lib->index()) own = lib->shape(d.key);
        const V3 mir{flags & 1 ? -1.f : 1.f, flags & 2 ? -1.f : 1.f, flags & 4 ? -1.f : 1.f};
        k->attr = own ? own->attr : attributes(d.key); of = d.key;
        surfaces(P, d, mir, *k);
        if (!k->attr.empty()) {
            k->known = true;
            add(k->attr["mesh_data_name"], {}, mir, k->mesh);
            for (int m = 0; m < 3; ++m) {
                std::string n = k->attr["mesh_" + std::to_string(m) + "_name"];
                bool skip = n.empty();
                for (const char* no : {"add", "glow", "backlight", "_hat_", "numbers", "plusminus", "parachute_round"}) skip |= n.find(no) != std::string::npos;
                if (skip) continue;
                if (n.size() < 5 || n.compare(n.size() - 5, 5, ".mesh")) n += "_m.mesh";   // wheels come with several tyres
                V3 at;
                if (d.type == TYPE_WHEEL || d.type == TYPE_WHEEL_ADV) at = vec(k->attr["constraint_pos_parent"]);
                if (d.type == TYPE_FORCE && m == 1 && n.find("blade") != std::string::npos) {   // one blade, the game turns copies of it around the axle
                    at.y = num(k->attr["force_emitter_blade_height"]);
                    add(n, at, mir, k->blade);
                } else add(n, at, mir, k->mesh);
            }
        }
        k->flat = k->mesh.v.empty() && k->blade.v.empty() && k->faces.empty();
        looks[d.addr] = k;
        return k;
    }

    // A microcontroller: a board as big as its size says, put together from the game's corner, edge and top pieces.
    std::shared_ptr<const Look> board(const Def& d, int w, int l) {
        w = std::max(1, std::min(w, 64)); l = std::max(1, std::min(l, 64)); auto& k = boards[w * 100 + l]; if (k) return k;
        auto b = std::make_shared<Look>(); b->known = true; of = d.key;
        auto put = [&](const char* piece, float x, float z, int quarter) {   // turned around the upright axis
            auto m = file(std::string("meshes/component_microprocessor_") + piece + ".mesh"); const u32 first = (u32)b->mesh.v.size();
            auto way = [&](V3 p) { for (int i = 0; i < quarter; ++i) p = V3{p.z, p.y, -p.x}; return p; };
            for (auto p : m->v) { p.p = way(p.p) * 4.f + V3{x, 0, z}; p.n = way(p.n); b->mesh.v.push_back(p); } for (u32 i : m->i) b->mesh.i.push_back(first + i);
        };
        const float x1 = (float)w - 1, z1 = (float)l - 1;
        for (auto n : {"corner", "top_corner"}) { put(n, 0, 0, 0); put(n, 0, z1, 1); put(n, x1, z1, 2); put(n, x1, 0, 3); }
        for (auto n : {"edge", "top_edge"}) { for (int i = 0; i + 1 < w; ++i) { put(n, i + .5f, 0, 0); put(n, i + .5f, z1, 2); } for (int i = 0; i + 1 < l; ++i) { put(n, 0, i + .5f, 1); put(n, x1, i + .5f, 3); } }
        for (int i = 0; i + 1 < w; ++i) for (int j = 0; j + 1 < l; ++j) put("top", i + .5f, j + .5f, 0);
        b->flat = b->mesh.v.empty(); return k = b;
    }

    static V3 turn(const Comp& c, V3 p) {
        const int* r = c.rot;
        return {r[0] * p.x + r[3] * p.y + r[6] * p.z, r[1] * p.x + r[4] * p.y + r[7] * p.z, r[2] * p.x + r[5] * p.y + r[8] * p.z};
    }
    static V3 place(const Comp& c, V3 p) { return turn(c, p) + V3{(float)c.pos.x, (float)c.pos.y, (float)c.pos.z}; }
    static int sideOf(V3 n) {
        for (int a = 0; a < 3; ++a) for (int s = 0; s < 2; ++s) if ((&n.x)[a] * (s ? -1 : 1) > 0.99f) return a * 2 + s;
        return -1;
    }

    // paint: 0 a color per kind of block, 1 as painted. shade: overrides the color of a hull face by its direction (flight overlay), 0 leaves it.
    typedef std::function<u32(const Comp&)> CompColor;
    typedef std::function<u32(const Comp&, V3)> Shade;
    struct Built { std::vector<Map3D::Vertex> vb; std::vector<u32> ib, glass; int cubes = 0, unknown = 0; bool full = false; };

    Built build(const Proc& P, const Vehicle& v, int body, int cutAxis, int cut, bool paint, const CompColor& classColor, const Shade& shade, const std::atomic<bool>* stop = nullptr) {
        Built out;
        std::unordered_set<u64> covered;
        std::vector<std::shared_ptr<const Look>> art(v.comps.size());
        auto shown = [&](const Comp& c) { return (body < 0 || c.body == body) && !(cutAxis >= 0 && (&c.pos.x)[cutAxis] > cut); };
        auto key = [](V3i p, int side) { return ((u64)(p.x + (1 << 19)) << 43 | (u64)(p.y + (1 << 19)) << 23 | (u64)(p.z + (1 << 19)) << 3) | (u64)side; };
        for (size_t i = 0; i < v.comps.size(); ++i) {
            if (stop && *stop) return out;
            auto& c = v.comps[i];
            if (!shown(c) || !c.def) continue;
            art[i] = c.mc >= 0 && c.mc < (int)v.mcs.size() ? board(*c.def, v.mcs[c.mc].w, v.mcs[c.mc].l) : look(P, *c.def);
            for (auto& f : art[i]->faces) if (f.side >= 0) covered.insert(key(c.world(f.cell), sideOf(turn(c, f.n))));
        }
        for (size_t i = 0; i < v.comps.size(); ++i) {
            if (stop && *stop) return out;
            auto& c = v.comps[i];
            if (!art[i]) continue;
            const Look& k = *art[i];
            if (k.flat) { out.cubes++; out.unknown += !k.known; continue; }
            u32 colors[3]; if (c.paint) memcpy(colors, c.paint->color, 12); else if (!P.read(c.addr + C_COLORS, colors, 12)) for (u32& q : colors) q = c.color;
            std::vector<u32> own;
            struct { u64 p; u32 n; } list{};
            if (paint && c.paint) own = c.paint->faces;
            else if (paint && !k.faces.empty() && P.read(c.addr + C_FACES, &list, 12) && Proc::isPtr(list.p) && list.n && list.n < 4096) { own.resize(list.n); if (!P.read(list.p, own.data(), list.n * 4)) own.clear(); }
            const u32 plain = paint ? colors[0] : classColor(c);
            for (auto& f : k.faces) {
                V3 n = turn(c, f.n);
                if (f.side >= 0) {
                    const int s = sideOf(n); V3i q = c.world(f.cell); (&q.x)[s / 2] += s & 1 ? -1 : 1;
                    if (covered.count(key(q, s ^ 1))) continue;
                }
                u32 col = f.slot < (int)own.size() ? own[f.slot] : plain;
                if (u32 over = shade ? shade(c, n) : 0) col = over;
                const u32 first = (u32)out.vb.size();
                for (auto& p : f.p) out.vb.push_back(vertex(place(c, p), n, col, (int)i));
                for (u32 t = 2; t < f.p.size(); ++t) for (u32 q : {0u, t - 1, t}) out.ib.push_back(first + q);
            }
            const u32 over = shade ? shade(c, {0, 0, 0}) : 0;
            auto put = [&](const Mesh& m, float spin) {
                if (m.v.empty()) return;
                if (out.vb.size() + m.v.size() > MOST_VERTICES) { out.full = true; return; }
                const u32 first = (u32)out.vb.size(); const float s = sinf(spin), t = cosf(spin);
                auto way = [&](V3 p) { return spin ? V3{p.x * t + p.z * s, p.y, p.z * t - p.x * s} : p; };
                for (auto& p : m.v) out.vb.push_back(vertex(place(c, way(p.p)), turn(c, way(p.n)), over ? over : isSlot(p.color) ? (paint ? colors[p.color & 15] : plain) : p.color, (int)i));
                for (u32 q : m.i) out.ib.push_back(first + q);
                for (u32 q : m.glass) { out.glass.push_back(first + q); if (!over) out.vb[first + q].color = (out.vb[first + q].color & 0xFFFFFFu) | 0x60000000u; }
            };
            put(k.mesh, 0);
            if (k.blade.v.empty()) continue;
            const u32 all = c.paint ? c.paint->blades : P.rd<u32>(c.addr + C_BLADES), left = c.paint ? ~0u : P.rd<u32>(c.addr + C_BLADES_LEFT);
            for (u32 b = 0; b < all && b < 32; ++b) if (left >> b & 1) put(k.blade, b * 6.2831853f / all);
        }
        return out;
    }
    static float num(const std::string& s) { return s.empty() ? 0.f : (float)atof(s.c_str()); }
    static V3 vec(const std::string& s) { V3 v; for (int a = 0; a < 3; ++a) { const char n[] = {" xyz"[a + 1], '=', '"', 0}; size_t i = s.find(n); if (i != std::string::npos) (&v.x)[a] = (float)atof(s.c_str() + i + 3); } return v; }
    void clear() { looks.clear(); boards.clear(); files.clear(); missing = 0; }

private:
    std::unordered_map<u64, std::shared_ptr<const Look>> looks; std::unordered_map<int, std::shared_ptr<const Look>> boards;
    std::unordered_map<std::string, std::shared_ptr<const Mesh>> files;
    std::string of;                                              // block whose meshes are being read

    static Map3D::Vertex vertex(V3 p, V3 n, u32 color, int comp) {
        Map3D::Vertex x{}; x.p[0] = p.x; x.p[1] = p.y; x.p[2] = p.z; x.n[0] = n.x; x.n[1] = n.y; x.n[2] = n.z; x.uv[0] = x.uv[1] = 0.5f; x.color = color | 0xFF000000u; x.comp = comp; return x;
    }
    static std::string readFile(const std::string& path) {
        std::string s; FILE* f = fopen(path.c_str(), "rb"); if (!f) return s;
        char b[65536]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0 && s.size() < (64u << 20)) s.append(b, n);
        fclose(f); return s;
    }
    // The attributes of <definition>, and those small elements that only hold a position.
    std::map<std::string, std::string> attributes(const std::string& key) const {
        std::map<std::string, std::string> r;
        if (key.empty() || key.find_first_of("/\\:.") != std::string::npos) return r;
        const std::string s = readFile(rom + "\\rom\\data\\definitions\\" + key + ".xml");
        size_t a = s.find("<definition"), e = a == std::string::npos ? a : s.find('>', a);
        if (e == std::string::npos) return r;
        for (size_t i = a; i < e;) {
            size_t q = s.find("=\"", i); if (q == std::string::npos || q > e) break;
            size_t z = s.find('"', q + 2); if (z == std::string::npos) break;
            size_t n = q; while (n > a && !isspace((u8)s[n - 1])) --n;
            r[s.substr(n, q - n)] = s.substr(q + 2, z - q - 2); i = z + 1;
        }
        for (const char* n : {"constraint_pos_parent", "force_dir", "dynamic_rotation_axes"}) {
            size_t i = s.find(std::string("<") + n); if (i == std::string::npos) continue;
            size_t z = s.find('>', i); if (z != std::string::npos) r[n] = s.substr(i, z - i);
        }
        return r;
    }

    // One of the game's .mesh files: vertices of 28 bytes (position, color, normal), then 16-bit indices.
    std::shared_ptr<const Mesh> file(const std::string& name) {
        auto ix = lib ? lib->index() : nullptr; const BlockDef* bd = ix ? ix->find(of) : nullptr;
        const std::string id = (bd && bd->mod >= 0 ? std::to_string(bd->mod) + "|" : "") + name;
        auto it = files.find(id);
        if (it != files.end()) return it->second;
        std::string s; if (ix) s = lib->bytes(of, name); else { std::string path = rom + "\\rom\\" + name; for (char& c : path) if (c == '/') c = '\\'; s = readFile(path); }
        auto m = read(s); if (m->v.empty()) ++missing;
        files[id] = m;
        return m;
    }
public:
    static std::shared_ptr<Mesh> read(const std::string& s) {
        auto m = std::make_shared<Mesh>();
        u16 n = 0; u32 count = 0;
        if (s.size() > 18 && !memcmp(s.data(), "mesh", 4)) {
            memcpy(&n, &s[8], 2);
            const size_t at = 14 + n * (size_t)28;
            if (s.size() >= at + 4) memcpy(&count, &s[at], 4);
            if (count && count < 3000000 && s.size() >= at + 4 + count * (size_t)2) {
                for (u32 i = 0; i < n; ++i) {
                    const char* q = &s[14 + i * (size_t)28]; Point p; memcpy(&p.p, q, 12); memcpy(&p.color, q + 12, 4); memcpy(&p.n, q + 16, 12);
                    const u32 c = p.color & 0xFFFFFF;   // (255,125,0) and the like stand for the three paint colors
                    p.color = c == 0x007DFF ? paintSlot(0) : c == 0x007D9B ? paintSlot(1) : c == 0x007D37 ? paintSlot(2) : c | 0xFF000000u;
                    m->v.push_back(p);
                }
// Parts of the mesh, each with its own look: 0 solid, 1 glass, 2 light that only shows when the block is on.
                size_t p = at + 4 + count * (size_t)2; u16 parts = 0; if (s.size() >= p + 2) memcpy(&parts, &s[p], 2); p += 2;
                std::vector<u8> kind(count);
                for (u16 k = 0; k < parts && s.size() >= p + 40; ++k) {
                    u32 from, n3; u16 look, name; memcpy(&from, &s[p], 4); memcpy(&n3, &s[p + 4], 4); memcpy(&look, &s[p + 10], 2); memcpy(&name, &s[p + 38], 2); p += 40 + name + 12;
                    for (u64 i = from; i < std::min<u64>(count, (u64)from + n3); ++i) kind[i] = (u8)look;
                }
                for (u32 i = 0; i < count; ++i) { u16 q; memcpy(&q, &s[at + 4 + i * (size_t)2], 2); if (kind[i] != 2) (kind[i] == 1 ? m->glass : m->i).push_back(q < n ? q : 0); }
            }
        }
        return m;
    }
private:
    void add(const std::string& name, V3 at, V3 mir, Mesh& k) {
        if (name.empty()) return;
        auto m = file(name);
        const u32 first = (u32)k.v.size();
        auto fix = [&](V3 p) { return V3{p.x * mir.x, p.y * mir.y, p.z * mir.z}; };
        for (auto p : m->v) { p.p = fix(p.p) + V3{at.x * mir.x, at.y * mir.y, at.z * mir.z}; p.p = p.p * 4.f; p.n = fix(p.n); k.v.push_back(p); }
        for (u32 i : m->i) k.i.push_back(first + i);
        for (u32 i : m->glass) k.glass.push_back(first + i);
    }

    // Cuts a flat shape at a plane, keeps the side where dot(n, p) <= d.
    static void clip(std::vector<V3>& s, V3 n, float d) {
        std::vector<V3> r;
        for (size_t i = 0; i < s.size(); ++i) {
            const V3 a = s[i], b = s[(i + 1) % s.size()]; const float x = Dot(n, a) - d, y = Dot(n, b) - d;
            if (x <= 1e-4f) r.push_back(a);
            if ((x < -1e-4f && y > 1e-4f) || (x > 1e-4f && y < -1e-4f)) r.push_back(a + (b - a) * (x / (x - y)));
        }
        s.swap(r);
    }
    static V3 unit(V3 v) { float l = sqrtf(Dot(v, v)); return l > 0 ? v * (1 / l) : v; }

    // Hull blocks are cubes cut by one plane. The plane follows from the name of the block and the room it takes.
    static bool slope(const Def& d, V3 mir, V3& n, float& at) {
        int lo[3] = {99, 99, 99}, hi[3] = {-99, -99, -99};
        for (auto& q : d.voxels) for (int a = 0; a < 3; ++a) { lo[a] = std::min(lo[a], (&q.x)[a]); hi[a] = std::max(hi[a], (&q.x)[a]); }
        const float nx = (float)(hi[0] - lo[0] + 1), nz = (float)(hi[2] - lo[2] + 1);
        const auto has = [&](const char* t) { return d.key.find(t) != std::string::npos; };
        if (d.key.size() < 4 || !isdigit((u8)d.key[0]) || !isdigit((u8)d.key[1]) || d.key[2] != '_') return false;
        // u, w and h run from 0 to 1 away from the +x, +z and -y side
        if (has("invpyramid")) { n = {-1 / nx, 1, -1 / nz}; at = 1 + .5f - .5f / nx - .5f / nz; }   // u + w - (.5 - y) <= 1
        else if (has("pyramid")) { n = {-1 / nx, 1, -1 / nz}; at = 1 - .5f - .5f / nx - .5f / nz; }  // u + w + (y + .5) <= 1
        else if (has("wedge")) { n = {0, 1, -1 / nz}; at = 1 - .5f - .5f / nz; }
        else return false;
        n = {n.x * mir.x, n.y * mir.y, n.z * mir.z};
        return true;
    }

public:
    struct RawSide { V3i cell; int side, turn; int m[9]; int shape; };
    static void sideMatrix(RawSide& q) {   // the matrix the game makes from direction and rotation
        static const int A[6][3] = {{0, -1, 0}, {0, 1, 0}, {1, 0, 0}, {-1, 0, 0}, {1, 0, 0}, {1, 0, 0}}, C[6][3] = {{0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, -1, 0}, {0, 1, 0}};
        if (q.side < 0 || q.side > 5) { q.shape = 0; return; }
        q.m[3 + q.side / 2] = q.side & 1 ? -1 : 1; const int t = q.turn & 3;
        for (int i = 0; i < 3; ++i) { const int x = A[q.side][i], z = C[q.side][i]; q.m[i] = t == 0 ? x : t == 1 ? -z : t == 2 ? -x : z; q.m[6 + i] = t == 0 ? z : t == 1 ? x : t == 2 ? -z : -x; }
    }
private:
    void surfaces(const Proc& P, const Def& d, V3 mir, Look& k) const {
        std::vector<RawSide> all; const bool file = d.shape != nullptr;
        if (file) {
            for (auto& s : d.shape->sides) { RawSide q{s.at, s.side, s.turn, {}, s.shape}; sideMatrix(q); all.push_back(q); }
        } else {
            struct { u64 p; u32 cap, head, n; } r;
            if (!P.read(d.addr + DEF_SURFACES, &r, 20) || !Proc::isPtr(r.p) || !r.n || r.n > 4096 || r.cap > 65536 || r.n > r.cap) return;
            std::vector<u64> list(r.cap); if (!P.read(r.p, list.data(), r.cap * 8ull)) return;
            for (u32 i = 0; i < r.n; ++i) { RawSide q{}; if (!P.read(list[(r.head + i) % r.cap], &q, sizeof q)) q.shape = 0; all.push_back(q); }
        }
        // From a file the shape is made as it is written and flipped at the end, the game's memory has it flipped already.
        const V3 one{1, 1, 1}, how = file ? one : mir;
        V3 sn; float sd = 0; const bool cut = slope(d, how, sn, sd);
        for (u32 i = 0; i < all.size(); ++i) {
            const RawSide& q = all[i];
            if (q.shape <= 0 || q.shape > 64) continue;
            Face f; f.cell = q.cell; f.slot = (int)i;
            const V3 mid{(float)q.cell.x, (float)q.cell.y, (float)q.cell.z};
            const bool straight = q.shape <= 5 || (q.shape >= 9 && q.shape <= 20);
            V3 n;
            if (straight) { if (q.side < 0 || q.side > 5) continue; (&n.x)[q.side / 2] = q.side & 1 ? -1.f : 1.f; }
            else if (cut) n = unit(sn);
            else { const float x = q.shape == 6 ? 0.f : -1.f; n = unit({q.m[0] * x + q.m[3] + q.m[6], q.m[1] * x + q.m[4] + q.m[7], q.m[2] * x + q.m[5] + q.m[8]}); }
            // a square through the cell, wide enough for a slope
            V3 a = fabsf(n.y) < .9f ? V3{0, 1, 0} : V3{0, 0, 1}, s{a.y * n.z - a.z * n.y, a.z * n.x - a.x * n.z, a.x * n.y - a.y * n.x}; s = unit(s);
            V3 t{n.y * s.z - n.z * s.y, n.z * s.x - n.x * s.z, n.x * s.y - n.y * s.x};
            V3 o = straight ? mid + n * .5f : cut ? mid + n * ((sd - Dot(sn, mid)) / sqrtf(Dot(sn, sn))) : mid + (q.shape == 8 ? n * .2886751f : q.shape == 7 ? n * -.2886751f : V3{});
            const float w = straight ? .5f : 3.f;
            f.p = {o + s * -w + t * -w, o + s * w + t * -w, o + s * w + t * w, o + s * -w + t * w};
            if (!straight) for (int x = 0; x < 3; ++x) for (int g = -1; g <= 1; g += 2) { V3 z; (&z.x)[x] = (float)g; clip(f.p, z, g * (&mid.x)[x] + .5f); }
            else if (cut && q.shape != 1 && q.shape != 3 && q.shape != 5) clip(f.p, sn, sd);
            else if (q.shape == 2) half(q.side, q.m, n, mid, f.p);
            else f.side = q.side;
            f.n = n;
            if (file) { auto fl = [&](V3 p) { return V3{p.x * mir.x, p.y * mir.y, p.z * mir.z}; }; for (auto& p : f.p) p = fl(p); f.n = fl(n); f.cell = {(int)(f.cell.x * mir.x), (int)(f.cell.y * mir.y), (int)(f.cell.z * mir.z)}; }
            if (f.p.size() >= 3) k.faces.push_back(f);
        }
    }
    // Half a square, on blocks that are not one of the hull shapes. Which half comes from the matrix, the same way the game picks its lift faces.
    static void half(int side, const int* m, V3 n, V3 mid, std::vector<V3>& p) {
        static const int row[6][3] = {{0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 1, 0}, {0, -1, 0}};
        static const signed char edge[6][4][3] = {   // the edges of the four quarters of each side
            {{0, 0, -1}, {0, 1, 0}, {0, 0, 1}, {0, -1, 0}}, {{0, 0, -1}, {0, -1, 0}, {0, 0, 1}, {0, 1, 0}}, {{0, 0, -1}, {-1, 0, 0}, {0, 0, 1}, {1, 0, 0}},
            {{0, 0, -1}, {1, 0, 0}, {0, 0, 1}, {-1, 0, 0}}, {{0, 1, 0}, {-1, 0, 0}, {0, -1, 0}, {1, 0, 0}}, {{0, -1, 0}, {-1, 0, 0}, {0, 1, 0}, {1, 0, 0}}};
        auto along = [&](int r) { int s = 0; for (int i = 0; i < 3; ++i) s += row[side][i] * m[r * 3 + i]; return s; };
        const int a = along(2), b = along(0), k = a == -1 ? 0 : a == 1 ? 2 : b == 1 ? 1 : 3;
        V3 e; for (int i = 0; i < 3; ++i) (&e.x)[i] = (float)(edge[side][k][i] + edge[side][(k + 1) % 4][i]);
        clip(p, e * -1.f, -Dot(e, mid));
    }
};
