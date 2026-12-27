// What the game connects behind the blocks of a vehicle: pipe runs, shafts and electric circuits, plus tanks and rooms.
// Read out of the game's own vehicle step (v1.15.33). Fluid amounts are kept in units of 10 litres there, in litres here.
#pragma once
#include "model.h"

namespace NL {
enum : u32 {
    V_FLUID = 0x68, V_TORQUE = 0x80, V_ELECTRIC = 0x98,                     // lists in the vehicle
    S_NET = 0x20,                                                            // any fluid, torque or electric port: the network it is part of
    F_WANT = 0x28, F_FLOW = 0x30, F_PORTS = 0x68,                            // fluid port; fluid network (its contents start at 0)
    C_CAP = 0x8, C_FLUIDS = 0xC, C_TOTAL = 0x40, C_TEMP = 0x44, C_SIZE = 0x4C, // fluid contents: network, tank or room
    W_TANK = 0x598, W_TANK2 = 0x5E4, W_ROOM = 0x4B0, B_ROOMS = 0xF28, ROOM_CONTENTS = 0x44,
    T_SPEED = 0, T_INERTIA = 0x8, T_PORTS = 0x10,                            // torque network
    TS_INERTIA = 0x28, TS_SPEED = 0x2C, TS_LINK = 0x38, TS_ENGAGED = 0x40, TS_RATIO = 0x44,
    E_PORTS = 0, E_ROOM = 0x18, E_LEFT = 0x1C, E_SHARED = 0x20,              // electric network
    ES_IDLE = 0x28, ES_LINK = 0x30, ES_STORES = 0x38, ES_SEEN = 0x3C, ES_CHARGE = 0x40, ES_CAP = 0x44
};
}
const char* const kFluids[13] = {"fresh water", "diesel", "jet fuel", "air", "exhaust", "oil", "sea water", "steam", "slurry", "saturated slurry", "oxygen", "nitrogen", "hydrogen"};
inline bool IsGas(int f) { return f == 3 || f == 4 || f == 7 || f >= 10; }

struct FluidBox {
    u64 addr = 0; float cap = 0, total = 0, temp = 0, amount[13] = {};  // litres
    bool ok() const { return cap > 0 && cap < 1e9f && !BadF(total); }
    float fill() const { return cap > 0 ? total / cap : 0; }
    // atm. Up to 80 l everything counts as one gas, larger spaces treat liquids as nearly solid.
    float pressure() const {
        if (cap <= 0) return 0;
        if (cap <= 80) return total / cap * 60;
        float liquid = 0, gas = 0, c = cap / 10;
        for (int i = 0; i < 13; ++i) (IsGas(i) ? gas : liquid) += amount[i] / 10;
        float free = c - liquid, squeeze = free > 0 ? std::min(1.f, 8 / free) : 1.f;
        return (gas * squeeze + std::max(liquid * 4 / (c * 60), liquid - (c - 8))) * 7.5f;
    }
    std::string text(int most = 2) const {
        std::vector<int> o; for (int i = 0; i < 13; ++i) if (amount[i] >= 0.05f) o.push_back(i);
        std::sort(o.begin(), o.end(), [&](int a, int b) { return amount[a] > amount[b]; });
        std::string s; for (int i = 0; i < (int)o.size() && i < most; ++i) s += (i ? ", " : "") + std::string(kFluids[o[i]]) + " " + LitreText(amount[o[i]]);
        if ((int)o.size() > most) s += ", ...";
        return s.empty() ? "empty" : s;
    }
    static std::string LitreText(float l) { char b[40]; snprintf(b, sizeof b, l < 100 ? "%.1f l" : l < 10000 ? "%.0f l" : "%.1fk l", l < 10000 ? l : l / 1000); return b; }
};
struct NetPort { u64 slot = 0; int ix = -1; int link = -1; float a = 0, b = 0, c = 0, d = 0; bool stores = false; };
struct FluidNet { FluidBox box; std::vector<NetPort> ports; };                                  // a: litres per tick into the block
struct TorqueNet { u64 addr = 0; float rps = 0, inertia = 0; std::vector<NetPort> ports; };     // a: inertia, b: push, c: clutch 0..1, d: ratio
struct ElecNet { u64 addr = 0; int circuit = 0; std::vector<NetPort> ports; };                  // a: charge seen, b: charge, c: capacity, d: ticks without power
struct Tank { FluidBox box; int comp = -1; };
struct Room { FluidBox box; int body = 0; V3i lo, hi; std::vector<int> comps; };
struct Nets {
    std::vector<FluidNet> fluid; std::vector<TorqueNet> torque; std::vector<ElecNet> electric;
    std::vector<Tank> tanks; std::vector<Room> rooms;
    std::vector<int> loose[3];  // ports of each kind that are part of no network: fluid, torque, electric
    int circuits = 0;
};

class NetReader {
    const Vehicle* of = nullptr;
    std::unordered_map<u64, int> bySlot;
    std::vector<int> loose[3];
    const Vehicle* looseOf = nullptr;
    u64 looseAt = 0;
public:
    static bool box(const Proc& P, u64 a, FluidBox& o) {
        float f[NL::C_SIZE / 4];
        if (!P.read(a, f, sizeof f)) return false;
        o.addr = a; o.cap = f[NL::C_CAP / 4] * 10; o.total = 0; o.temp = f[NL::C_TEMP / 4];
        for (int i = 0; i < 13; ++i) { o.amount[i] = f[NL::C_FLUIDS / 4 + i] * 10; if (BadF(o.amount[i])) return false; o.total += o.amount[i]; }
        return o.ok();
    }
    Nets read(const Builder& B, const std::shared_ptr<const Vehicle>& v) {
        Nets n;
        const Proc& P = *B.P;
        if (of != v.get()) {
            of = v.get(); bySlot.clear();
            for (int i = 0; i < (int)v->slots.size(); ++i) bySlot[v->slots[i].addr] = i;
        }
        if (!v->addr) return n;
        auto at = [&](u64 s) { auto it = bySlot.find(s); return it == bySlot.end() ? -1 : it->second; };
        for (u64 a : B.ringPtrs(v->addr + NL::V_FLUID)) {
            FluidNet f;
            if (!box(P, a, f.box)) continue;
            for (u64 s : B.ringPtrs(a + NL::F_PORTS)) {
                float z[3] = {}; P.read(s + NL::F_WANT, z, 12);
                NetPort p; p.slot = s; p.ix = at(s);
                // The step moves at most half of what a port asked for, and pushes at most 10 l into a pipe.
                float half = fabsf(z[0]) * .5f, q = z[0] ? std::min(fabsf(z[2]), half) : fabsf(z[2]) * .5f;
                p.a = std::max(-1.f, z[2] < 0 ? -q : q) * 10; if (BadF(p.a)) p.a = 0;
                f.ports.push_back(p);
            }
            n.fluid.push_back(std::move(f));
        }
        for (u64 a : B.ringPtrs(v->addr + NL::V_TORQUE)) {
            TorqueNet t; t.addr = a; t.rps = P.rd<float>(a + NL::T_SPEED); t.inertia = P.rd<float>(a + NL::T_INERTIA);
            if (BadF(t.rps) || BadF(t.inertia)) continue;
            for (u64 s : B.ringPtrs(a + NL::T_PORTS)) {
                NetPort p; p.slot = s; p.ix = at(s); p.a = P.rd<float>(s + NL::TS_INERTIA); p.b = p.a * (P.rd<float>(s + NL::TS_SPEED) - t.rps);
                u64 l = P.ptr(s + NL::TS_LINK); if (l) p.link = at(l);
                p.c = P.rd<float>(s + NL::TS_ENGAGED); p.d = P.rd<float>(s + NL::TS_RATIO);
                t.ports.push_back(p);
            }
            n.torque.push_back(std::move(t));
        }
        std::unordered_map<int, int> netOf;  // port index -> electric network
        for (u64 a : B.ringPtrs(v->addr + NL::V_ELECTRIC)) {
            ElecNet e; e.addr = a;
            bool taken = P.ptr(a + NL::E_SHARED) != 0;  // read in the middle of a step: the batteries have lent out up to 10 units
            for (u64 s : B.ringPtrs(a + NL::E_PORTS)) {
                NetPort p; p.slot = s; p.ix = at(s); p.stores = P.rd<u8>(s + NL::ES_STORES) == 1;
                float z[3] = {}; P.read(s + NL::ES_SEEN, z, 12); p.a = z[0]; p.b = z[1]; p.c = z[2]; p.d = (float)P.rd<u32>(s + NL::ES_IDLE);
                if (p.stores && taken && p.c > 0) p.b += std::min(p.c, 10.f) * p.a / p.c;
                u64 l = P.ptr(s + NL::ES_LINK); if (l) p.link = at(l);
                if (BadF(p.a) || BadF(p.b) || BadF(p.c)) continue;
                if (p.ix >= 0) netOf[p.ix] = (int)n.electric.size();
                e.ports.push_back(p);
            }
            n.electric.push_back(std::move(e));
        }
        for (auto& e : n.electric) e.circuit = -1;
        for (int i = 0; i < (int)n.electric.size(); ++i) {  // closed relays join networks into one circuit
            if (n.electric[i].circuit >= 0) continue;
            std::vector<int> open{i}; n.electric[i].circuit = n.circuits;
            while (!open.empty()) {
                int k = open.back(); open.pop_back();
                for (auto& p : n.electric[k].ports) { auto it = p.link >= 0 ? netOf.find(p.link) : netOf.end(); if (it != netOf.end() && n.electric[it->second].circuit < 0) { n.electric[it->second].circuit = n.circuits; open.push_back(it->second); } }
            }
            ++n.circuits;
        }
        std::unordered_map<u64, int> roomAt;
        for (int b = 0; b < (int)v->bodies.size(); ++b)
            for (u64 r : B.ringPtrs(v->bodies[b].addr + NL::B_ROOMS)) {
                Room m; m.body = b;
                if (!box(P, r + NL::ROOM_CONTENTS, m.box)) continue;
                m.lo = P.rd<V3i>(r); m.hi = P.rd<V3i>(r + 12);
                roomAt[r] = (int)n.rooms.size(); n.rooms.push_back(m);
            }
        for (int i = 0; i < (int)v->comps.size(); ++i) {
            auto& c = v->comps[i];
            if (c.cls != "water") continue;
            for (u32 o : {(u32)NL::W_TANK, (u32)NL::W_TANK2}) { Tank t; t.comp = i; if (box(P, c.addr + o, t.box)) n.tanks.push_back(t); }
            auto r = roomAt.find(P.ptr(c.addr + NL::W_ROOM));
            if (r != roomAt.end()) n.rooms[r->second].comps.push_back(i);
        }
        if (looseOf == v.get() && GetTickCount64() - looseAt < 1000) { for (int k = 0; k < 3; ++k) n.loose[k] = loose[k]; return n; }  // hardly ever changes
        for (int i = 0; i < (int)v->slots.size(); ++i) {
            auto& s = v->slots[i];
            int k = s.kind == K_FLUID ? 0 : s.kind == K_TORQUE ? 1 : s.kind == K_ELECTRIC ? 2 : -1;
            if (k >= 0 && s.exists && !P.ptr(s.addr + NL::S_NET)) n.loose[k].push_back(i);
        }
        for (int k = 0; k < 3; ++k) loose[k] = n.loose[k];
        looseOf = v.get(); looseAt = GetTickCount64();
        return n;
    }
};
