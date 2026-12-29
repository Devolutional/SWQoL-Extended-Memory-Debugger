// The World map page in 3D. Included by worldui.h.
#pragma once
#include "world3d.h"

static struct {
    struct Tile { World3D::Mesh lod[LandLoader::LODS]; bool asked[LandLoader::LODS] = {}, none[LandLoader::LODS] = {}; };
    struct Body { World3D::Mesh mesh; };
    struct Veh { std::vector<World3D::Mesh> bodies; size_t comps = 0; int id = -1; double at = 0; std::shared_ptr<const Vehicle> from; };
    World3D view; LandLoader land; std::unordered_map<std::string, Tile> tiles; std::string rom; World3D::Mesh man, animal, thing, dead;
    std::map<u64, Veh> vehs; BlockArt art; std::shared_ptr<Proc> proc; std::thread job; std::atomic<bool> busy{false}, done{false}, stop{false}; BlockArt::Built built; std::shared_ptr<const Vehicle> jobOf;
    float dist = 0; float reach = 12; double zoomed = 0; bool buildings = true;
} W3;
static void World3DStop() { W3.stop = true; if (W3.job.joinable()) W3.job.join(); W3.stop = false; W3.busy = W3.done = false; W3.land.stop(); }
static void World3DRelease() { World3DStop(); for (auto& t : W3.tiles) for (auto& m : t.second.lod) m.release(); for (auto& v : W3.vehs) for (auto& m : v.second.bodies) m.release(); for (auto* m : {&W3.man, &W3.animal, &W3.thing, &W3.dead}) m->release(); W3.tiles.clear(); W3.vehs.clear(); W3.view.release(); }

// One vehicle after the other: the real shapes of its blocks, split up by body.
static void World3DVehicles(const World& w, const P3& mid) {
    const double now = ImGui::GetTime();
    if (W3.proc != S.proc) { if (W3.job.joinable()) { W3.stop = true; W3.job.join(); W3.stop = false; } W3.busy = W3.done = false; W3.art.clear(); W3.art.rom = GameFolder(S.proc); W3.art.lib = &gLib; W3.proc = S.proc; for (auto& v : W3.vehs) for (auto& m : v.second.bodies) m.release(); W3.vehs.clear(); }
    if (W3.done) {
        W3.job.join(); W3.done = W3.busy = false; auto v = W3.jobOf; auto& b = W3.built; W3.jobOf.reset(); std::vector<LandMesh> out(v->bodies.size()); std::vector<std::vector<int>> to(1); std::vector<u8> has(v->comps.size()); std::vector<u32> at(b.vb.size(), ~0u);
        auto put = [&](u32 i) { auto& x = b.vb[i]; const int c = x.comp; if (c < 0 || c >= (int)v->comps.size()) return; auto& m = out[v->comps[c].body]; has[c] = 1; if (at[i] == ~0u) { at[i] = (u32)m.v.size(); m.v.push_back({{x.p[0] * .25f, x.p[1] * .25f, x.p[2] * .25f}, x.color | 0xFF000000u, {x.n[0], x.n[1], x.n[2]}}); } m.i.push_back(at[i]); };
        for (u32 i : b.ib) put(i); for (u32 i : b.glass) put(i);
        for (size_t c = 0; c < v->comps.size(); ++c) if (!has[c]) for (auto& q : Footprint(v->comps[c], v->mcs)) { const V3i p = v->comps[c].world(q); World3D::box(out[v->comps[c].body], {p.x * .25f - .125f, p.y * .25f - .125f, p.z * .25f - .125f}, {p.x * .25f + .125f, p.y * .25f + .125f, p.z * .25f + .125f}, v->comps[c].color | 0xFF000000u); }
        auto& k = W3.vehs[v->addr]; for (auto& m : k.bodies) m.release(); k.bodies.assign(v->bodies.size(), {}); for (size_t i = 0; i < out.size(); ++i) World3D::upload(gDev, k.bodies[i], out[i]); k.comps = v->comps.size(); k.id = v->id; k.at = now; k.from = v; b = {};
    }
    if (!S.snap) return; std::unordered_set<u64> here; const Vehicle* next = nullptr; double best = 4000;
    for (auto& v : S.snap->vehicles) {
        if (v->bodies.empty()) continue; here.insert(v->addr); auto f = W3.vehs.find(v->addr); if (f != W3.vehs.end() && f->second.id == v->id && f->second.bodies.size() == v->bodies.size() && (f->second.comps == v->comps.size() || now - f->second.at < 5)) { f->second.from = v; continue; }
        const double d = Dist(mid, {v->bodies[0].m[12], v->bodies[0].m[13], v->bodies[0].m[14]}); if (d < best) { best = d; next = v.get(); }
    }
    for (auto i = W3.vehs.begin(); i != W3.vehs.end();) if (here.count(i->first)) ++i; else { for (auto& m : i->second.bodies) m.release(); i = W3.vehs.erase(i); }
    if (!next || W3.busy || !S.proc || W3.vehs.size() > 120) return;
    for (auto& v : S.snap->vehicles) if (v.get() == next) W3.jobOf = v; W3.busy = true;
    W3.job = std::thread([proc = S.proc, own = W3.jobOf] { W3.built = W3.art.build(*proc, *own, -1, -1, 0, true, [](const Comp& c) { return (u32)ClassColor(c); }, {}, &W3.stop); W3.done = true; }); (void)w;
}
static void World3DFigures() {
    if (W3.man.count) return; LandMesh m; const u32 skin = 0xFF9CB8DC, cloth = 0xFFD0D0D0, dark = 0xFF606468;   // 1.8 m tall, looking along z
    World3D::box(m, {-.21f, 0, -.09f}, {-.03f, .84f, .1f}, dark); World3D::box(m, {.03f, 0, -.09f}, {.21f, .84f, .1f}, dark); World3D::box(m, {-.23f, .84f, -.13f}, {.23f, 1.46f, .13f}, cloth); World3D::box(m, {-.36f, .8f, -.08f}, {-.24f, 1.44f, .08f}, cloth); World3D::box(m, {.24f, .8f, -.08f}, {.36f, 1.44f, .08f}, cloth); World3D::box(m, {-.11f, 1.5f, -.12f}, {.11f, 1.8f, .13f}, skin); World3D::box(m, {-.03f, 1.6f, .13f}, {.03f, 1.66f, .18f}, skin);
    World3D::upload(gDev, W3.man, m); LandMesh d = m; for (auto& v : d.v) { v.p = {v.p.x, v.p.z + .15f, v.p.y - .9f}; v.n = {v.n.x, v.n.z, v.n.y}; } World3D::upload(gDev, W3.dead, d);
    LandMesh a; World3D::box(a, {-.16f, .35f, -.45f}, {.16f, .7f, .4f}, cloth); World3D::box(a, {-.1f, .55f, .4f}, {.1f, .82f, .7f}, cloth); for (int i = 0; i < 4; ++i) { const float x = i & 1 ? .1f : -.1f, z = i & 2 ? .3f : -.35f; World3D::box(a, {x - .04f, 0, z - .04f}, {x + .04f, .35f, z + .04f}, dark); } World3D::upload(gDev, W3.animal, a);
    LandMesh t; World3D::box(t, {-.25f, 0, -.25f}, {.25f, .5f, .25f}, 0xFFFFFFFF); World3D::upload(gDev, W3.thing, t);
}
static void MapMenu();   // worldui.h
static const RadarHit* MapHit() { if (M.sel == SEL_HIT) for (auto& h : RH.hits) if (HitKey(h) == M.key) return &h; return nullptr; }
static void ShowHit(const RadarHit& h) { M.threeD = M.radar = M.follow = true; ShowOnMap(SEL_HIT, HitKey(h), {h.at[0], h.at[1], h.at[2]}); }
// Radars that may be shown: on somebody else's server that hides vehicles, only of vehicles the map shows as well.
static bool RadarShown(const World& w, const Vehicle& v) { if (!w.hideVehicles) return true; for (auto& q : w.vehs) if (q.vehicle == v.addr) return true; return false; }

static void MapView3D(const World& w, const Ref& y) {
    const ImVec2 p0 = ImGui::GetCursorScreenPos(), sz = ImGui::GetContentRegionAvail(); if (sz.x < 80 || sz.y < 80) return; ImGuiIO& io = ImGui::GetIO(); const float fs = ImGui::GetFontSize(); const ImVec2 p1(p0.x + sz.x, p0.y + sz.y);
    ImGui::InvisibleButton("world3", sz, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle); const bool hov = ImGui::IsItemHovered(); Orbit& cam = W3.view.cam;
    if (M.scene != w.scene || M.mpp <= 0) { if (M.scene != w.scene) { M.sel = SEL_NONE; M.marker = false; } M.scene = w.scene; const P3* c = y.ok ? &y.pos : nullptr; for (auto& v : w.vehs) if (!c && !v.isStatic) c = &v.pos; M.cx = c ? c->x : 0; M.cz = c ? c->z : 0; M.mpp = c ? .12 : 20; M.height = c ? c->y : 0; M.grid = OnMoon({M.cx, 0, 0}); W3.dist = 0; }
    const float focal = cam.focal(); if (W3.dist <= 0) { cam.yaw = 3.14159f + .5f; cam.pitch = .5f; } W3.dist = float(M.mpp * sz.y * focal / 2);   // the flat map and this one share place and zoom
    if (M.follow) { const P3* c = y.ok ? &y.pos : nullptr; if (M.sel == SEL_OBJ) for (auto& o : w.objs) if (o.addr == M.key) c = &o.pos; if (M.sel == SEL_VEH) for (auto& v : w.vehs) if (v.addr == M.key) c = &v.pos; P3 hit; if (auto* h = MapHit()) { hit = {h->at[0], h->at[1], h->at[2]}; c = &hit; } if (c) { M.cx = c->x; M.cz = c->z; M.height = c->y; } }
    cam.target = {}; if (hov && io.MouseWheel) W3.dist *= powf(.85f, io.MouseWheel); W3.dist = std::max(2.f, std::min(60000.f, W3.dist)); cam.dist = W3.dist; M.mpp = W3.dist * 2 / (sz.y * focal);
    if (ImGui::IsItemActive()) {
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Left, 4)) { cam.yaw += io.MouseDelta.x * .007f; cam.pitch = std::max(-.6f, std::min(1.55f, cam.pitch + io.MouseDelta.y * .007f)); }
        else if (ImGui::IsMouseDragging(ImGuiMouseButton_Right, 4) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0)) { const float k = 2 * cam.dist / focal / sz.y; const V3 r = cam.right(); V3 f = cam.ahead(); f.y = 0; const float l = std::max(.05f, sqrtf(Dot(f, f))); f = f * (1 / l); if (io.KeyShift) M.height += io.MouseDelta.y * k; else { const V3 d = r * (-io.MouseDelta.x * k) + f * (io.MouseDelta.y * k / std::max(.25f, sinf(fabsf(cam.pitch)))); M.cx += d.x; M.cz += d.z; } M.follow = false; }
    }
    const P3 mid{M.cx, M.height, M.cz}; auto rel = [&](const P3& p) { return V3{float(p.x - mid.x), float(p.y - mid.y), float(p.z - mid.z)}; }; const float reach = W3.reach * 1000; W3.view.fog = std::max(reach, cam.dist * 1.6f);
    static std::string rom; static std::string triedFor; if (const std::string q = gPlaces.game + "|" + gGameDir + "|" + gGameKnown; q != triedFor) { triedFor = q; rom.clear(); std::string test;
#ifdef CHECKS
        if (auto* e = getenv("SW_LAND")) test = e;
#endif
        for (auto& f : {test, gPlaces.game, gGameDir, gGameKnown}) if (rom.empty() && !f.empty() && IsFile(f + "\\rom\\meshes\\workbench.mesh")) rom = f; } if (rom != W3.rom) { W3.rom = rom; W3.land.folder(rom); for (auto& t : W3.tiles) for (auto& m : t.second.lod) m.release(); W3.tiles.clear(); } W3.land.start(); World3DVehicles(w, mid); World3DFigures();
    { LandLoader::Done d; for (int i = 0; i < 6 && W3.land.take(d); ++i) { auto f = W3.tiles.find(d.name); if (f == W3.tiles.end()) continue; World3D::upload(gDev, f->second.lod[d.lod], d.mesh); f->second.none[d.lod] = d.mesh.i.empty(); } }
    if (!W3.view.begin(gDev, gCtx, (int)sz.x, (int)sz.y)) { ImGui::GetWindowDrawList()->AddText(p0, ImGui::GetColorU32(cBad), W3.view.error.c_str()); return; }
    int known = 0, land = 0; const size_t left = W3.land.waiting();
    if (M.tiles && w.tiles) {
        struct See { const WTile* t; float d; }; std::vector<See> see; const V3 eye = cam.eye(); const float far_ = std::max(reach, cam.dist * 1.8f);
        for (auto& t : *w.tiles) { if (t.grid != M.grid) continue; const V3 c = rel({t.x * 1000.0, 0, t.z * 1000.0}), q = cam.view(c); const float dx = std::max(0.f, fabsf(eye.x - c.x) - 500), dz = std::max(0.f, fabsf(eye.z - c.z) - 500), d = sqrtf(dx * dx + dz * dz + eye.y * eye.y * .5f); if (d > far_ || q.z < -900) continue; see.push_back({&t, d}); }
        std::sort(see.begin(), see.end(), [](const See& a, const See& b) { return a.d < b.d; }); size_t ask = left;
        for (auto& s : see) {
            auto& t = W3.tiles[s.t->name]; const int want = s.d < 2500 && W3.buildings ? LandLoader::NEAR_ : s.d < 9000 ? LandLoader::MID : LandLoader::FAR_;
            if (!t.asked[want] && ask < 6) { t.asked[want] = true; W3.land.ask(s.t->name, want); ++ask; } const World3D::Mesh* m = &t.lod[want]; for (int l : {LandLoader::MID, LandLoader::NEAR_, LandLoader::FAR_}) if (!m->count) m = &t.lod[l];
            if (!m->count) { land += t.none[want]; continue; } ++known; World3D::Place p; const V3 c = rel({s.t->x * 1000.0, 0, s.t->z * 1000.0}); p.at[0] = c.x; p.at[1] = c.y; p.at[2] = c.z; W3.view.draw(*m, p);
        }
        for (auto& t : W3.tiles) if (t.second.lod[0].count) { bool close = false; for (auto& s : see) close |= s.d < 5000 && s.t->name == t.first; if (!close) { t.second.lod[0].release(); t.second.asked[0] = false; } }
    }
    struct Box { P3 at; float r; }; std::map<u64, Box> size;   // of vehicles, for clicking
    if (M.vehs && S.proc) for (auto& e : W3.vehs) {
        auto& k = e.second; if (!k.from) continue; for (size_t b = 0; b < k.bodies.size() && b < k.from->bodies.size(); ++b) {
            double m[16]; if (!S.proc->read(k.from->bodies[b].addr + L::B_XFORM, m, sizeof m) || BadF((float)m[12])) continue; World3D::Place p; for (int i = 0; i < 3; ++i) { p.x[i] = (float)m[i]; p.y[i] = (float)m[4 + i]; p.z[i] = (float)m[8 + i]; } V3 com; if (!S.proc->read(k.from->bodies[b].addr + L::B_CENTER, &com, 12) || !Flight::good(com)) com = {};   // the game keeps the place of the center of mass, the blocks count from the vehicle's origin
            const V3 c = rel({m[12], m[13], m[14]}); for (int i = 0; i < 3; ++i) p.at[i] = (&c.x)[i] - p.x[i] * com.x - p.y[i] * com.y - p.z[i] * com.z;
            W3.view.draw(k.bodies[b], p); if (!b) size[e.first] = {{m[12], m[13], m[14]}, 0};
        }
    }
    auto kind = [](const WObj& o) { return o.peer >= 0 ? 2 : o.type == 1 ? 1 : o.type == 59 || o.type == 72 ? 3 : 4; }; auto shown = [&](const WObj& o) { const int k = kind(o); return k == 2 ? M.players : k == 1 ? M.npcs : k == 3 ? M.animals : M.items; };
    for (auto& o : w.objs) {
        if (!shown(o) || OnMoon(o.pos) != (M.grid == 1)) continue; const V3 c = rel(o.pos); if (Dot(c, c) > 9e6f) continue; const int k = kind(o); World3D::Place p; const float s = o.scale > 0 ? o.scale : 1; for (int i = 0; i < 3; ++i) { p.x[i] = o.ax[0][i] * s; p.y[i] = o.ax[1][i] * s; p.z[i] = o.ax[2][i] * s; p.at[i] = (&c.x)[i] - (o.person() ? .9f * o.ax[1][i] : 0); }
        W3.view.draw(k == 4 ? W3.thing : k == 3 ? W3.animal : o.alive() ? W3.man : W3.dead, p, (ObjColor(o, y) & 0xFFFFFF) | 0x90000000);
    }
    if (!M.grid) W3.view.water(gDev, float(-mid.y)); auto* pic = W3.view.finish(); auto* dl = ImGui::GetWindowDrawList(); dl->AddImage((ImTextureID)(intptr_t)pic, p0, ImVec2(p0.x + (int)sz.x, p0.y + (int)sz.y)); dl->PushClipRect(p0, p1, true);

    // ---- names, markers and lines on top
    const float nz = W3.view.nearZ(); auto flat = [&](V3 q) { const float k = focal / q.z * sz.y / 2; return ImVec2(p0.x + sz.x / 2 + q.x * k, p0.y + sz.y / 2 - q.y * k); };
    auto spot = [&](const P3& p, ImVec2& o, float* scale = nullptr) { const V3 q = cam.view(rel(p)); if (q.z < nz) return false; o = flat(q); if (scale) *scale = focal / q.z * sz.y / 2; return o.x > p0.x - 200 && o.x < p1.x + 200 && o.y > p0.y - 200 && o.y < p1.y + 200; };
    auto line = [&](const P3& pa, const P3& pb, ImU32 c, float t) { V3 a = cam.view(rel(pa)), b = cam.view(rel(pb)); if (a.z < nz && b.z < nz) return; if (a.z < nz) a = b + (a - b) * ((b.z - nz) / (b.z - a.z)); else if (b.z < nz) b = a + (b - a) * ((a.z - nz) / (a.z - b.z)); dl->AddLine(flat(a), flat(b), c, t); };
    struct Hit { int kind = 0; u64 key = 0; std::string name; float d = 1e9f; P3 p; } best; auto touch = [&](ImVec2 c, float r, int k, u64 key, const std::string& name, const P3& p) { const float dx = io.MousePos.x - c.x, dy = io.MousePos.y - c.y, d = sqrtf(dx * dx + dy * dy) - r; if (hov && d < 10 && d < best.d) best = {k, key, name, d, p}; };
    std::vector<ImVec4> used; auto tag = [&](ImVec2 c, const std::string& t, ImU32 col, bool must) { const ImVec2 z = ImGui::CalcTextSize(t.c_str()); const ImVec4 r(c.x - z.x / 2 - 4, c.y - z.y - 12, c.x + z.x / 2 + 4, c.y - 9); if (!must) for (auto& u : used) if (r.x < u.z && r.z > u.x && r.y < u.w && r.w > u.y) return; used.push_back(r); dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.z, r.w), IM_COL32(12, 16, 22, 190), 4); dl->AddText(ImVec2(r.x + 4, r.y + 1), col, t.c_str()); };
    struct Late { ImVec2 at; std::string name; bool sel; }; std::vector<Late> later;   // names of tiles, where there is room left
    if (M.lines && w.tiles) for (auto& t : *w.tiles) { if (t.grid != M.grid) continue; const P3 c{t.x * 1000.0, 0, t.z * 1000.0}; const bool sel = M.sel == SEL_TILE && M.key == (t.addr ^ (u64)((t.x + 1000) * 4096 + t.z + 1000)); const V3 r = rel(c); if (!sel && Dot(r, r) > 36e6f) continue; const ImU32 col = sel ? IM_COL32(255, 255, 255, 230) : t.owned ? IM_COL32(90, 220, 130, 120) : IM_COL32(255, 255, 255, 28); for (int k = 0; k < 4; ++k) { auto q = [&](int i) { i &= 3; return P3{c.x + (i == 1 || i == 2 ? 500 : -500), 0, c.z + (i >= 2 ? 500 : -500)}; }; line(q(k), q(k + 1), col, sel ? 2.f : 1.f); } ImVec2 o; if (M.names && t.name.compare(0, 6, "seabed") && spot(c, o)) later.push_back({o, t.name, sel}); }
    if (M.zones && !M.grid) for (auto& z : w.zones) { const V3 r = rel(z.pos); if (Dot(r, r) > 16e6f) continue; const bool sel = M.sel == SEL_ZONE && M.key == z.addr; const ImU32 col = IM_COL32(250, 220, 90, sel ? 230 : 90); const float a = float(z.yaw * .0174533), s = sinf(a), c = cosf(a);
        if (z.type == 0) { auto q = [&](int i) { const double x = (i & 1 ? .5 : -.5) * z.size.x, h = (i & 2 ? .5 : -.5) * z.size.y, d = (i & 4 ? .5 : -.5) * z.size.z; return P3{z.pos.x + x * c + d * s, z.pos.y + h, z.pos.z - x * s + d * c}; }; for (int i = 0; i < 8; ++i) for (int k = 0; k < 3; ++k) if (!(i >> k & 1)) line(q(i), q(i | 1 << k), col, sel ? 2.f : 1.f); }
        else for (int i = 0; i < 40; ++i) { const float u = i * .15708f, v = u + .15708f; line({z.pos.x + cosf(u) * z.radius, z.pos.y, z.pos.z + sinf(u) * z.radius}, {z.pos.x + cosf(v) * z.radius, z.pos.y, z.pos.z + sinf(v) * z.radius}, col, sel ? 2.f : 1.f); }
        ImVec2 o; if (spot(z.pos, o)) { if (sel) tag(o, z.name.empty() ? "zone" : z.name, col | 0xFF000000, true); touch(o, 0, SEL_ZONE, z.addr, z.name.empty() ? "Zone" : z.name, z.pos); } }
    auto place = [&](const std::vector<WSpot>& l, bool on, int k, const char* n, ImU32 c) { if (on && !M.grid) for (auto& s : l) { ImVec2 o; if (!spot(s.pos, o)) continue; dl->AddCircle(o, 6, c, 0, 2); tag(o, n, c, M.sel == k && M.key == s.addr); touch(o, 0, k, s.addr, n, s.pos); } };
    place(w.volcanos, M.volcanos, SEL_VOLCANO, "volcano", IM_COL32(255, 100, 60, 255)); place(w.oil, M.oil, SEL_OIL, "oil deposit", IM_COL32(200, 150, 255, 255)); if (w.sky) place(w.sky->storms, M.storms, SEL_STORM, "storm", IM_COL32(160, 190, 255, 255));
    if (M.vehs) for (auto& v : w.vehs) {
        if (OnMoon(v.pos) != (M.grid == 1)) continue; ImVec2 o; float k; if (!spot(v.pos, o, &k)) continue; const bool sel = M.sel == SEL_VEH && M.key == v.addr, mine = y.owns(v.id), built = W3.vehs.count(v.vehicle) > 0; const ImU32 col = mine ? IM_COL32(80, 210, 255, 255) : v.crewAi ? IM_COL32(255, 170, 60, 255) : IM_COL32(255, 255, 255, v.loaded ? 240 : 150);
        if (!built || k < 1.2f || sel) dl->AddCircleFilled(o, sel ? 5.f : 3.5f, col); if (M.labels && (sel || !v.isStatic)) tag(o, v.title(), col, sel); touch(o, std::min(60.f, k * 1.5f), SEL_VEH, v.addr, v.title() + (v.loaded ? "" : "\nnot loaded"), v.pos);
    }
    for (auto& o : w.objs) {
        if (!shown(o) || OnMoon(o.pos) != (M.grid == 1)) continue; ImVec2 q; float k; if (!spot(o.pos, q, &k)) continue; const bool sel = M.sel == SEL_OBJ && M.key == o.addr; const ImU32 col = ObjColor(o, y); if (k < 5 || sel) dl->AddCircleFilled(q, sel ? 4.f : 2.5f, col);
        auto* tv = o.tgtVeh >= 0 ? w.veh(o.tgtVeh) : nullptr; auto* tc = o.tgtChar >= 0 ? w.obj(o.tgtChar) : nullptr; if (tv || tc) line(o.pos, tv ? tv->pos : tc->pos, IM_COL32(255, 90, 80, sel ? 230 : 110), sel ? 2.f : 1.f);
        if (o.person() && o.alive() && (sel || o.peer >= 0)) { const P3 e{o.pos.x + o.ax[1][0] * .7, o.pos.y + o.ax[1][1] * .7, o.pos.z + o.ax[1][2] * .7}; auto far_ = [&](double d) { return P3{e.x + o.look[0] * d, e.y + o.look[1] * d, e.z + o.look[2] * d}; }; line(e, far_(o.peer >= 0 ? 4 : 2.5), col, 2); }   // where the eyes point
        if (M.labels && (sel || o.peer >= 0 || (o.person() && k > 6))) tag({q.x, q.y - k * .9f}, o.title(), col, sel); touch(q, std::min(30.f, k * .6f), SEL_OBJ, o.addr, o.title() + (o.person() && o.peer < 0 ? "\n" + StateText(o) + "\n" + Relate(o, y).text : ""), o.pos);
    }
    if (M.radar && S.proc && S.snap) {
        ReadRadars(); const Proc& P = *S.proc; const double now = ImGui::GetTime(); auto to = [](const P3& a, V3 d, double k) { return P3{a.x + d.x * k, a.y + d.y * k, a.z + d.z * k}; };
        static std::shared_ptr<const Snapshot> of; static std::vector<std::shared_ptr<const Vehicle>> with; if (of != S.snap) { of = S.snap; with.clear(); for (auto& v : of->vehicles) for (auto& c : v->comps) if (c.def && (c.def->type == 56 || (c.def->type == 16 && c.def->key.find("radar") != std::string::npos))) { with.push_back(v); break; } }
        for (auto& v : with) {
            if (!RadarShown(w, *v)) continue; std::map<int, BodyPlace> at; const bool sel = M.sel == SEL_VEH && [&] { for (auto& q : w.vehs) if (q.addr == M.key) return q.vehicle == v->addr; return false; }();
            for (int i = 0; i < (int)v->comps.size(); ++i) {
                if (!v->comps[i].def || (v->comps[i].def->type != 56 && v->comps[i].def->type != 16)) continue; RadarBeam r; if (!RadarBeam::read(P, *v, i, r) || (M.radarOn && !r.on)) continue;
                auto b = at.find(r.body); if (b == at.end()) b = at.emplace(r.body, BodyPlace(P, v->bodies[r.body].addr)).first; if (!b->second.ok) continue;
                const P3 o = b->second.point(r.at); if (OnMoon(o) != (M.grid == 1)) continue; const double far_ = r.range * M.radarLen / 100; const ImU32 c = r.on ? IM_COL32(90, 230, 150, sel ? 220 : 130) : IM_COL32(150, 158, 168, 110);
                r.lines([&](V3 p, V3 q, bool edge) { line(edge ? o : to(o, b->second.way(p), far_), to(o, b->second.way(q), far_), c, sel ? 1.8f : 1.2f); });
                line(o, to(o, b->second.way(r.aim(0, 0, r.yaw)), far_), IM_COL32(90, 230, 150, r.on ? 200 : 70), 1.2f);
                ImVec2 q; if (M.labels && spot(o, q) && Dot(rel(o), rel(o)) < 4e6f) tag({q.x, q.y + fs * 2.4f}, v->comps[i].title() + ": " + r.text() + (r.on ? "" : ", off"), c | 0xFF000000, sel);
            }
        }
        std::map<u64, int> many; std::vector<ImVec4> tags; for (auto& h : RH.hits) {   // the targets, where the radar says they are
            if (!RadarShown(w, *h.from)) continue; const u64 key = HitKey(h); const bool sel = M.sel == SEL_HIT && M.key == key, old = now - h.seen > .5; const P3 p{h.at[0], h.at[1], h.at[2]}; if (OnMoon(p) != (M.grid == 1)) continue; const ImU32 c = old ? IM_COL32(170, 160, 120, 200) : IM_COL32(255, 210, 70, 255);
            BodyPlace b(P, h.from->bodies[h.from->comps[h.comp].body].addr); auto& rc = h.from->comps[h.comp]; if (b.ok) line(b.point({(float)rc.pos.x, (float)rc.pos.y, (float)rc.pos.z}), p, IM_COL32(255, 210, 70, sel ? 200 : 70), sel ? 1.8f : 1);
            if (auto t = RH.trail.find(key); t != RH.trail.end()) for (size_t i = 1; i < t->second.size(); ++i) line(t->second[i - 1].second, t->second[i].second, IM_COL32(255, 160, 60, std::max(30, int(220 - (now - t->second[i].first) * 3.3))), sel ? 2.5f : 1.6f);
            if (p.y > 4) line(p, {p.x, 0, p.z}, IM_COL32(255, 210, 70, 60), 1); const P3 s = HitSpeed(h); if (s.x || s.y || s.z) line(p, {p.x + s.x * 3, p.y + s.y * 3, p.z + s.z * 3}, IM_COL32(120, 200, 255, 230), 2);   // where it is in 3 seconds
            ImVec2 q; float k; if (!spot(p, q, &k)) continue; const float r = std::max(7.f, std::min(60.f, k * 2.5f)); for (int i = 0; i < 4; ++i) { const float x = i & 1 ? r : -r, z = i & 2 ? r : -r, l = r * .45f; dl->AddLine({q.x + x, q.y + z}, {q.x + x - (x > 0 ? l : -l), q.y + z}, c, sel ? 2.4f : 1.6f); dl->AddLine({q.x + x, q.y + z}, {q.x + x, q.y + z - (z > 0 ? l : -l)}, c, sel ? 2.4f : 1.6f); }
            if (M.labels && (many[h.thing]++ < 3 || sel)) { const double v = sqrt(s.x * s.x + s.y * s.y + s.z * s.z); const std::string a = Fmt("ID %d  ", h.slot) + HitName(h) + (old ? Fmt(", %.0f s ago", std::max(1., now - h.seen)) : v > .5 ? Fmt(", %.0f m/s", v) : ""), e = HitData(h); float y0 = q.y + r + 6; const float wd = std::max(ImGui::CalcTextSize(a.c_str()).x, ImGui::CalcTextSize(e.c_str()).x);
                for (size_t i = 0; i < tags.size(); ++i) if (q.x - wd / 2 - 5 < tags[i].z && q.x + wd / 2 + 5 > tags[i].x && y0 < tags[i].w && y0 + fs * 2 + 5 > tags[i].y) { y0 = tags[i].w + 3; i = (size_t)-1; }   // below the texts that are there already
                tags.push_back({q.x - wd / 2 - 5, y0, q.x + wd / 2 + 5, y0 + fs * 2 + 5}); dl->AddRectFilled({q.x - wd / 2 - 5, y0}, {q.x + wd / 2 + 5, y0 + fs * 2 + 5}, IM_COL32(12, 16, 22, 205), 4); dl->AddText({q.x - wd / 2, y0 + 1}, c, a.c_str()); dl->AddText({q.x - wd / 2, y0 + fs + 2}, IM_COL32(210, 216, 224, 255), e.c_str()); }
            touch(q, r, SEL_HIT, key, Fmt("ID %d on ", h.slot) + h.from->comps[h.comp].title() + "\n" + VehName(*h.from), p);
        }
    }
    for (auto& t : later) tag(t.at, t.name, IM_COL32(190, 200, 212, 170), t.sel);
    if (M.shots) for (auto& s : w.shots) { ImVec2 o; if (spot(s.pos, o)) dl->AddCircleFilled(o, 2.5f, IM_COL32(255, 240, 160, 255)); }
    if (M.marker) { ImVec2 o; line(M.mark, {M.mark.x, M.mark.y + 40, M.mark.z}, IM_COL32(255, 90, 200, 255), 2); if (spot({M.mark.x, M.mark.y + 40, M.mark.z}, o)) tag(o, y.ok ? "Marker, " + Metres(Dist(y.pos, M.mark)) : "Marker", IM_COL32(255, 160, 225, 255), true); }
    // Where the mouse meets the sea, or the level the picture turns around when that is above it.
    P3 under; bool ground = false; if (hov) { const V3 d = cam.ray((io.MousePos.x - p0.x) / sz.x * 2 - 1, 1 - (io.MousePos.y - p0.y) / sz.y * 2, sz.x / sz.y), e = cam.eye(); const float level = float(std::max(0.0, M.height) - mid.y), t = d.y ? (level - e.y) / d.y : -1; if (t > 0) { ground = true; under = {mid.x + e.x + d.x * t, mid.y + level, mid.z + e.z + d.z * t}; } }
    { double u = 1; const double per = M.mpp; while (u / per < 70) u *= u / per * 2 >= 70 ? 2 : u / per * 5 >= 70 ? 5 : 10; const ImVec2 s0(p0.x + 14, p1.y - 16); const float l = float(u / per); dl->AddRectFilled(ImVec2(s0.x - 6, s0.y - fs - 8), ImVec2(s0.x + l + 8, s0.y + 8), IM_COL32(18, 21, 27, 170), 4); dl->AddLine(s0, ImVec2(s0.x + l, s0.y), IM_COL32(255, 255, 255, 230), 2); dl->AddText(ImVec2(s0.x, s0.y - fs - 4), IM_COL32(255, 255, 255, 230), (u < 1000 ? Fmt("%.0f m", u) : Fmt("%.0f km", u / 1000)).c_str());
      const ImVec2 o(p1.x - 40, p0.y + 40); const V3 r = cam.right(); const float rl = std::max(.001f, sqrtf(r.x * r.x + r.z * r.z)); const ImVec2 e(o.x + r.z / rl * 24, o.y - r.x / rl * 24); dl->AddCircleFilled(o, 28, IM_COL32(18, 21, 27, 170)); dl->AddLine(ImVec2(o.x * 2 - e.x, o.y * 2 - e.y), e, IM_COL32(255, 255, 255, 200), 2); dl->AddText(ImVec2(e.x - 5, e.y - fs / 2), IM_COL32(255, 110, 100, 255), "N"); }
    std::string say; if (rom.empty()) say = "The game's folder is not known, so there is no land to draw. Choose it on the Files page."; else if (left > 1) say = "Loading land..."; else if (!known && land) say = ""; if (!say.empty()) dl->AddText(ImVec2(p0.x + 10, p0.y + 8), ImGui::GetColorU32(cDim), say.c_str());
    if (hov) {
        if (ground) { const std::string t = Fmt("x %.0f   z %.0f", under.x, under.z); const ImVec2 ts = ImGui::CalcTextSize(t.c_str()); dl->AddRectFilled(ImVec2(p1.x - ts.x - 20, p1.y - fs - 14), ImVec2(p1.x - 6, p1.y - 6), IM_COL32(18, 21, 27, 170), 4); dl->AddText(ImVec2(p1.x - ts.x - 13, p1.y - fs - 10), IM_COL32(255, 255, 255, 230), t.c_str()); }
        if (best.kind && !ImGui::IsMouseDragging(ImGuiMouseButton_Left, 4)) ImGui::SetTooltip("%s", best.name.c_str());
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && io.MouseDragMaxDistanceSqr[0] < 16) { if (best.kind) SelectMap(best.kind, best.key, nullptr); else if (auto* tl = ground ? TileAt(w, under.x, under.z) : nullptr) SelectMap(SEL_TILE, tl->addr ^ (u64)((tl->x + 1000) * 4096 + tl->z + 1000), nullptr); else M.sel = SEL_NONE; }
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && (best.kind || ground)) { const P3 c = best.kind ? best.p : under; M.cx = c.x; M.cz = c.z; M.height = c.y; if (best.kind) M.mpp = std::min(M.mpp, 30 * 2 / (double)(sz.y * focal)); }
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Right) && io.MouseDragMaxDistanceSqr[1] < 16 && (best.kind || ground)) { MenuAt = best.kind ? best.p : under; ImGui::OpenPopup("mapmenu"); }
    }
    dl->PopClipRect(); MapMenu();
}
