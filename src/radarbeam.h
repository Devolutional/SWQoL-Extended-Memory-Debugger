// Where a radar looks, on vehicles in the world. The same rules as in the overlay (game.rs): the numbers of the radar's own menu, read live.
#pragma once
#include "flight.h"

struct RadarBeam {
    enum { FIXED, FULL, LIMITED, AIMED };
    int comp = -1, body = 0; V3 at, right, up, ahead;      // at: in blocks, all along the vehicle's axes
    float w = 0, h = 0, yaw = 0, pitch = 0, range = 0, limit = 0, turning = 0; int sweep = FIXED; bool on = false;   // degrees, full width. range: metres

    static inline bool endless = false;   // the world's setting for batteries that never run empty
    static float half(float fov) { return tanf(std::min(fov / 2, 85.f) * .0174533f); }
    // A direction in the field of view, across and along from -1 to 1. Length 1.
    V3 aim(float across, float along, float turn) const {
        const float sp = sinf(pitch * .0174533f), cp = cosf(pitch * .0174533f), s = sinf(turn * .0174533f), c = cosf(turn * .0174533f);
        const V3 level = ahead * c + right * s, side = right * c - ahead * s, front = level * cp + up * sp, above = up * cp - level * sp;
        const V3 d = front + side * (across * half(w)) + above * (along * half(h)); return d * (1 / Flight::len(d));
    }
    static bool read(const Proc& P, const Vehicle& v, int i, RadarBeam& r) {
        const Comp& c = v.comps[i]; if (!c.def || c.def->shape) return false; const u64 a = c.addr, d = c.def->addr; const int type = c.def->type; const bool first = type == 16;
        if (type != 56 && !(first && P.rd<int>(d + 0xE70) == 50)) return false;
        r = RadarBeam(); r.comp = i; r.body = c.body; r.at = {(float)c.pos.x, (float)c.pos.y, (float)c.pos.z}; r.range = P.rd<float>(d + 0x2CAC);
        const int f = P.rd<int>(d + 0x40); auto axis = [&](int k, float s) { if (f >> k & 1) s = -s; return V3{c.rot[k * 3] * s, c.rot[k * 3 + 1] * s, c.rot[k * 3 + 2] * s}; };
        if (P.rd<int>(d + 0x2CCC) == 1) { r.right = axis(0, 1); r.up = axis(2, -1); r.ahead = axis(1, 1); } else { r.right = axis(0, 1); r.up = axis(1, 1); r.ahead = axis(2, 1); }   // a missile's seeker looks along the block's Y
        if (!first) {
            const float x = P.rd<float>(a + 0x41C), y = P.rd<float>(a + 0x418); r.w = x * 360; r.h = y * 360; r.yaw = P.rd<float>(a + 0x468) * 57.29578f; r.pitch = P.rd<float>(a + 0x420) * 360;
            const int mode = P.rd<int>(a + 0x45C); const float speed = P.rd<float>(d + 0x2CB0) * 60 * 57.29578f * P.rd<float>(a + 0x450); r.sweep = mode == 1 || mode == 2 ? FULL : mode == 3 ? LIMITED : mode == 4 ? AIMED : FIXED; r.limit = P.rd<float>(a + 0x438) * 360;
            r.turning = mode == 1 ? speed : mode == 2 ? -speed : mode == 3 ? (P.rd<u8>(a + 0x46C) ? speed : -speed) : 0; if (x * y > 0) r.range *= .0004f / (x * y);
        } else {
            const bool square = P.rd<int>(d + 0xE74) == 2; r.w = Flight::clamp(P.rd<float>(a + 0x694), .01f, square ? .5f : .125f) * 360; r.h = square ? r.w : 90; r.yaw = Flight::clamp(P.rd<float>(a + 0x698), -.5f, .5f) * 360; r.pitch = Flight::clamp(P.rd<float>(a + 0x69C), -.25f, .25f) * -360; r.sweep = AIMED;
        }
        const u64 e = a + (first ? 0x368 : 0x168); r.on = P.rd<int>(a + 8) == 0 && (first || P.rd<u8>(a + 0x1A8)) && (endless || (P.rd<float>(e + 0x1C) > 0 && P.rd<u32>(e + 8) < 300));
        return std::isfinite(r.w) && std::isfinite(r.h) && std::isfinite(r.yaw) && std::isfinite(r.pitch) && std::isfinite(r.range) && r.w > 0 && r.h > 0 && r.range > 0;
    }
    // The outline, as directions of length 1: seg(from, to, edge). edge: a line from the radar itself, `from` is zero then.
    template <class S> void lines(S seg) const {
        const float c[5][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}, {-1, -1}}; for (int i = 0; i < 4; ++i) { seg(V3{}, aim(c[i][0], c[i][1], yaw), true); V3 last = aim(c[i][0], c[i][1], yaw); for (int k = 1; k <= 12; ++k) { const float t = k / 12.f; const V3 q = aim(c[i][0] + (c[i + 1][0] - c[i][0]) * t, c[i][1] + (c[i + 1][1] - c[i][1]) * t, yaw); seg(last, q, false); last = q; } }
    }
    std::string text() const { return Fmt("%.4g x %.4g\xC2\xB0, %s", w, h, range >= 1000 ? Fmt("%.1f km", range / 1000).c_str() : Fmt("%.0f m", range).c_str()) + (fabsf(pitch) > .05f ? Fmt(", %.4g\xC2\xB0 %s", fabsf(pitch), pitch > 0 ? "up" : "down") : ""); }
};
static std::vector<RadarBeam> RadarBeams(const Proc& P, const Vehicle& v) {
    static const Comp* of = nullptr; static size_t n = 0; static std::vector<int> which; if (of != v.comps.data() || n != v.comps.size()) { of = v.comps.data(); n = v.comps.size(); which.clear(); for (int i = 0; i < (int)n; ++i) if (auto& d = v.comps[i].def; d && (d->type == 56 || d->type == 16)) { RadarBeam r; if (RadarBeam::read(P, v, i, r)) which.push_back(i); } }
    std::vector<RadarBeam> l; for (int i : which) { RadarBeam r; if (RadarBeam::read(P, v, i, r)) l.push_back(r); } return l;
}
