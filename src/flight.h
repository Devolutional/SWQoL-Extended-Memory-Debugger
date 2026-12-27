// The forces that decide how a vehicle flies: air on the hull and the wings, propellers, jets, rockets and weight.
// The formulas are the game's own (v1.15.33). Forces are newtons, positions metres, both along the vehicle's own axes.
#pragma once
#include <cmath>
#include "map3d.h"

// Which way the 58 kinds of hull faces look.
static const signed char kFaceDir[58][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {0, 1, -1}, {-1, 1, 0}, {0, 1, 1}, {1, 1, 0}, {1, 0, -1}, {-1, 0, -1}, {0, -1, 1}, {1, -1, 0}, {0, -1, -1}, {-1, -1, 0}, {-1, 0, 1}, {1, 0, 1}, {1, 1, -1}, {-1, 1, -1}, {-1, 1, 1}, {1, 1, 1}, {-1, -1, 1}, {1, -1, 1}, {1, -1, -1}, {-1, -1, -1}, {-1, -1, 1}, {1, -1, 1}, {1, -1, -1}, {-1, -1, -1}, {1, 1, -1}, {-1, 1, -1}, {-1, 1, 1}, {1, 1, 1}};

struct Flight {
    enum { B_COM = 0x6C8, B_AREA = 0x848, B_CENTER = 0x930, TYPE_FORCE = 2, TYPE_FIN = 18, TYPE_JET = 34, TYPE_ROCKET = 47 };
    struct Hull { int body; float mass, area[58]; V3 center[58], com; };
    struct Wing { int comp, body; V3 at, normal, heading; bool lifts; float area, strength; };
    enum Kind { ROTOR, PROPELLER, JET, SOLID, LIQUID };
    struct Push { int comp, body, kind; V3 at, dir; float force = 0, most = 0, rps = 0, pitch = 0, radius = 0; int blades = 0; bool out = false; std::string note; };
    struct Load { V3 at, f; int comp = -1, face = -1, body = 0; };       // one force and where it acts
    struct Total { V3 f, m; float lift = 0, wings = 0, drag = 0; V3 center; bool hasCenter = false; };  // m: moment around the center of mass
    struct Air { V3 v, up{0, 1, 0}; };

    std::vector<Hull> hulls;
    std::vector<Wing> wings;
    std::vector<Push> pushes;
    V3 com, inertia, spin, velocity, up{0, 1, 0}, forward{0, 0, 1};
    float mass = 0, height = 0, span = 1;

    static V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
    static float len(V3 a) { return sqrtf(Dot(a, a)); }
    static float clamp(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
    static bool good(V3 a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }
    static V3 turn(const Comp& c, V3 p) {
        const int* r = c.rot;
        return {r[0] * p.x + r[3] * p.y + r[6] * p.z, r[1] * p.x + r[4] * p.y + r[7] * p.z, r[2] * p.x + r[5] * p.y + r[8] * p.z};
    }
    // The air gets thinner with height, this is what is left of it.
    static float density(float y) { return y <= 0 ? 1.f : y > 40000 ? 0.f : powf(1 - y * 2.24138e-5f, 5.3595f); }

    void read(const Proc& P, const Vehicle& v) {
        hulls.clear(); wings.clear(); pushes.clear(); com = {}; mass = 0;
        std::vector<Body> now(v.bodies);
        for (int i = 0; i < (int)v.bodies.size(); ++i) {
            auto& b = v.bodies[i];
            Hull h{}; h.body = i;
            P.read(b.addr + B_COM, &h.com, 12); P.read(b.addr + B_AREA, h.area, sizeof h.area); P.read(b.addr + B_CENTER, h.center, sizeof h.center);
            if (u64 ph = P.ptr(b.addr + L::B_PHYS)) { h.mass = P.rd<float>(ph + 8); P.read(ph + 0x98, now[i].lin, 12); P.read(ph + 0xA4, now[i].ang, 12); }
            if (!(h.mass > 0) || !std::isfinite(h.mass)) h.mass = b.mass;
            if (!good(h.com)) h.com = {};
            for (int f = 0; f < 58; ++f) if (!(h.area[f] > 0) || h.area[f] > 1e6f || !good(h.center[f])) h.area[f] = 0;
            com = com + h.com * h.mass; mass += h.mass;
            hulls.push_back(h);
        }
        if (mass > 0) com = com * (1 / mass);
        inertia = {}; V3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
        for (auto& c : v.comps) {
            if (!c.def) continue;
            const V3 at{c.pos.x * .25f, c.pos.y * .25f, c.pos.z * .25f}, d = at - com;
            inertia = inertia + V3{d.y * d.y + d.z * d.z, d.x * d.x + d.z * d.z, d.x * d.x + d.y * d.y} * c.def->mass;
            for (int a = 0; a < 3; ++a) { (&lo.x)[a] = std::min((&lo.x)[a], (&at.x)[a]); (&hi.x)[a] = std::max((&hi.x)[a], (&at.x)[a]); }
        }
        span = std::max(1.f, len(hi - lo));
        if (!v.bodies.empty()) {
            double m[16]; if (!P.read(v.bodies[0].addr + L::B_XFORM, m, sizeof m)) memcpy(m, v.bodies[0].m, sizeof m);
            auto in = [&](const float* w) { return V3{float(w[0] * m[0] + w[1] * m[1] + w[2] * m[2]), float(w[0] * m[4] + w[1] * m[5] + w[2] * m[6]), float(w[0] * m[8] + w[1] * m[9] + w[2] * m[10])}; };
            const float sky[3] = {0, 1, 0};
            velocity = in(now[0].lin); spin = in(now[0].ang); up = in(sky); height = (float)m[13];
            if (!good(velocity)) velocity = {}; if (!good(spin)) spin = {}; if (!good(up) || len(up) < .5f) up = {0, 1, 0};
        }
        V3 way;
        for (int i = 0; i < (int)v.comps.size(); ++i) {
            auto& c = v.comps[i];
            if (!c.def) continue;
            const float bodyMass = c.body < (int)hulls.size() ? hulls[c.body].mass : 0;
            if (c.def->type == TYPE_FIN) wing(P, c, i, bodyMass, way);
            else if (c.def->type == TYPE_FORCE) rotor(P, c, i);
            else if (c.def->type == TYPE_JET) jet(P, c, i);
            else if (c.def->type == TYPE_ROCKET) rocket(P, c, i, v);
        }
        if (len(way) > 1e-6f) forward = fabsf(way.x) > fabsf(way.z) ? V3{way.x > 0 ? 1.f : -1.f, 0, 0} : V3{0, 0, way.z > 0 ? 1.f : -1.f};
        else forward = {0, 0, 1};
    }

    // Air on every kind of face and every wing. No air force at all below 15 m/s.
    void air(const Air& a, std::vector<Load>& out) const {
        const float speed = len(a.v), fast = speed - 15;
        if (fast <= 0) return;
        const V3 way = a.v * (1 / speed);
        for (auto& h : hulls) for (int f = 0; f < 58; ++f) if (h.area[f] > 0) out.push_back({h.center[f], panel(normalOf(f), way, speed, a.up) * h.area[f], -1, f, h.body});
        for (auto& w : wings) {
            float push = Dot(a.v, w.normal);
            if (w.lifts) { const float k = Dot(way, w.heading); if (k > 0) push += powf(k, 5) * 3 * clamp(fast / 25, 0, 1); }
            out.push_back({w.at, w.normal * -(push * fast * w.strength), w.comp, -1, w.body});
        }
    }
    static V3 normalOf(int f) { V3 n{(float)kFaceDir[f][0], (float)kFaceDir[f][1], (float)kFaceDir[f][2]}; return n * (1 / len(n)); }
    // On one square metre of hull.
    static V3 panel(V3 n, V3 way, float speed, V3 up) {
        const float fast = speed - 15;
        if (fast <= 0) return {};
        const float drag = 0.25f * 0.2f * 1.225f * (20 / (fast * 55248.62f + 10) + 1.5f) * 0.00075f * (std::max(0.f, speed - 50) * 8 + 1) * fast * fast;
        const float k = Dot(way, n), push = k > 0 ? powf(k, 0.6f) * (0.1f * fast * fast + 0.05f * fast) : powf(-k, 0.4f) * (0.05f * fast * fast + 0.025f * fast);
        const float lift = 0.25f * (1 - fabsf(k)) * clamp(Dot(n, up), 0, 1) * std::min(fast * fast, 2500.f);
        return n * (lift - push) - way * drag;
    }

    Total sum(const std::vector<Load>& l, const Air& a) const {
        Total t; V3 at; float gross = 0;
        const V3 way = len(a.v) > 0 ? a.v * (1 / len(a.v)) : V3{};
        for (auto& x : l) {
            t.f = t.f + x.f; t.m = t.m + cross(x.at - com, x.f);
            const float up = Dot(x.f, a.up);
            t.lift += up; gross += fabsf(up); at = at + x.at * up;
            if (x.comp >= 0) t.wings += up;
        }
        t.drag = -Dot(t.f, way);
        if (fabsf(t.lift) > 1 && fabsf(t.lift) > gross * .1f) { t.center = at * (1 / t.lift); t.hasCenter = true; }
        return t;
    }
    Total at(const Air& a) const { std::vector<Load> l; air(a, l); return sum(l, a); }

    // Speed forward, nose up and slip to the right in degrees.
    Air flying(float speed, float nose, float slip) const {
        const V3 side = cross({0, 1, 0}, forward); const float n = nose * .0174533f, s = slip * .0174533f;
        const V3 level = forward * cosf(s) + side * sinf(s);
        Air a; a.v = (level * cosf(n) + V3{0, -sinf(n), 0}) * speed; a.up = forward * sinf(n) + V3{0, cosf(n), 0};
        return a;
    }
    // The same air with the vehicle turned a little: which way the air then wants to turn it. Axis along the vehicle's axes, radians.
    static V3 rotate(V3 v, V3 axis, float r) { return v * cosf(r) + cross(axis, v) * sinf(r) + axis * (Dot(axis, v) * (1 - cosf(r))); }
    Air turned(const Air& a, V3 axis, float r) const { return {rotate(a.v, axis, -r), rotate(a.up, axis, -r)}; }

private:
    static V3 place(const Comp& c) { return {c.pos.x * .25f, c.pos.y * .25f, c.pos.z * .25f}; }
    static V3 mirror(const Proc& P, const Def& d) { const int f = P.rd<int>(d.addr + 0x40); return {f & 1 ? -1.f : 1.f, f & 2 ? -1.f : 1.f, f & 4 ? -1.f : 1.f}; }

    void wing(const Proc& P, const Comp& c, int i, float bodyMass, V3& way) {
        struct { V3 axis, normal; float lo, hi; } d; if (!P.read(c.def->addr + 0xE50, &d, sizeof d) || !good(d.axis) || !good(d.normal)) return;
        Wing w; w.comp = i; w.body = c.body; w.area = P.rd<float>(c.def->addr + 0xEC4); w.lifts = P.rd<int>(c.def->addr + 0x2CDC) == 1;
        const V3 m = mirror(P, *c.def); const float rest = (d.lo + d.hi) / 2;
        w.normal = turn(c, rotate(d.normal, d.axis, rest));
        if (w.lifts) w.heading = turn(c, rotate({-d.axis.x * m.x, -d.axis.y * m.y, -d.axis.z * m.z}, d.axis, rest));
        w.at = place(c) + turn(c, {0, .5f * m.y, 0});
        w.strength = std::min(bodyMass * 3e-5f, .2f) * w.area * 24;
        if (!std::isfinite(w.strength)) return;
        way = way + w.heading * w.strength;
        wings.push_back(w);
    }
    void rotor(const Proc& P, const Comp& c, int i) {
        struct { float power, vector; V3 dir; int pad; float bladeHeight, rate, length, bladeEff, eff; } d;
        if (!P.read(c.def->addr + 0x848, &d, sizeof d) || !good(d.dir)) return;
        float in[3] = {}; P.read(c.addr + 0x258, in, 12);
        const V3 m = mirror(P, *c.def); const u32 flags = P.rd<u32>(c.def->addr + 0x2B8), all = P.rd<u32>(c.addr + 0x264), left = P.rd<u32>(c.addr + 0x304);
        Push p; p.comp = i; p.body = c.body; p.at = place(c); p.radius = d.length;
        for (u32 b = 0; b < all && b < 32; ++b) p.blades += left >> b & 1;
        const bool wet = flags & 2, perBlade = (P.rd<u8>(P.ptr(c.def->addr) + 0x580) && !wet) || (wet && flags & 4);
        p.kind = wet ? PROPELLER : ROTOR;
        // Pitch and roll tilt the push of a rotor.
        const V3 dir{d.dir.x + in[0] * .4f * m.x, d.dir.y, d.dir.z + in[1] * .4f * m.z};
        p.dir = turn(c, dir) * (P.rd<u8>(c.addr + 0x4F8) ? -1.f : 1.f);
        p.pitch = clamp(in[2], -1, 1); p.rps = P.ptr(c.addr + 0x1D8) ? P.rd<float>(c.addr + 0x1E8) : P.rd<float>(c.addr + 0x150);
        const float weight = (perBlade ? p.blades * .125f : 1.f) * d.power / 1000;
        p.pitch = clamp(p.pitch + P.rd<int>(c.addr + 0x268), -1, 1);
        const float extra = P.rd<float>(c.addr + 0x26C);
        auto pushAt = [&](float pitch) {
            const float w = p.rps * .9999f;
            const float air = (w * d.rate * 2 * 3.14159265f * d.length * pitch * .75f + pitch * extra) * d.bladeEff * p.blades * .32f;
            float x = weight > 0 ? clamp(air * .5f / weight, -10, 10) : 0;
            if (height < 0) x *= 10;
            return (1 - 1 / (x * x + 1)) * w * weight * 1500 * d.eff * (pitch < 0 ? -1.f : 1.f) * (wet ? 1.f : density(height));
        };
        p.out = wet ? height > 0 : height < 0;
        p.most = pushAt(1); p.force = p.out ? 0 : pushAt(p.pitch);
        p.note = Fmt("%.2f RPS, pitch %.0f%%, %d blade%s", p.rps, p.pitch * 100, p.blades, p.blades == 1 ? "" : "s");
        add(p);
    }
    void jet(const Proc& P, const Comp& c, int i) {
        if (c.def->key.find("exhaust") == std::string::npos) return;
        float turnBy[3], eff = P.rd<float>(c.def->addr + 0xF08); P.read(c.addr + 0x4C8, turnBy, 12);
        Push p; p.comp = i; p.body = c.body; p.kind = JET; p.at = place(c);
        V3 d{turnBy[0], turnBy[1], turnBy[2]}; if (!good(d) || fabsf(len(d) - 1) > .1f) d = {1, 0, 0};
        p.dir = turn(c, d * (P.rd<int>(c.def->addr + 0x40) & 1 ? 1.f : -1.f));
        const float gas = P.rd<float>(c.addr + 0x1D0);
        p.force = std::max(0.f, gas - 1000) * 32 * eff * clamp(1 - height * 1.5f / 40000, 0, 1) * clamp(1 - P.rd<float>(c.addr + 0x260), 0, 1);
        p.note = "jet exhaust";
        add(p);
    }
    void rocket(const Proc& P, const Comp& c, int i, const Vehicle& v) {
        const bool liquid = c.def->key.find("liquid") != std::string::npos;
        if (!liquid && c.def->key.find("nozzle") == std::string::npos && P.rd<V3>(c.addr + 0x680).y == 0) return;   // only the end of the stack pushes
        Push p; p.comp = i; p.body = c.body; p.kind = liquid ? LIQUID : SOLID; p.at = place(c);
        V3 f = P.rd<V3>(c.addr + (liquid ? 0x27C : 0x680));                    // along the world's axes
        double m[16]; if (!P.read(v.bodies[c.body].addr + L::B_XFORM, m, sizeof m)) return;
        f = {float(f.x * m[0] + f.y * m[1] + f.z * m[2]), float(f.x * m[4] + f.y * m[5] + f.z * m[6]), float(f.x * m[8] + f.y * m[9] + f.z * m[10])};
        const float l = good(f) ? len(f) : 0;
        p.dir = l > 1e-3f ? f * (1 / l) : turn(c, {0, 1, 0});
        if (liquid) { const float on = clamp(P.rd<float>(c.addr + 0x5B0), 0, 1); p.most = 1000.f * P.rd<u32>(c.def->addr + 0xB8); p.force = l > 1e-3f ? p.most * on : 0; p.note = Fmt("throttle %.0f%%", on * 100); }
        else { p.force = l; p.note = l > 0 ? "burning" : "not lit"; }
        add(p);
    }
    void add(Push& p) {
        if (!good(p.dir) || !std::isfinite(p.force) || fabsf(p.force) > 1e9f) return;
        if (!std::isfinite(p.most)) p.most = 0;
        pushes.push_back(p);
    }
};
