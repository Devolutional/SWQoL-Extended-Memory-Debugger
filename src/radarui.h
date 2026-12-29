// What radars put on their composite, and on which vehicle it is. Included by main.cpp.
#pragma once
#include <tuple>
#include "radarbeam.h"

struct RadarHit {
    std::shared_ptr<const Vehicle> from, on;  // on: null for things that are no vehicle
    int comp = -1, body = -1, slot = 0;       // block of the radar, body that was hit, slot counted from 1
    float distance = 0, azimuth = 0, elevation = 0, age = 0;  // as on the composite
    double at[3] = {}, seen = 0; u64 thing = 0, radar = 0;   // seen: when it was last on the composite
};
static struct { std::vector<RadarHit> hits; int radars = 0; double when = -1; std::shared_ptr<const Snapshot> of; std::vector<std::tuple<std::shared_ptr<const Vehicle>, int>> list; std::unordered_map<u64, std::pair<int, int>> bodies; std::map<u64, std::deque<std::pair<double, P3>>> trail; } RH;
static u64 HitKey(const RadarHit& h) { return h.radar * 1099511628211ull ^ h.thing; }

// Every radar of every loaded vehicle. The game writes the entries of its last scan to the composite in the same order.
// A turning radar loses its targets between two passes, so they stay in the list for three seconds.
static void ReadRadars() {
    const double now = ImGui::GetTime();
    if (!S.proc || !S.snap || RH.when == now) return;
    RH.when = now;
    const Proc& P = *S.proc;
    enum : u32 { COMPOSITE = 0x220, FOUND = 0x478, ENTRY = 0x40, SLOTS = 8 };
    if (RH.of != S.snap) {
        RH.of = S.snap; RH.list.clear(); RH.bodies.clear(); RH.hits.clear();
        for (int i = 0; i < (int)S.snap->vehicles.size(); ++i) {
            auto& v = S.snap->vehicles[i];
            for (int b = 0; b < (int)v->bodies.size(); ++b) if (const u64 q = P.ptr(v->bodies[b].addr + L::B_PHYS)) RH.bodies[q] = {i, b};
            for (int c = 0; c < (int)v->comps.size(); ++c) if (v->comps[c].cls == "radar") RH.list.push_back({v, c});
        }
        RH.radars = (int)RH.list.size();
    }
    for (auto& [v, c] : RH.list) {
        const u64 a = v->comps[c].addr;
        struct { u64 p; u32 cap, head, n; } r; struct { u32 taken; float ch[32]; } k;
        if (!P.read(a + FOUND, &r, 20) || !Proc::isPtr(r.p) || !r.cap || r.cap > 4096 || !r.n || r.n > SLOTS || !P.read(a + COMPOSITE, &k, sizeof k)) continue;
        for (u32 i = 0; i < r.n; ++i) {
            struct { u64 body; double at[3]; } e;
            if (!(k.taken >> i & 1) || !P.read(r.p + (r.head + i) % r.cap * (u64)ENTRY, &e, 32)) continue;
            RadarHit h; h.from = v; h.comp = c; h.slot = (int)i + 1; h.distance = k.ch[i * 4]; h.azimuth = k.ch[i * 4 + 1]; h.elevation = k.ch[i * 4 + 2]; h.age = k.ch[i * 4 + 3]; memcpy(h.at, e.at, 24); h.thing = e.body; h.radar = a; h.seen = now;
            auto it = RH.bodies.find(e.body); if (it != RH.bodies.end()) { h.on = S.snap->vehicles[it->second.first]; h.body = it->second.second; }
            auto old = std::find_if(RH.hits.begin(), RH.hits.end(), [&](const RadarHit& o) { return o.radar == a && o.thing == e.body; });
            if (old == RH.hits.end()) RH.hits.push_back(h); else *old = h;
            auto& t = RH.trail[HitKey(h)]; const P3 at{h.at[0], h.at[1], h.at[2]}; if (t.empty() || (now - t.back().first > .2 && Dist(at, t.back().second) > .05)) t.push_back({now, at}); while (t.size() > 240 || (!t.empty() && now - t.front().first > 60)) t.pop_front();
        }
    }
    RH.hits.erase(std::remove_if(RH.hits.begin(), RH.hits.end(), [&](const RadarHit& h) { return now - h.seen > 3; }), RH.hits.end());
    for (auto i = RH.trail.begin(); i != RH.trail.end();) if (i->second.empty() || now - i->second.back().first > 60) i = RH.trail.erase(i); else ++i;
}
static std::string HitWho(const double* at);   // worldui.h: the person or object there
static std::string HitName(const RadarHit& h) { if (h.on) return VehName(*h.on); const std::string s = HitWho(h.at); return s.empty() ? "not a vehicle" : s; }
// Speed over the last seconds of its trail, in m/s.
static P3 HitSpeed(const RadarHit& h) {
    auto t = RH.trail.find(HitKey(h)); if (t == RH.trail.end() || t->second.size() < 2) return {}; auto& q = t->second; auto& b = q.back(); size_t i = q.size() - 1; while (i && b.first - q[i].first < 2) --i; const double s = b.first - q[i].first; if (s < .3 || ImGui::GetTime() - b.first > 1.5) return {};
    return {(b.second.x - q[i].second.x) / s, (b.second.y - q[i].second.y) / s, (b.second.z - q[i].second.z) / s};
}
static std::string HitData(const RadarHit& h) { return Fmt("%.0f m, azimuth %+.1f\xC2\xB0, elevation %+.1f\xC2\xB0", h.distance, h.azimuth * 360, h.elevation * 360); }
static void ShowHit(const RadarHit& h);   // map3dui.h
// Where a point of the vehicle is in the world. at: in blocks.
struct BodyPlace {
    double m[16]; V3 com; bool ok = false;
    BodyPlace(const Proc& P, u64 body) { ok = P.read(body + L::B_XFORM, m, sizeof m) && std::isfinite(m[12]) && P.read(body + L::B_CENTER, &com, 12) && Flight::good(com); }
    P3 point(V3 at) const { const double x = at.x * .25 - com.x, y = at.y * .25 - com.y, z = at.z * .25 - com.z; return {m[12] + x * m[0] + y * m[4] + z * m[8], m[13] + x * m[1] + y * m[5] + z * m[9], m[14] + x * m[2] + y * m[6] + z * m[10]}; }
    V3 way(V3 d) const { return {float(d.x * m[0] + d.y * m[4] + d.z * m[8]), float(d.x * m[1] + d.y * m[5] + d.z * m[9]), float(d.x * m[2] + d.y * m[6] + d.z * m[10])}; }
    V3 back(const P3& w) const { const double x = w.x - m[12], y = w.y - m[13], z = w.z - m[14]; return {float((x * m[0] + y * m[1] + z * m[2] + com.x) * 4), float((x * m[4] + y * m[5] + z * m[6] + com.y) * 4), float((x * m[8] + y * m[9] + z * m[10] + com.z) * 4)}; }   // to blocks
};
static void OpenVehicle(const Vehicle& v) { if (!v.bodies.empty()) W.selVeh = v.bodies[0].addr; }

// seen: the radars that see this vehicle. Otherwise what this vehicle's radars see, or only the radar with this address.
static int RadarTable(const Vehicle& v, bool seen, u64 only = 0) {
    std::vector<const RadarHit*> l;
    for (auto& h : RH.hits) if (seen ? h.on && h.on->addr == v.addr : h.from->addr == v.addr && (!only || h.from->comps[h.comp].addr == only)) l.push_back(&h);
    if (l.empty()) return 0;
    const float fs = ImGui::GetFontSize();
    const ImGuiTableFlags tf = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY | ImGuiTableFlags_ScrollX | ImGuiTableFlags_SizingFixedFit;
    if (!ImGui::BeginTable(seen ? "seen" : "sees", 8, tf, ImVec2(0, std::min<float>(l.size() + 1.8f, 9) * ImGui::GetFrameHeight()))) return (int)l.size();
    for (const char* n : {"ID", "Channels", seen ? "Radar" : "Target", "Distance", "Azimuth", "Elevation", "Age", seen ? "Body hit" : "Radar"}) ImGui::TableSetupColumn(n);
    ImGui::TableSetupScrollFreeze(1, 1); ImGui::TableHeadersRow(); int id = 0;
    for (auto* h : l) {
        ImGui::TableNextRow(); ImGui::PushID(++id);
        ImGui::TableNextColumn(); if (Link(Fmt("%d", h->slot), 9)) ShowHit(*h); Tip("Shows this target in the 3D world and follows it.");
        ImGui::TableNextColumn(); ImGui::Text("on/off %d, numbers %d-%d", h->slot, h->slot * 4 - 3, h->slot * 4); Tip("Where logic finds this target on the radar's composite: distance, azimuth, elevation, age.");
        ImGui::TableNextColumn();
        if (seen) { if (Link(h->from->comps[h->comp].title() + " on " + VehName(*h->from), 0)) { OpenVehicle(*h->from); SelectComp(*h->from, h->comp, true); } }
        else if (h->on) { if (Link(VehName(*h->on), 0)) OpenVehicle(*h->on); }
        else { ImGui::Text("%s, at %.0f, %.0f, %.0f", HitName(*h).c_str(), h->at[0], h->at[1], h->at[2]); Tip("A person, an object or something else with a body of its own."); }
        ImGui::TableNextColumn(); ImGui::Text("%.1f m", h->distance);
        ImGui::TableNextColumn(); ImGui::Text("%+.4f", h->azimuth); ImGui::SameLine(0, fs * .4f); ImGui::TextColored(cDim, "%+.1f\xC2\xB0", h->azimuth * 360);
        ImGui::TableNextColumn(); ImGui::Text("%+.4f", h->elevation); ImGui::SameLine(0, fs * .4f); ImGui::TextColored(cDim, "%+.1f\xC2\xB0", h->elevation * 360);
        ImGui::TableNextColumn(); const double gone = ImGui::GetTime() - h->seen; if (gone > .25) ImGui::TextColored(cDim, "seen %.1f s ago", gone); else ImGui::Text("%.0f ticks", h->age); Tip("Since the scan that found it. A target that left the beam stays in this list for three seconds.");
        ImGui::TableNextColumn(); if (seen) ImGui::Text("%d", h->on->bodies[h->body].id); else ImGui::TextUnformatted(h->from->comps[h->comp].title().c_str());
        ImGui::PopID();
    }
    ImGui::EndTable();
    return (int)l.size();
}
static void RadarOverview(const Vehicle& v) {
    ReadRadars();
    int seen = 0, sees = 0, own = 0;
    for (auto& h : RH.hits) { seen += h.on && h.on->addr == v.addr; sees += h.from->addr == v.addr; }
    for (auto& c : v.comps) own += c.cls == "radar";
    if (!RH.radars || (!seen && !own)) return;
    ImGui::SeparatorText("Radar"); Tip("Live, from the radars' last scans. The numbers are the ones on their composite, noise included.");
    if (seen) { ImGui::TextColored(cWarn, "Seen by %d radar%s", seen, seen == 1 ? "" : "s"); RadarTable(v, true); }
    else { ImGui::PushTextWrapPos(0); ImGui::TextColored(cDim, "No radar has it on its composite right now."); ImGui::PopTextWrapPos(); }
    if (own) { ImGui::TextColored(cDim, "%d radar%s on board, %d target%s", own, own == 1 ? "" : "s", sees, sees == 1 ? "" : "s"); if (sees) RadarTable(v, false); }
}
