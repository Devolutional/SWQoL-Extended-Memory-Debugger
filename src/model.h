// Turns raw memory into vehicles, bodies, components, logic nodes and microcontrollers.
#pragma once
#include "mem.h"
#include <array>
#include <cmath>
#include <cstdarg>
#include <functional>

inline std::string Fmt(const char* f, ...) {
    char b[1024]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); return b;
}

// ---------------------------------------------------------------- memory layout (Stormworks v1.15.33)
// Verified against live objects and identical in stormworks64.exe and server64.exe.
// The first four are re-detected automatically if a game update moves them.
struct Layout {
    u32 compBody = 0x28, bodyComps = 0x398, bodyVehicle = 0x1F8, compSlots = 0xB8;
    int samples = 0, okBody = 0, okVehicle = 0;
    bool shifted = false, direct = false;  // direct: vehicles come from the game's own vehicle list
    bool good() const { return samples > 0 && okBody * 10 >= samples * 5; }
};
namespace L {
// component
enum { C_VOXEL = 0x18, C_ROT = 0x30, C_DEF = 0x58, C_COLOR = 0x60, C_NAME = 0xA8, C_READ = 0x130 };
// body
enum { B_CENTER = 0x6C8 /* of mass, metres, vehicle axes: B_XFORM is the place of this point */, B_XFORM = 0x0, B_AABB = 0x2F0, B_VOXCOUNT = 0x350, B_MASS = 0x6D4, B_ID = 0x1424 };
// vehicle
enum { V_BODIES = 0x0, V_XFORM = 0x190, V_MAINBODY = 0x294 /* id of the heaviest body, not the vehicle's id */, V_MASS = 0x29C, V_NAME = 0x2C8 };
// physics object (body + B_PHYS)
enum { B_PHYS = 0x6C0, PH_LINVEL = 0x98, PH_ANGVEL = 0xA4 };
// static path to the running world. RVA is for stormworks64.exe v1.15.33 only and is checked against class names before use.
enum : u32 { KERNEL_RVA = 0xDD2350, KERNEL_STAMP = 0x6B21AD68 };
enum { APP_KERNEL = 0x5E58, APP_VTABLE = 0xDB0, APP_STATE = 0xA808, STATE_SCENE = 0x12060, SCENE_VEHICLES = 0x4D48 };
enum { VE_REMOVED = 0x0 /* one byte, the next three are never written */, VE_ID = 0x4, VE_VEHICLE = 0x8, VE_TYPE = 0x10, VE_IS_VEHICLE = 5 };
// definition
enum { D_NODES = 0x78, D_VOXELS = 0xA8, D_TYPE = 0x2AC, D_MASS = 0x2B0, D_KEY = 0x288, D_NAME = 0x298, D_DESC = 0x2C0, D_VOXSTRIDE = 0x3C };
// logic node description (part of a definition or of a microcontroller)
enum { N_LABEL = 0x0, N_DESC = 0x10, N_POS = 0x20, N_MODE = 0x30, N_TYPE = 0x34, N_BRIDGE = 0x48 };
// slots
enum { S_VALUE = 0x18, S_NODE_LOGIC = 0x10, S_NODE_OTHER = 0x18, S_LINKS = 0x20, S_COMPOSITE = 0x18, S_COMPOSITE_LINKS = 0xA0 };
// microcontroller component
enum { M_NAME = 0x168, M_DESC = 0x178, M_W = 0x188, M_L = 0x18C, M_IO = 0x190, M_COMPS = 0x258, M_BRIDGES = 0x270 };
// element inside a microcontroller
enum { E_ID = 0x8, E_X = 0xC, E_Y = 0x10, E_OUTS = 0x20, E_INS = 0x38 };
enum { P_COMP = 0x8, P_INDEX = 0x10, P_SRCID = 0x18, P_SRC = 0x30, P_IN_VALUE = 0x38, P_OUT_VALUE = 0x20 };
}

enum FieldType : u8 { FT_F32, FT_I32, FT_BOOL, FT_STR, FT_PROP };
struct FieldDef { const char* cls; const char* name; u32 off; FieldType type; };
#include "fieldmap.inc"

const u32 kKnownStamps[] = {0x6B21AD68u /* stormworks64.exe v1.15.33 */, 0x6B21ADECu /* server64.exe v1.15.33 */};

enum Kind : u8 { K_BOOL, K_NUMBER, K_COMPOSITE, K_VIDEO, K_AUDIO, K_ELECTRIC, K_FLUID, K_TORQUE, K_ROPE, K_UNKNOWN };
inline const char* KindName(int k) {
    static const char* n[] = {"On/Off", "Number", "Composite", "Video", "Audio", "Electric", "Fluid", "Torque", "Rope", "?"};
    return n[std::min(k, 9)];
}

struct Val {  // one live reading
    bool ok = false;
    float num = 0;       // number, or 0/1 for on/off
    u32 mask = 0;        // composite on/off channels
    float ch[32] = {};   // composite number channels
};
inline bool BadF(float f) { return std::isnan(f) || std::isinf(f); }

struct V3i { int x = 0, y = 0, z = 0; };

struct BlockShape;
struct Def {
    u64 addr = 0;
    std::string key, name, desc;
    float mass = 0;
    int type = 0;
    std::vector<V3i> voxels;
    std::shared_ptr<const BlockShape> shape;   // only for vehicles read from a file: what its definition says
    int mirror = 0;                            // one bit per flipped axis
};
struct FilePaint { u32 color[3]; std::vector<u32> faces, grid; u32 blades = 4; };
struct NodeDesc { std::string label, desc; V3i pos; int mode = 0, type = 0; };

struct Slot {
    u64 addr = 0;
    Kind kind = K_UNKNOWN;
    bool output = false, exists = false;  // exists: the block actually exposes this node
    int comp = -1, body = -1;
    V3i pos;                              // voxel position inside the body
    std::string label;
    int source = -1;                      // for inputs: index of the driving output
    std::vector<int> targets;             // for outputs
};
struct Comp {
    u64 addr = 0;
    std::string cls;   // class name without the c_scene_vehicle_component_ prefix
    int body = 0;
    V3i pos;
    int rot[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    u32 color = 0xFFFFFFFF;
    std::string custom;
    std::shared_ptr<const Def> def;
    int slot0 = 0, slotN = 0;
    int mc = -1;
    std::shared_ptr<const FilePaint> paint;    // only for vehicles read from a file
    V3i world(V3i p) const {
        return {pos.x + rot[0] * p.x + rot[3] * p.y + rot[6] * p.z,
                pos.y + rot[1] * p.x + rot[4] * p.y + rot[7] * p.z,
                pos.z + rot[2] * p.x + rot[5] * p.y + rot[8] * p.z};
    }
    std::string title() const {
        std::string n = def && !def->name.empty() ? def->name : cls;
        return custom.empty() || custom == n ? n : mc >= 0 ? custom : custom + " (" + n + ")";
    }
};

struct McPin {
    u64 addr = 0;
    Kind kind = K_UNKNOWN;
    bool output = false;
    int elem = -1, index = 0;
    int srcPin = -1;
};
struct McField { std::string name; u64 addr = 0; FieldType type = FT_F32; };  // a setting or memory of an element
struct McElem {
    u64 addr = 0;
    std::string cls;  // without c_microprocessor_component_
    int id = 0;
    float x = 0, y = 0;
    std::vector<int> ins, outs;  // pin indices
    std::string info;            // name / expression / constant for quick reading
    std::string script;
    std::vector<McField> fields;
    std::string io;              // label of the outside node for bridges
};
struct Mc {
    int comp = -1;
    std::string name, desc;
    int w = 0, l = 0;
    std::vector<McElem> elems;
    std::vector<McPin> pins;
};
// Local voxels a component covers. Microcontrollers get theirs from the board size.
inline std::vector<V3i> Footprint(const Comp& c, const std::vector<Mc>& mcs) {
    if (c.mc < 0) return c.def->voxels;
    std::vector<V3i> r;
    const Mc& m = mcs[c.mc];
    for (int x = 0; x < std::max(1, std::min(m.w, 64)); ++x) for (int z = 0; z < std::max(1, std::min(m.l, 64)); ++z) r.push_back({x, 0, z});
    return r;
}
// A microcontroller weighs its definition's mass for every block of its board.
inline float CompMass(const Comp& c, const std::vector<Mc>& mcs) { return c.def ? c.def->mass * (c.mc >= 0 ? (float)Footprint(c, mcs).size() : 1.f) : 0.f; }
struct Body {
    u64 addr = 0;
    int id = 0, comps = 0, voxels = 0;
    float mass = 0;
    double m[16] = {};
    float lin[3] = {}, ang[3] = {};  // m/s and rad/s from the physics engine
    float speed() const { return sqrtf(lin[0] * lin[0] + lin[1] * lin[1] + lin[2] * lin[2]); }
};
struct Vehicle {
    u64 addr = 0;
    int id = -1;          // the vehicle_id addon scripts use, -1 if the vehicle is not in the world's list
    bool listed = false;  // in the world's list
    std::string name;
    float mass = 0;
    std::vector<Body> bodies;
    std::vector<Comp> comps;
    std::vector<Slot> slots;
    std::vector<Mc> mcs;
    u32 signature = 0;
    int links = 0;
};
struct Snapshot {
    u64 serial = 0;
    std::vector<std::shared_ptr<const Vehicle>> vehicles;
    Layout layout;
    double scanMs = 0, buildMs = 0;
    u64 scanned = 0;
    int stale = 0;  // freed leftovers that were rejected
    int listed = 0, removed = 0, empty = 0, others = 0;  // the world's list: vehicles, despawning, without bodies, other objects
};

struct Ring { u64 data = 0; u32 cap = 0, head = 0, count = 0; };

class Builder {
public:
    explicit Builder(std::shared_ptr<Proc> p) : P(std::move(p)) {
        const std::string pre = "c_scene_vehicle_component_";
        for (auto& v : P->vt) {
            if (v.second.cls.compare(0, pre.size(), pre) == 0) compVt.push_back(v.first);
            if (v.second.cls == "c_application_state_game") stateVt = v.first;
        }
    }
    std::shared_ptr<Proc> P;
    std::vector<u64> compVt;
    u64 stateVt = 0;
    u64 scene = 0;  // c_scene of the running game, 0 while unknown
    Layout lay;

    // ---- small readers
    bool ring(u64 a, Ring& r) const {
        struct { u64 d; u32 cap, head, count; } z;
        if (!P->read(a, &z, 20) || !Proc::isPtr(z.d) || !z.cap || z.cap > (1u << 22) || z.count > z.cap || z.head > z.cap) return false;
        r = {z.d, z.cap, z.head, z.count};
        return true;
    }
    std::vector<u64> ringPtrs(u64 a) const {
        Ring r;
        std::vector<u64> out;
        if (!ring(a, r) || !r.count) return out;
        std::vector<u64> all(r.cap);
        P->readLoose(r.data, (u8*)all.data(), r.cap * 8ull);
        out.reserve(r.count);
        for (u32 i = 0; i < r.count; ++i) out.push_back(all[(r.head + i) % r.cap]);
        return out;
    }
    std::string str(u64 a, u32 maxLen = 65536) const {
        struct { u64 p; u32 len, cap; } z;
        if (!P->read(a, &z, 16) || !Proc::isPtr(z.p) || z.len > z.cap || !z.len || z.len > maxLen) return {};
        std::string s(z.len, 0);
        return P->read(z.p, &s[0], z.len) ? s : std::string();
    }
    std::string text(u64 a, u32 maxLen = 4096) const {  // printable strings only
        std::string s = str(a, maxLen);
        for (unsigned char c : s) if (c < 32 && c != '\n' && c != '\t' && c != '\r') return {};
        return s;
    }
    std::string cls(u64 obj) const { auto* v = P->classOf(P->ptr(obj)); return v ? v->cls : std::string(); }

    static std::string strip(const std::string& s, const char* pre) {
        size_t n = strlen(pre);
        return s.compare(0, n, pre) == 0 ? s.substr(n) : s;
    }

    // ---- the game's own list of vehicles
    bool sceneOk(u64 sc) const {
        if (!sc || cls(sc) != "c_scene") return false;
        Ring r; if (ring(sc + L::SCENE_VEHICLES, r)) return true;
        struct { u64 d; u32 cap, head, count; } z;  // the list has no storage while there is not a single vehicle
        return P->read(sc + L::SCENE_VEHICLES, &z, 20) && !z.count && (!z.d || Proc::isPtr(z.d)) && z.cap < (1u << 22);
    }
    u64 findScene() const {
        if (P->stamp != L::KERNEL_STAMP) return 0;
        u64 k = P->ptr(P->base + L::KERNEL_RVA);
        if (!Proc::isPtr(k)) return 0;
        u64 app = k - L::APP_KERNEL;
        if (cls(app + L::APP_VTABLE) != "c_application") return 0;
        u64 st = P->ptr(app + L::APP_STATE);
        if (cls(st) != "c_application_state_game" || !sceneOk(st + L::STATE_SCENE)) return 0;
        return st + L::STATE_SCENE;
    }
    std::vector<u64> sceneVehicles(Snapshot* info = nullptr) {
        std::vector<u64> out;
        ids.clear();
        int removed = 0, empty = 0, others = 0;
        for (u64 e : ringPtrs(scene + L::SCENE_VEHICLES)) {
            struct { u8 removed, pad[3]; int id; u64 veh; u32 type; } z;
            if (!P->read(e, &z, 20)) continue;
            if (z.type != L::VE_IS_VEHICLE) { others++; continue; }
            if (z.removed) { removed++; continue; }
            Ring r;
            if (!Proc::isPtr(z.veh) || !ring(z.veh, r) || !r.count) { empty++; continue; }
            if (ids.emplace(z.veh, z.id).second) out.push_back(z.veh);
        }
        if (info) { info->listed = (int)out.size(); info->removed = removed; info->empty = empty; info->others = others; }
        return out;
    }
    // Confirms the block layout on vehicles taken from the game's list.
    bool checkDirect(const std::vector<u64>& vehicles) {
        Layout l;
        l.direct = true;
        for (u64 v : vehicles)
            for (u64 b : ringPtrs(v)) {
                l.okVehicle += P->ptr(b + l.bodyVehicle) == v;
                auto cs = ringPtrs(b + l.bodyComps);
                for (size_t i = 0; i < cs.size() && l.samples < 400; i += std::max<size_t>(1, cs.size() / 20)) {
                    l.samples++;
                    l.okBody += P->ptr(cs[i] + l.compBody) == b && cls(cs[i]).compare(0, 26, "c_scene_vehicle_component_") == 0;
                }
            }
        if (l.samples && l.okBody * 10 < l.samples * 9) return false;
        lay = l;
        return true;
    }

    // ---- layout detection: a component must be listed by the body it points to, a body by its vehicle
    static bool has(const std::vector<u64>& v, u64 x) { return std::find(v.begin(), v.end(), x) != v.end(); }

    void calibrate(const std::vector<Proc::Hit>& hits) {
        std::vector<u64> s;
        size_t step = std::max<size_t>(1, hits.size() / 400);
        for (size_t i = 0; i < hits.size(); i += step) s.push_back(hits[i].addr);
        Layout def;
        auto test = [&](u32 cb, u32 bc) {
            std::unordered_map<u64, std::vector<u64>> cache;
            int ok = 0;
            for (u64 c : s) {
                u64 b = P->ptr(c + cb);
                if (!Proc::isPtr(b)) continue;
                auto it = cache.find(b);
                if (it == cache.end()) it = cache.emplace(b, ringPtrs(b + bc)).first;
                ok += has(it->second, c);
            }
            return ok;
        };
        lay = def;
        lay.samples = (int)s.size();
        lay.okBody = test(def.compBody, def.bodyComps);
        // Freed blocks keep stale vtables, so 100% is not expected. Search nearby only if almost nothing matches.
        if (s.size() >= 5 && lay.okBody * 20 < lay.samples) {
            std::vector<u64> few(s.begin(), s.begin() + std::min<size_t>(s.size(), 60));
            std::swap(s, few);
            int best = 0;
            for (u32 cb = 0x18; cb <= 0x60; cb += 8)
                for (u32 bc = 0x200; bc <= 0x700; bc += 8) {
                    int k = test(cb, bc);
                    if (k > best) { best = k; lay.compBody = cb; lay.bodyComps = bc; }
                }
            std::swap(s, few);
            lay.okBody = test(lay.compBody, lay.bodyComps);
            lay.shifted = best > 0;
        }
        // vehicle pointer
        std::unordered_set<u64> bodies;
        for (u64 c : s) {
            u64 b = P->ptr(c + lay.compBody);
            if (Proc::isPtr(b) && has(ringPtrs(b + lay.bodyComps), c)) bodies.insert(b);
        }
        auto vt = [&](u32 bv) { int ok = 0; for (u64 b : bodies) { u64 v = P->ptr(b + bv); ok += Proc::isPtr(v) && has(ringPtrs(v), b); } return ok; };
        lay.okVehicle = vt(lay.bodyVehicle);
        if (!bodies.empty() && !lay.okVehicle)
            for (u32 bv = 0x100; bv <= 0x400; bv += 8) {
                int k = vt(bv);
                if (k > lay.okVehicle) { lay.okVehicle = k; lay.bodyVehicle = bv; lay.shifted = true; }
            }
        // first slot list inside a component
        for (int d : {0, 8, -8, 16, -16, 24, -24}) {
            int ok = 0;
            for (u64 c : s) for (u64 q : ringPtrs(c + def.compSlots + d)) { ok += cls(q).compare(0, 21, "c_vehicle_logic_slot_") == 0; break; }
            if (ok) { lay.compSlots = def.compSlots + d; lay.shifted |= d != 0; break; }
        }
    }

    // ---- definitions and node descriptions are shared and never change while the game runs
    std::shared_ptr<const Def> definition(u64 a) {
        auto it = defs.find(a);
        if (it != defs.end()) return it->second;
        auto d = std::make_shared<Def>();
        d->addr = a;
        if (Proc::isPtr(a)) {
            d->key = text(a + L::D_KEY, 200); d->mirror = P->rd<int>(a + 0x40) & 7;
            d->name = text(a + L::D_NAME, 200);
            d->desc = text(a + L::D_DESC, 1000);
            d->mass = P->rd<float>(a + L::D_MASS);
            d->type = P->rd<int>(a + L::D_TYPE);
            Ring r;
            if (!d->key.empty() && ring(a + L::D_VOXELS, r) && r.count <= 20000) {
                std::vector<u8> z((size_t)r.cap * L::D_VOXSTRIDE);
                P->readLoose(r.data, z.data(), z.size());
                for (u32 i = 0; i < r.count; ++i) {
                    V3i v; memcpy(&v, &z[((r.head + i) % r.cap) * (size_t)L::D_VOXSTRIDE], 12);
                    if (abs(v.x) < 200 && abs(v.y) < 200 && abs(v.z) < 200) d->voxels.push_back(v);
                }
            }
        }
        if (d->voxels.empty()) d->voxels.push_back({0, 0, 0});
        if (!d->key.empty()) defs[a] = d;
        return d;
    }
    NodeDesc node(u64 a) const {
        NodeDesc n;
        if (!Proc::isPtr(a)) return n;
        n.label = text(a + L::N_LABEL, 200);
        n.desc = text(a + L::N_DESC, 1000);
        n.pos = P->rd<V3i>(a + L::N_POS);
        n.mode = P->rd<int>(a + L::N_MODE);
        n.type = P->rd<int>(a + L::N_TYPE);
        return n;
    }

    static bool slotClass(const std::string& c, Kind& k, bool& out) {
        out = false;
        if (c == "c_vehicle_electric_slot") { k = K_ELECTRIC; return true; }
        if (c == "c_vehicle_fluid_slot") { k = K_FLUID; return true; }
        if (c == "c_vehicle_torque_slot") { k = K_TORQUE; return true; }
        if (c == "c_vehicle_rope_slot") { k = K_ROPE; return true; }
        return ioClass(strip(c, "c_vehicle_logic_slot_"), k, out);
    }
    static bool ioClass(const std::string& s, Kind& k, bool& out) {
        std::string t;
        if (s.compare(0, 6, "input_") == 0) { out = false; t = s.substr(6); }
        else if (s.compare(0, 7, "output_") == 0) { out = true; t = s.substr(7); }
        else return false;
        k = t == "bool" ? K_BOOL : t == "f32" ? K_NUMBER : t == "composite" ? K_COMPOSITE : t == "video" ? K_VIDEO : t == "audio" ? K_AUDIO : K_UNKNOWN;
        return k != K_UNKNOWN;
    }

    // ---- live values
    Val slotValue(const Slot& s) const {
        Val v;
        if (s.kind == K_NUMBER) v.ok = P->read(s.addr + L::S_VALUE, &v.num, 4);
        else if (s.kind == K_BOOL) { u8 b = 0; v.ok = P->read(s.addr + L::S_VALUE, &b, 1); v.num = b ? 1.f : 0.f; }
        else if (s.kind == K_COMPOSITE) v.ok = P->read(s.addr + L::S_COMPOSITE, &v.mask, 4 + 128);
        return v;
    }
    Val pinValue(const McPin& p) const {
        Val v;
        u64 a = p.addr + (p.output ? L::P_OUT_VALUE : L::P_IN_VALUE);
        if (p.kind == K_NUMBER) v.ok = P->read(a, &v.num, 4);
        else if (p.kind == K_BOOL) { u8 b = 0; v.ok = P->read(a, &b, 1); v.num = b ? 1.f : 0.f; }
        else if (p.kind == K_COMPOSITE) v.ok = P->read(a, &v.mask, 4 + 128);
        return v;
    }

    struct FieldVal { const FieldDef* f; std::string text; };
    std::vector<FieldVal> fields(u64 obj, const std::string& fullCls) const {
        std::vector<FieldVal> out;
        for (auto& f : kFields) {
            if (fullCls != f.cls) continue;
            char b[64] = "?";
            std::string s;
            switch (f.type) {
                case FT_F32: snprintf(b, sizeof b, "%.6g", P->rd<float>(obj + f.off)); s = b; break;
                case FT_I32: snprintf(b, sizeof b, "%d", P->rd<int>(obj + f.off)); s = b; break;
                case FT_BOOL: s = P->rd<u8>(obj + f.off) ? "on" : "off"; break;
                case FT_STR: s = "\"" + text(obj + f.off) + "\""; break;
                case FT_PROP: {  // {text, float}
                    std::string t = text(obj + f.off, 200);
                    snprintf(b, sizeof b, "%.6g", P->rd<float>(obj + f.off + 0x10));
                    s = b;
                    if (!t.empty() && t != s) s += "   [" + t + "]";
                }
            }
            out.push_back({&f, s});
        }
        return out;
    }

    // ---- microcontroller
    Mc buildMc(u64 c, int compIndex) {
        Mc m;
        m.comp = compIndex;
        m.name = text(c + L::M_NAME, 500);
        m.desc = text(c + L::M_DESC, 2000);
        m.w = P->rd<int>(c + L::M_W);
        m.l = P->rd<int>(c + L::M_L);
        std::unordered_map<u64, std::string> ioLabel;
        for (u64 n : ringPtrs(c + L::M_IO)) ioLabel[P->ptr(n + L::N_BRIDGE)] = text(n + L::N_LABEL, 200);
        std::unordered_map<u64, int> pinAt;
        std::unordered_set<u64> seen;
        for (u32 list : {(u32)L::M_BRIDGES, (u32)L::M_COMPS})
            for (u64 e : ringPtrs(c + list)) {
                std::string full = cls(e);
                if (full.compare(0, 26, "c_microprocessor_component") || !seen.insert(e).second) continue;
                McElem el;
                el.addr = e;
                el.cls = strip(full, "c_microprocessor_component_");
                el.id = P->rd<int>(e + L::E_ID);
                el.x = P->rd<float>(e + L::E_X);
                el.y = P->rd<float>(e + L::E_Y);
                auto io = ioLabel.find(e);
                if (io != ioLabel.end()) el.io = io->second.empty() ? "(unnamed)" : io->second;
                int ei = (int)m.elems.size();
                for (int side = 0; side < 2; ++side) {
                    int k = 0;
                    for (u64 q : ringPtrs(e + (side ? L::E_OUTS : L::E_INS))) {
                        McPin p;
                        p.addr = q;
                        p.elem = ei;
                        p.index = k++;
                        if (!ioClass(strip(cls(q), "c_microprocessor_logic_node_"), p.kind, p.output)) continue;
                        pinAt[q] = (int)m.pins.size();
                        (side ? el.outs : el.ins).push_back((int)m.pins.size());
                        m.pins.push_back(p);
                    }
                }
                for (auto& f : fields(e, full)) {
                    if (!strcmp(f.f->name, "script")) { el.script = str(e + f.f->off, 1 << 20); continue; }
                    el.fields.push_back({f.f->name, e + f.f->off + (f.f->type == FT_PROP ? 0x10 : 0), f.f->type});
                    if (!el.info.empty()) el.info += "  ";
                    el.info += std::string(f.f->name) + "=" + f.text;
                }
                m.elems.push_back(std::move(el));
            }
        for (auto& p : m.pins)
            if (!p.output) {
                auto it = pinAt.find(P->ptr(p.addr + L::P_SRC));
                if (it != pinAt.end()) p.srcPin = it->second;
            }
        return m;
    }

    // ---- links of an output slot: a list of input slots. Offset differs per signal type, found once per class.
    std::vector<u64> linksOf(const Slot& s, u64 vtable) {
        if (s.kind == K_BOOL || s.kind == K_NUMBER) return ringPtrs(s.addr + L::S_LINKS);
        if (s.kind == K_COMPOSITE) return ringPtrs(s.addr + L::S_COMPOSITE_LINKS);
        auto it = linkOff.find(vtable);
        if (it != linkOff.end()) return ringPtrs(s.addr + it->second);
        u32 end = s.kind == K_AUDIO ? 0x60 : 0x250;
        for (u32 o = 0x18; o < end; o += 8) {
            auto r = ringPtrs(s.addr + o);
            if (r.empty() || r.size() > 4096) continue;
            Kind k; bool out;
            if (slotClass(cls(r[0]), k, out) && !out && k == s.kind) { linkOff[vtable] = o; return r; }
        }
        return {};
    }

    void readMotion(Body& b) const {
        P->read(b.addr + L::B_XFORM, b.m, sizeof b.m);
        b.mass = P->rd<float>(b.addr + L::B_MASS);
        u64 ph = P->ptr(b.addr + L::B_PHYS);
        if (Proc::isPtr(ph) && cls(ph).compare(0, 23, "mm_physics_scene_object") == 0) { P->read(ph + L::PH_LINVEL, b.lin, 12); P->read(ph + L::PH_ANGVEL, b.ang, 12); }
    }

    u32 signature(const std::vector<u64>& bodies) const {
        u32 h = 2166136261u;
        for (u64 b : bodies) {
            Ring r;
            ring(b + lay.bodyComps, r);
            for (u64 x : {b, (u64)r.count, r.data}) h = (h ^ (u32)(x ^ (x >> 32))) * 16777619u;
        }
        return h;
    }

    std::shared_ptr<const Vehicle> buildVehicle(u64 va, std::vector<u64> bodies) {
        auto v = std::make_shared<Vehicle>();
        v->addr = va;
        auto known = ids.find(va);
        if (known != ids.end()) { v->id = known->second; v->listed = true; }
        if (va) { v->mass = P->rd<float>(va + L::V_MASS); v->name = text(va + L::V_NAME, 300); }
        v->signature = signature(bodies);
        std::unordered_map<u64, int> slotAt;
        std::vector<u64> slotVt;
        for (u64 b : bodies) {
            Body bd;
            bd.addr = b;
            bd.id = P->rd<int>(b + L::B_ID);
            bd.mass = P->rd<float>(b + L::B_MASS);
            bd.voxels = P->rd<int>(b + L::B_VOXCOUNT);
            readMotion(bd);
            int bi = (int)v->bodies.size();
            for (u64 c : ringPtrs(b + lay.bodyComps)) {
                u8 z[L::C_READ];
                if (!P->read(c, z, sizeof z)) continue;
                u64 vt; memcpy(&vt, z, 8);
                auto* k = P->classOf(vt);
                if (!k || k->cls.compare(0, 26, "c_scene_vehicle_component_")) continue;
                Comp cp;
                cp.addr = c;
                cp.cls = strip(k->cls, "c_scene_vehicle_component_");
                cp.body = bi;
                memcpy(&cp.pos, z + L::C_VOXEL, 12);
                memcpy(cp.rot, z + L::C_ROT, 36);
                memcpy(&cp.color, z + L::C_COLOR, 4);
                u64 d; memcpy(&d, z + L::C_DEF, 8);
                cp.def = definition(d);
                u32 nl; memcpy(&nl, z + L::C_NAME + 8, 4);
                if (nl && nl < 1000) cp.custom = text(c + L::C_NAME, 1000);
                cp.slot0 = (int)v->slots.size();
                int ci = (int)v->comps.size();
                for (int li = 0; li < 5; ++li) {  // logic, fluid, torque, electric, rope
                    u32 off = lay.compSlots + li * 0x18, cnt;
                    if (off + 20 > sizeof z) break;
                    memcpy(&cnt, z + off + 16, 4);
                    if (!cnt || cnt > 1024) continue;
                    for (u64 s : ringPtrs(c + off)) {
                        Slot sl;
                        sl.addr = s;
                        u64 svt = P->ptr(s);
                        auto* sk = P->classOf(svt);
                        if (!sk || !slotClass(sk->cls, sl.kind, sl.output)) continue;
                        u64 nd = P->ptr(s + (sl.kind >= K_ELECTRIC ? L::S_NODE_OTHER : L::S_NODE_LOGIC));
                        sl.comp = ci;
                        sl.body = bi;
                        sl.pos = cp.pos;
                        if (Proc::isPtr(nd)) {
                            NodeDesc n = node(nd);
                            sl.exists = true;
                            sl.label = n.label;
                            sl.pos = cp.world(n.pos);
                            if (sl.kind >= K_ELECTRIC) sl.output = n.mode == 0;
                        }
                        slotAt[s] = (int)v->slots.size();
                        slotVt.push_back(svt);
                        v->slots.push_back(std::move(sl));
                    }
                }
                cp.slotN = (int)v->slots.size() - cp.slot0;
                if (cp.cls == "microprocessor") {
                    cp.mc = (int)v->mcs.size();
                    v->mcs.push_back(buildMc(c, ci));
                    if (cp.custom.empty()) cp.custom = v->mcs.back().name;
                }
                v->comps.push_back(std::move(cp));
                bd.comps++;
            }
            v->bodies.push_back(bd);
        }
        for (size_t i = 0; i < v->slots.size(); ++i) {
            Slot& s = v->slots[i];
            if (!s.output || s.kind > K_AUDIO) continue;
            for (u64 t : linksOf(s, slotVt[i])) {
                auto it = slotAt.find(t);
                if (it == slotAt.end()) continue;
                s.targets.push_back(it->second);
                v->slots[it->second].source = (int)i;
                v->links++;
            }
        }
        return v;
    }

    std::shared_ptr<Snapshot> scan(std::atomic<float>* progress, bool fullHeap = false) {
        auto now = [] { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return c.QuadPart * 1000.0 / f.QuadPart; };
        auto s = std::make_shared<Snapshot>();
        double t0 = now();
        if (!sceneOk(scene)) scene = findScene();
        if (scene && !fullHeap) {
            auto vs = sceneVehicles(s.get());
            if (checkDirect(vs)) {
                double t1 = now();
                for (u64 v : vs) { auto b = ringPtrs(v); if (!b.empty()) s->vehicles.push_back(buildVehicle(v, b)); }
                sortVehicles(*s);
                s->layout = lay;
                s->scanMs = t1 - t0;
                s->buildMs = now() - t1;
                return s;
            }
        }
        auto want = compVt;
        if (stateVt) want.push_back(stateVt);
        auto hits = P->scan(want, lay.compBody, progress, &s->scanned);
        for (auto& h : hits) if (h.vtable == stateVt && !scene && sceneOk(h.addr + L::STATE_SCENE)) scene = h.addr + L::STATE_SCENE;
        hits.erase(std::remove_if(hits.begin(), hits.end(), [&](const Proc::Hit& h) { return h.vtable == stateVt; }), hits.end());
        calibrate(hits);
        lay.direct = scene != 0;
        if (scene) sceneVehicles(s.get());
        double t1 = now();
        std::unordered_set<u64> live;
        std::unordered_set<u64> tried;
        std::vector<std::pair<u64, std::vector<u64>>> groups;  // vehicle -> bodies
        std::unordered_map<u64, size_t> gi;
        for (auto& h : hits) {
            u64 b = lay.shifted ? P->ptr(h.addr + lay.compBody) : h.body;
            if (!Proc::isPtr(b) || !tried.insert(b).second) continue;
            auto comps = ringPtrs(b + lay.bodyComps);
            size_t ok = 0;
            for (size_t i = 0; i < comps.size() && i < 8; ++i) ok += P->ptr(comps[i] + lay.compBody) == b;
            if (!ok) continue;
            live.insert(comps.begin(), comps.end());
            u64 va = P->ptr(b + lay.bodyVehicle);
            auto vb = Proc::isPtr(va) ? ringPtrs(va) : std::vector<u64>();
            if (!has(vb, b)) { va = 0; vb = {b}; }
            if (!va) { groups.push_back({0, vb}); continue; }
            if (gi.count(va)) continue;
            gi[va] = groups.size();
            groups.push_back({va, vb});
        }
        for (auto& h : hits) s->stale += !live.count(h.addr);
        for (auto& g : groups) s->vehicles.push_back(buildVehicle(g.first, g.second));
        sortVehicles(*s);
        s->layout = lay;
        s->scanMs = t1 - t0;
        s->buildMs = now() - t1;
        return s;
    }
    static void sortVehicles(Snapshot& s) {
        std::stable_sort(s.vehicles.begin(), s.vehicles.end(), [](auto& a, auto& b) { return a->comps.size() > b->comps.size(); });
    }
    // Returns true if the vehicle still matches the snapshot. gone is set when it despawned.
    bool unchanged(const Vehicle& v, std::vector<u64>& bodies, bool& gone) const {
        if (v.addr) bodies = ringPtrs(v.addr);
        else for (auto& b : v.bodies) bodies.push_back(b.addr);
        auto known = ids.find(v.addr);
        if (known != ids.end() && (!v.listed || known->second != v.id)) { gone = false; return bodies.empty(); }
        gone = bodies.empty() || (v.addr && P->ptr(bodies[0] + lay.bodyVehicle) != v.addr);
        if (!gone && !v.addr) { Ring r; gone = !ring(bodies[0] + lay.bodyComps, r) || !r.count; }
        return !gone && signature(bodies) == v.signature;
    }

private:
    std::unordered_map<u64, std::shared_ptr<const Def>> defs;
    std::unordered_map<u64, u32> linkOff;
    std::unordered_map<u64, int> ids;  // vehicle address -> vehicle id, from the last sceneVehicles()
};

// ---------------------------------------------------------------- automatic problem finder
struct Problem { int severity; std::string what; int comp, slot, mc, elem; };  // severity 2 error, 1 warning, 0 info


inline std::vector<Problem> FindProblems(const Vehicle& v, const std::function<Val(const Slot&)>& sv, const std::function<Val(const McPin&)>& pv) {
    std::vector<Problem> out;
    auto bad = [](const Val& x, Kind k, std::string& d) {
        if (!x.ok) return false;
        if (k == K_NUMBER && BadF(x.num)) { d = std::isnan(x.num) ? "NaN" : "infinite"; return true; }
        if (k == K_COMPOSITE) for (int i = 0; i < 32; ++i) if (BadF(x.ch[i])) { d = Fmt("%s on number channel %d", std::isnan(x.ch[i]) ? "NaN" : "infinite", i + 1); return true; }
        return false;
    };
    for (size_t i = 0; i < v.slots.size(); ++i) {
        const Slot& s = v.slots[i];
        if (!s.exists) continue;
        const Comp& c = v.comps[s.comp];
        std::string d;
        Val x = sv(s);
        if (bad(x, s.kind, d)) out.push_back({2, c.title() + " / " + s.label + ": value is " + d, s.comp, (int)i, -1, -1});
        if (!s.output && s.source < 0 && s.kind <= K_AUDIO)
            out.push_back({0, c.title() + " / " + s.label + ": " + KindName(s.kind) + " input is not connected", s.comp, (int)i, -1, -1});
        if (!s.output && s.source >= 0 && v.slots[s.source].kind != s.kind)
            out.push_back({2, c.title() + " / " + s.label + ": wired to a different signal type", s.comp, (int)i, -1, -1});
    }
    for (size_t m = 0; m < v.mcs.size(); ++m) {
        const Mc& mc = v.mcs[m];
        for (auto& p : mc.pins) {
            std::string d;
            if (p.output && bad(pv(p), p.kind, d))
                out.push_back({2, mc.name + " > " + mc.elems[p.elem].cls + Fmt(" #%d: output is ", mc.elems[p.elem].id) + d, mc.comp, -1, (int)m, p.elem});
        }
        for (size_t e = 0; e < mc.elems.size(); ++e) {
            const McElem& el = mc.elems[e];
            if (el.script.size() > 8000) out.push_back({1, mc.name + Fmt(" > Lua script #%d uses %d of 8192 characters", el.id, (int)el.script.size()), mc.comp, -1, (int)m, (int)e});
            // board inputs have no inner input, and writers only use as many inputs as they have channels
            if (el.cls.compare(0, 7, "bridge_") == 0 && el.cls.find("_input") != std::string::npos) continue;
            if (el.cls.compare(0, 15, "composite_write") == 0) continue;
            for (int p : el.ins)
                if (mc.pins[p].srcPin < 0) out.push_back({0, mc.name + " > " + el.cls + Fmt(" #%d: input %d is not connected", el.id, mc.pins[p].index + 1), mc.comp, -1, (int)m, (int)e});
        }
    }
    // two components sharing the same origin voxel in one body
    std::map<std::array<int, 4>, int> at;
    for (size_t i = 0; i < v.comps.size(); ++i) {
        const Comp& c = v.comps[i];
        auto r = at.insert({{c.body, c.pos.x, c.pos.y, c.pos.z}, (int)i});
        if (!r.second) out.push_back({1, c.title() + " and " + v.comps[r.first->second].title() + Fmt(" occupy the same voxel (%d, %d, %d)", c.pos.x, c.pos.y, c.pos.z), (int)i, -1, -1, -1});
    }
    for (auto& b : v.bodies)
        if (BadF(b.mass) || BadF((float)b.m[12]) || BadF((float)b.m[13]) || BadF((float)b.m[14])) out.push_back({2, Fmt("Body %d has an invalid mass or position", b.id), -1, -1, -1, -1});
    std::stable_sort(out.begin(), out.end(), [](const Problem& a, const Problem& b) { return a.severity > b.severity; });
    return out;
}

// ---------------------------------------------------------------- export
inline std::string J(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
        else if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else if (c == '\t') o += "\\t";
        else if (c < 32 || c > 126) o += Fmt("\\u%04x", c);
        else o += (char)c;
    }
    return o + "\"";
}
inline std::string JF(double f) { return std::isfinite(f) ? Fmt("%.9g", f) : std::isnan(f) ? "\"NaN\"" : f > 0 ? "\"Infinity\"" : "\"-Infinity\""; }
inline std::string JV(const Val& v, Kind k) {
    if (!v.ok) return "null";
    if (k == K_BOOL) return v.num ? "true" : "false";
    if (k == K_NUMBER) return JF(v.num);
    std::string s = "{\"bool\":[", n = "],\"number\":[";
    for (int i = 0; i < 32; ++i) { s += (i ? "," : ""); s += (v.mask >> i & 1) ? "true" : "false"; n += (i ? "," : "") + JF(v.ch[i]); }
    return s + n + "]}";
}
inline std::string VehicleJson(const Builder& B, const Vehicle& v) {
    std::string o = "{\"id\":" + (v.id < 0 ? std::string("null") : Fmt("%d", v.id)) + ",\"in_world\":" + (v.listed ? "true" : "false") + ",\"name\":" + J(v.name) + Fmt(",\"address\":\"0x%llX\",\"mass\":%s,\"links\":%d,\"bodies\":[", (unsigned long long)v.addr, JF(v.mass).c_str(), v.links);
    for (size_t i = 0; i < v.bodies.size(); ++i) {
        auto& b = v.bodies[i];
        o += (i ? "," : "") + Fmt("{\"id\":%d,\"address\":\"0x%llX\",\"components\":%d,\"voxels\":%d,\"mass\":%s,\"position\":[%s,%s,%s],\"velocity\":[%s,%s,%s],\"angular_velocity\":[%s,%s,%s]}", b.id, (unsigned long long)b.addr, b.comps, b.voxels,
                                  JF(b.mass).c_str(), JF(b.m[12]).c_str(), JF(b.m[13]).c_str(), JF(b.m[14]).c_str(), JF(b.lin[0]).c_str(), JF(b.lin[1]).c_str(), JF(b.lin[2]).c_str(), JF(b.ang[0]).c_str(), JF(b.ang[1]).c_str(), JF(b.ang[2]).c_str());
    }
    o += "],\n\"components\":[";
    for (size_t i = 0; i < v.comps.size(); ++i) {
        auto& c = v.comps[i];
        o += (i ? ",\n" : "\n") + Fmt("{\"index\":%d,\"address\":\"0x%llX\",\"class\":", (int)i, (unsigned long long)c.addr) + J(c.cls) + ",\"definition\":" + J(c.def->key) + ",\"name\":" + J(c.def->name) +
             ",\"custom_name\":" + J(c.custom) + Fmt(",\"body\":%d,\"voxel\":[%d,%d,%d],\"mirrored\":%d,\"rotation\":[%d,%d,%d,%d,%d,%d,%d,%d,%d]", c.body, c.pos.x, c.pos.y, c.pos.z, c.def->mirror, c.rot[0], c.rot[1], c.rot[2], c.rot[3], c.rot[4], c.rot[5], c.rot[6], c.rot[7], c.rot[8]);
        auto f = B.fields(c.addr, "c_scene_vehicle_component_" + c.cls);
        if (!f.empty()) {
            o += ",\"fields\":{";
            for (size_t k = 0; k < f.size(); ++k) o += (k ? "," : "") + J(f[k].f->name + Fmt("@%X", f[k].f->off)) + ":" + J(f[k].text);
            o += "}";
        }
        o += "}";
    }
    o += "],\n\"nodes\":[";
    bool first = true;
    for (size_t i = 0; i < v.slots.size(); ++i) {
        auto& s = v.slots[i];
        if (!s.exists) continue;
        o += (first ? "\n" : ",\n") + Fmt("{\"index\":%d,\"address\":\"0x%llX\",\"component\":%d,\"label\":", (int)i, (unsigned long long)s.addr, s.comp) + J(s.label) + ",\"type\":" + J(KindName(s.kind)) + ",\"direction\":" + (s.output ? "\"out\"" : "\"in\"") +
             Fmt(",\"voxel\":[%d,%d,%d],\"source\":%d,\"value\":", s.pos.x, s.pos.y, s.pos.z, s.source) + JV(B.slotValue(s), s.kind) + "}";
        first = false;
    }
    o += "],\n\"microcontrollers\":[";
    for (size_t i = 0; i < v.mcs.size(); ++i) {
        auto& m = v.mcs[i];
        o += (i ? ",\n" : "\n") + Fmt("{\"component\":%d,\"size\":[%d,%d],\"name\":", m.comp, m.w, m.l) + J(m.name) + ",\"description\":" + J(m.desc) + ",\"elements\":[";
        for (size_t e = 0; e < m.elems.size(); ++e) {
            auto& x = m.elems[e];
            o += (e ? ",\n " : "\n ") + Fmt("{\"id\":%d,\"type\":", x.id) + J(x.cls) + ",\"x\":" + JF(x.x) + ",\"y\":" + JF(x.y) + ",\"io\":" + J(x.io) + ",\"info\":" + J(x.info) + ",\"inputs\":[";
            for (size_t k = 0; k < x.ins.size(); ++k) {
                auto& p = m.pins[x.ins[k]];
                o += (k ? "," : "") + Fmt("{\"from\":%d,\"value\":", p.srcPin < 0 ? -1 : m.elems[m.pins[p.srcPin].elem].id) + JV(B.pinValue(p), p.kind) + "}";
            }
            o += "],\"outputs\":[";
            for (size_t k = 0; k < x.outs.size(); ++k) o += (k ? "," : "") + JV(B.pinValue(m.pins[x.outs[k]]), m.pins[x.outs[k]].kind);
            o += "]" + (x.script.empty() ? std::string() : ",\"script\":" + J(x.script)) + "}";
        }
        o += "]}";
    }
    return o + "]}";
}
inline std::string Csv(std::string s) {
    for (char& c : s) if (c == '\n' || c == '\r') c = ' ';
    if (s.find_first_of(",\"") == std::string::npos) return s;
    std::string o = "\"";
    for (char c : s) { if (c == '"') o += '"'; o += c; }
    return o + "\"";
}
