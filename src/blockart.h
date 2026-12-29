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
#include "faceshapes.h"

struct BlockArt {
    enum { TYPE_SIGN = 28, TYPE_FORCE = 2, TYPE_WHEEL = 4, TYPE_WHEEL_ADV = 41, DEF_MIRROR = 0x40, DEF_SURFACES = 0x48, C_COLORS = 0x60, C_FACES = 0x70, C_SIGN = 0x1B8, C_BLADES = 0x264, C_BLADES_LEFT = 0x304, MOST_VERTICES = 7000000 };
    struct Point { V3 p, n; u32 color; };                        // voxels of the block; color FFFFFFFx: paint slot x
    struct Mesh { std::vector<Point> v; std::vector<u32> i, glass; };
    struct Face { std::vector<V3> p; V3 n; V3i cell; int side = -1, slot = 0; };  // side 0..5: a whole square, can be covered by a neighbour
    struct Look { Mesh mesh, blade; std::vector<Face> faces; std::map<std::string, std::string> attr; bool known = false; bool flat = false; int sign = -1; V3 mir{1, 1, 1}; };   // sign: the face with 9 x 9 squares of its own

    std::string rom;                                             // game folder
    std::function<bool(const std::string&, std::string&)> local; // files that are not saved yet, asked first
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
        surfaces(P, d, mir, *k); k->mir = mir; if (d.type == TYPE_SIGN) for (int f = 0; f < (int)k->faces.size(); ++f) if (k->faces[f].side >= 0 && k->faces[f].n.y * mir.y > .9f) k->sign = f;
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
            std::vector<u32> grid; if (paint && k.sign >= 0) { if (c.paint) grid = c.paint->grid; else grid = signColors(P, c.addr); if (grid.size() != 81) grid.clear(); }
            for (auto& f : k.faces) {
                V3 n = turn(c, f.n);
                if (f.side >= 0) {
                    const int s = sideOf(n); V3i q = c.world(f.cell); (&q.x)[s / 2] += s & 1 ? -1 : 1;
                    if (covered.count(key(q, s ^ 1))) continue;
                }
                u32 col = f.slot < (int)own.size() ? own[f.slot] : plain;
                if (u32 over = shade ? shade(c, n) : 0) col = over;
                else if (!grid.empty() && &f - k.faces.data() == k.sign) {   // squares run along x, then z. Those of one color in a row are one piece
                    const V3 mid{(float)f.cell.x, (float)f.cell.y, (float)f.cell.z};
                    for (int z = 0; z < 9; ++z) for (int x = 0; x < 9;) {
                        int e = x + 1; while (e < 9 && grid[z * 9 + e] == grid[z * 9 + x]) ++e; const float x0 = (x / 9.f - .5f) * k.mir.x, x1 = (e / 9.f - .5f) * k.mir.x, z0 = (z / 9.f - .5f) * k.mir.z, z1 = ((z + 1) / 9.f - .5f) * k.mir.z, y = .5f * k.mir.y; const u32 first = (u32)out.vb.size();
                        for (auto& q : {V3{x0, y, z0}, V3{x0, y, z1}, V3{x1, y, z1}, V3{x1, y, z0}}) out.vb.push_back(vertex(place(c, mid + q), n, grid[z * 9 + x], (int)i)); for (u32 q : {0u, 1u, 2u, 0u, 2u, 3u}) out.ib.push_back(first + q); x = e;
                    }
                    continue;
                }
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
    // The 81 colors of a sign in the running game.
    static std::vector<u32> signColors(const Proc& P, u64 comp) { struct { u64 p; u32 n; } q{}; std::vector<u32> o; if (P.read(comp + C_SIGN, &q, 12) && Proc::isPtr(q.p) && q.n == 81) { o.resize(81); if (!P.read(q.p, o.data(), 81 * 4)) o.clear(); } return o; }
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
        std::string s; if (local && local(name, s)) {} else if (ix) s = lib->bytes(of, name); else { std::string path = rom + "\\rom\\" + name; for (char& c : path) if (c == '/') c = '\\'; s = readFile(path); }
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

    static V3 unit(V3 v) { float l = sqrtf(Dot(v, v)); return l > 0 ? v * (1 / l) : v; }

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
        for (u32 i = 0; i < all.size(); ++i) {
            const RawSide& q = all[i]; if (q.shape <= 0 || q.side < 0 || q.side > 5) continue;
            const V3 mid{(float)q.cell.x, (float)q.cell.y, (float)q.cell.z}, X{(float)q.m[0], (float)q.m[1], (float)q.m[2]}, N{(float)q.m[3], (float)q.m[4], (float)q.m[5]}, Z{(float)q.m[6], (float)q.m[7], (float)q.m[8]};
            const FaceShape* fs = nullptr; for (auto& t : kFaceShapes) if (t.id == q.shape) fs = &t; if (!fs && q.shape > 5) continue;
            Face f; f.cell = q.cell; f.slot = (int)i;
            if (fs) { for (int j = 0; j < fs->n; ++j) f.p.push_back(mid + X * (fs->p[j][0] * .25f) + N * (fs->p[j][1] * .25f) + Z * (fs->p[j][2] * .25f)); const V3 e = f.p[1] - f.p[0], g = f.p[2] - f.p[0]; f.n = unit({e.y * g.z - e.z * g.y, e.z * g.x - e.x * g.z, e.x * g.y - e.y * g.x}); if (Dot(f.n, N) < 0) f.n = f.n * -1.f; }
            else { for (auto& c : {V3{-.5f, .5f, -.5f}, V3{-.5f, .5f, .5f}, V3{.5f, .5f, .5f}, V3{.5f, .5f, -.5f}}) f.p.push_back(mid + X * c.x + N * c.y + Z * c.z); f.n = N; f.side = q.side; }
            if (file) { auto fl = [&](V3 p) { return V3{p.x * mir.x, p.y * mir.y, p.z * mir.z}; }; for (auto& p : f.p) p = fl(p); f.n = fl(f.n); f.cell = {(int)(f.cell.x * mir.x), (int)(f.cell.y * mir.y), (int)(f.cell.z * mir.z)}; }
            if (f.p.size() >= 3) k.faces.push_back(f);
        }
    }
};
