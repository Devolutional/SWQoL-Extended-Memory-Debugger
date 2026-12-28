// The Data tab: clock, weather, vehicle physics, ballistics, rules, settings, the game's own constants, and where things are in memory.
#pragma once

// A game setting as a checkbox, anywhere.
static void SettingBox(const World& w, const char* label, u32 off, const char* tip, bool invert = false) {
    if (!w.settings || !S.proc) return;
    bool on = (S.proc->rd<u8>(w.settings + off) != 0) != invert; EditScope menu(ED_MENU);
    ImGui::BeginDisabled(!MemBlocked().empty());
    if (ImGui::Checkbox(label, &on)) MemSetT<u8>(w.settings + off, MT_U8, on != invert, std::string("setting ") + label, 0);
    ImGui::EndDisabled(); Tip("%s", tip);
}


// ---------------------------------------------------------------- ballistics
struct Fire { double keep = 0.998, speed = 800; int life = 3600; bool light = false; double y0 = 0, y1 = 0, own = 0, along = 0, cross = 0; };
struct Impact { double x = -1, t = 0, v = 0, drift = 0, top = 0, angle = 0; bool ok() const { return x >= 0; } };
static Impact Simulate(const Fire& f, double elev, std::vector<ImVec2>* path = nullptr) {
    Shot s; s.p.y = f.y0;
    s.v.x = f.speed * cos(elev) + f.own; s.v.y = f.speed * sin(elev);
    Impact r; r.top = f.y0;
    for (int i = 0; i < f.life; ++i) {
        // Machine gun and autocannon rounds disappear once they are slower than 50 m/s.
        if (f.light && s.v.x * s.v.x + s.v.y * s.v.y + s.v.z * s.v.z < 2500) break;
        Shot p = s;
        ShotStep(s, f.keep, f.along, f.cross);
        r.top = std::max(r.top, s.p.y);
        if (path && (i % 4 == 0)) path->push_back(ImVec2((float)s.p.x, (float)s.p.y));
        if (s.p.y <= f.y1 && s.p.y < p.p.y && (p.p.y > f.y1 || (i == 0 && f.y0 <= f.y1 && f.y0 == f.y1))) {
            double k = p.p.y > s.p.y ? (p.p.y - f.y1) / (p.p.y - s.p.y) : 0;
            r.x = p.p.x + (s.p.x - p.p.x) * k; r.t = p.t + k / 60; r.drift = p.p.z + (s.p.z - p.p.z) * k;
            r.v = sqrt(p.v.x * p.v.x + p.v.y * p.v.y + p.v.z * p.v.z); r.angle = atan2(-p.v.y, p.v.x) * 57.29577951308232;
            if (path) path->push_back(ImVec2((float)r.x, (float)f.y1));
            return r;
        }
    }
    return r;
}
struct Solution { bool ok = false; double elev = 0; Impact at; };
struct Curve {
    std::vector<std::pair<double, Impact>> pts;
    double best = 0, bestElev = 0;
    void build(const Fire& f) {
        pts.clear(); best = 0; bestElev = 0;
        for (double e = -30; e <= 89.01; e += e < 10 ? 0.5 : 1.0) { Impact i = Simulate(f, e * 0.017453292519943295); pts.push_back({e, i}); if (i.x > best) { best = i.x; bestElev = e; } }
    }
    Solution solve(const Fire& f, double dist, bool high) const {
        Solution s;
        for (size_t i = 1; i < pts.size(); ++i) {
            auto &a = pts[i - 1], &b = pts[i];
            if (!a.second.ok() || !b.second.ok()) continue;
            bool rising = a.second.x <= dist && b.second.x >= dist, falling = a.second.x >= dist && b.second.x <= dist;
            if (!(high ? falling : rising)) continue;
            double lo = a.first, hi = b.first;
            for (int k = 0; k < 28; ++k) { double m = (lo + hi) / 2; Impact q = Simulate(f, m * 0.017453292519943295); if ((q.x < dist) == !high) lo = m; else hi = m; }
            s.ok = true; s.elev = (lo + hi) / 2; s.at = Simulate(f, s.elev * 0.017453292519943295);
            return s;
        }
        return s;
    }
};
static void LuaSnippet(const Fire& f, const char* name) {
    std::string s = Fmt("-- %s: flight of a shell, tick by tick as the game does it.\n-- elev in radians, y0 and y1 heights in m, wind along the shot in m/s (+ is tail wind). Returns distance in m and seconds.\n"
        "SPEED=%g KEEP=%g LIFE=%d WINDK=%.4g\nfunction shot(elev,y0,y1,wind)\n local x,y,vx,vy=0,y0,SPEED*math.cos(elev),SPEED*math.sin(elev)\n for t=1,LIFE do\n  local dx,dy=vx/60,vy/60\n"
        "  x=x+dx y=y+dy\n  local g=138750/(y+138750)\n  vx=(vx+wind/60*WINDK)*KEEP\n  vy=(vy-0.5*g*g)*KEEP\n  if dy<0 and y<=y1 then return x,t/60 end\n end\nend\n", name, f.speed, f.keep, f.life, ShotWind(f.keep));
    ImGui::SetClipboardText(s.c_str());
    Toast("Copied a Lua function for this shell");
}
static void DataBallistics() {
    static const GameTables fallback = GameTables::builtIn();
    static GameTables live; live = gTables ? *gTables : fallback;
    if (gTables && S.proc) { if (live.guns) S.proc->read(live.guns, live.gun.data(), live.gun.size() * sizeof(GunRow)); if (live.shots) S.proc->read(live.shots, live.shot.data(), live.shot.size() * sizeof(ShotRow)); }  // the Weapons page may have changed them
    const GameTables& T = live;
    static int gun = 4; static bool custom = false;
    static float cSpeed = 800, cKeep = 0.998f; static int cLife = 3600;
    static float dist = 2000, h0 = 5, h1 = 0, own = 0, along = 0, cross = 0, elev = 10; static bool useElev = false;
    float fs = ImGui::GetFontSize();
    if (ImGui::BeginTable("guns", 8, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
        for (auto* n : {"Weapon", "Muzzle", "Drag per tick", "Lifetime", "Wind push", "Rounds/min", "Spin-up", "Round mass"}) ImGui::TableSetupColumn(n, ImGuiTableColumnFlags_WidthStretch, n[0] == 'W' && n[1] == 'e' ? 1.6f : 1.f);
        ImGui::TableHeadersRow();
        for (auto& g : T.gun) {
            const ShotRow* s = g.shot < (int)T.shot.size() ? &T.shot[g.shot] : nullptr;
            ImGui::TableNextRow(); ImGui::TableNextColumn();
            if (ImGui::Selectable(g.id < 7 ? kGunNames[g.id] : "?", !custom && gun == g.id, ImGuiSelectableFlags_SpanAllColumns)) { gun = g.id; custom = false; }
            ImGui::TableNextColumn(); ImGui::Text("%.0f m/s", g.speed);
            ImGui::TableNextColumn(); if (s) ImGui::Text("%.4g", 1 - s->keep); Tip("The shell keeps %.2f%% of its speed every tick.", s->keep * 100);
            ImGui::TableNextColumn(); if (s) ImGui::Text("%.0f s", s->life / 60.0); Tip("%d ticks", s->life);
            ImGui::TableNextColumn(); if (s) ImGui::Text("%.1f%%", ShotWind(s->keep) * 100); Tip("How much of the wind speed is added to the shell every second.");
            ImGui::TableNextColumn(); ImGui::Text("%.0f", 3600.0 / std::max(1, g.delay));
            ImGui::TableNextColumn(); if (g.spinUp) ImGui::Text("%d ticks", g.spinUp); else ImGui::TextColored(cDim, "-");
            ImGui::TableNextColumn(); ImGui::Text("%.4g", g.ammoMass);
        }
        ImGui::EndTable();
    }
    if (!T.guns) ImGui::TextColored(cDim, "Values of v1.15.33, the table was not found in this version of the game.");
    ImGui::SeparatorText("Firing calculator");
    ImGui::PushItemWidth(fs * 7);
    ImGui::Checkbox("Own values", &custom);
    if (custom) { ImGui::SameLine(); ImGui::InputFloat("m/s##cs", &cSpeed, 0, 0, "%.0f"); ImGui::SameLine(); ImGui::InputFloat("kept per tick", &cKeep, 0, 0, "%.4f"); ImGui::SameLine(); ImGui::InputInt("ticks", &cLife, 0); cKeep = std::max(0.5f, std::min(1.f, cKeep)); cLife = std::max(1, std::min(20000, cLife)); cSpeed = std::max(1.f, std::min(10000.f, cSpeed)); }
    ImGui::InputFloat("Distance, m", &dist, 0, 0, "%.0f"); ImGui::SameLine(fs * 15);
    ImGui::InputFloat("Gun height, m", &h0, 0, 0, "%.1f"); ImGui::SameLine(fs * 30);
    ImGui::InputFloat("Target height, m", &h1, 0, 0, "%.1f");
    ImGui::InputFloat("Tail wind, m/s", &along, 0, 0, "%.1f"); Tip("Negative for head wind."); ImGui::SameLine(fs * 15);
    ImGui::InputFloat("Cross wind, m/s", &cross, 0, 0, "%.1f"); ImGui::SameLine(fs * 30);
    ImGui::InputFloat("Own speed, m/s", &own, 0, 0, "%.1f"); Tip("Speed of your vehicle towards the target. Shells inherit it.");
    ImGui::PopItemWidth();
    if (gWorld) {
        Ref y = You(*gWorld);
        const P3* a = nullptr; std::string from;
        if (y.ok) { a = &y.pos; from = "you"; }
        if (M.sel == SEL_VEH) for (auto& v : gWorld->vehs) if (v.addr == M.key && (!M.marker || y.owns(v.id))) { a = &v.pos; from = v.title(); }
        ImGui::BeginDisabled(!a || !M.marker);
        if (ImGui::Button(Fmt("Fill in from %s to the map marker", from.empty() ? "you" : from.c_str()).c_str()) && a && M.marker) {
            double dx = M.mark.x - a->x, dz = M.mark.z - a->z, d = sqrt(dx * dx + dz * dz);
            dist = (float)d; h0 = (float)a->y; h1 = (float)M.mark.y; own = 0;
            if (gWorld->sky && d > 0) { Weather k = gWorld->sky->at(*a); along = float((k.vx * dx + k.vz * dz) / d); cross = float((k.vx * dz - k.vz * dx) / d); }
        }
        ImGui::EndDisabled();
        if (!M.marker) { ImGui::SameLine(); ImGui::TextColored(cDim, "Right-click the World map to place the marker"); }
    }
    Fire f;
    const GunRow* g = nullptr; for (auto& q : T.gun) if (q.id == gun) g = &q;
    if (custom || !g || g->shot >= (int)T.shot.size()) { f.speed = cSpeed; f.keep = cKeep; f.life = cLife; }
    else { f.speed = g->speed; f.keep = T.shot[g->shot].keep; f.life = T.shot[g->shot].life; f.light = g->shot < 10; }
    f.y0 = h0; f.y1 = h1; f.own = own; f.along = along; f.cross = cross;
    static Curve curve; static Fire last; static bool have = false;
    if (!have || memcmp(&last, &f, sizeof f)) { memcpy(&last, &f, sizeof f); curve.build(f); have = true; }
    static Solution lo, hi; static float solvedFor = -1; static double solvedBest = -1;
    if (solvedFor != dist || solvedBest != curve.best) { solvedFor = dist; solvedBest = curve.best; lo = curve.solve(f, dist, false); hi = curve.solve(f, dist, true); }
    ImGui::Text("Longest range %s at %.0f°", Metres(curve.best).c_str(), curve.bestElev); ImGui::SameLine(); if (ImGui::SmallButton("Copy as Lua")) LuaSnippet(f, custom || !g ? "Own values" : kGunNames[g->id]);
    Tip("Copies a function for your microcontroller that repeats the game's own steps, so the result matches exactly.");
    auto say = [&](const char* n, const Solution& s) {
        if (!s.ok) { ImGui::TextColored(cDim, "%s: not possible", n); return; }
        ImGui::Text("%s: %.3f°  (%.4f turns)", n, s.elev, s.elev / 360); ImGui::SameLine(); ImGui::TextColored(cDim, "%.2f s, hits at %.0f m/s and %.0f°, peak %.0f m%s", s.at.t, s.at.v, s.at.angle, s.at.top, fabs(s.at.drift) > 0.05 ? Fmt(", drifts %.1f m sideways", s.at.drift).c_str() : "");
    };
    say("Low shot", lo); say("High shot", hi);
    ImGui::Checkbox("Draw elevation", &useElev); ImGui::SameLine(); ImGui::SetNextItemWidth(fs * 12); if (ImGui::SliderFloat("##el", &elev, -30, 89, "%.1f°")) useElev = true;
    static std::vector<ImVec2> pl, ph, pe; pl.clear(); ph.clear(); pe.clear();
    if (lo.ok) Simulate(f, lo.elev * 0.0174532925, &pl);
    if (hi.ok) Simulate(f, hi.elev * 0.0174532925, &ph);
    if (useElev) { Impact i = Simulate(f, elev * 0.0174532925, &pe); ImGui::SameLine(); ImGui::TextColored(cDim, i.ok() ? "lands at %s after %.1f s" : "never comes down at target height", Metres(i.x).c_str(), i.t); }
    ImVec2 p0 = ImGui::GetCursorScreenPos(), sz(ImGui::GetContentRegionAvail().x, fs * 11);
    ImGui::Dummy(sz);
    auto* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, ImVec2(p0.x + sz.x, p0.y + sz.y), IM_COL32(16, 19, 25, 255), 4);
    float mx = std::max(10.f, dist) * 1.08f, top = 10, bot = std::min(h0, h1);
    for (auto* v : {&pl, &ph, &pe}) for (auto& q : *v) { mx = std::max(mx, q.x * 1.02f); top = std::max(top, q.y); bot = std::min(bot, q.y); }
    float k = std::min((sz.x - 16) / mx, (sz.y - 24) / std::max(1.f, (top - bot) * 1.05f)), ky = k;
    if ((top - bot) * k < (sz.y - 24) * 0.45f) ky = (sz.y - 24) * 0.8f / std::max(1.f, top - bot);
    k = (sz.x - 16) / mx;
    if (ky > k * 1.001f || ky < k * 0.999f) dl->AddText(ImVec2(p0.x + sz.x - fs * 12, p0.y + 3), ImGui::GetColorU32(cDim), Fmt("heights drawn x%.2g", ky / k).c_str());
    auto at = [&](ImVec2 q) { return ImVec2(p0.x + 8 + q.x * k, p0.y + sz.y - 14 - (q.y - bot) * ky); };
    dl->PushClipRect(p0, ImVec2(p0.x + sz.x, p0.y + sz.y), true);
    dl->AddLine(at(ImVec2(0, h1)), at(ImVec2(mx, h1)), IM_COL32(70, 130, 150, 160));
    auto line = [&](std::vector<ImVec2>& v, ImU32 c) { ImVec2 a = at(ImVec2(0, h0)); for (auto& q : v) { ImVec2 b = at(q); dl->AddLine(a, b, c, 1.8f); a = b; } };
    line(ph, IM_COL32(250, 190, 80, 220)); line(pl, IM_COL32(80, 195, 247, 255)); line(pe, IM_COL32(255, 255, 255, 150));
    ImVec2 tg = at(ImVec2(dist, h1)); dl->AddCircle(tg, 5, IM_COL32(255, 90, 90, 255), 0, 2);
    dl->PopClipRect();
    ImGui::SeparatorText("Range table (low shot)");
    static std::vector<std::pair<double, Solution>> table; static double tableBest = -1; static Fire tableFor;
    if (tableBest != curve.best || memcmp(&tableFor, &f, sizeof f)) {
        tableBest = curve.best; memcpy(&tableFor, &f, sizeof f); table.clear();
        double step = 1; while (curve.best / step > 14) step *= curve.best / (step * 2) <= 14 ? 2 : curve.best / (step * 5) <= 14 ? 5 : 10;
        for (double d = step; d <= curve.best; d += step) table.push_back({d, curve.solve(f, d, false)});
    }
    if (ImGui::BeginTable("rt", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
        for (auto* n : {"Distance", "Elevation", "Flight time", "Hit speed", "Side drift", "Lead for 10 m/s"}) ImGui::TableSetupColumn(n);
        ImGui::TableHeadersRow();
        for (auto& e : table) {
            if (!e.second.ok) continue;
            ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextUnformatted(Metres(e.first).c_str());
            ImGui::TableNextColumn(); ImGui::Text("%.2f°", e.second.elev); ImGui::TableNextColumn(); ImGui::Text("%.2f s", e.second.at.t); ImGui::TableNextColumn(); ImGui::Text("%.0f m/s", e.second.at.v);
            ImGui::TableNextColumn(); ImGui::Text("%.1f m", e.second.at.drift); ImGui::TableNextColumn(); ImGui::Text("%.1f m", e.second.at.t * 10);
        }
        ImGui::EndTable();
    }
}

// ---------------------------------------------------------------- the other pages
static double AirFactor(double y) { return y >= 44600 ? 0 : pow(std::max(0.0, 1 - std::max(0.0, y) * 2.2413793e-5), 5.3595023); }
static void DataClock() {
    if (!NeedWorld()) return;
    const World& w = *gWorld;
    double tps = Tps();
    if (S.proc) {
        const Proc& P = *S.proc; const float fs = ImGui::GetFontSize(); const u64 td = w.scene + WL::S_DAYTICK, dd = w.scene + WL::S_DAYS; const double full = std::max(1, w.dayLen) * 3600.0;
        EditScope menu(ED_MENU); const bool guest = W.guest > 0; ImGui::BeginDisabled(!MemBlocked().empty());
        float h = float(P.rd<u32>(td) / full * 24); ImGui::SetNextItemWidth(fs * 16);
        if (ImGui::SliderFloat("Time of day", &h, 0, 24, Fmt("%02d:%02d", (int)h % 24, (int)(h * 60) % 60).c_str(), ImGuiSliderFlags_NoRoundToFormat)) MemSetT(td, MT_U32, (u32)(std::min(h, 23.999f) / 24 * full), "time of day", w.scene, 0, MemHeld(td) != nullptr);
        ImGui::SameLine(); if (guest) SettingBox(w, "Stop the clock", 0x40, "The game's override_time setting. The server keeps the time where it is."); else { bool k = MemHeld(td) != nullptr; if (ImGui::Checkbox("Stop the clock", &k)) { if (auto* e = MemHeld(td)) e->hold = false; else MemSetT(td, MT_U32, P.rd<u32>(td), "time of day", w.scene, 0, true); } Tip("Keeps the time of day where it is."); }
        ImGui::EndDisabled(); ImGui::BeginDisabled(guest || !MemBlocked().empty()); ImGui::SameLine(0, fs); int days = (int)P.rd<u32>(dd); ImGui::SetNextItemWidth(fs * 4); if (TypeInt("Day", days)) MemSetT(dd, MT_I32, std::max(0, days), "day", w.scene);
        ImGui::EndDisabled();
    }
    if (KVBegin("clk", 0.3f)) {
        KV("Simulation speed", Fmt("%.1f ticks/s (%.0f%% of full speed)", tps, tps / 60 * 100), "The game simulates 60 ticks per second. A lower number means the simulation is running slow.", tps > 1 && tps < 55 ? cWarn : ImVec4(0, 0, 0, 0));
        KV("One tick", "16.667 ms of game time");
        KV("World tick", std::to_string(w.tick));
        KV("Time of day", Fmt("%s  (%.4f of a day)", ClockText(w).c_str(), w.hours() / 24));
        KV("One game day", w.dayLen ? Fmt("%d min of real time", w.dayLen) : "?");
        KV("Seed", std::to_string(w.seed));
        if (w.moneyAt) KV("Money", Fmt("$%d, %d research points", w.money, w.research));
        KV("Map tiles", w.tiles ? Fmt("%d with land or sea floor features", (int)w.tiles->size()) : "-");
        int loaded = 0, npc = 0, act = 0, ai = 0; for (auto& v : w.vehs) loaded += v.loaded; for (auto& o : w.objs) { npc += o.person() && o.peer < 0; act += o.active; ai += o.person() && o.active && o.aiState; }
        KV("Vehicles", Fmt("%d, %d of them loaded", (int)w.vehs.size(), loaded));
        KV("Objects", Fmt("%d, plus %d loot spots; %d loaded", (int)w.objs.size(), w.props ? (int)w.props->size() : 0, act));
        KV("NPCs", Fmt("%d, %d with a running AI state", npc, ai));
        int bodies = 0, blocks = 0, slots = 0; if (S.snap) for (auto& v : S.snap->vehicles) { bodies += (int)v->bodies.size(); blocks += (int)v->comps.size(); slots += (int)v->slots.size(); }
        KV("Physics load", Fmt("%d bodies, %d blocks, %d logic nodes in loaded vehicles", bodies, blocks, slots));
        KV("Shells in flight", std::to_string(w.shots.size()));
        KV("This tool", Fmt("%.1f ms to read the world, %.2f ms for the selected vehicle", w.readMs, S.live.readMs));
        ImGui::EndTable();
    }
    if (gClock.tps.size() > 2) { ImGui::TextColored(cDim, "Ticks per second, last two minutes"); ImGui::PlotLines("##tps", gClock.tps.data(), (int)gClock.tps.size(), 0, nullptr, 0, 70, ImVec2(-1, ImGui::GetFontSize() * 6)); }
    ImGui::SeparatorText("Players");
    if (ImGui::BeginTable("pl", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
        for (auto* n : {"Name", "Peer", "Admin", "Character", "Position", "Address"}) ImGui::TableSetupColumn(n);
        ImGui::TableHeadersRow();
        for (auto& p : w.players) {
            ImGui::TableNextRow(); ImGui::PushID(p.peer);
            ImGui::TableNextColumn(); ImGui::TextUnformatted((p.name + (p.peer == w.mePeer ? "  (this game)" : "")).c_str()); ImGui::TableNextColumn(); ImGui::Text("%d", p.peer); ImGui::TableNextColumn(); ImGui::TextUnformatted(p.admin ? "yes" : p.auth ? "auth" : "no");
            ImGui::TableNextColumn(); if (p.objId) ImGui::Text("%u", p.objId); else ImGui::TextColored(cDim, "-"); ImGui::TableNextColumn(); if (p.placed) ImGui::Text("%.0f, %.0f, %.0f", p.pos.x, p.pos.y, p.pos.z); else ImGui::TextColored(cDim, "-");
            ImGui::TableNextColumn(); if (Link(HexA(p.addr), 0)) OpenMemory(p.addr);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}
static void DataWeather() {
    if (!NeedWorld()) return;
    const World& w = *gWorld;
    if (!w.sky || !w.sky->ok()) { ImGui::TextColored(cDim, "No weather in this world"); return; }
    Ref y = You(w);
    static int where = 0;
    std::vector<std::pair<std::string, P3>> l;
    if (y.ok) l.push_back({y.name, y.pos});
    for (auto* v : y.vehs) l.push_back({v->title(), v->pos});
    if (M.marker) l.push_back({"Map marker", M.mark});
    l.push_back({"Middle of the map", {M.cx, 0, M.cz}});
    where = std::min(where, (int)l.size() - 1);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
    if (ImGui::BeginCombo("Place", l[where].first.c_str())) { for (int i = 0; i < (int)l.size(); ++i) { ImGui::PushID(i); if (ImGui::Selectable(l[i].first.c_str(), i == where)) where = i; ImGui::PopID(); } ImGui::EndCombo(); }
    const P3 p = l[where].second;
    Weather k = w.sky->at(p);
    if (w.settings && S.proc) {
        const Proc& P = *S.proc; const u64 a = w.scene + WL::S_WEATHER; const float fs = ImGui::GetFontSize();
        ImGui::SeparatorText("Set the weather"); SettingBox(w, "Fixed rain, fog and wind strength", 0x3F, "The game's override_weather setting. Storms no longer count while it is on."); ImGui::SameLine(0, fs); SettingBox(w, "Fixed wind direction", 0x41, "The game's override_wind setting.");
        EditScope menu(ED_MENU); ImGui::BeginDisabled(!MemBlocked().empty());
        struct { const char* n; u32 off; } f[] = {{"Rain", 0x98}, {"Fog", 0x90}, {"Wind", 0xA0}};
        for (int i = 0; i < 3; ++i) { if (i) ImGui::SameLine(0, fs); float x = P.rd<float>(a + f[i].off + 4); ImGui::SetNextItemWidth(fs * 8); if (ImGui::SliderFloat(f[i].n, &x, 0, 1, "%.2f")) { float v[2] = {x, x}; MemSet(a + f[i].off, MT_BYTES, v, 8, std::string("weather ") + f[i].n, w.scene); } }  // what it is now, then what it slowly moves to
        ImGui::SameLine(0, fs); float d = P.rd<float>(a + 0xA8), to = fmodf(720 - d * 57.29578f, 360); ImGui::SetNextItemWidth(fs * 8); if (ImGui::SliderFloat("Blows to", &to, 0, 360, "%.0f°")) MemSetT(a + 0xA8, MT_F32, fmodf(720 - to, 360) / 57.29578f, "wind direction", w.scene); Tip("Compass direction the wind blows towards.");
        ImGui::EndDisabled(); ImGui::SeparatorText("Weather there");
    }
    if (KVBegin("wx", 0.3f)) {
        KV("Wind", Fmt("%.2f m/s (%.0f km/h), blows towards %.0f°", k.speed, k.speed * 3.6, Bearing({}, {k.vx, 0, k.vz})));
        KV("Wind vector", Fmt("x %.2f, z %.2f m/s", k.vx, k.vz));
        KV("server.getWeather", Fmt("wind %.3f, rain %.3f, fog %.3f", k.wind, k.rain, k.fog), "The same numbers addon scripts get.");
        KV("Temperature", Fmt("%.1f °C", k.celsius));
        KV("Air", Fmt("%.1f%% of sea level", AirFactor(p.y) * 100), "Lift and air drag scale with this.");
        KV("Storms", w.sky->storms.empty() ? "none" : Fmt("%d", (int)w.sky->storms.size()));
        if (w.sky->forced || w.sky->forcedWind) KV("Override", "The custom weather setting is on", nullptr, cWarn);
        ImGui::EndTable();
    }
    ImGui::SeparatorText("By height");
    if (ImGui::BeginTable("alt", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
        for (auto* n : {"Height", "Wind", "Temperature", "Air", "Shell gravity"}) ImGui::TableSetupColumn(n);
        ImGui::TableHeadersRow();
        for (double h : {0., 250., 500., 1000., 2000., 3000., 5000., 7500., 10000., 15000., 20000., 30000., 40000.}) {
            Weather q = w.sky->at({p.x, h, p.z});
            ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextUnformatted(Metres(h).c_str()); ImGui::TableNextColumn(); ImGui::Text("%.1f m/s", q.speed); ImGui::TableNextColumn(); ImGui::Text("%.0f °C", q.celsius);
            ImGui::TableNextColumn(); ImGui::Text("%.1f%%", AirFactor(h) * 100); ImGui::TableNextColumn(); ImGui::Text("%.2f m/s²", ShotGravity(h) * 60);
        }
        ImGui::EndTable();
    }
}
static void DataVehicle() {
    auto v = S.live.veh;
    if (!v || S.live.bodies.empty()) { ImGui::TextColored(cDim, "Select a vehicle on the left"); return; }
    int mi = 0; for (int i = 0; i < (int)S.live.bodies.size(); ++i) if (S.live.bodies[i].mass > S.live.bodies[mi].mass) mi = i;
    const Body& b = S.live.bodies[mi];
    static u64 of = 0; static float lv[3]; static double lt = 0; static float acc[3];
    static std::vector<float> gs, ss, as;
    double t = ImGui::GetTime();
    if (of != b.addr) { of = b.addr; memcpy(lv, b.lin, 12); lt = t; memset(acc, 0, 12); gs.clear(); ss.clear(); as.clear(); }
    if (t - lt >= 0.2) {
        for (int i = 0; i < 3; ++i) { acc[i] = (b.lin[i] - lv[i]) / float(t - lt); lv[i] = b.lin[i]; }
        lt = t;
        gs.push_back(sqrtf(acc[0] * acc[0] + acc[1] * acc[1] + acc[2] * acc[2]) / 10); ss.push_back(b.speed()); as.push_back((float)b.m[13]);
        for (auto* q : {&gs, &ss, &as}) if (q->size() > 300) q->erase(q->begin());
    }
    const double* m = b.m;
    double heading = atan2(m[8], m[10]) * 57.29577951308232; if (heading < 0) heading += 360;
    double pitch = asin(std::max(-1.0, std::min(1.0, m[9]))) * 57.29577951308232, roll = atan2(-m[1], m[5]) * 57.29577951308232;
    double fwd = b.lin[0] * m[8] + b.lin[1] * m[9] + b.lin[2] * m[10], right = b.lin[0] * m[0] + b.lin[1] * m[1] + b.lin[2] * m[2], up = b.lin[0] * m[4] + b.lin[1] * m[5] + b.lin[2] * m[6];
    double total = 0; for (auto& q : S.live.bodies) total += q.mass;
    double hs = sqrt(b.lin[0] * b.lin[0] + b.lin[2] * b.lin[2]), W10 = total * 10;
    Weather k; if (gWorld && gWorld->sky) k = gWorld->sky->at({m[12], m[13], m[14]});
    double wx = b.lin[0] - k.vx, wz = b.lin[2] - k.vz, air = sqrt(wx * wx + b.lin[1] * b.lin[1] + wz * wz);
    ImGui::Text("%s", VehName(*v).c_str()); ImGui::SameLine(); ImGui::TextColored(cDim, "motion of the heaviest body");
    if (KVBegin("vp", 0.3f)) {
        KV("Speed", Fmt("%.2f m/s   %.1f km/h   %.1f kn   %.1f mph", b.speed(), b.speed() * 3.6, b.speed() * 1.943844, b.speed() * 2.236936));
        KV("Air speed", Fmt("%.2f m/s", air), "Speed against the local wind. This is what wings, fins and rotors feel.");
        KV("Forward, right, up", Fmt("%.2f, %.2f, %.2f m/s", fwd, right, up), "In the direction the vehicle is facing.");
        KV("Ground, climb", Fmt("%.2f m/s over ground, %.2f m/s up", hs, b.lin[1]));
        KV("Acceleration", Fmt("%.2f, %.2f, %.2f m/s²  (%.2f g)", acc[0], acc[1], acc[2], gs.empty() ? 0 : gs.back()), "World axes, averaged over 0.2 s. 1 g is the game's 10 m/s².");
        KV("Rotation", Fmt("%.3f, %.3f, %.3f rad/s  (%.1f rpm)", b.ang[0], b.ang[1], b.ang[2], sqrt(b.ang[0] * b.ang[0] + b.ang[1] * b.ang[1] + b.ang[2] * b.ang[2]) * 9.549297));
        KV("Heading, pitch, roll", Fmt("%.1f°, %.1f°, %.1f°   compass sensor %.4f", heading, pitch, roll, -(heading > 180 ? heading - 360 : heading) / 360));
        KV("Position", Fmt("%.2f, %.2f, %.2f", m[12], m[13], m[14]));
        KV("Mass", Fmt("%.1f in %d bodies, heaviest %.1f", total, (int)S.live.bodies.size(), b.mass));
        KV("Weight", Fmt("%.0f, the lift needed to hover", W10), "Mass times the game's gravity of 10.");
        KV("Kinetic energy", Fmt("%.4g", 0.5 * total * b.speed() * b.speed()));
        KV("Stopping distance", b.speed() > 2 ? Fmt("%.0f m at 1 g, %.0f m at 0.3 g", b.speed() * b.speed() / 20, b.speed() * b.speed() / 6) : "-");
        KV("Air at this height", Fmt("%.1f%% of sea level", AirFactor(m[13]) * 100));
        ImGui::EndTable();
    }
    float ww = (ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().ItemSpacing.x) / 3;
    struct { const char* n; std::vector<float>* v; const char* f; } pl[] = {{"Speed, m/s", &ss, "%.1f"}, {"Height, m", &as, "%.1f"}, {"Acceleration, g", &gs, "%.2f"}};
    for (int i = 0; i < 3; ++i) { if (i) ImGui::SameLine(); ImGui::BeginGroup(); ImGui::TextColored(cDim, "%s", pl[i].n); if (pl[i].v->size() > 1) ImGui::PlotLines(Fmt("##p%d", i).c_str(), pl[i].v->data(), (int)pl[i].v->size(), 0, Fmt(pl[i].f, pl[i].v->back()).c_str(), FLT_MAX, FLT_MAX, ImVec2(ww, ImGui::GetFontSize() * 5)); else ImGui::Dummy(ImVec2(ww, ImGui::GetFontSize() * 5)); ImGui::EndGroup(); }
    ImGui::SeparatorText("Bodies");
    if (ImGui::BeginTable("vb", 7, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY)) {
        for (auto* n : {"Body", "Mass", "Share", "Speed", "Relative to heaviest", "Rotation", "Distance"}) ImGui::TableSetupColumn(n);
        ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
        for (auto& q : S.live.bodies) {
            double rx = q.lin[0] - b.lin[0], ry = q.lin[1] - b.lin[1], rz = q.lin[2] - b.lin[2];
            ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::Text("%d", q.id); ImGui::TableNextColumn(); ImGui::Text("%.1f", q.mass); ImGui::TableNextColumn(); ImGui::Text("%.1f%%", total > 0 ? q.mass / total * 100 : 0);
            ImGui::TableNextColumn(); ImGui::Text("%.2f m/s", q.speed()); ImGui::TableNextColumn(); ImGui::Text("%.2f m/s", sqrt(rx * rx + ry * ry + rz * rz)); ImGui::TableNextColumn(); ImGui::Text("%.2f rad/s", sqrt(q.ang[0] * q.ang[0] + q.ang[1] * q.ang[1] + q.ang[2] * q.ang[2]));
            ImGui::TableNextColumn(); ImGui::Text("%.2f m", Dist({q.m[12], q.m[13], q.m[14]}, {m[12], m[13], m[14]}));
        }
        ImGui::EndTable();
    }
}
static void DataRules() {
    static const struct { const char *group, *what, *value, *how; } r[] = {
        {"Time and space", "Tick rate", "60 per second", "All physics, logic and Lua onTick run once per tick."},
        {"Time and space", "Voxel", "0.25 m", "One block. Four blocks are a metre."},
        {"Time and space", "Map tile", "1000 x 1000 m", "Centred on whole kilometres: tile (2, -1) covers x 1500 to 2500, z -1500 to -500."},
        {"Time and space", "Axes", "x east, y up, z north", "Compass sensor: 0 north, -0.25 east, 0.25 west, in turns."},
        {"Time and space", "Loading distance", "1900 m in, 2100 m out", "From the nearest player. Beyond that a vehicle or object is only stored: no physics, logic or AI. The overlay can raise it in your own world."},
        {"Vehicles", "Gravity", "10 m/s²", "Force on a body is its mass x 10. The gravity constant on the Physics constants page."},
        {"Vehicles", "Joints", "mass ratio 40 at most", "Bodies joined by hinges, pivots or tracks act as if the lighter one weighs at least 1/40 of the heavier one."},
        {"Air", "Air density", "(1 - height x 0.0000224138) ^ 5.3595", "1.0 at sea level, 0.89 at 1 km, 0.55 at 4.7 km, 0.005 at 28 km. Scales lift, drag and wind."},
        {"Air", "Wind speed", "(wind x 0.3999 + 0.0001) x 100 x air density", "wind is what server.getWeather returns at sea level, so 40 m/s at most. Storms add to it."},
        {"Air", "Temperature", "-6.5 °C per 1000 m", "On top of the local temperature, which also drops in rain and wind."},
        {"Air", "Rain, fog and wind value by height", "x (1 - height / 10000)", "All gone at 10 km."},
        {"Shells", "Step", "position += speed / 60, then speed changes", "The order matters for exact predictions."},
        {"Shells", "Gravity", "0.5 m/s per tick (30 m/s²)", "Times (138750 / (138750 + height))². In water 0.2 per tick."},
        {"Shells", "Drag", "speed x kept, every tick", "Kept per tick: machine gun 0.975, light autocannon 0.98, rotary 0.99, heavy 0.995, battle cannon 0.998, artillery 0.999, bertha 0.9995."},
        {"Shells", "In water", "another x 0.8 per tick", "On top of the normal drag."},
        {"Shells", "Wind", "speed += wind / 60 x share", "share = 1 - (kept - 0.91) / 0.1, limited to 0..1. Light rounds are pushed much harder than heavy shells."},
        {"Shells", "Minimum speed", "50 m/s", "Machine gun and autocannon rounds disappear below it. Cannon shells only in water."},
        {"Shells", "Start speed", "muzzle speed + speed of the vehicle", "Shells inherit the full velocity of the body the gun is on."},
        {"NPCs", "Hand weapon range", "500 m", "An armed NPC picks the closest living target of a team it attacks, if it is in front of it and in plain sight."},
        {"NPCs", "How often they look", "every 32 ticks", "So up to half a second passes before they notice."},
        {"NPCs", "What hostile means", "one bit per team", "server.setAICharacterTargetTeam(npc, team, true). Players are on team 0 unless an addon changes it."},
        {"NPCs", "Pilots, gunners, designators", "driven by addons", "They only act on setAIState and setAITarget. The game never picks targets for seats by itself."},
        {"NPCs", "Ceasefire setting", "stops hand weapons", "Vehicle weapons too."},
        {"Radar", "Effective range", "range x 0.02² / (FOV x x FOV y)", "In turns. A narrow beam sees farther, up to the block's limit."}};
    static char find[64] = "";
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16); ImGui::InputTextWithHint("##rf", "Find", find, sizeof find);
    if (!ImGui::BeginTable("rules", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY)) return;
    ImGui::TableSetupColumn("What", ImGuiTableColumnFlags_WidthStretch, 1.2f); ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 1.6f); ImGui::TableSetupColumn("Details", ImGuiTableColumnFlags_WidthStretch, 3); ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
    const char* g = "";
    for (auto& e : r) {
        if (find[0] && !Match(std::string(e.group) + " " + e.what + " " + e.value + " " + e.how, find)) continue;
        if (strcmp(g, e.group)) { g = e.group; ImGui::TableNextRow(ImGuiTableRowFlags_Headers); ImGui::TableNextColumn(); ImGui::TextColored(cAccent, "%s", g); }
        ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextWrapped("%s", e.what); ImGui::TableNextColumn(); ImGui::TextWrapped("%s", e.value); ImGui::TableNextColumn(); ImGui::PushStyleColor(ImGuiCol_Text, cDim); ImGui::TextWrapped("%s", e.how); ImGui::PopStyleColor();
    }
    ImGui::EndTable();
}
#include "gameconst.inc"

static void DataSettings() {
    if (!NeedWorld()) return;
    const World& w = *gWorld;
    if (!w.settings || !S.proc) { ImGui::TextColored(cWarn, "The settings were not found in this version of the game."); return; }
    const float fs = ImGui::GetFontSize(); const Proc& P = *S.proc; static char find[48] = "";
    ImGui::SetNextItemWidth(fs * 14); ImGui::InputTextWithHint("##sf", "Find", find, sizeof find); ImGui::SameLine();
    EditScope menu(ED_MENU); const bool guest = W.guest > 0; ImGui::BeginDisabled(guest || !MemBlocked().empty());
    if (ImGui::BeginTable("len", 8, ImGuiTableFlags_SizingFixedFit)) {
        auto num = [&](const char* n, u64 at, const char* unit, int lo) { int v = P.rd<int>(at); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(n); ImGui::TableNextColumn(); ImGui::PushID(n); ImGui::SetNextItemWidth(fs * 5); if (TypeInt("##v", v)) MemSetT(at, MT_I32, std::max(lo, v), n, 0); ImGui::PopID(); if (*unit) { ImGui::SameLine(0, 4); ImGui::TextColored(cDim, "%s", unit); } };
        num("day_length", w.settings, "min", 1); num("night_length", w.settings + 4, "min", 1);
        if (w.moneyAt) { num("money", w.moneyAt, "", 0); num("research points", w.researchAt, "", 0); }
        ImGui::EndTable();
    }
    ImGui::EndDisabled(); ImGui::BeginDisabled(!MemBlocked().empty());
    if (ImGui::BeginTable("set", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY)) {
        std::vector<const SettingDef*> l; for (auto& k : kSettings) if (Match(k.name, find)) l.push_back(&k);
        std::sort(l.begin(), l.end(), [](auto* a, auto* b) { return strcmp(a->name, b->name) < 0; });
        const size_t h = (l.size() + 2) / 3;
        for (size_t i = 0; i < h; ++i) for (size_t k : {i, i + h, i + h * 2}) {
            ImGui::TableNextColumn(); if (k >= l.size()) continue;
            const u64 at = w.settings + l[k]->off; bool on = P.rd<u8>(at) != 0; ImGui::PushStyleColor(ImGuiCol_Text, on ? cGood : cDim);
            const bool stays = guest && !Post::sendsSetting(l[k]->off); ImGui::BeginDisabled(stays); if (ImGui::Checkbox(l[k]->name, &on)) MemSetT<u8>(at, MT_U8, on, std::string("setting ") + l[k]->name, 0); ImGui::EndDisabled(); if (stays) Tip("The game has no way to change this one from a guest.");
            ImGui::PopStyleColor();
        }
        ImGui::EndTable();
    }
    ImGui::EndDisabled();
}

// The numbers the physics runs on. They sit right behind the settings and are saved with the world.
static bool ConstantsThere(const World& w, float* v) {
    if (!w.settings || !S.proc || !S.proc->read(w.settings + CONST_AT, v, CONST_N * 4)) return false;
    int same = 0; for (int i = 0; i < CONST_N; ++i) { if (BadF(v[i])) return false; same += fabsf(v[i] - kConst[i].normal) <= fabsf(kConst[i].normal) * 1e-5f; }
    return same >= CONST_N / 3;   // another version of the game may keep something else here
}
static void DataPhysics() {
    if (!NeedWorld()) return;
    const World& w = *gWorld; float v[CONST_N]; const float fs = ImGui::GetFontSize();
    if (!ConstantsThere(w, v)) { ImGui::TextColored(cWarn, "The physics constants were not found in this version of the game."); return; }
    static char find[48] = ""; static bool changed = false; int n = 0; for (int i = 0; i < CONST_N; ++i) n += fabsf(v[i] - kConst[i].normal) > fabsf(kConst[i].normal) * 1e-5f;
    const u64 at = w.settings + CONST_AT;
    ImGui::SetNextItemWidth(fs * 14); ImGui::InputTextWithHint("##pf", "Find, e.g. drag or recoil", find, sizeof find);
    ImGui::SameLine(); ImGui::Checkbox("Changed only", &changed); ImGui::SameLine();
    ImGui::BeginDisabled(!n || !MemBlocked().empty()); if (ImGui::Button(Fmt("Reset all (%d)###ra", n).c_str())) for (int i = 0; i < CONST_N; ++i) if (v[i] != kConst[i].normal) MemSetT(at + i * 4, MT_F32, kConst[i].normal, kConst[i].name, 0); ImGui::EndDisabled();
    if (n) { ImGui::PushTextWrapPos(0); ImGui::TextColored(cWarn, "%d changed from normal. The game saves these with your world, so reset them before saving if you don't want to keep them.", n); ImGui::PopTextWrapPos(); }
    if (!ImGui::BeginTable("pc", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY)) return;
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.6f); ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthFixed, fs * 14); ImGui::TableSetupColumn("Normal", ImGuiTableColumnFlags_WidthFixed, fs * 6); ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 1.4f); ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
    ImGui::BeginDisabled(!MemBlocked().empty());
    for (const char* g : {"General", "Vehicles", "Air", "Water", "Sensors", "Weapons"}) {
        bool head = false;
        for (int i = 0; i < CONST_N; ++i) {
            auto& k = kConst[i]; const bool off = fabsf(v[i] - k.normal) > fabsf(k.normal) * 1e-5f;
            if (strcmp(k.group, g) || (changed && !off) || !Match(std::string(k.name) + " " + k.group + " " + k.tip, find)) continue;
            if (!head) { head = true; ImGui::TableNextRow(ImGuiTableRowFlags_Headers); ImGui::TableNextColumn(); ImGui::TextColored(cAccent, "%s", g); }
            ImGui::PushID(i); ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(k.name);
            ImGui::TableNextColumn(); if (off) ImGui::PushStyleColor(ImGuiCol_Text, cWarn); ImGui::SetNextItemWidth(fs * 7);
            float x = v[i]; if (ImGui::DragFloat("##v", &x, std::max(0.0001f, fabsf(k.normal) * 0.005f), 0, 0, "%.6g", ImGuiSliderFlags_NoRoundToFormat)) MemSetT(at + i * 4, MT_F32, x, k.name, 0);
            if (off) ImGui::PopStyleColor();
            if (*k.unit) { ImGui::SameLine(0, 4); ImGui::TextColored(cDim, "%s", k.unit); }
            if (off) { ImGui::SameLine(); if (ImGui::SmallButton("Reset")) MemSetT(at + i * 4, MT_F32, k.normal, k.name, 0); }
            ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextColored(cDim, "%.6g", k.normal); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::PushStyleColor(ImGuiCol_Text, cDim); ImGui::TextWrapped("%s", k.tip); ImGui::PopStyleColor();
            ImGui::PopID();
        }
    }
    ImGui::EndDisabled(); ImGui::EndTable();
}

// Guns and shells, as compiled into the game. Written there directly, so a change lasts until the game is restarted.
static void DataWeapons() {
    if (!gTables || !gTables->guns || !gTables->shots || !S.proc) { W.wantWorld = true; ImGui::TextColored(cDim, "The weapon tables were not found. Load a save first."); return; }
    const Proc& P = *S.proc; static const GameTables normal = GameTables::builtIn(); const float fs = ImGui::GetFontSize();
    gMemTables = {{gTables->guns, 7 * sizeof(GunRow)}, {gTables->shots, 15 * sizeof(ShotRow)}};
    GunRow g[7]; ShotRow t[15]; if (!P.read(gTables->guns, g, sizeof g) || !P.read(gTables->shots, t, sizeof t)) return;
    ImGui::BeginDisabled(!MemBlocked().empty());
    if (ImGui::Button("Reset all")) {
        for (int i = 0; i < 7; ++i) { auto& n = normal.gun[i]; const u64 a = gTables->guns + i * sizeof(GunRow); const std::string w = kGunNames[i];
            MemSetT(a + offsetof(GunRow, delay), MT_I32, n.delay, w + " reload", 0); MemSetT(a + offsetof(GunRow, delay2), MT_I32, n.delay2, w + " reload", 0); MemSetT(a + offsetof(GunRow, spinUp), MT_I32, n.spinUp, w + " spin-up", 0); MemSetT(a + offsetof(GunRow, speed), MT_F32, n.speed, w + " speed", 0); MemSetT(a + offsetof(GunRow, heat), MT_F32, n.heat, w + " heat", 0); MemSetT(a + offsetof(GunRow, spread), MT_F32, n.spread, w + " spread", 0); }
        for (int i = 0; i < 15; ++i) { const u64 a = gTables->shots + i * sizeof(ShotRow); MemSetT(a + offsetof(ShotRow, life), MT_I32, normal.shot[i].life, "shell life", 0); MemSetT(a + offsetof(ShotRow, keep), MT_F32, normal.shot[i].keep, "shell drag", 0); }
    }
    auto cellF = [&](const char* id, u64 a, float now, float was, float step, const std::string& what, float lo, float hi) { ImGui::TableNextColumn(); const bool off = fabsf(now - was) > fabsf(was) * 1e-5f; if (off) ImGui::PushStyleColor(ImGuiCol_Text, cWarn); ImGui::SetNextItemWidth(-1); if (ImGui::DragFloat(id, &now, step, lo, hi, "%.6g", ImGuiSliderFlags_NoRoundToFormat | ImGuiSliderFlags_AlwaysClamp)) MemSetT(a, MT_F32, now, what, 0); if (off) ImGui::PopStyleColor(); Tip("Normal: %.6g", was); };
    auto cellI = [&](const char* id, u64 a, int now, int was, const std::string& what, int lo) { ImGui::TableNextColumn(); bool set = false; const bool off = now != was; if (off) ImGui::PushStyleColor(ImGuiCol_Text, cWarn); ImGui::SetNextItemWidth(-1); if (ImGui::DragInt(id, &now, 0.5f, lo, 100000, "%d", ImGuiSliderFlags_AlwaysClamp)) { MemSetT(a, MT_I32, now, what, 0); set = true; } if (off) ImGui::PopStyleColor(); Tip("Normal: %d", was); return set ? now : INT_MIN; };
    ImGui::SeparatorText("Guns");
    if (ImGui::BeginTable("gn", 7, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
        const std::pair<const char*, const char*> c[] = {{"Gun", ""}, {"Muzzle speed, m/s", ""}, {"Reload, ticks", "60 ticks are a second."}, {"Spin-up, ticks", ""}, {"Heat per shot", ""}, {"Spread", ""}, {"Shell type", "The row of the table below that its shells use."}};
        for (auto& k : c) ImGui::TableSetupColumn(k.first);
        ImGui::TableNextRow(ImGuiTableRowFlags_Headers); for (int i = 0; i < 7; ++i) { ImGui::TableSetColumnIndex(i); ImGui::TableHeader(c[i].first); if (*c[i].second) Tip("%s", c[i].second); }
        for (int i = 0; i < 7; ++i) {
            const u64 a = gTables->guns + i * sizeof(GunRow); auto& n = normal.gun[i]; const std::string w = kGunNames[i]; ImGui::PushID(i); ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(kGunNames[i]);
            cellF("##s", a + offsetof(GunRow, speed), g[i].speed, n.speed, 2, w + " speed", 1, 5000);
            int d = cellI("##d", a + offsetof(GunRow, delay), g[i].delay, n.delay, w + " reload", 1); if (d != INT_MIN) MemSetT(a + offsetof(GunRow, delay2), MT_I32, d, w + " reload", 0);
            cellI("##u", a + offsetof(GunRow, spinUp), g[i].spinUp, n.spinUp, w + " spin-up", 0); cellF("##h", a + offsetof(GunRow, heat), g[i].heat, n.heat, 0.0005f, w + " heat", 0, 10); cellF("##p", a + offsetof(GunRow, spread), g[i].spread, n.spread, 0.0005f, w + " spread", 0, 10);
            ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::Text("%d", g[i].shot); ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::SeparatorText("Shells");
    if (ImGui::BeginTable("sh", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY)) {
        for (auto* c : {"Type", "Life, ticks", "Speed kept per tick", "Used by"}) ImGui::TableSetupColumn(c); ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
        for (int i = 0; i < 15; ++i) {
            const u64 a = gTables->shots + i * sizeof(ShotRow); const std::string w = Fmt("shell %d", i); ImGui::PushID(i); ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::Text("%d", i);
            cellI("##l", a + offsetof(ShotRow, life), t[i].life, normal.shot[i].life, w + " life", 1); cellF("##k", a + offsetof(ShotRow, keep), t[i].keep, normal.shot[i].keep, 0.0001f, w + " drag", 0.01f, 1);
            std::string by; for (int k = 0; k < 7; ++k) if (g[k].shot == i) by += (by.empty() ? "" : ", ") + std::string(kGunNames[k]); if (t[i].thrust > 0) by += by.empty() ? "rockets" : ", rockets";
            ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextColored(cDim, "%s", by.empty() ? "hand weapons and effects" : by.c_str()); ImGui::PopID();
        }
        ImGui::EndTable();
    }
    (void)fs; ImGui::EndDisabled();
}
static void DataConstants() {
    struct C { std::string file, name, type, value; };
    static std::vector<C> all; static std::string of = "?"; static char find[96] = ""; static int file = 0; static std::vector<std::string> files;
    std::string dir = gGameDir;
    if (of != dir) {
        of = dir; all.clear(); files.clear();
        std::string root = dir + "\\rom\\data\\realtime_values\\";
        WIN32_FIND_DATAA fd; HANDLE h = dir.empty() ? INVALID_HANDLE_VALUE : FindFirstFileA((root + "*.txt").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                std::string n = fd.cFileName; files.push_back(n.substr(0, n.size() - 4));
                FILE* f = fopen((root + n).c_str(), "rb"); if (!f) continue;
                char ln[1024];
                while (fgets(ln, sizeof ln, f)) {
                    char type[32], name[256]; int used = 0;
                    if (sscanf(ln, "%31s %255s %n", type, name, &used) < 2 || !used) continue;
                    std::string v = ln + used; while (!v.empty() && (unsigned char)v.back() <= 32) v.pop_back();
                    all.push_back({files.back(), name, type, v});
                }
                fclose(f);
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
    }
    if (dir.empty()) W.wantWorld = true;
    if (all.empty()) { ImGui::TextWrapped(dir.empty() ? "Start the game to read its constants." : "No constants found in %s\\rom\\data\\realtime_values", dir.c_str()); return; }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16); ImGui::InputTextWithHint("##cf", "Find, e.g. drag or buoyancy", find, sizeof find);
    ImGui::SameLine(); ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
    if (ImGui::BeginCombo("##ff", file ? files[file - 1].c_str() : "All files")) { for (int i = 0; i <= (int)files.size(); ++i) if (ImGui::Selectable(i ? files[i - 1].c_str() : "All files", i == file)) file = i; ImGui::EndCombo(); }
    ImGui::SameLine(); ImGui::TextColored(cDim, "%d values in rom\\data\\realtime_values", (int)all.size()); Tip("Read from the files the game comes with. Mostly colors, cameras and leftovers of its development: the numbers the physics really runs on are on the Physics constants page, and some differ from these.");
    std::vector<const C*> l; for (auto& c : all) if ((!file || c.file == files[file - 1]) && Match(c.name + " " + c.file, find)) l.push_back(&c);
    if (!ImGui::BeginTable("const", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable)) return;
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 3); ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 2); ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthStretch, .6f); ImGui::TableSetupColumn("File", ImGuiTableColumnFlags_WidthStretch, 1); ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
    ImGuiListClipper cl; cl.Begin((int)l.size());
    while (cl.Step()) for (int i = cl.DisplayStart; i < cl.DisplayEnd; ++i) {
        auto& c = *l[i];
        ImGui::TableNextRow(); ImGui::PushID(i); ImGui::TableNextColumn(); if (ImGui::Selectable(c.name.c_str(), false, ImGuiSelectableFlags_SpanAllColumns)) Copy(c.name + " = " + c.value);
        ImGui::TableNextColumn();
        int r, g, b, a = 255; if (c.type == "color8" && sscanf(c.value.c_str(), "%d, %d, %d, %d", &r, &g, &b, &a) >= 3) { ImVec2 p = ImGui::GetCursorScreenPos(); float s = ImGui::GetTextLineHeight(); ImGui::GetWindowDrawList()->AddRectFilled(p, ImVec2(p.x + s * 1.6f, p.y + s), IM_COL32(r, g, b, 255), 3); ImGui::Dummy(ImVec2(s * 1.6f, s)); ImGui::SameLine(); }
        ImGui::TextUnformatted(c.value.c_str()); ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%s", c.type.c_str()); ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%s", c.file.c_str());
        ImGui::PopID();
    }
    ImGui::EndTable();
}
static void DataAddresses() {
    if (!NeedWorld()) return;
    const World& w = *gWorld;
    if (!ImGui::BeginTable("adr", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY)) return;
    ImGui::TableSetupColumn("What", ImGuiTableColumnFlags_WidthStretch, 1.4f); ImGui::TableSetupColumn("Address", ImGuiTableColumnFlags_WidthStretch, 1); ImGui::TableSetupColumn("Holds", ImGuiTableColumnFlags_WidthStretch, 3); ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
    int id = 0;
    auto row = [&](const char* n, u64 a, const char* d) {
        ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextWrapped("%s", n); ImGui::TableNextColumn();
        if (a) { if (Link(HexA(a), id++)) OpenMemory(a); } else ImGui::TextColored(cDim, "not found");
        ImGui::TableNextColumn(); ImGui::PushStyleColor(ImGuiCol_Text, cDim); ImGui::TextWrapped("%s", d); ImGui::PopStyleColor();
    };
    u64 s = w.scene;
    row("Game state", w.state, "c_application_state_game: the running save. The scene is at +0x12060.");
    row("Scene", s, "c_scene: everything in the world. All offsets below are from here.");
    row("Vehicles, +0x30", s + WL::S_ENTITIES, "List of all vehicles, loaded or not: id +0x4, group +0x8, transform +0x10, authors +0xA8, name +0xC0, tags +0x120, team +0x160.");
    row("Loaded vehicles, +0x4D48", s + L::SCENE_VEHICLES, "List of entries: removed +0x0, id +0x4, vehicle +0x8, type +0x10 (5 is a vehicle).");
    row("Shells, +0x6090", s + WL::S_PROJECTILES, "0x78 bytes each: type +0x0, ammo +0x4, age in ticks +0x8, position +0x10, velocity +0x28 (doubles), in water +0x54.");
    row("Objects, +0x6418", s + WL::S_OBJECTS, "Characters, animals, items, fires: loaded object +0x0, type +0x8, transform +0x10, id +0x98, AI target position +0x3B0, target vehicle +0x3C8, target character +0x3CC, team +0x3D0, attacked teams +0x3D4, AI state +0x3D8, health +0x3F4.");
    row("Tiles, +0x6550", s + WL::S_TILES, "Two trees of map tiles, 0x270 bytes each: the world and the moon. Four children per node, 1 km per tile.");
    row("Weather, +0xBB000", s + WL::S_WEATHER, "Two pictures of 256 x 256 that slide over the map, clock +0xAC, storms +0x78.");
    row("Clock, +0xBB0D4", s + WL::S_TICK, "World tick, then ticks of the current day.");
    row("Seed, +0xBB0E8", s + WL::S_SEED, "The world seed.");
    row("Money", w.moneyAt, "Money, then research points.");
    row("Oil, +0xBB2F8", s + WL::S_OIL, "List of oil deposits.");
    row("Volcanoes, +0xBB5B8", s + WL::S_VOLCANOS, "0x100 bytes each, position +0x8.");
    row("Zones, +0xBB7C0", s + WL::S_ZONES, "List of addon zones: name +0x58, tags +0x68, transform +0x98, type +0x118, corners +0x120 and +0x138, radius +0x150.");
    row("Session", w.data, "c_application_data: players +0x410, this player +0x470. On somebody else's server the players are at +0x458.");
    row("Settings", w.settings, "All game settings as single bytes, day length +0x0, night length +0x4.");
    row("Gun table", gTables ? gTables->guns : 0, "One 0x34 byte row per weapon size: shell type +0x4, reload ticks +0x10, spin-up +0x18, mass per round +0x20, muzzle speed +0x24.");
    row("Shell table", gTables ? gTables->shots : 0, "One 0x34 byte row per shell type: lifetime +0x4, speed kept per tick +0xC, rocket thrust +0x30.");
    ImGui::EndTable();
}
static void DataFormulas(); static void DataPower();   // formulas.h
static void TabData() {
    W.wantWorld = true;
    static int page = 0;
    static const struct { const char* n; void (*f)(); const char* tip; } p[] = {{"Clock and load", DataClock, "Time of day, game speed and how much the game has to do."}, {"Weather", DataWeather, "Rain, fog, wind and temperature at any place, and setting them."}, {"Vehicle physics", DataVehicle, "Mass, speed, air and water forces of the chosen vehicle."}, {"Ballistics", DataBallistics, "Speed, drag and range of every gun, and a calculator for the elevation.\nGravity on shells is 30 m/s\xC2\xB2, in water 12 m/s\xC2\xB2, and falls off slowly with height."}, {"Settings", DataSettings, "All world settings, named as in server.setGameSetting. They act at once and are saved with the world."}, {"Physics constants", DataPhysics, "The numbers the game's physics runs on, such as gravity and drag. Changes act at once and are saved with your world."}, {"Weapons", DataWeapons, "Speed, drag, spread and more of each gun. Counts for every gun of that size in the world, yours and theirs, until the game is restarted. Not saved."}, {"Game rules", DataRules, "Limits and fixed numbers in the game's code. What can be changed is on Settings, Physics constants and Weapons."}, {"Values in files", DataConstants, "The values the game reads from rom\\data\\realtime_values."}, {"Addresses", DataAddresses, "Where the main objects are in memory. Click one to open it on the Memory page."}, {"Formulas", DataFormulas, "Every calculation of the game in plain words, with a calculator."}, {"Electric use", DataPower, "What every electric block uses or makes per tick, from a full battery. 60 ticks are one second. A battery at half charge gives half."}};
    static const struct { const char* name; std::vector<int> pages; } groups[] = {{"Live", {0, 1, 2}}, {"Calculate", {3, 10, 11}}, {"Change", {4, 5, 6}}, {"Look up", {7, 8, 9}}};
    if (S.dataPage >= 0) { page = std::min(S.dataPage, 11); S.dataPage = -1; }
    ImGui::BeginChild("dl", ImVec2(ImGui::GetFontSize() * 10, 0));
    for (auto& g : groups) { if (&g != groups) ImGui::Spacing(); ImGui::TextColored(cDim, "%s", g.name); for (int i : g.pages) { if (ImGui::Selectable(p[i].n, page == i)) page = i; Tip("%s", p[i].tip); } }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("dp", ImVec2(0, 0), ImGuiChildFlags_Borders);
    if (page == 0 || page == 1 || (page >= 4 && page <= 6)) { EditScope menu(page == 5 || page == 6 ? ED_SHARED : ED_MENU); MemBar(false); }
    S.dataVehicle = page == 2; p[page].f();
    ImGui::EndChild();
}
