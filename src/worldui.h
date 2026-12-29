// The World, NPCs and Data tabs. Included by main.cpp.
#pragma once
static TileArt gArt;
static std::shared_ptr<const World> gWorld;
static std::string HitWho(const double* at) {
    const WObj* b = nullptr; double best = 2.5; if (gWorld) for (auto& o : gWorld->objs) { const double x = o.pos.x - at[0], y = o.pos.y - at[1], z = o.pos.z - at[2], d = sqrt(x * x + y * y + z * z); if (d < best) { best = d; b = &o; } } return b ? b->title() : "";
}
static std::shared_ptr<const GameTables> gTables;
static std::string gGameDir;

static ImU32 Col(const ImVec4& c, float a = 1) { return ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, c.w * a)); }
static std::string Metres(double d) { return fabs(d) < 1000 ? Fmt("%.0f m", d) : Fmt("%.2f km", d / 1000); }
static void KV(const char* k, const std::string& v, const char* tip = nullptr, ImVec4 c = ImVec4(0, 0, 0, 0)) {
    ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%s", k); if (tip) Tip("%s", tip);
    ImGui::TableNextColumn(); if (c.w > 0) ImGui::PushStyleColor(ImGuiCol_Text, c);
    ImGui::TextWrapped("%s", v.c_str());
    if (c.w > 0) ImGui::PopStyleColor();
}
static bool KVBegin(const char* id, float first = 0.42f) {
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) return false;
    ImGui::TableSetupColumn("k", ImGuiTableColumnFlags_WidthStretch, first); ImGui::TableSetupColumn("v", ImGuiTableColumnFlags_WidthStretch, 1 - first);
    return true;
}
static void Copy(const std::string& s) { ImGui::SetClipboardText(s.c_str()); Toast("Copied " + s); }
static std::string LuaPos(const P3& p) { return Fmt("matrix.translation(%.2f, %.2f, %.2f)", p.x, p.y, p.z); }

// ---------------------------------------------------------------- who "you" are
static struct {
    int peer = INT_MIN;          // INT_MIN: pick automatically
    std::set<int> star, notMine; // vehicle ids set by hand
} gYou;
struct Ref {
    bool ok = false; std::string name; P3 pos; int peer = -1, team = 0; u32 obj = 0; bool alive = false;
    std::vector<const WVeh*> vehs;
    bool owns(int id) const { for (auto* v : vehs) if (v->id == id) return true; return false; }
};
static Ref You(const World& w) {
    Ref r;
    const WPlayer* p = nullptr;
    if (gYou.peer != INT_MIN) p = w.player(gYou.peer);
    if (!p && w.mePeer >= 0) { p = w.player(w.mePeer); if (p && !p->placed) p = nullptr; }
    if (!p) for (auto& q : w.players) if (q.placed) { p = &q; break; }
    if (p) {
        r.ok = p->placed; r.name = p->name; r.pos = p->pos; r.peer = p->peer; r.obj = p->objId;
        if (auto* o = p->objId ? w.obj(p->objId) : nullptr) { r.team = o->team; r.alive = o->alive(); }
    }
    for (auto& v : w.vehs) {
        if (gYou.notMine.count(v.id)) continue;
        bool m = gYou.star.count(v.id) || (p && w.mine(v, *p));
        if (m) r.vehs.push_back(&v);
    }
    return r;
}
static void YouPicker(const World& w, const Ref& r) {
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
    if (ImGui::BeginCombo("##you", r.name.empty() ? "You: nobody" : ("You: " + r.name).c_str())) {
        if (ImGui::Selectable("Automatic", gYou.peer == INT_MIN)) gYou.peer = INT_MIN;
        for (auto& p : w.players) if (p.placed && ImGui::Selectable(Fmt("%s (peer %d)", p.name.c_str(), p.peer).c_str(), gYou.peer == p.peer)) gYou.peer = p.peer;
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Distances and NPC reactions are measured against this player and the player's vehicles.\nA vehicle counts as yours if you sit in it, or if a player spawned it from a workbench and it has your name on it or you are the only player.\nVehicles that addons or scripts spawned are never counted by themselves. You can mark any vehicle by hand on the World map page.");
}

// ---------------------------------------------------------------- NPC behavior against you
enum { REL_NONE, REL_FAR, REL_CLOSE, REL_TARGET, REL_AIM };
struct Relation { int level = REL_NONE; std::string text; double me = -1, veh = -1; const WVeh* closest = nullptr; };
static double Turn(double from, double to) { double d = fmod(to - from + 540, 360) - 180; return d < -180 ? d + 360 : d; }
static Relation Relate(const WObj& o, const Ref& y) {
    Relation r;
    if (y.ok) r.me = Dist(o.pos, y.pos);
    for (auto* v : y.vehs) { double d = Dist(o.pos, v->pos); if (v->id != o.seatVehId && (r.veh < 0 || d < r.veh)) { r.veh = d; r.closest = v; } }
    auto owned = [&](int id) -> const WVeh* { for (auto* v : y.vehs) if (id >= 0 && v->id == id) return v; return nullptr; };
    if (!o.alive()) { r.text = "down"; return r; }
    if (y.obj && o.aimChar == (int)y.obj) { r.level = REL_AIM; r.text = "Aiming its weapon at you"; return r; }
    if (auto* v = owned(o.aimVeh)) { r.level = REL_AIM; r.text = "Aiming its weapon at " + v->title(); return r; }
    std::string who = y.obj && o.tgtChar == (int)y.obj ? "you" : "";
    if (who.empty()) if (auto* v = owned(o.tgtVeh)) who = v->title();
    if (!who.empty()) {
        std::string st = AiStateName(o.seatType, o.aiState);
        r.level = o.active && (st == "gun run" || st == "fire at target" || st == "aim at target") ? REL_AIM : REL_TARGET;
        r.text = o.aiState ? AiStateName(o.seatType, o.aiState) + ", target: " + who : "Target is " + who + ", but its AI state is idle";
        if (!o.active) r.text += " (not loaded, so it does nothing)";
        return r;
    }
    if (o.hostile) {
        bool me = y.ok && y.alive && y.team < 30 && (o.hostile >> y.team & 1), veh = false;
        for (auto* v : y.vehs) veh |= v->team >= 0 && v->team < 30 && (o.hostile >> v->team & 1);
        double d = me ? r.me : veh ? r.veh : -1;
        P3 at = me ? y.pos : r.closest ? r.closest->pos : P3();
        if (d >= 0) {
            bool front = fabs(Turn(o.yaw, Bearing(o.pos, at))) <= 90;
            r.level = d <= 500 ? REL_TARGET : REL_CLOSE;
            r.text = std::string("Hostile to ") + (me ? "you" : "your vehicle's team") + (d > 500 ? ", too far to notice (500 m)" : front ? ", in range and in front: attacks when it sees " + std::string(me ? "you" : "it") : ", in range but facing away");
            if (!o.active) r.text += " (not loaded)"; else if (gWorld && gWorld->setting(0x36)) r.text += " (ceasefire is on)";
            return r;
        }
        r.text = "Hostile, but not to your team"; r.level = REL_FAR;
        return r;
    }
    double d = r.me >= 0 && (r.veh < 0 || r.me < r.veh) ? r.me : r.veh;
    r.level = d >= 0 && d < 500 ? REL_FAR : REL_NONE;
    r.text = o.peer >= 0 ? "Player" : "Not hostile";
    return r;
}
static ImVec4 RelColor(int l) { return l == REL_AIM ? cBad : l == REL_TARGET ? cWarn : l == REL_CLOSE ? ImVec4(0.95f, 0.85f, 0.55f, 1) : l == REL_FAR ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : cDim; }
static std::string StateText(const WObj& o) {
    if (!o.alive()) return "down";
    std::string s = AiStateName(o.seatType, o.aiState);
    if (o.aiState && (o.phase == 1 || o.phase == 2) && s == "gun run") s += o.phase == 1 ? " (turning in)" : " (attacking)";
    return s;
}
static const char* RelName(int l) { static const char* n[] = {"ignores you", "near, ignores you", "hostile, too far", "targets or can attack", "attacking you"}; return n[l]; }

struct NpcSample { double t; float d; int state, rel; };
struct NpcTrack { WObj last; Relation rel; std::string key; std::deque<NpcSample> h; bool here = true; double enteredAt = 0; };
struct NpcEvent { double t; u32 id; std::string who, what; double d; int level; };
struct StateStat { double time = 0, dsum = 0, dtime = 0, dmin = 1e18, startSum = 0, onYou = 0; int entered = 0, starts = 0; };
static struct {
    std::map<u32, NpcTrack> t;
    std::deque<NpcEvent> ev;
    std::map<std::string, StateStat> st;
    double last = 0;
    u64 scene = 0;
    bool on = true;
    u32 sel = 0;
} gNpc;
static double Near(const Relation& r) { return r.me >= 0 && (r.veh < 0 || r.me < r.veh) ? r.me : r.veh; }
static void TrackNpcs(const World& w) {
    if (w.scene != gNpc.scene) { gNpc.t.clear(); gNpc.ev.clear(); gNpc.st.clear(); gNpc.scene = w.scene; gNpc.last = w.when; gNpc.sel = 0; }
    if (!gNpc.on || w.when <= gNpc.last) { gNpc.last = w.when; return; }
    const double dt = std::min(1.0, w.when - gNpc.last);
    const bool first = gNpc.t.empty();
    gNpc.last = w.when;
    Ref y = You(w);
    for (auto& e : gNpc.t) e.second.here = false;
    auto log = [&](const WObj& o, const Relation& r, const std::string& what, int level) {
        gNpc.ev.push_back({w.when, o.id, o.title(), what, Near(r), level});
        while (gNpc.ev.size() > 1000) gNpc.ev.pop_front();
    };
    for (auto& o : w.objs) {
        if (!o.person() || o.peer >= 0) continue;
        auto it = gNpc.t.find(o.id);
        bool fresh = it == gNpc.t.end();
        NpcTrack& t = fresh ? gNpc.t[o.id] : it->second;
        Relation r = Relate(o, y);
        double d = Near(r);
        std::string key = std::string(o.seatVehId >= 0 || o.seatType ? SeatName(o.seatType) : o.active ? "on foot" : "not loaded") + ": " + (o.alive() ? AiStateName(o.seatType, o.aiState) : "down");
        auto& s = gNpc.st[key];
        if (key != t.key) { s.entered++; if (d >= 0) { s.startSum += d; s.starts++; } t.enteredAt = w.when; }
        s.time += dt; if (d >= 0) { s.dsum += d * dt; s.dtime += dt; s.dmin = std::min(s.dmin, d); }
        if (r.level >= REL_TARGET) s.onYou += dt;
        if (fresh) { if (!first) log(o, r, "appeared, " + StateText(o), r.level); }
        else {
            const WObj& p = t.last;
            if (o.aiState != p.aiState || o.seatType != p.seatType) log(o, r, StateText(p) + " > " + StateText(o), std::max(r.level, (int)REL_FAR));
            if (r.level != t.rel.level && (r.level >= REL_TARGET || t.rel.level >= REL_TARGET)) log(o, r, r.level > t.rel.level ? r.text : "stopped: now " + r.text, r.level);
            if (o.tgtVeh != p.tgtVeh || o.tgtChar != p.tgtChar) log(o, r, o.tgtVeh >= 0 ? Fmt("new target: vehicle %d", o.tgtVeh) : o.tgtChar >= 0 ? Fmt("new target: character %d", o.tgtChar) : "target cleared", r.level);
            if (o.hp < p.hp - 0.5f) log(o, r, o.hp <= 0 ? "went down" : Fmt("hurt, %.0f > %.0f HP", p.hp, o.hp), REL_CLOSE);
            if (o.active != p.active) log(o, r, o.active ? "loaded, its AI runs now" : "unloaded, its AI stopped", REL_NONE);
            if (o.hostile != p.hostile) log(o, r, o.hostile ? "became hostile to other teams" : "no longer hostile", REL_CLOSE);
            if (o.seatVehId != p.seatVehId) log(o, r, o.seatVehId >= 0 ? Fmt("sat down in vehicle %d", o.seatVehId) : "left its seat", REL_FAR);
        }
        t.key = key; t.last = o; t.rel = r; t.here = true;
        if (t.h.empty() || w.when - t.h.back().t > 0.5 || t.h.back().state != o.aiState || t.h.back().rel != r.level) t.h.push_back({w.when, (float)d, o.aiState, r.level});
        while (t.h.size() > 1200) t.h.pop_front();
    }
    for (auto it = gNpc.t.begin(); it != gNpc.t.end();) {
        if (it->second.here) { ++it; continue; }
        log(it->second.last, it->second.rel, "gone", REL_NONE);
        it = gNpc.t.erase(it);
    }
}

// ---------------------------------------------------------------- clock
static struct { std::deque<std::pair<double, u32>> h; std::vector<float> tps; double lastPlot = 0; } gClock;
static void TrackClock(const World& w) {
    auto& h = gClock.h;
    if (!h.empty() && (w.tick < h.back().second || w.when < h.back().first)) { h.clear(); gClock.tps.clear(); }
    if (h.empty() || w.when > h.back().first) h.push_back({w.when, w.tick});
    while (h.size() > 2 && w.when - h.front().first > 2.5) h.pop_front();
    if (w.when - gClock.lastPlot > 0.5 && h.size() > 2) {
        gClock.lastPlot = w.when;
        double t = h.back().first - h.front().first;
        gClock.tps.push_back(t > 0.4 ? float((h.back().second - h.front().second) / t) : 0);
        if (gClock.tps.size() > 240) gClock.tps.erase(gClock.tps.begin());
    }
}
static double Tps() { auto& h = gClock.h; double t = h.size() > 1 ? h.back().first - h.front().first : 0; return t > 0.4 ? (h.back().second - h.front().second) / t : 0; }

// Called once per frame: takes the newest world and updates everything that depends on it.
static void PullWorld() {
    std::shared_ptr<const World> w;
    { std::lock_guard<std::mutex> g(W.mu); w = W.world; gTables = W.tables; gGameDir = W.gameDir; }
    if (w == gWorld) return;
    gWorld = w; if (w) RadarBeam::endless = w->setting(0x33);
    if (!w) { gClock.h.clear(); return; }
    TrackClock(*w); TrackNpcs(*w);
}
static bool NeedWorld() {
    W.wantWorld = true;
    if (gWorld) return true;
    ImGui::Dummy(ImVec2(0, 12));
    ImGui::PushTextWrapPos(0); ImGui::TextColored(cDim, "%s", !S.proc ? S.status.c_str() : W.direct ? "Reading the world..." : "No world is running. Load a save, and the map will show up here."); ImGui::PopTextWrapPos();
    return false;
}
static void Goto(const WVeh& v) {
    if (S.snap) for (auto& k : S.snap->vehicles) if (k->addr == v.vehicle && v.vehicle && !k->bodies.empty()) { W.selVeh = k->bodies[0].addr; W.selMc = -1; S.selMc = -1; S.selComp = 0; S.mapZoom = 0; S.problemsAt = 0; S.gotoTab = TAB_OVERVIEW; return; }
    Toast("That vehicle is not loaded, so its blocks are not in memory");
}
// The seat somebody sits in, as a block of a loaded vehicle.
static const Comp* SeatBlock(const WObj& o) {
    if (o.seat && S.snap) for (auto& k : S.snap->vehicles) if (k->addr == o.seatVeh) for (auto& c : k->comps) if (c.addr == o.seat) return &c;
    return nullptr;
}
static std::string SeatText(const WObj& o) { auto* c = SeatBlock(o); return !c ? std::string(SeatName(o.seatType)) : c->custom.empty() ? c->title() : c->custom; }
static void GotoSeat(const WVeh& v, const WObj& o) { Goto(v); if (S.gotoTab == TAB_OVERVIEW && SeatBlock(o)) { S.selComp = o.seat; S.scrollComp = true; } }
static void SeatLinks(const World& w, const WObj& o) {
    if (o.seatVehId < 0) { ImGui::TextColored(cDim, o.active ? "On foot" : "Not loaded"); return; }
    auto* v = w.veh(o.seatVehId);
    if (!v) { ImGui::TextColored(cDim, "In vehicle %d, which is gone", o.seatVehId); return; }
    auto link = [](const std::string& t, int id) { ImGui::PushID(id); ImGui::PushStyleColor(ImGuiCol_Text, cAccent); const bool r = ImGui::Selectable(t.c_str(), false, 0, ImGui::CalcTextSize(t.c_str())); ImGui::PopStyleColor(); ImGui::PopID(); return r; };
    ImGui::TextColored(cDim, "Rides in"); ImGui::SameLine(); if (link(Fmt("%s (ID %d)", v->title().c_str(), v->id), 71)) Goto(*v); Tip("Opens this vehicle in the vehicle editor.");
    ImGui::SameLine(); ImGui::TextColored(cDim, "seat"); ImGui::SameLine(); if (link(SeatText(o), 72)) GotoSeat(*v, o); Tip("Opens the vehicle and selects this seat.");
}

// ---------------------------------------------------------------- World tab
enum { SEL_NONE, SEL_TILE, SEL_OBJ, SEL_VEH, SEL_ZONE, SEL_VOLCANO, SEL_OIL, SEL_STORM, SEL_HIT };
static struct {
    double cx = 0, cz = 0, mpp = 0;  // centre and metres per pixel, 0: fit on first use
    int grid = 0;                    // 0 world, 1 moon
    int sel = SEL_NONE; u64 key = 0;
    bool follow = false, marker = false;
    P3 mark;
    bool tiles = true, lines = true, names = true, vehs = true, npcs = true, players = true, animals = true, items = true, loot = false, zones = true, volcanos = true, oil = true, storms = true, shots = true, labels = true;
    int sky = 0;  // weather picture: none, wind, rain, fog, temperature
    char find[64] = "";
    int list = 0;
    u64 scene = 0;
    bool radar = true, radarOn = true; float radarLen = 100; bool threeD = true; double height = 0;   // height: of the last thing the map was centred on
} M;
static P3 MenuAt;
static bool OnMoon(const P3& p) { return p.x > 156000; }  // the game keeps the moon 200 km east of the world
static ImU32 ObjColor(const WObj& o, const Ref& y) {
    if (o.peer >= 0) return o.peer == y.peer ? IM_COL32(80, 210, 255, 255) : IM_COL32(120, 170, 255, 255);
    if (o.type == 1) { if (!o.alive()) return IM_COL32(130, 130, 130, 255); int l = Relate(o, y).level; return l == REL_AIM ? IM_COL32(255, 70, 70, 255) : l >= REL_CLOSE || o.hostile ? IM_COL32(255, 170, 60, 255) : IM_COL32(120, 235, 130, 255); }
    if (o.type == 58) return IM_COL32(255, 110, 30, 255);
    if (o.type == 59 || o.type == 72) return IM_COL32(225, 160, 255, 255);
    return IM_COL32(240, 235, 200, 255);
}
static void SelectMap(int kind, u64 key, const P3* center) {
    M.sel = kind; M.key = key;
    if (kind == SEL_OBJ && gWorld) for (auto& o : gWorld->objs) if (o.addr == key && o.person()) gNpc.sel = o.id;
    if (center) { M.grid = OnMoon(*center); M.cx = center->x; M.cz = center->z; M.height = center->y; M.mpp = std::min(M.mpp, M.threeD ? .15 : 4.0); }
}
static void ShowOnMap(int kind, u64 key, const P3& p) { SelectMap(kind, key, &p); S.gotoTab = TAB_WORLD; }

static void Place(const P3& p, const Ref& y) {
    KV("Position", Fmt("%.1f, %.1f, %.1f", p.x, p.y, p.z), "East, height, north. The same x, y, z addons and GPS use (GPS: x and z).");
    if (y.ok) KV("From you", Fmt("%s, bearing %.0f°", Metres(Dist(y.pos, p)).c_str(), Bearing(y.pos, p)));
    if (M.marker) KV("From marker", Fmt("%s, bearing %.0f°", Metres(Dist(M.mark, p)).c_str(), Bearing(M.mark, p)));
}
static void PlaceButtons(const P3& p, u64 mem) {
    if (ImGui::SmallButton("Centre")) { M.cx = p.x; M.cz = p.z; M.height = p.y; }
    ImGui::SameLine(); if (ImGui::SmallButton("Copy x, y, z")) Copy(Fmt("%.2f, %.2f, %.2f", p.x, p.y, p.z));
    ImGui::SameLine(); if (ImGui::SmallButton("Lua")) Copy(LuaPos(p));
    Tip("Copies the position as matrix.translation(x, y, z) for addon scripts.");
    if (mem) { ImGui::SameLine(); if (ImGui::SmallButton("Memory")) OpenMemory(mem); }
}
static std::string Teams(u32 m) { std::string s; for (int i = 0; i < 32; ++i) if (m >> i & 1) s += (s.empty() ? "" : ", ") + std::to_string(i); return s.empty() ? "none" : s; }

static void ObjDetails(const World& w, const WObj& o, const Ref& y) {
    ImGui::TextWrapped("%s", o.title().c_str());
    ImGui::TextColored(cDim, "%s", o.peer >= 0 ? Fmt("Player, peer %d", o.peer).c_str() : NameOf(kObjTypes, o.type).c_str());
    PlaceButtons(o.pos, o.addr);
    if (KVBegin("od")) {
        Place(o.pos, y);
        KV("Object ID", std::to_string(o.id), "The object_id addon scripts use.");
        KV("Heading", Fmt("%.0f°", o.yaw)); if (o.person()) KV("Looks", Fmt("%.0f\xC2\xB0 %s", fabsf(o.pitch), o.pitch < 0 ? "down" : "up"));
        KV("Loaded", o.active ? "yes" : "no, too far from any player", "Objects far from every player are only stored. Their physics and AI do not run.");
        if (o.type == 1) {
            KV("Health", Fmt("%.0f", o.hp), nullptr, o.hp <= 0 ? cBad : ImVec4(0, 0, 0, 0));
            KV("Outfit", NameOf(kOutfits, o.outfit));
            KV("Team", std::to_string(o.team));
            if (o.item > 0 || o.items[0]) { if (S.proc) gNpcTools.find(*S.proc); std::string s; for (int i : o.items) if (i) s += (s.empty() ? "" : ", ") + gNpcTools.itemName(i); if (!s.empty()) KV("Items", s, "What it carries. Select it on the NPCs page to change it."); }
            if (o.seatVehId >= 0) { auto* v = w.veh(o.seatVehId); KV("Rides in", (v ? Fmt("%s (ID %d)", v->title().c_str(), v->id) : Fmt("vehicle %d", o.seatVehId)) + "\n" + SeatText(o)); }
            if (o.peer < 0) {
                Relation r = Relate(o, y);
                KV("AI state", Fmt("%s (%d)", StateText(o).c_str(), o.aiState), "Set with server.setAIState. What a number means depends on the seat.");
                KV("Attacks teams", Teams(o.hostile), "Set with server.setAICharacterTargetTeam.");
                if (o.tgtVeh >= 0) { auto* v = w.veh(o.tgtVeh); KV("Target", v ? v->title() : Fmt("vehicle %d", o.tgtVeh)); }
                if (o.tgtChar >= 0) { auto* c = w.obj(o.tgtChar); KV("Target", c ? c->title() : Fmt("character %d", o.tgtChar)); }
                if (o.dest.x || o.dest.y || o.dest.z) KV("Destination", Fmt("%.0f, %.0f, %.0f (%s away)", o.dest.x, o.dest.y, o.dest.z, Metres(Dist(o.pos, o.dest)).c_str()));
                KV("Reaction to you", r.text, nullptr, RelColor(r.level));
            }
        }
        if (o.type == 72) KV("Kind", NameOf(kCreatures, o.creature));
        if (o.scale != 1) KV("Scale", Fmt("%.2f", o.scale));
        ImGui::EndTable();
    }
    if (o.type == 1 && o.peer < 0 && ImGui::SmallButton("Show its history")) { gNpc.sel = o.id; S.gotoTab = TAB_NPCS; }
}
static void VehDetails(const World& w, const WVeh& v, const Ref& y) {
    ImGui::TextWrapped("%s", v.title().c_str());
    ImGui::TextColored(cDim, "Vehicle, %s", v.loaded ? "loaded" : "not loaded");
    PlaceButtons(v.pos, v.addr);
    ImGui::BeginDisabled(!v.loaded);
    if (ImGui::SmallButton("Open its blocks")) Goto(v);
    ImGui::EndDisabled();
    ImGui::SameLine(); if (ImGui::SmallButton("Save")) ImGui::OpenPopup("savev"); if (ImGui::BeginPopup("savev")) { SaveMenu(v.id, v.title(), v.loaded); ImGui::EndPopup(); }
    ImGui::SameLine();
    bool m = y.owns(v.id);
    if (ImGui::SmallButton(m ? "Not mine" : "Mark as mine")) { if (m) { gYou.notMine.insert(v.id); gYou.star.erase(v.id); } else { gYou.star.insert(v.id); gYou.notMine.erase(v.id); } }
    if (KVBegin("vd")) {
        Place(v.pos, y);
        KV("Vehicle ID", Fmt("%d (group %d)", v.id, v.group));
        KV("Heading", Fmt("%.0f°", v.yaw));
        KV("Owner", m ? "yours" : "not yours");
        KV("Came from", v.bench ? "a workbench, spawned by a player" : v.isStatic ? "the map" : !v.mission.empty() ? "an addon: " + v.mission : "an addon or a script");
        std::string a; for (auto& x : v.authors) a += (a.empty() ? "" : ", ") + x.second;
        if (!a.empty()) KV("Authors", a);
        if (!v.tags.empty()) KV("Tags", v.tags);
        KV("Team", std::to_string(v.team), "NPCs that attack this team shoot at the vehicle.");
        std::string f = v.isStatic ? "static" : ""; if (v.invulnerable) f += f.empty() ? "invulnerable" : ", invulnerable"; if (!v.editable) f += f.empty() ? "not editable" : ", not editable";
        if (!f.empty()) KV("Flags", f);
        std::string crew, foes;
        for (auto& o : w.objs) {
            if (o.seatVehId == v.id && v.id >= 0) crew += (crew.empty() ? "" : "\n") + o.title() + " (" + SeatText(o) + ")";
            if (o.person() && o.alive() && v.id >= 0 && (o.tgtVeh == v.id || o.aimVeh == v.id)) foes += (foes.empty() ? "" : "\n") + o.title() + ", " + StateText(o);
        }
        if (!crew.empty()) KV("On board", crew);
        if (!foes.empty()) KV("Targeted by", foes, nullptr, cWarn);
        ImGui::EndTable();
    }
}
static void SkyRows(const World& w, const P3& p) {
    if (!w.sky || !w.sky->ok()) return;
    Weather k = w.sky->at(p);
    KV("Wind", Fmt("%.1f m/s towards %.0f°  (%.0f%%)", k.speed, k.dir < 0 ? 0 : Bearing({}, {k.vx, 0, k.vz}), k.wind * 100));
    KV("Rain, fog", Fmt("%.0f%%, %.0f%%", k.rain * 100, k.fog * 100));
    KV("Temperature", Fmt("%.1f °C", k.celsius));
}
static const WTile* TileAt(const World& w, double x, double z) {
    int tx = (int)floor(x / 1000 + .5), tz = (int)floor(z / 1000 + .5);
    static const void* of = nullptr; static std::unordered_map<int64_t, int> ix;
    if (!w.tiles) return nullptr;
    if (of != w.tiles.get()) { of = w.tiles.get(); ix.clear(); for (int i = 0; i < (int)w.tiles->size(); ++i) { auto& t = (*w.tiles)[i]; ix[(int64_t)t.grid << 60 | (int64_t)(t.x + 100000) << 24 | (t.z + 100000)] = i; } }
    auto it = ix.find((int64_t)M.grid << 60 | (int64_t)(tx + 100000) << 24 | (tz + 100000));
    return it == ix.end() ? nullptr : &(*w.tiles)[it->second];
}

static const RadarHit* MapHit(); static bool RadarShown(const World& w, const Vehicle& v); static void MapMenu();   // map3dui.h and below
static void MapSide(const World& w, const Ref& y) {
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##mf", "Find by name, ID, type or tag", M.find, sizeof M.find);
    static const char* kinds[] = {"Vehicles", "NPCs", "Players", "Animals", "Objects", "Zones", "Places", "Radar targets"};
    ReadRadars(); int n[8] = {(int)w.vehs.size(), 0, 0, 0, 0, (int)w.zones.size(), 0, (int)RH.hits.size()};
    for (auto& o : w.objs) n[o.peer >= 0 ? 2 : o.type == 1 ? 1 : o.type == 59 || o.type == 72 ? 3 : 4]++;
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##mk", Fmt("%s (%d)", kinds[M.list], n[M.list]).c_str())) {
        for (int i = 0; i < 8; ++i) if (ImGui::Selectable(i != 6 ? Fmt("%s (%d)", kinds[i], n[i]).c_str() : kinds[i], i == M.list)) M.list = i;
        ImGui::EndCombo();
    }
    struct Row { std::string name, right; int kind; u64 key; P3 p; double d; ImU32 c; };
    std::vector<Row> rows;
    auto add = [&](const std::string& name, const std::string& more, int kind, u64 key, const P3& p, ImU32 c) {
        if (M.find[0] && !Match(name + " " + more, M.find)) return;
        double d = y.ok ? Dist(y.pos, p) : sqrt((p.x - M.cx) * (p.x - M.cx) + (p.z - M.cz) * (p.z - M.cz));
        rows.push_back({name, Metres(d), kind, key, p, d, c});
    };
    if (M.list == 0) for (auto& v : w.vehs) add(v.title(), v.tags, SEL_VEH, v.addr, v.pos, y.owns(v.id) ? IM_COL32(80, 210, 255, 255) : v.loaded ? IM_COL32(255, 255, 255, 255) : IM_COL32(160, 165, 175, 255));
    if (M.list >= 1 && M.list <= 4) for (auto& o : w.objs) { int k = o.peer >= 0 ? 2 : o.type == 1 ? 1 : o.type == 59 || o.type == 72 ? 3 : 4; if (k == M.list) add(o.title(), NameOf(kObjTypes, o.type) + " " + NameOf(kOutfits, o.outfit), SEL_OBJ, o.addr, o.pos, ObjColor(o, y)); }
    if (M.list == 5) for (auto& z : w.zones) add(z.name.empty() ? "zone" : z.name, z.tags, SEL_ZONE, z.addr, z.pos, IM_COL32(250, 220, 90, 255));
    if (M.list == 7) for (auto& h : RH.hits) if (RadarShown(w, *h.from)) add(Fmt("%d  ", h.slot) + HitName(h) + ", by " + VehName(*h.from), h.from->comps[h.comp].title(), SEL_HIT, HitKey(h), {h.at[0], h.at[1], h.at[2]}, ImGui::GetTime() - h.seen > .5 ? IM_COL32(170, 160, 120, 255) : IM_COL32(255, 210, 70, 255));
    if (M.list == 6 && w.tiles) {
        for (auto& t : *w.tiles) if (t.grid == M.grid && (M.find[0] || t.name.compare(0, 6, "island") == 0)) add(t.name, "tile", SEL_TILE, t.addr ^ (u64)((t.x + 1000) * 4096 + t.z + 1000), {t.x * 1000.0, 0, t.z * 1000.0}, IM_COL32(164, 184, 117, 255));
        for (auto& v : w.volcanos) add("volcano", "", SEL_VOLCANO, v.addr, v.pos, IM_COL32(255, 100, 60, 255));
        for (auto& v : w.oil) add("oil deposit", "", SEL_OIL, v.addr, v.pos, IM_COL32(200, 150, 255, 255));
    }
    static std::unordered_map<u64, int> order; static bool held = false;   // under the mouse the rows stay where they are: choosing one changes the distances
    auto at = [&](const Row& r) { auto i = order.find(r.key); return !held ? 0 : i == order.end() ? 1 << 30 : i->second; };
    std::sort(rows.begin(), rows.end(), [&](const Row& a, const Row& b) { const int i = at(a), j = at(b); return i != j ? i < j : a.d < b.d; });
    if (!held) { order.clear(); for (auto& r : rows) order.emplace(r.key, (int)order.size()); }
    ImGui::BeginChild("ml", ImVec2(0, ImGui::GetContentRegionAvail().y * 0.42f), ImGuiChildFlags_Borders);
    if (rows.empty()) ImGui::TextColored(cDim, "Nothing here");
    ImGuiListClipper cl; cl.Begin((int)rows.size());
    while (cl.Step()) for (int i = cl.DisplayStart; i < cl.DisplayEnd; ++i) {
        auto& r = rows[i];
        ImGui::PushID(i);
        ImVec2 p = ImGui::GetCursorScreenPos(); float ww = ImGui::GetContentRegionAvail().x, lh = ImGui::GetTextLineHeight();
        if (ImGui::Selectable("##r", M.sel == r.kind && M.key == r.key)) SelectMap(r.kind, r.key, &r.p);
        auto* dl = ImGui::GetWindowDrawList();
        dl->AddCircleFilled(ImVec2(p.x + 6, p.y + lh / 2), 4, r.c);
        float rw = ImGui::CalcTextSize(r.right.c_str()).x;
        dl->PushClipRect(p, ImVec2(p.x + ww - rw - 10, p.y + lh + 2), true); dl->AddText(ImVec2(p.x + 16, p.y), ImGui::GetColorU32(ImGuiCol_Text), r.name.c_str()); dl->PopClipRect();
        dl->AddText(ImVec2(p.x + ww - rw, p.y), ImGui::GetColorU32(cDim), r.right.c_str());
        ImGui::PopID();
    }
    held = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    ImGui::EndChild();
    ImGui::BeginChild("mdet");
    bool any = false;
    if (M.sel == SEL_OBJ) {
        for (auto& o : w.objs) if (o.addr == M.key) { ObjDetails(w, o, y); any = true; }
        if (!any && w.props) for (auto& o : *w.props) if (o.addr == M.key) { ObjDetails(w, o, y); any = true; }
    }
    if (M.sel == SEL_VEH) for (auto& v : w.vehs) if (v.addr == M.key) { VehDetails(w, v, y); any = true; }
    if (auto* h = MapHit()) {
        any = true; const P3 p{h->at[0], h->at[1], h->at[2]}, s = HitSpeed(*h); const double flat = sqrt(s.x * s.x + s.z * s.z); ImGui::TextWrapped("Radar target %d: %s", h->slot, HitName(*h).c_str());
        if (ImGui::SmallButton("Open the radar")) { OpenVehicle(*h->from); SelectComp(*h->from, h->comp, true); S.gotoTab = TAB_COMPS; } if (h->on) { ImGui::SameLine(); if (ImGui::SmallButton("Open the target")) { OpenVehicle(*h->on); S.gotoTab = TAB_OVERVIEW; } }
        PlaceButtons(p, 0);
        if (KVBegin("hd")) {
            KV("ID", Fmt("%d", h->slot), "The place on the radar's composite."); KV("Channels", Fmt("on/off %d, numbers %d to %d", h->slot, h->slot * 4 - 3, h->slot * 4)); KV("Radar", h->from->comps[h->comp].title() + " on " + VehName(*h->from));
            KV("Distance", Fmt("%.1f m", h->distance)); KV("Azimuth", Fmt("%+.4f turns, %+.1f\xC2\xB0", h->azimuth, h->azimuth * 360)); KV("Elevation", Fmt("%+.4f turns, %+.1f\xC2\xB0", h->elevation, h->elevation * 360));
            const double gone = ImGui::GetTime() - h->seen; KV("Age", gone > .25 ? Fmt("seen %.1f s ago", gone) : Fmt("%.0f ticks", h->age)); if (h->on) KV("Body hit", Fmt("%d", h->on->bodies[h->body].id));
            Place(p, y); KV("Speed", Fmt("%.1f m/s", sqrt(flat * flat + s.y * s.y))); if (flat > .5) KV("Course", Fmt("%.0f\xC2\xB0", Bearing({}, s))); KV("Climbs", Fmt("%+.1f m/s", s.y)); ImGui::EndTable();
        }
        ImGui::TextColored(cDim, "Distance and angles are what logic gets, noise included.\nPosition, speed and course are measured from where it was found.");
    }
    if (M.sel == SEL_ZONE) for (auto& z : w.zones) if (z.addr == M.key) {
        any = true;
        ImGui::TextWrapped("%s", z.name.empty() ? "Zone" : z.name.c_str());
        PlaceButtons(z.pos, z.addr);
        if (KVBegin("zd")) {
            Place(z.pos, y);
            static const char* zt[] = {"box", "sphere", "radius"};
            KV("Shape", z.type >= 0 && z.type < 3 ? zt[z.type] : "?");
            if (z.type == 0) KV("Size", Fmt("%.0f x %.0f x %.0f m", z.size.x, z.size.y, z.size.z)); else KV("Radius", Metres(z.radius));
            if (!z.tags.empty()) KV("Tags", z.tags);
            ImGui::EndTable();
        }
    }
    auto spot = [&](const std::vector<WSpot>& l, const char* name) {
        for (auto& s : l) if (s.addr == M.key) { any = true; ImGui::TextUnformatted(name); PlaceButtons(s.pos, s.addr); if (KVBegin("sd")) { Place(s.pos, y); if (s.r > 0) KV("Radius", Metres(s.r)); if (s.amount > 0) KV("Oil", Fmt("%.0f L", s.amount)); ImGui::EndTable(); } }
    };
    if (M.sel == SEL_VOLCANO) spot(w.volcanos, "Volcano");
    if (M.sel == SEL_OIL) spot(w.oil, "Oil deposit");
    if (M.sel == SEL_STORM && w.sky) spot(w.sky->storms, "Storm");
    if (M.sel == SEL_TILE && w.tiles) for (auto& t : *w.tiles) if ((t.addr ^ (u64)((t.x + 1000) * 4096 + t.z + 1000)) == M.key) {
        any = true;
        P3 c{t.x * 1000.0, 0, t.z * 1000.0};
        ImGui::TextWrapped("%s", t.name.c_str());
        PlaceButtons(c, t.addr);
        if (KVBegin("td")) {
            Place(c, y);
            KV("Tile", Fmt("%d, %d", t.x, t.z), "Tiles are 1000 x 1000 m.");
            KV("File", "data/tiles/" + t.name + ".xml");
            KV("Sea floor", Fmt("%.0f m", t.floor));
            KV("Bought", t.owned ? "yes" : t.cost ? Fmt("no, costs $%u", t.cost) : "not for sale");
            int nv = 0, no = 0; for (auto& v : w.vehs) nv += (int)floor(v.pos.x / 1000 + .5) == t.x && (int)floor(v.pos.z / 1000 + .5) == t.z;
            for (auto& o : w.objs) no += (int)floor(o.pos.x / 1000 + .5) == t.x && (int)floor(o.pos.z / 1000 + .5) == t.z;
            KV("On it now", Fmt("%d vehicles, %d objects", nv, no));
            SkyRows(w, c);
            ImGui::EndTable();
        }
    }
    if (!any) { ImGui::TextColored(cDim, "Nothing selected"); if (M.sel != SEL_NONE && M.sel != SEL_TILE) ImGui::TextColored(cDim, "The last selection no longer exists."); }
    ImGui::EndChild();
}

static ImU32 SkyColor(int mode, const Weather& k) {
    if (mode == 1) { float f = std::min(1.f, k.speed / 40); return IM_COL32(60 + (int)(195 * f), (int)(200 - 120 * f), 255 - (int)(200 * f), 30 + (int)(130 * f)); }
    if (mode == 2) return IM_COL32(60, 110, 255, (int)(170 * k.rain));
    if (mode == 3) return IM_COL32(235, 238, 242, (int)(190 * k.fog));
    float f = std::max(0.f, std::min(1.f, (k.celsius + 30) / 65)); return IM_COL32((int)(255 * f), (int)(90 + 60 * (1 - fabsf(2 * f - 1))), (int)(255 * (1 - f)), 95);
}
static void MapView(const World& w, const Ref& y) {
    ImVec2 p0 = ImGui::GetCursorScreenPos(), sz = ImGui::GetContentRegionAvail();
    if (sz.x < 80 || sz.y < 80) return;
    ImGui::InvisibleButton("world", sz, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    bool hov = ImGui::IsItemHovered();
    ImGuiIO& io = ImGui::GetIO();
    const float fs = ImGui::GetFontSize();
    if (M.scene != w.scene || M.mpp <= 0) {
        if (M.scene != w.scene) { M.sel = SEL_NONE; M.marker = false; }
        M.scene = w.scene;
        const P3* c = y.ok ? &y.pos : nullptr;
        for (auto& v : w.vehs) if (!c && !v.isStatic) c = &v.pos;
        M.cx = c ? c->x : 0; M.cz = c ? c->z : 0; M.mpp = c ? 8 : 60; M.grid = OnMoon({M.cx, 0, 0});
    }
    if (M.follow) {
        if (M.sel == SEL_OBJ) for (auto& o : w.objs) if (o.addr == M.key) { M.cx = o.pos.x; M.cz = o.pos.z; }
        if (M.sel == SEL_VEH) for (auto& v : w.vehs) if (v.addr == M.key) { M.cx = v.pos.x; M.cz = v.pos.z; }
        if (M.sel != SEL_OBJ && M.sel != SEL_VEH && y.ok) { M.cx = y.pos.x; M.cz = y.pos.z; }
    }
    ImVec2 mid(p0.x + sz.x / 2, p0.y + sz.y / 2), p1(p0.x + sz.x, p0.y + sz.y);
    auto world = [&](ImVec2 s) { return P3{M.cx + (s.x - mid.x) * M.mpp, 0, M.cz - (s.y - mid.y) * M.mpp}; };
    if (hov && io.MouseWheel) {
        P3 a = world(io.MousePos);
        M.mpp = std::max(0.02, std::min(400.0, M.mpp * pow(0.82, io.MouseWheel)));
        P3 b = world(io.MousePos);
        if (!M.follow) { M.cx += a.x - b.x; M.cz += a.z - b.z; }
    }
    if (ImGui::IsItemActive() && (ImGui::IsMouseDragging(ImGuiMouseButton_Left, 4) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0))) { M.cx -= io.MouseDelta.x * M.mpp; M.cz += io.MouseDelta.y * M.mpp; M.follow = false; }
    auto at = [&](double x, double z) { return ImVec2(float(mid.x + (x - M.cx) / M.mpp), float(mid.y - (z - M.cz) / M.mpp)); };
    auto inside = [&](ImVec2 s, float m) { return s.x > p0.x - m && s.y > p0.y - m && s.x < p1.x + m && s.y < p1.y + m; };
    auto* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(p0, p1, true);
    dl->AddRectFilled(p0, p1, M.grid ? IM_COL32(70, 70, 74, 255) : IM_COL32(32, 80, 89, 255));
    const float tp = float(1000 / M.mpp);
    // tiles
    if (M.tiles && w.tiles) {
        gArt.setFolder(gGameDir);
        for (auto& t : *w.tiles) {
            if (t.grid != M.grid) continue;
            ImVec2 a = at(t.x * 1000.0 - 500, t.z * 1000.0 + 500), b(a.x + tp, a.y + tp);
            if (b.x < p0.x || b.y < p0.y || a.x > p1.x || a.y > p1.y) continue;
            auto& pic = gArt.get(t.name, tp > 110);
            auto* v = tp > 110 && pic.hi ? pic.hi : pic.lo;
            if (v) dl->AddImage((ImTextureID)(intptr_t)v, a, b);
            else if (pic.missing && !gArt.anyFound && t.name.compare(0, 6, "seabed"))  // tiles without a shape are plain sea dl->AddRectFilled(a, b, IM_COL32(150, 160, 130, 60));
            if (t.owned && M.lines) dl->AddRect(a, b, IM_COL32(90, 220, 130, 150));
            if (M.names && tp > 130) dl->AddText(ImVec2(a.x + 4, b.y - fs - 2), IM_COL32(20, 30, 36, 170), t.name.c_str());
        }
    }
    // weather
    if (M.sky && w.sky && w.sky->ok() && !M.grid) {
        float step = std::max(18.f, fs * 1.3f);
        for (float sy = p0.y; sy < p1.y; sy += step) for (float sx = p0.x; sx < p1.x; sx += step) {
            Weather k = w.sky->at(world(ImVec2(sx + step / 2, sy + step / 2)));
            dl->AddRectFilled(ImVec2(sx, sy), ImVec2(sx + step, sy + step), SkyColor(M.sky, k));
        }
        if (M.sky == 1) for (float sy = p0.y + step; sy < p1.y; sy += step * 3) for (float sx = p0.x + step; sx < p1.x; sx += step * 3) {
            Weather k = w.sky->at(world(ImVec2(sx, sy)));
            float l = step * (0.35f + std::min(1.f, k.speed / 25)), n = std::max(0.01f, sqrtf(k.vx * k.vx + k.vz * k.vz));
            ImVec2 d(k.vx / n * l, -k.vz / n * l), e(sx + d.x, sy + d.y);
            dl->AddLine(ImVec2(sx - d.x, sy - d.y), e, IM_COL32(255, 255, 255, 190), 1.5f);
            dl->AddTriangleFilled(e, ImVec2(e.x - d.x * .5f - d.y * .3f, e.y - d.y * .5f + d.x * .3f), ImVec2(e.x - d.x * .5f + d.y * .3f, e.y - d.y * .5f - d.x * .3f), IM_COL32(255, 255, 255, 190));
        }
    }
    // lines every 1, 10, 100 m...
    if (M.lines) {
        double g = 1; while (g / M.mpp < 60) g *= 10;
        const double off = g >= 1000 && g < 10000 ? 500 : 0;  // tile borders lie between whole kilometres
        P3 a = world(p0), b = world(p1);
        for (double x = floor((a.x - off) / g) * g + off; x <= b.x; x += g) dl->AddLine(at(x, a.z), at(x, b.z), IM_COL32(0, 0, 0, 38));
        for (double z = floor((b.z - off) / g) * g + off; z <= a.z; z += g) dl->AddLine(at(a.x, z), at(b.x, z), IM_COL32(0, 0, 0, 38));
        for (double e = 0; e < 1; ++e) { ImVec2 o = at(0, 0); if (inside(o, 0)) { dl->AddLine(ImVec2(o.x - 6, o.y), ImVec2(o.x + 6, o.y), IM_COL32(0, 0, 0, 110)); dl->AddLine(ImVec2(o.x, o.y - 6), ImVec2(o.x, o.y + 6), IM_COL32(0, 0, 0, 110)); } }
    }
    auto here = [&](const P3& p) { return OnMoon(p) == (M.grid == 1); };
    struct Hit { float d; int kind; u64 key; std::string name; P3 p; } best{14 * 14, SEL_NONE, 0, {}, {}};
    auto touch = [&](ImVec2 s, int kind, u64 key, const std::function<std::string()>& name, const P3& p) {
        if (!hov) return;
        float d = (s.x - io.MousePos.x) * (s.x - io.MousePos.x) + (s.y - io.MousePos.y) * (s.y - io.MousePos.y);
        if (d < best.d) best = {d, kind, key, name(), p};
    };
    auto tag = [&](ImVec2 s, const std::string& t, ImU32 c) {
        dl->AddText(ImVec2(s.x + 9, s.y - fs / 2 + 1), IM_COL32(0, 0, 0, 190), t.c_str()); dl->AddText(ImVec2(s.x + 8, s.y - fs / 2), c, t.c_str());
    };
    auto ring = [&](ImVec2 s) { dl->AddCircle(s, 12, IM_COL32(255, 255, 255, 240), 0, 2); };
    auto diamond = [&](ImVec2 s, float r, ImU32 c) { dl->AddQuadFilled(ImVec2(s.x, s.y - r), ImVec2(s.x + r, s.y), ImVec2(s.x, s.y + r), ImVec2(s.x - r, s.y), c); };
    if (M.storms && w.sky && !M.grid) for (auto& s : w.sky->storms) { ImVec2 c = at(s.pos.x, s.pos.z); float r = float(s.r / M.mpp); if (!inside(c, r)) continue; dl->AddCircleFilled(c, r, IM_COL32(120, 130, 200, 45), 64); dl->AddCircle(c, r, IM_COL32(170, 180, 255, 200), 64); touch(c, SEL_STORM, s.addr, [] { return std::string("Storm"); }, s.pos); }
    if (M.zones && !M.grid) for (auto& z : w.zones) {
        ImVec2 c = at(z.pos.x, z.pos.z);
        float hx = float((z.type == 0 ? z.size.x / 2 : z.radius) / M.mpp), hz = float((z.type == 0 ? z.size.z / 2 : z.radius) / M.mpp);
        if (!inside(c, std::max(hx, hz))) continue;
        if (std::max(hx, hz) > 3) { if (z.type == 0) {
            float a = float(z.yaw * 0.0174533), ca = cosf(a), sa = sinf(a); ImVec2 q[4]; int k = 0;
            for (auto e : {ImVec2(-1, -1), ImVec2(1, -1), ImVec2(1, 1), ImVec2(-1, 1)}) { float x = e.x * hx, zz = e.y * hz; q[k++] = ImVec2(c.x + x * ca + zz * sa, c.y - (zz * ca - x * sa)); }
            dl->AddPolyline(q, 4, IM_COL32(250, 220, 90, 170), ImDrawFlags_Closed, 1);
        } else dl->AddCircle(c, hx, IM_COL32(250, 220, 90, 170), 48); }
        else dl->AddCircleFilled(c, 2.5f, IM_COL32(250, 220, 90, 200));
        if (M.sel == SEL_ZONE && M.key == z.addr) ring(c);
        touch(c, SEL_ZONE, z.addr, [&] { return z.name.empty() ? std::string("Zone") : z.name + "\n" + z.tags; }, z.pos);
    }
    if (M.oil && !M.grid) for (auto& s : w.oil) { ImVec2 c = at(s.pos.x, s.pos.z); if (!inside(c, 10)) continue; dl->AddCircle(c, std::max(3.f, float(s.r / M.mpp)), IM_COL32(200, 150, 255, 210)); if (M.sel == SEL_OIL && M.key == s.addr) ring(c); touch(c, SEL_OIL, s.addr, [] { return std::string("Oil deposit"); }, s.pos); }
    if (M.volcanos && !M.grid) for (auto& s : w.volcanos) { ImVec2 c = at(s.pos.x, s.pos.z); if (!inside(c, 10)) continue; dl->AddTriangleFilled(ImVec2(c.x, c.y - 8), ImVec2(c.x + 7, c.y + 6), ImVec2(c.x - 7, c.y + 6), IM_COL32(255, 90, 50, 235)); if (M.sel == SEL_VOLCANO && M.key == s.addr) ring(c); touch(c, SEL_VOLCANO, s.addr, [] { return std::string("Volcano"); }, s.pos); }
    if (M.loot && w.props) for (auto& o : *w.props) { if (!here(o.pos)) continue; ImVec2 c = at(o.pos.x, o.pos.z); if (!inside(c, 4)) continue; dl->AddRectFilled(ImVec2(c.x - 1.5f, c.y - 1.5f), ImVec2(c.x + 1.5f, c.y + 1.5f), IM_COL32(255, 215, 120, 200)); if (M.sel == SEL_OBJ && M.key == o.addr) ring(c); if (M.mpp < 20) touch(c, SEL_OBJ, o.addr, [&] { return o.title(); }, o.pos); }
    std::unordered_map<int64_t, int> taken;
    auto room = [&](ImVec2 s) { return !taken[(int64_t)(int)(s.y / fs) << 32 | (u32)(int)(s.x / (fs * 7))]++; };  // keeps labels from piling up
    for (auto& o : w.objs) {
        bool crit = o.type == 59 || o.type == 72, ppl = o.type == 1;
        if (!(o.peer >= 0 ? M.players : ppl ? M.npcs : crit ? M.animals : M.items) || !here(o.pos)) continue;
        ImVec2 c = at(o.pos.x, o.pos.z);
        bool sel = M.sel == SEL_OBJ && M.key == o.addr;
        ImU32 col = ObjColor(o, y);
        if (ppl && o.peer < 0 && o.alive() && (sel || o.aiState)) {
            const WVeh* tv = o.tgtVeh >= 0 ? w.veh(o.tgtVeh) : nullptr; const WObj* tc = o.tgtChar >= 0 ? w.obj(o.tgtChar) : nullptr;
            const P3* t = tv ? &tv->pos : tc ? &tc->pos : o.dest.x || o.dest.z ? &o.dest : nullptr;
            if (t) dl->AddLine(c, at(t->x, t->z), (tv || tc) ? IM_COL32(255, 90, 80, sel ? 230 : 110) : IM_COL32(120, 235, 130, sel ? 200 : 70), sel ? 2.f : 1.f);
        }
        if (!inside(c, 12)) continue;
        if (o.peer >= 0) { float a = float(o.yaw * 0.0174533); ImVec2 f(sinf(a), -cosf(a)); dl->AddTriangleFilled(ImVec2(c.x + f.x * 11, c.y + f.y * 11), ImVec2(c.x - f.x * 6 - f.y * 6, c.y - f.y * 6 + f.x * 6), ImVec2(c.x - f.x * 6 + f.y * 6, c.y - f.y * 6 - f.x * 6), col); }
        else if (ppl) { dl->AddCircleFilled(c, 4.5f, col); dl->AddCircle(c, 5, IM_COL32(0, 0, 0, 160)); }
        else if (crit) diamond(c, 4.5f, col);
        else dl->AddRectFilled(ImVec2(c.x - 2.5f, c.y - 2.5f), ImVec2(c.x + 2.5f, c.y + 2.5f), col);
        if (sel) ring(c);
        if (M.labels && (sel || o.peer >= 0 || (M.mpp < 3 && ppl)) && (sel || room(c))) tag(c, o.title(), col);
        touch(c, SEL_OBJ, o.addr, [&] { return o.title() + (ppl && o.peer < 0 ? "\n" + StateText(o) + "\n" + Relate(o, y).text : ""); }, o.pos);
    }
    if (M.vehs) for (auto& v : w.vehs) {
        if (!here(v.pos)) continue;
        ImVec2 c = at(v.pos.x, v.pos.z);
        if (!inside(c, 14)) continue;
        bool m = y.owns(v.id), sel = M.sel == SEL_VEH && M.key == v.addr;
        ImU32 col = m ? IM_COL32(80, 210, 255, 255) : v.crewAi ? IM_COL32(255, 170, 60, 255) : v.isStatic ? IM_COL32(170, 175, 185, 220) : IM_COL32(255, 255, 255, 240);
        float a = float(v.yaw * 0.0174533), r = v.isStatic ? 3.5f : 6.f; ImVec2 f(sinf(a) * r, -cosf(a) * r);
        ImVec2 q[4] = {{c.x + f.x * 1.7f, c.y + f.y * 1.7f}, {c.x - f.y * .8f, c.y + f.x * .8f}, {c.x - f.x * 1.3f, c.y - f.y * 1.3f}, {c.x + f.y * .8f, c.y - f.x * .8f}};
        dl->AddConvexPolyFilled(q, 4, v.loaded ? col : (col & 0x00FFFFFF) | 0x90000000); dl->AddPolyline(q, 4, IM_COL32(0, 0, 0, 190), ImDrawFlags_Closed, 1);
        if (sel) ring(c);
        if (M.labels && (sel || !v.isStatic) && (sel || room(c))) tag(c, v.title(), col);
        touch(c, SEL_VEH, v.addr, [&] { return v.title() + (v.loaded ? "" : "\nnot loaded"); }, v.pos);
    }
    if (M.shots && gTables && !M.grid) for (auto& s : w.shots) {
        ImVec2 c = at(s.pos.x, s.pos.z);
        double keep = s.type >= 0 && s.type < (int)gTables->shot.size() ? gTables->shot[s.type].keep : 1;
        Shot q{s.pos, s.vel}; ImVec2 last = c;
        for (int i = 0; i < 3600 && q.p.y > 0; ++i) {
            ShotStep(q, keep, 0, 0);
            if (i % 12 == 0) { ImVec2 n = at(q.p.x, q.p.z); if (fabsf(n.x - last.x) + fabsf(n.y - last.y) > 2) { dl->AddLine(last, n, IM_COL32(255, 230, 120, 110)); last = n; } }
            if (q.v.x * q.v.x + q.v.y * q.v.y + q.v.z * q.v.z < 2500) break;
        }
        dl->AddLine(last, at(q.p.x, q.p.z), IM_COL32(255, 230, 120, 110));
        dl->AddCircleFilled(c, 2.5f, IM_COL32(255, 240, 160, 255));
    }
    if (M.marker) {
        ImVec2 c = at(M.mark.x, M.mark.z);
        dl->AddCircle(c, 7, IM_COL32(255, 90, 200, 255), 0, 2); dl->AddLine(ImVec2(c.x - 11, c.y), ImVec2(c.x + 11, c.y), IM_COL32(255, 90, 200, 255)); dl->AddLine(ImVec2(c.x, c.y - 11), ImVec2(c.x, c.y + 11), IM_COL32(255, 90, 200, 255));
        if (hov) { dl->AddLine(c, io.MousePos, IM_COL32(255, 90, 200, 120)); P3 q = world(io.MousePos); q.y = M.mark.y; tag(ImVec2(io.MousePos.x + 8, io.MousePos.y - fs), Fmt("%s, %.0f°", Metres(Dist(M.mark, q)).c_str(), Bearing(M.mark, q)), IM_COL32(255, 160, 225, 255)); }
    }
    if (M.sel == SEL_TILE && w.tiles) for (auto& t : *w.tiles) if (t.grid == M.grid && (t.addr ^ (u64)((t.x + 1000) * 4096 + t.z + 1000)) == M.key) { ImVec2 a = at(t.x * 1000.0 - 500, t.z * 1000.0 + 500); dl->AddRect(a, ImVec2(a.x + tp, a.y + tp), IM_COL32(255, 255, 255, 230), 0, 0, 2); }
    // scale bar
    double u = 1; while (u / M.mpp < 70) u *= u / M.mpp * 2 >= 70 ? 2 : u / M.mpp * 5 >= 70 ? 5 : 10;
    ImVec2 s0(p0.x + 14, p1.y - 16);
    dl->AddRectFilled(ImVec2(s0.x - 6, s0.y - fs - 8), ImVec2(s0.x + float(u / M.mpp) + 8, s0.y + 8), IM_COL32(18, 21, 27, 170), 4);
    dl->AddLine(s0, ImVec2(s0.x + float(u / M.mpp), s0.y), IM_COL32(255, 255, 255, 230), 2); dl->AddText(ImVec2(s0.x, s0.y - fs - 4), IM_COL32(255, 255, 255, 230), (u < 1000 ? Fmt("%.0f m", u) : Fmt("%.0f km", u / 1000)).c_str());
    if (hov) {
        P3 q = world(io.MousePos);
        std::string t = Fmt("x %.0f   z %.0f", q.x, q.z);
        if (w.sky && w.sky->ok() && !M.grid) { Weather k = w.sky->at(q); t += Fmt("   wind %.1f m/s   %.0f °C", k.speed, k.celsius); }
        ImVec2 ts = ImGui::CalcTextSize(t.c_str());
        dl->AddRectFilled(ImVec2(p1.x - ts.x - 20, p1.y - fs - 14), ImVec2(p1.x - 6, p1.y - 6), IM_COL32(18, 21, 27, 170), 4); dl->AddText(ImVec2(p1.x - ts.x - 13, p1.y - fs - 10), IM_COL32(255, 255, 255, 230), t.c_str());
        if (best.kind) ImGui::SetTooltip("%s", best.name.c_str());
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && io.MouseDragMaxDistanceSqr[0] < 16) {
            if (best.kind) SelectMap(best.kind, best.key, nullptr);
            else if (auto* tl = TileAt(w, q.x, q.z)) SelectMap(SEL_TILE, tl->addr ^ (u64)((tl->x + 1000) * 4096 + tl->z + 1000), nullptr);
            else M.sel = SEL_NONE;
        }
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Right)) { MenuAt = best.kind ? best.p : q; ImGui::OpenPopup("mapmenu"); }
    }
    dl->PopClipRect();
    MapMenu();
}
#include "map3dui.h"
static void MapMenu() {
    if (ImGui::BeginPopup("mapmenu")) {
        ImGui::TextColored(cDim, "%.1f, %.1f, %.1f", MenuAt.x, MenuAt.y, MenuAt.z);
        if (ImGui::MenuItem("Put marker here")) { M.marker = true; M.mark = MenuAt; }
        if (ImGui::MenuItem("Remove marker", nullptr, false, M.marker)) M.marker = false;
        if (ImGui::MenuItem("Copy x, z")) Copy(Fmt("%.1f, %.1f", MenuAt.x, MenuAt.z));
        if (ImGui::MenuItem("Copy as Lua matrix")) Copy(LuaPos(MenuAt));
        ImGui::EndPopup();
    }
}
static std::string WorldCsv(const World& w, const Ref& y) {
    std::string s = "kind,id,name,x,y,z,heading,distance to you,loaded,team,health,AI state,target,reaction to you\r\n";
    auto d = [&](const P3& p) { return y.ok ? Fmt("%.1f", Dist(y.pos, p)) : std::string(); };
    for (auto& v : w.vehs) s += Fmt("vehicle,%d,", v.id) + Csv(v.name) + Fmt(",%.2f,%.2f,%.2f,%.1f,", v.pos.x, v.pos.y, v.pos.z, v.yaw) + d(v.pos) + Fmt(",%d,%d,,,,", v.loaded, v.team) + (y.owns(v.id) ? "yours" : "") + "\r\n";
    for (auto& o : w.objs) {
        bool npc = o.person() && o.peer < 0;
        s += Csv(o.peer >= 0 ? "player" : npc ? "NPC" : NameOf(kObjTypes, o.type)) + Fmt(",%u,", o.id) + Csv(o.title()) + Fmt(",%.2f,%.2f,%.2f,%.1f,", o.pos.x, o.pos.y, o.pos.z, o.yaw) + d(o.pos) + Fmt(",%d,", o.active);
        if (o.person()) s += Fmt("%d,%.0f,", o.team, o.hp); else s += ",,";
        if (npc) s += Csv(StateText(o)) + "," + (o.tgtVeh >= 0 ? Fmt("vehicle %d", o.tgtVeh) : o.tgtChar >= 0 ? Fmt("character %d", o.tgtChar) : "") + "," + Csv(Relate(o, y).text); else s += ",,";
        s += "\r\n";
    }
    for (auto& z : w.zones) s += "zone,," + Csv(z.name) + Fmt(",%.2f,%.2f,%.2f,%.1f,", z.pos.x, z.pos.y, z.pos.z, z.yaw) + d(z.pos) + ",,,,,,\r\n";
    if (w.tiles) for (auto& t : *w.tiles) s += "tile,," + Csv(t.name) + Fmt(",%d,0,%d,,", t.x * 1000, t.z * 1000) + d({t.x * 1000.0, 0, t.z * 1000.0}) + ",,,,,,\r\n";
    return s;
}
static std::string ClockText(const World& w) { float h = w.hours(); return Fmt("%02d:%02d", (int)h % 24, (int)(h * 60) % 60); }
static void TabWorld() {
    if (!NeedWorld()) return;
    const World& w = *gWorld;
    Ref y = You(w);
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Seed %u", w.seed); if (ImGui::IsItemClicked()) Copy(std::to_string(w.seed)); Tip("Click to copy.");
    ImGui::SameLine(); ImGui::TextColored(cDim, "%s, %.0f ticks/s", ClockText(w).c_str(), Tps());
    ImGui::SameLine(); YouPicker(w, y);
    ImGui::SameLine(); if (ImGui::RadioButton("Map", !M.threeD)) M.threeD = false; Tip("The flat map, from above."); ImGui::SameLine(); if (ImGui::RadioButton("3D", M.threeD)) M.threeD = true; Tip("The world in 3D: the land and buildings, and every vehicle and person at its real size.\nDrag to turn, right-drag to move, Shift + right-drag for up and down, wheel to zoom, double-click to go there.");
    ImGui::SameLine(); if (ImGui::Button("Layers")) ImGui::OpenPopup("layers");
    if (ImGui::BeginPopup("layers")) {
        ImGui::Checkbox("Land", &M.tiles); ImGui::Checkbox("Grid", &M.lines); ImGui::Checkbox("Tile names", &M.names); ImGui::Checkbox("Labels", &M.labels);
        if (M.threeD) { ImGui::Checkbox("Buildings", &W3.buildings); Tip("Buildings, docks and roads on the land nearby."); ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9); ImGui::SliderFloat("##reach", &W3.reach, 2, 40, "Land up to %.0f km"); Tip("How far away land is drawn. More takes longer to load."); }
        ImGui::Separator();
        ImGui::Checkbox("Vehicles", &M.vehs); ImGui::Checkbox("Players", &M.players); ImGui::Checkbox("NPCs", &M.npcs); ImGui::Checkbox("Animals and creatures", &M.animals); ImGui::Checkbox("Objects and fires", &M.items);
        ImGui::Checkbox(Fmt("Loot spots (%d)", w.props ? (int)w.props->size() : 0).c_str(), &M.loot);
        ImGui::Checkbox("Shells and bullets in flight", &M.shots);
        if (M.threeD) { ImGui::Checkbox("Radars and their targets", &M.radar); Tip("The field of view of every radar, and each target where the radar found it: ID, distance, azimuth, elevation, the path it took and where it is going."); if (M.radar) { ImGui::Indent(); ImGui::Checkbox("Only radars that are on", &M.radarOn); ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9); ImGui::SliderFloat("##rl", &M.radarLen, 1, 100, "%.0f%% of the range"); ImGui::Unindent(); } }
        ImGui::Separator();
        ImGui::Checkbox("Zones", &M.zones); ImGui::Checkbox("Volcanoes", &M.volcanos); ImGui::Checkbox("Oil deposits", &M.oil); ImGui::Checkbox("Storms", &M.storms);
        ImGui::EndPopup();
    }
    static const char* skies[] = {"No weather", "Wind", "Rain", "Fog", "Temperature"};
    ImGui::SameLine(); ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.5f); ImGui::Combo("##sky", &M.sky, skies, 5);
    ImGui::SameLine(); ImGui::Checkbox("Follow", &M.follow); Tip("Keeps the selected vehicle, object or radar target in the middle, or you if nothing is selected.");
    ImGui::SameLine(); if (ImGui::Button("Me") && y.ok) { M.cx = y.pos.x; M.cz = y.pos.z; M.height = y.pos.y; M.grid = OnMoon(y.pos); if (M.threeD) M.mpp = std::min(M.mpp, .1); }
    ImGui::SameLine(); if (ImGui::Button("All")) {
        double a = 1e9, b = -1e9, c = 1e9, d = -1e9;
        if (w.tiles) for (auto& t : *w.tiles) if (t.grid == M.grid) { a = std::min(a, (double)t.x); b = std::max(b, (double)t.x); c = std::min(c, (double)t.z); d = std::max(d, (double)t.z); }
        if (a <= b) { M.cx = (a + b) * 500; M.cz = (c + d) * 500; ImVec2 s = ImGui::GetContentRegionAvail(); M.mpp = std::max((b - a + 1) * 1000 / std::max(100.f, s.x - ImGui::GetFontSize() * 21), (d - c + 1) * 1000 / std::max(100.f, s.y)); M.follow = false; }
    }
    ImGui::SameLine(); if (ImGui::Button("Export")) SaveFile(Fmt("world-%u-", w.seed) + Stamp() + ".csv", WorldCsv(w, y)); Tip("Writes every vehicle, player, NPC, object, zone and tile to a CSV file.");
    bool moon = false; if (w.tiles) for (auto& t : *w.tiles) moon |= t.grid == 1;
    if (moon) { ImGui::SameLine(); if (ImGui::Button(M.grid ? "Earth" : "Moon")) M.grid ^= 1; }
    if (w.joined && (w.hidePlayers || w.hideVehicles)) ImGui::TextColored(cWarn, "You are on somebody else's server. Its map hides other %s, so here they show only within 100 m of you.", w.hidePlayers && w.hideVehicles ? "players and vehicles" : w.hidePlayers ? "players" : "vehicles");
    float side = ImGui::GetFontSize() * 20;
    ImGui::BeginChild("wmap", ImVec2(ImGui::GetContentRegionAvail().x - side - ImGui::GetStyle().ItemSpacing.x, 0)); if (M.threeD) MapView3D(w, y); else MapView(w, y); ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("wside"); MapSide(w, y); ImGui::EndChild();
}

// ---------------------------------------------------------------- NPCs tab
static void NpcTimeline(const NpcTrack& t) {
    ImVec2 p0 = ImGui::GetCursorScreenPos(), sz(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 8);
    ImGui::Dummy(sz);
    auto* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, ImVec2(p0.x + sz.x, p0.y + sz.y), IM_COL32(16, 19, 25, 255), 4);
    if (t.h.size() < 2) return;
    double t1 = gNpc.last, t0 = std::max(t.h.front().t, t1 - 600), span = std::max(10.0, t1 - t0);
    float mx = 50; for (auto& s : t.h) if (s.t >= t0) mx = std::max(mx, s.d);
    float fs = ImGui::GetFontSize(), bar = 7, H = sz.y - bar - 6;
    auto X = [&](double a) { return p0.x + float((a - t0) / span) * sz.x; };
    auto Y = [&](float d) { return p0.y + 4 + (H - 6) * (1 - std::max(0.f, d) / mx); };
    for (size_t i = 0; i < t.h.size(); ++i) {
        auto& s = t.h[i]; double e = i + 1 < t.h.size() ? t.h[i + 1].t : t1;
        if (e < t0) continue;
        ImU32 c = Col(RelColor(s.rel));
        dl->AddRectFilled(ImVec2(X(std::max(s.t, t0)), p0.y + sz.y - bar), ImVec2(X(e) + 1, p0.y + sz.y), c);
        if (i + 1 < t.h.size() && s.d >= 0 && t.h[i + 1].d >= 0) dl->AddLine(ImVec2(X(std::max(s.t, t0)), Y(s.d)), ImVec2(X(e), Y(t.h[i + 1].d)), c, 1.8f);
        if (i && t.h[i - 1].state != s.state && s.t >= t0) { dl->AddLine(ImVec2(X(s.t), p0.y + 2), ImVec2(X(s.t), p0.y + sz.y - bar), IM_COL32(255, 255, 255, 80)); dl->AddText(ImVec2(X(s.t) + 3, p0.y + 2), IM_COL32(210, 215, 225, 220), std::to_string(s.state).c_str()); }
    }
    if (mx > 500) { dl->AddLine(ImVec2(p0.x, Y(500)), ImVec2(p0.x + sz.x, Y(500)), IM_COL32(250, 190, 80, 90)); dl->AddText(ImVec2(p0.x + 5, Y(500) - fs), IM_COL32(250, 190, 80, 160), "500 m"); }
    std::string top = Metres(mx); dl->AddText(ImVec2(p0.x + sz.x - ImGui::CalcTextSize(top.c_str()).x - 5, p0.y + 2), ImGui::GetColorU32(cDim), top.c_str());
    { std::string a = Fmt("last %.0f s", span); dl->AddText(ImVec2(p0.x + sz.x - ImGui::CalcTextSize(a.c_str()).x - 5, p0.y + H - fs + 2), ImGui::GetColorU32(cDim), a.c_str()); }
}
#include "npcui.h"
#include "ownui.h"

// Who sits in a vehicle, for its Overview page.
static void CrewTable(const Vehicle& v) {
    W.wantWorld = true;
    if (!gWorld || v.id < 0) return;
    const World& w = *gWorld;
    std::vector<const WObj*> l; for (auto& o : w.objs) if (o.seatVehId == v.id) l.push_back(&o);
    if (l.empty()) return;
    ImGui::Dummy(ImVec2(0, 4)); ImGui::SeparatorText(Fmt("On board (%d)", (int)l.size()).c_str());
    if (!ImGui::BeginTable("crew", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY, ImVec2(0, std::min<float>((float)l.size() + 1.6f, 8) * ImGui::GetFrameHeight()))) return;
    for (auto& c : {std::pair<const char*, float>{"Who", 1.4f}, {"HP", .4f}, {"Seat", 1.6f}, {"AI state", 1.4f}, {"Target", 1.4f}}) ImGui::TableSetupColumn(c.first, ImGuiTableColumnFlags_WidthStretch, c.second);
    ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
    for (auto* o : l) {
        ImGui::TableNextRow(); ImGui::PushID((int)o->id);
        ImGui::TableNextColumn(); if (o->person() && o->peer < 0) { if (Link(o->title(), 1)) { gNpc.sel = o->id; S.gotoTab = TAB_NPCS; } } else ImGui::TextUnformatted(o->title().c_str());
        ImGui::TableNextColumn(); ImGui::TextColored(o->hp <= 0 ? cBad : o->hp < 50 ? cWarn : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%.0f", o->hp);
        ImGui::TableNextColumn(); if (Link(SeatText(*o), 2) && SeatBlock(*o)) { S.selComp = o->seat; S.scrollComp = true; } Tip("Selects this seat.");
        ImGui::TableNextColumn(); ImGui::TextUnformatted(o->peer >= 0 ? "player" : StateText(*o).c_str());
        auto* tv = o->tgtVeh >= 0 ? w.veh(o->tgtVeh) : nullptr; auto* tc = o->tgtChar >= 0 ? w.obj(o->tgtChar) : nullptr;
        ImGui::TableNextColumn(); if (tv) { if (Link(Fmt("%s (%d)", tv->title().c_str(), tv->id), 3)) Goto(*tv); } else ImGui::TextUnformatted(tc ? tc->title().c_str() : "-");
        ImGui::PopID();
    }
    ImGui::EndTable();
}

static void TabNpcs() {
    if (!NeedWorld()) return;
    const World& w = *gWorld;
    Ref y = You(w);
    static char filter[64] = ""; static bool only = false;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.5f); ImGui::InputTextWithHint("##nf", "Filter", filter, sizeof filter);
    ImGui::SameLine(); YouPicker(w, y);
    ImGui::SameLine(); ImGui::Checkbox("Only those reacting to me", &only);
    ImGui::SameLine(); ImGui::Checkbox("Record", &gNpc.on); Tip("Keeps the event list and the averages below up to date.");
    ImGui::SameLine(); if (ImGui::Button("Clear")) { gNpc.ev.clear(); gNpc.st.clear(); for (auto& t : gNpc.t) { t.second.h.clear(); t.second.key.clear(); } }
    ImGui::SameLine(); if (ImGui::Button("Export")) {
        std::string s = "seconds ago,npc,id,event,distance m\n";
        for (auto& e : gNpc.ev) s += Fmt("%.1f,", gNpc.last - e.t) + Csv(e.who) + Fmt(",%u,", e.id) + Csv(e.what) + Fmt(",%.0f\n", e.d);
        SaveFile("npc-events-" + Stamp() + ".csv", s);
    }
    ImGui::SameLine(); MemBar(false);
    std::vector<std::pair<const WObj*, Relation>> l;
    int cnt[5] = {};
    for (auto& o : w.objs) {
        if (!o.person() || o.peer >= 0) continue;
        Relation r = Relate(o, y);
        cnt[r.level]++;
        auto* v = o.seatVehId >= 0 ? w.veh(o.seatVehId) : nullptr;
        if ((only && r.level < REL_CLOSE) || !Match(o.title() + " " + StateText(o) + " " + r.text + " " + (v ? v->title() + Fmt(" %d ", v->id) + SeatText(o) : ""), filter)) continue;
        l.push_back({&o, r});
    }
    if (!y.ok) ImGui::TextColored(cWarn, y.vehs.empty() ? "No player character is in the world yet. Mark a vehicle as yours on the World map page to measure against it." : "No player character is in the world. Distances are to your vehicles.");
    else ImGui::TextColored(cDim, "%d attacking you, %d targeting you or able to, %d hostile but far, %d others. You are on team %d with %d vehicle%s.", cnt[REL_AIM], cnt[REL_TARGET], cnt[REL_CLOSE], cnt[REL_FAR] + cnt[REL_NONE], y.team, (int)y.vehs.size(), y.vehs.size() == 1 ? "" : "s");
    const ImGuiTableFlags tf = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Sortable | ImGuiTableFlags_SortTristate;
    if (ImGui::BeginTable("npcs", 9, tf, ImVec2(0, ImGui::GetContentRegionAvail().y * (gNpc.sel ? 0.3f : 0.46f)))) {
        const std::pair<const char*, float> cols[] = {{"NPC", 1.5f}, {"HP", .5f}, {"Vehicle", 1.4f}, {"Seat", 1.6f}, {"AI state", 1.7f}, {"Target", 1.3f}, {"You", .7f}, {"Your vehicle", .9f}, {"Reaction to you", 2.2f}};
        for (auto& c : cols) ImGui::TableSetupColumn(c.first, ImGuiTableColumnFlags_WidthStretch, c.second);
        ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
        int sc = -1; bool up = true;
        if (auto* ss = ImGui::TableGetSortSpecs()) if (ss->SpecsCount) { sc = ss->Specs[0].ColumnIndex; up = ss->Specs[0].SortDirection == ImGuiSortDirection_Ascending; }
        auto far1 = [](double d) { return d < 0 ? 1e18 : d; };
        std::stable_sort(l.begin(), l.end(), [&](auto& a, auto& b) {
            auto c = [&](auto x, auto z) { return up ? x < z : z < x; };
            switch (sc) {
                case 0: return c(a.first->title(), b.first->title()); case 1: return c(a.first->hp, b.first->hp); case 2: return c(a.first->seatVehId, b.first->seatVehId);
                case 3: return c(a.first->seatType, b.first->seatType); case 4: return c(a.first->aiState, b.first->aiState); case 5: return c(a.first->tgtVeh, b.first->tgtVeh); case 6: return c(far1(a.second.me), far1(b.second.me)); case 7: return c(far1(a.second.veh), far1(b.second.veh)); case 8: return c(a.second.level, b.second.level);
            }
            return a.second.level != b.second.level ? a.second.level > b.second.level : far1(Near(a.second)) < far1(Near(b.second));
        });
        ImGuiListClipper cl; cl.Begin((int)l.size());
        while (cl.Step()) for (int i = cl.DisplayStart; i < cl.DisplayEnd; ++i) {
            auto& o = *l[i].first; auto& r = l[i].second;
            ImGui::TableNextRow(); ImGui::PushID((int)o.id);
            ImGui::TableNextColumn();
            if (ImGui::Selectable(o.title().c_str(), gNpc.sel == o.id, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap)) gNpc.sel = o.id;
            if (ImGui::BeginPopupContextItem("nm")) { auto* sv = o.seatVehId >= 0 ? w.veh(o.seatVehId) : nullptr; if (ImGui::MenuItem("Open its vehicle", nullptr, false, sv != nullptr)) Goto(*sv); if (ImGui::MenuItem("Select its seat", nullptr, false, sv && SeatBlock(o))) GotoSeat(*sv, o); if (ImGui::MenuItem("Show on map")) ShowOnMap(SEL_OBJ, o.addr, o.pos); if (ImGui::MenuItem("Copy object ID")) Copy(std::to_string(o.id)); if (ImGui::MenuItem("Show in memory")) OpenMemory(o.addr); ImGui::EndPopup(); }
            ImGui::TableNextColumn(); ImGui::TextColored(o.hp <= 0 ? cBad : o.hp < 50 ? cWarn : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%.0f", o.hp);
            auto* v = o.seatVehId >= 0 ? w.veh(o.seatVehId) : nullptr;
            ImGui::TableNextColumn(); if (v) { if (Link(Fmt("%s (%d)", v->title().c_str(), v->id), 61)) Goto(*v); Tip("%s, ID %d\nClick to open it in the vehicle editor.", v->title().c_str(), v->id); } else ImGui::TextColored(cDim, o.active ? "on foot" : "not loaded");
            ImGui::TableNextColumn(); if (v) { if (Link(SeatText(o), 62)) GotoSeat(*v, o); if (ImGui::IsItemHovered()) { auto* sb = SeatBlock(o); ImGui::SetTooltip("%s (%s)\nClick to open the vehicle with this seat selected.", (sb ? sb->title() : SeatText(o)).c_str(), SeatName(o.seatType)); } } else ImGui::TextColored(cDim, "-");
            ImGui::TableNextColumn(); ImGui::TextColored(o.aiState ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : cDim, "%s", StateText(o).c_str());
            auto* tv = o.tgtVeh >= 0 ? w.veh(o.tgtVeh) : nullptr; auto* tc = o.tgtChar >= 0 ? w.obj(o.tgtChar) : nullptr;
            ImGui::TableNextColumn(); ImGui::TextUnformatted((tv ? tv->title() : tc ? tc->title() : o.tgtVeh >= 0 ? Fmt("vehicle %d (gone)", o.tgtVeh) : o.tgtChar >= 0 ? Fmt("character %d (gone)", o.tgtChar) : "-").c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(r.me < 0 ? "-" : Metres(r.me).c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(r.veh < 0 ? "-" : Metres(r.veh).c_str()); if (r.closest) Tip("%s", r.closest->title().c_str());
            ImGui::TableNextColumn(); ImGui::TextColored(RelColor(r.level), "%s", r.text.c_str()); Tip("%s", r.text.c_str());
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    auto sel = gNpc.t.find(gNpc.sel);
    float half = ImGui::GetContentRegionAvail().x * 0.5f;
    ImGui::BeginChild("nl", ImVec2(half, 0));
    const WObj* chosen = nullptr; for (auto& o : w.objs) if (o.id == gNpc.sel && o.person()) chosen = &o;
    const bool tabs = ImGui::BeginTabBar("nt");
    if (tabs && ImGui::BeginTabItem("Change")) {
        if (chosen) { ImGui::TextUnformatted(chosen->title().c_str()); ImGui::SameLine(); if (ImGui::SmallButton("Show on map")) ShowOnMap(SEL_OBJ, chosen->addr, chosen->pos); SeatLinks(w, *chosen); NpcEdit(w, *chosen, y); }
        else ImGui::TextColored(cDim, "No NPC selected");
        ImGui::EndTabItem();
    }
    if (tabs && ImGui::BeginTabItem("Behavior")) {
    if (sel != gNpc.t.end()) {
        auto& t = sel->second;
        ImGui::SeparatorText((t.last.title() + ": distance to you or your nearest vehicle").c_str());
        NpcTimeline(t);
        for (int i = REL_FAR; i <= REL_AIM; ++i) { if (i > REL_FAR) ImGui::SameLine(0, 14); ImGui::TextColored(RelColor(i), "%s", RelName(i)); }
        if (ImGui::SmallButton("Show on map")) ShowOnMap(SEL_OBJ, t.last.addr, t.last.pos);
        ImGui::SameLine(); ImGui::TextColored(cDim, "In \"%s\" for %.0f s", StateText(t.last).c_str(), gNpc.last - t.enteredAt);
    }
    ImGui::SeparatorText("Behavior and distance");
    Tip("For every AI state seen while recording: how long NPCs were in it, how close they were to you or your nearest vehicle, how far away they were when it started, and how much of that time they were targeting you or yours.");
    if (gNpc.st.empty()) ImGui::TextColored(cDim, "Nothing recorded yet");
    else if (ImGui::BeginTable("st", 7, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY)) {
        const std::pair<const char*, float> cols[] = {{"State", 2.3f}, {"Time", .8f}, {"Times", .7f}, {"Began at", 1}, {"Average", 1}, {"Closest", 1}, {"On you", .8f}};
        for (auto& c : cols) ImGui::TableSetupColumn(c.first, ImGuiTableColumnFlags_WidthStretch, c.second);
        ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
        for (auto& e : gNpc.st) {
            auto& s = e.second;
            ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextUnformatted(e.first.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(s.time < 120 ? Fmt("%.0f s", s.time).c_str() : Fmt("%.0f min", s.time / 60).c_str());
            ImGui::TableNextColumn(); ImGui::Text("%d", s.entered);
            ImGui::TableNextColumn(); ImGui::TextUnformatted(s.starts ? Metres(s.startSum / s.starts).c_str() : "-");
            ImGui::TableNextColumn(); ImGui::TextUnformatted(s.dtime > 0 ? Metres(s.dsum / s.dtime).c_str() : "-");
            ImGui::TableNextColumn(); ImGui::TextUnformatted(s.dmin < 1e17 ? Metres(s.dmin).c_str() : "-");
            float f = s.time > 0 ? float(s.onYou / s.time) : 0;
            ImGui::TableNextColumn(); ImGui::TextColored(f > 0.5f ? cBad : f > 0 ? cWarn : cDim, "%.0f%%", f * 100);
        }
        ImGui::EndTable();
    }
        ImGui::EndTabItem();
    }
    if (tabs) ImGui::EndTabBar();
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("ne");
    ImGui::SeparatorText("What changed");
    if (ImGui::BeginTable("ev", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupColumn("When", ImGuiTableColumnFlags_WidthStretch, .8f); ImGui::TableSetupColumn("NPC", ImGuiTableColumnFlags_WidthStretch, 1); ImGui::TableSetupColumn("Event", ImGuiTableColumnFlags_WidthStretch, 3); ImGui::TableSetupColumn("Distance", ImGuiTableColumnFlags_WidthStretch, .8f);
        ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
        ImGuiListClipper cl; cl.Begin((int)gNpc.ev.size());
        while (cl.Step()) for (int i = cl.DisplayStart; i < cl.DisplayEnd; ++i) {
            auto& e = gNpc.ev[gNpc.ev.size() - 1 - i];
            ImGui::TableNextRow(); ImGui::PushID(i);
            ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%s", Ago(gNpc.last - e.t).c_str());
            ImGui::TableNextColumn(); if (ImGui::Selectable(e.who.c_str())) gNpc.sel = e.id;
            ImGui::TableNextColumn(); ImGui::TextColored(RelColor(e.level), "%s", e.what.c_str()); Tip("%s", e.what.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(e.d < 0 ? "-" : Metres(e.d).c_str());
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
}
