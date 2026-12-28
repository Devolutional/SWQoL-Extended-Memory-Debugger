// The 3D side of the Block map: the vehicle as the game draws it, and the forces that make it fly.
static struct MapUi {
    BlockArt art;
    std::thread job;
    std::atomic<bool> busy{false}, stop{false}, done{false};
    BlockArt::Built built;
    std::string wanted, shown, jobKey;
    std::shared_ptr<const Vehicle> jobOf;
    std::shared_ptr<Proc> proc;
    int cubes = 0, unknown = 0, missing = 0; bool full = false;
    // flight
    Flight fl; double flAt = 0; u64 flOf = 0;
    bool set = false, tint = true, hullArrows = true, wingArrows = true, thrust = true, points = true, bodies = false;
    float speed = 60, nose = 3, slip = 0;
} MU;

static std::string GameFolder(const std::shared_ptr<Proc>& p) {
    wchar_t b[MAX_PATH * 2]; DWORD n = MAX_PATH * 2;
    if (!p || !QueryFullProcessImageNameW(p->h, 0, b, &n)) return {};
    std::string s = Narrow(b); return s.substr(0, s.find_last_of("\\/"));
}
static void MapStop() { MU.stop = true; if (MU.job.joinable()) MU.job.join(); MU.stop = false; }

static void FitCam(V3i lo, V3i hi) {
    S.cam.target = {(lo.x + hi.x) / 2.f, (lo.y + hi.y) / 2.f, (lo.z + hi.z) / 2.f};
    V3 d{float(hi.x - lo.x + 1), float(hi.y - lo.y + 1), float(hi.z - lo.z + 1)};
    S.cam.dist = std::max(4.f, sqrtf(Dot(d, d)) * 0.5f / sinf(S.cam.fov / 2) * 0.9f);
}
static ImU32 Mix(ImU32 a, ImU32 b, float k) { ImVec4 x = ImGui::ColorConvertU32ToFloat4(a), y = ImGui::ColorConvertU32ToFloat4(b); return ImGui::ColorConvertFloat4ToU32(ImVec4(x.x + (y.x - x.x) * k, x.y + (y.y - x.y) * k, x.z + (y.z - x.z) * k, 1)); }

static const ImU32 kLift = IM_COL32(80, 205, 130, 255), kDown = IM_COL32(235, 85, 85, 255), kDrag = IM_COL32(245, 165, 60, 255), kPush = IM_COL32(110, 175, 255, 255), kFin = IM_COL32(205, 140, 250, 255), kPlain = IM_COL32(92, 100, 112, 255);

static Flight::Air MapAir() { const Flight& f = MU.fl; if (MU.set) return f.flying(MU.speed, MU.nose, MU.slip); Flight::Air a; a.v = f.velocity; a.up = f.up; return a; }

// Builds the shapes in the background and hands them to the 3D view.
static void MapShapes(const Vehicle& v, bool cutNow, std::shared_ptr<const Vehicle> file = nullptr) {
    if (MU.proc != S.proc && !file) { MapStop(); MU.busy = MU.done = false; MU.art.clear(); MU.proc = S.proc; MU.art.rom = GameFolder(S.proc); MU.shown.clear(); }
    if (cutNow) MU.shown.clear();
    const bool tint = S.mapFlight && MU.tint;
    const Flight::Air a = MapAir(); const float speed = Flight::len(a.v);
    std::string key = Fmt("%p %d %d %d %d", (const void*)v.comps.data(), S.map3Body, S.map3Cut, S.map3Cut ? S.map3Layer : 0, S.map3Paint);
    if (tint) { V3 w = speed > 15 ? a.v * (1 / speed) : V3{}; key += Fmt(" f%.0f %.0f %.0f %.0f %.0f %.0f", speed > 15 ? speed / 4 : 0.f, w.x * 20, w.y * 20, w.z * 20, a.up.x * 10, a.up.z * 10); }
    if (MU.done) {
        MU.job.join(); MU.done = MU.busy = false;
        if (MU.jobKey.compare(0, MU.jobKey.find(' '), key, 0, key.find(' ')) == 0) {
            MU.shown = MU.jobKey; MU.cubes = MU.built.cubes; MU.unknown = MU.built.unknown; MU.full = MU.built.full; MU.missing = MU.art.missing;
            gMap3.shapes(gDev, v, MU.built.vb, MU.built.ib, MU.built.glass, [&](const Comp& c) { return tint ? kPlain : S.map3Paint ? c.color : ClassColor(c); });
        }
        MU.built = {}; MU.jobOf.reset();
    }
    if (MU.shown == key || MU.busy) return;
    std::shared_ptr<const Vehicle> own = file; static auto none = std::make_shared<Proc>();
    if (!file && S.snap) for (auto& q : S.snap->vehicles) if (q.get() == &v) own = q;
    if (!own || (!S.proc && !file)) return;
    BlockArt::Shade shade;
    if (tint) {
        const V3 way = speed > 0 ? a.v * (1 / speed) : V3{}, up = a.up; const float fast = std::max(0.f, speed - 15), top = std::max(1.f, std::max(0.1f * fast * fast + 0.05f * fast, 0.25f * std::min(fast * fast, 2500.f)));
        std::unordered_map<const Comp*, u32> special;
        for (auto& w : MU.fl.wings) if (w.comp < (int)v.comps.size()) special[&own->comps[w.comp]] = kFin;
        for (auto& p : MU.fl.pushes) if (p.comp < (int)v.comps.size()) special[&own->comps[p.comp]] = kPush;
        shade = [=](const Comp& c, V3 n) -> u32 {
            if (auto s = special.find(&c); s != special.end()) return s->second;
            if (n.x == 0 && n.y == 0 && n.z == 0) return kPlain;
            const V3 f = Flight::panel(n, way, speed, up) * (1 / top);
            const float lift = Dot(f, up), drag = -Dot(f, way), k = std::min(1.f, sqrtf(Flight::len(f)));
            return Mix(kPlain, fabsf(lift) >= drag ? lift > 0 ? kLift : kDown : kDrag, k);
        };
    }
    MU.jobKey = key; MU.jobOf = own; MU.busy = true;
    MU.job = std::thread([proc = file ? none : S.proc, own, shade, body = S.map3Body, axis = S.map3Cut - 1, cut = S.map3Layer, paint = S.map3Paint] {
        MU.built = MU.art.build(*proc, *own, body, axis, cut, paint, [](const Comp& c) { return (u32)ClassColor(c); }, shade, &MU.stop);
        MU.done = true;
    });
}

static std::string Newtons(float n) { float a = fabsf(n); return a < 0.5f ? "0 N" : a >= 1e6f ? Fmt("%.2f MN", n / 1e6f) : a >= 1000 ? Fmt("%.1f kN", n / 1000) : Fmt("%.0f N", n); }
static void FlyRow(const char* name, const std::string& value, const ImVec4* color = nullptr) {
    ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%s", name); ImGui::TableNextColumn();
    if (color) ImGui::PushStyleColor(ImGuiCol_Text, *color);
    ImGui::TextWrapped("%s", value.c_str());
    if (color) ImGui::PopStyleColor();
}
static bool FlyTable(const char* id, const char* title) {
    ImGui::Spacing(); ImGui::PushFont(gHead); ImGui::TextUnformatted(title); ImGui::PopFont();
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersInnerH)) return false;
    ImGui::TableSetupColumn("n", 0, 0.42f); ImGui::TableSetupColumn("v", 0, 0.58f);
    return true;
}

// Everything the panel tells and the picture shows, for the chosen air.
struct FlyNow { Flight::Air air; std::vector<Flight::Load> loads, pushes; Flight::Total a, p; V3 side, thrustAt; float speed = 0, pitchHold = 0, yawHold = 0, liftHold = 0, thrust = 0; };
static FlyNow FlyWork() {
    const Flight& f = MU.fl; FlyNow n; n.air = MapAir(); n.speed = Flight::len(n.air.v); n.side = Flight::cross({0, 1, 0}, f.forward);
    f.air(n.air, n.loads); n.a = f.sum(n.loads, n.air);
    V3 at; for (auto& p : f.pushes) { const float k = fabsf(p.force) * Flight::len(p.dir); n.pushes.push_back({p.at, p.dir * p.force, p.comp, -1, p.body}); n.thrust += k; at = at + p.at * k; }
    n.p = f.sum(n.pushes, n.air); if (n.thrust > 1) n.thrustAt = at * (1 / n.thrust);
    // What the air does when the vehicle is turned one degree up and one to the right.
    const float d = .0174533f;
    auto up = f.at(f.turned(n.air, n.side, -d)), down = f.at(f.turned(n.air, n.side, d)), right = f.at(f.turned(n.air, {0, 1, 0}, d)), left = f.at(f.turned(n.air, {0, 1, 0}, -d));
    n.pitchHold = -(Dot(up.m, n.side) - Dot(down.m, n.side)) / 2; n.yawHold = (right.m.y - left.m.y) / 2; n.liftHold = (up.lift - down.lift) / 2;
    return n;
}

// Weight and lift of one body: the main one, or what a pivot, hinge or track carries. Places in blocks, like the voxels.
struct BodySum { float dry = 0, wet = 0, lift = 0; V3 dryAt, wetAt, liftAt; bool hasLift = false; };
static std::string BodyLabel(int i) { return i ? Fmt("Sub %d", i) : "Main"; }
static std::vector<BodySum> BodySums(const Vehicle& v, const FlyNow& n) {
    std::vector<BodySum> r(v.bodies.size());
    for (auto& c : v.comps) if (c.def && c.body >= 0 && c.body < (int)r.size()) {
        const auto cells = Footprint(c, v.mcs); V3 at; for (auto& q : cells) { const V3i w = c.world(q); at = at + V3{(float)w.x, (float)w.y, (float)w.z}; } if (cells.empty()) at = {(float)c.pos.x, (float)c.pos.y, (float)c.pos.z}; else at = at * (1.f / cells.size());
        const float m = CompMass(c, v.mcs); r[c.body].dry += m; r[c.body].dryAt = r[c.body].dryAt + at * m;
    }
    for (auto& b : r) { b.wet = b.dry; b.wetAt = b.dryAt; }
    auto add = [&](int b, V3 at, float m) { if (b >= 0 && b < (int)r.size() && m > 0 && std::isfinite(m)) { r[b].wet += m; r[b].wetAt = r[b].wetAt + at * m; } };
    // The game moves mass between joined bodies and corrects gravity for it, which the fluids get too.
    auto physics = [&](int b) { for (auto& h : MU.fl.hulls) if (h.body == b && h.mass > 0) return h.mass; return std::max(1.f, r[b].dry); };
    if (const Nets* q = S.live.veh.get() == &v ? S.live.nets.get() : nullptr) {
        for (auto& t : q->tanks) if (t.box.ok() && t.comp >= 0 && t.comp < (int)v.comps.size()) { auto& c = v.comps[t.comp]; if (c.body < (int)r.size()) add(c.body, {(float)c.pos.x, (float)c.pos.y, (float)c.pos.z}, t.box.total / 10 * r[c.body].dry / physics(c.body)); }
        for (auto& t : q->rooms) if (t.box.ok() && t.body >= 0 && t.body < (int)r.size()) {
            float wet = 0, gas = 0; for (int i = 0; i < 13; ++i) (IsGas(i) ? gas : wet) += t.box.amount[i] / 10; gas = std::max(0.f, gas - t.box.cap / 600);
            const float m = physics(t.body), heavy = Flight::clamp((m - 2000) / 23000, 0, 1);
            add(t.body, V3{float(t.lo.x + t.hi.x), float(t.lo.y + t.hi.y), float(t.lo.z + t.hi.z)} * .5f, (wet + gas) * 2 / (1 + heavy) * r[t.body].dry / m);
        }
    }
    for (int b = 0; b < (int)r.size(); ++b) {
        if (r[b].dry > 0) r[b].dryAt = r[b].dryAt * (1 / r[b].dry); if (r[b].wet > 0) r[b].wetAt = r[b].wetAt * (1 / r[b].wet);
        std::vector<Flight::Load> own; for (auto& l : n.loads) if (l.body == b) own.push_back(l); const auto t = MU.fl.sum(own, n.air); r[b].lift = t.lift; r[b].hasLift = t.hasCenter; r[b].liftAt = t.center * 4;
    }
    return r;
}

// "up and front", for a kind of hull face
static std::string FaceWords(int face) {
    static const char* const w[3][2] = {{"right", "left"}, {"up", "down"}, {"front", "back"}}; std::string r;
    for (int a : {1, 2, 0}) if (const int d = kFaceDir[face][a]) r += (r.empty() ? "" : ", ") + std::string(w[a][d < 0]);
    return r;
}
static void FlightPanel(const Vehicle& v, const FlyNow& n) {
    Flight& f = MU.fl; const float fs = ImGui::GetFontSize();
    if (ImGui::RadioButton("As it flies now", !MU.set)) MU.set = false;
    ImGui::SameLine(); if (ImGui::RadioButton("Try a speed", MU.set)) MU.set = true;
    ImGui::PushItemWidth(-fs * 5.2f);
    if (MU.set) {
        ImGui::SliderFloat("Speed", &MU.speed, 0, 300, Fmt("%%.0f m/s (%.0f km/h)", MU.speed * 3.6f).c_str());
        ImGui::SliderFloat("Nose up", &MU.nose, -20, 20, "%.1f\xC2\xB0"); ImGui::SliderFloat("Slip", &MU.slip, -20, 20, "%.1f\xC2\xB0");
    } else ImGui::TextColored(cDim, "%.1f m/s (%.0f km/h), %.0f m high", n.speed, n.speed * 3.6f, f.height);
    ImGui::PopItemWidth();
    auto box = [&](const char* t, bool* b, ImU32 c) { ImVec2 p = ImGui::GetCursorScreenPos(); ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(p.x, p.y + fs * .45f), ImVec2(p.x + 4, p.y + fs * 1.25f), c, 2); ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 9); ImGui::Checkbox(t, b); };
    box("Tint blocks by what the air does", &MU.tint, kLift);
    if (MU.tint) { ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 9); for (auto& l : {std::pair<const char*, ImU32>{"lifts", kLift}, {"presses down", kDown}, {"brakes", kDrag}}) { ImGui::PushStyleColor(ImGuiCol_Text, l.second); ImGui::TextUnformatted(l.first); ImGui::PopStyleColor(); ImGui::SameLine(0, fs * .8f); } ImGui::NewLine(); }
    box("Force on the hull", &MU.hullArrows, kLift); box("Wings and fins", &MU.wingArrows, kFin); box("Propulsion", &MU.thrust, kPush); box("Balance points", &MU.points, IM_COL32(250, 215, 70, 255));
    box("Each sub-body", &MU.bodies, IM_COL32(255, 170, 90, 255)); Tip("Center of mass and lift, dry and wet weight of every sub-body on its own. Dry: the blocks. Wet: with the fluids in its tanks right now.");

    const float weight = f.mass * 10;
    if (FlyTable("lift", "Lift")) {
        FlyRow("Weight", Newtons(weight) + Fmt(" (%.0f kg)", f.mass));
        if (n.speed <= 15) FlyRow("Air", "Below 15 m/s the game applies no air force");
        else {
            FlyRow("Lift from the air", Newtons(n.a.lift) + Fmt(", %.0f%% of the weight", weight > 0 ? n.a.lift / weight * 100 : 0));
            FlyRow("Of that, wings", Newtons(n.a.wings)); FlyRow("Drag", Newtons(n.a.drag));
        }
        const float left = n.a.lift + n.p.lift - weight; ImVec4 c = fabsf(left) < weight * .02f ? cGood : cWarn;
        FlyRow("With propulsion", weight > 0 ? Fmt("%s %.2f m/s\xC2\xB2", left >= 0 ? "climbs" : "sinks", fabsf(left) / f.mass) : "-", &c);
        ImGui::EndTable();
    }
    if (FlyTable("push", "Propulsion")) {
        if (f.pushes.empty()) FlyRow("None", "no rotor, propeller, jet or rocket on this vehicle");
        else { FlyRow("Together", Newtons(n.thrust)); FlyRow("Upward", Newtons(n.p.lift)); FlyRow("Forward", Newtons(Dot(n.p.f, f.forward))); }
        ImGui::EndTable();
    }
    int row = 0;
    for (auto& p : f.pushes) {
        if (++row > 24) { ImGui::TextColored(cDim, "and %d more", (int)f.pushes.size() - 24); break; }
        ImGui::PushID(row);
        const Comp& c = v.comps[p.comp];
        if (ImGui::Selectable(Fmt("%s  %s", c.title().c_str(), Newtons(p.force).c_str()).c_str(), c.addr == S.selComp)) SelectComp(v, p.comp, true);
        ImGui::TextColored(p.out ? cWarn : cDim, "  %s%s%s", p.note.c_str(), p.kind <= Flight::PROPELLER && p.most > 1 ? Fmt(", %s at full pitch", Newtons(p.most).c_str()).c_str() : "", p.out ? p.kind == Flight::PROPELLER ? ", out of the water" : ", under water" : "");
        ImGui::PopID();
    }
    auto off = [&](V3 at) { const V3 d = at - f.com; const float a = Dot(d, f.forward), s = Dot(d, n.side); return Fmt("%.2f m %s, %.2f m %s, %.2f m %s", fabsf(a), a >= 0 ? "ahead" : "behind", fabsf(d.y), d.y >= 0 ? "above" : "below", fabsf(s), s >= 0 ? "right" : "left"); };
    if (FlyTable("bal", "Balance, seen from the center of mass")) {
        FlyRow("Center of lift", n.a.hasCenter ? off(n.a.center) : "no lift to speak of");
        FlyRow("Center of thrust", n.thrust > 1 ? off(n.thrustAt) : "no thrust");
        ImGui::EndTable();
    }
    if (MU.bodies && FlyTable("bod", v.bodies.size() > 1 ? "Sub-bodies" : "Sub-bodies: none, only the main body")) {
        const auto all = BodySums(v, n); auto z = [](float x) { return fabsf(x) < .05f ? 0.f : x; }; auto at = [&](V3 p) { return Fmt("%.1f, %.1f, %.1f", z(p.x), z(p.y), z(p.z)); };
        for (int i = 0; i < (int)all.size(); ++i) { auto& b = all[i]; ImGui::PushID(i);
            FlyRow(BodyLabel(i).c_str(), Fmt("%.1f dry, %.1f wet", b.dry, b.wet)); FlyRow("  mass, dry", at(b.dryAt)); if (b.wet - b.dry > .05f) FlyRow("  mass, wet", at(b.wetAt)); FlyRow("  lift", b.hasLift ? at(b.liftAt) + ", " + Newtons(b.lift) : "none"); ImGui::PopID(); }
        ImGui::EndTable();
    }
    const float deg = 57.29578f; const V3 all = n.a.m + n.p.m;
    auto inertia = [&](V3 axis) { return std::max(1.f, fabsf(axis.x) * f.inertia.x + fabsf(axis.y) * f.inertia.y + fabsf(axis.z) * f.inertia.z); };
    const float ip = inertia(n.side), iy = inertia({0, 1, 0}), ir = inertia(f.forward);
    if (FlyTable("turn", "Turning")) {
        auto r = [&](const char* name, float m, float i, float rate, const char* plus, const char* minus) {
            const float acc = m / i * deg; ImVec4 c = fabsf(acc) < 1 ? cGood : fabsf(acc) < 10 ? cWarn : cBad;
            FlyRow(name, Fmt("%s %.1f\xC2\xB0/s\xC2\xB2 (%.1f kNm)%s", acc >= 0 ? plus : minus, fabsf(acc), fabsf(m) / 1000, MU.set ? "" : Fmt(", now %+.1f\xC2\xB0/s", rate * deg).c_str()), &c);
        };
        r("Pitch", -Dot(all, n.side), ip, -Dot(f.spin, n.side), "nose up", "nose down"); r("Yaw", all.y, iy, f.spin.y, "right", "left"); r("Roll", -Dot(all, f.forward), ir, -Dot(f.spin, f.forward), "right", "left");
        ImGui::EndTable();
    }
    if (FlyTable("stab", "Does the air hold it steady?")) {
        auto r = [&](const char* name, float hold, float i) {
            if (n.speed <= 15) { FlyRow(name, "no air force below 15 m/s"); return; }
            const float acc = hold / i * deg; const bool none = fabsf(acc) < .05f; ImVec4 c = none ? cDim : hold < 0 ? cGood : cBad;
            FlyRow(name, none ? "hardly any effect" : Fmt("%s, %.1f\xC2\xB0/s\xC2\xB2 for each degree", hold < 0 ? "turns it back" : "turns it further away", fabsf(acc)), &c);
        };
        r("Nose up or down", n.pitchHold, ip); r("Nose left or right", n.yawHold, iy);
        ImGui::EndTable();
    }
    // Only what follows from the numbers above.
    std::vector<std::string> tips;
    if (n.speed > 15 && n.pitchHold / ip * deg > .05f) tips.push_back(n.liftHold > 1 ? Fmt("The nose runs away up or down. Move the center of mass %.2f m forward, or add wing or fin area behind it.", n.pitchHold / n.liftHold) : "The nose runs away up or down. Move weight forward, or add wing or fin area behind the center of mass.");
    if (n.speed > 15 && n.yawHold / iy * deg > .05f) tips.push_back("It wants to turn sideways to the wind. Add upright fin area behind the center of mass.");
    if (n.thrust > 1 && fabsf(Dot(n.p.m, n.side)) / ip * deg > 2) tips.push_back(Fmt("The propulsion alone turns the nose %s with %.1f kNm.", Dot(n.p.m, n.side) < 0 ? "up" : "down", fabsf(Dot(n.p.m, n.side)) / 1000));
    if (n.thrust > 1 && fabsf(n.p.m.y) / iy * deg > 2) tips.push_back(Fmt("The propulsion alone turns it to the %s with %.1f kNm.", n.p.m.y > 0 ? "right" : "left", fabsf(n.p.m.y) / 1000));
    if (!tips.empty()) { ImGui::Spacing(); ImGui::PushFont(gHead); ImGui::TextUnformatted("What stands out"); ImGui::PopFont(); for (auto& t : tips) { ImGui::Bullet(); ImGui::TextWrapped("%s", t.c_str()); } }
}

static void TabMap3D(const Vehicle& v) {
    float fs = ImGui::GetFontSize();
    if (S.map3Body >= (int)v.bodies.size()) S.map3Body = -1;
    auto bodyName = [&](int i) { return i < 0 ? Fmt("All bodies (%d blocks)", (int)v.comps.size()) : Fmt("Body %d (%d blocks)", v.bodies[i].id, v.bodies[i].comps); };
    ImGui::SetNextItemWidth(fs * 11);
    bool fit = S.map3Of != v.addr;
    if (fit) { S.map3Of = v.addr; S.map3Body = -1; S.cam = Orbit(); }
    if (ImGui::BeginCombo("##body", bodyName(S.map3Body).c_str())) {
        for (int i = -1; i < (int)v.bodies.size(); ++i) if (ImGui::Selectable(bodyName(i).c_str(), i == S.map3Body)) { S.map3Body = i; fit = true; }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    Map2DOr3D();
    static const char* cuts[] = {"No cut", "Cut left/right", "Cut top", "Cut front"};
    ImGui::SetNextItemWidth(fs * 7.5f);
    bool newCut = ImGui::Combo("##cut", &S.map3Cut, cuts, 4);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Hides everything beyond one layer, to look inside.");
    ImGui::SameLine();
    if (S.mapFlight && (MU.flOf != v.addr || ImGui::GetTime() - MU.flAt > 0.15) && S.proc) { MU.fl.read(*S.proc, v); MU.flOf = v.addr; MU.flAt = ImGui::GetTime(); }
    const bool tint = S.mapFlight && MU.tint;
    bool changed = false;
    auto build = [&] {
        changed |= gMap3.update(gDev, v, S.map3Body, S.map3Cut - 1, S.map3Layer, tint ? 2 : S.map3Paint, S.mapMeshes, [&](const Comp& c) { return Footprint(c, v.mcs); }, [&](const Comp& c) { return tint ? kPlain : S.map3Paint ? c.color : ClassColor(c); });
    };
    build();
    if (S.map3Cut) {
        int a = S.map3Cut - 1, lo = (&gMap3.lo.x)[a], hi = (&gMap3.hi.x)[a];
        if (newCut || fit) S.map3Layer = (lo + hi) / 2;
        ImGui::SetNextItemWidth(fs * 8);
        ImGui::SliderInt("##cl", &S.map3Layer, lo, hi, "Layer %d"); ImGui::SameLine();
        build();
    }
    if (ImGui::Checkbox("Real shapes", &S.mapMeshes)) { gMap3.forget(); build(); }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Draws the blocks with the game's own models.\nOff: one cube for every voxel.");
    ImGui::SameLine();
    ImGui::Checkbox("Paint", &S.map3Paint); ImGui::SameLine();
    ImGui::Checkbox("Wires", &S.map3Wires); ImGui::SameLine();
    ImGui::Checkbox("Flight", &S.mapFlight); ImGui::SameLine();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Shows which faces lift, where the thrust acts and what turns the vehicle.\nFins count in their resting position. The twist of a spinning rotor is not included.");
    ImGui::Checkbox("Pipes", &PU.on); if (ImGui::IsItemHovered()) ImGui::SetTooltip("Every pipe run and shaft, through the blocks: what is in it, what turns it, and the logic that controls it."); ImGui::SameLine();
    int sel = -1;
    for (int i = 0; S.selComp && i < (int)v.comps.size(); ++i) if (v.comps[i].addr == S.selComp) sel = i;
    ImGui::BeginDisabled(sel < 0);
    if (ImGui::Button("Focus")) { auto& c = v.comps[sel]; S.cam.target = {(float)c.pos.x, (float)c.pos.y, (float)c.pos.z}; S.cam.dist = std::min(S.cam.dist, 15.f); }
    ImGui::EndDisabled();
    ImGui::SameLine();
    fit |= ImGui::Button("Fit"); ImGui::SameLine();
    if (ImGui::Button("Edit blocks")) { if (BuildOpen()) BuildShow(); else BuildFrom(v); }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(BuildOpen() ? "Goes to the vehicle file that is open." : "Opens the saved file of this vehicle, to add, remove, move and change blocks.");
    if (fit && gMap3.lo.x <= gMap3.hi.x) FitCam(gMap3.lo, gMap3.hi);
    if (S.mapMeshes) MapShapes(v, changed);

    const bool pipes = PU.on; if (pipes) PipesTick(v, false);
    const bool flight = S.mapFlight && MU.flOf == v.addr && !pipes;
    FlyNow now; if (flight) now = FlyWork();
    ImVec2 room = ImGui::GetContentRegionAvail(); const float side = flight || pipes ? std::min(fs * (pipes ? 21 : 25), room.x * .45f) : 0;
    ImVec2 p0 = ImGui::GetCursorScreenPos(), sz(room.x - side, room.y);
    if (sz.x < 50 || sz.y < 50) return;
    ImGui::InvisibleButton("map3", sz, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    bool hov = ImGui::IsItemHovered();
    ImGuiIO& io = ImGui::GetIO();
    Orbit& cam = S.cam;
    if (hov && io.MouseWheel) cam.dist = std::max(1.5f, std::min(20000.f, cam.dist * powf(0.85f, io.MouseWheel)));
    if (ImGui::IsItemActive()) {
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Left, 5)) {
            cam.yaw += io.MouseDelta.x * 0.008f;
            cam.pitch = std::max(-1.55f, std::min(1.55f, cam.pitch + io.MouseDelta.y * 0.008f));
        } else if (ImGui::IsMouseDragging(ImGuiMouseButton_Right, 0) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0)) {
            float k = 2 * cam.dist / cam.focal() / sz.y;
            cam.target = cam.target - cam.right() * (io.MouseDelta.x * k) + cam.up() * (io.MouseDelta.y * k);
        }
    }
    auto* dl = ImGui::GetWindowDrawList();
    ImVec2 p1(p0.x + sz.x, p0.y + sz.y);
    auto* pic = gMap3.draw(gDev, gCtx, (int)sz.x, (int)sz.y, cam, sel);
    if (!pic) dl->AddText(ImVec2(p0.x + 10, p0.y + 10), ImGui::GetColorU32(cBad), gMap3.error.c_str());
    else dl->AddImage((ImTextureID)(intptr_t)pic, p0, ImVec2(p0.x + (int)sz.x, p0.y + (int)sz.y));
    dl->PushClipRect(p0, p1, true);
    float aspect = sz.x / sz.y, nz = cam.nearZ();
    auto flat = [&](V3 q) { float k = cam.focal() / q.z * sz.y / 2; return ImVec2(p0.x + sz.x / 2 + q.x * k, p0.y + sz.y / 2 - q.y * k); };
    auto line = [&](V3 a, V3 b, ImU32 col, float w) {
        a = cam.view(a); b = cam.view(b);
        if (a.z < nz && b.z < nz) return;
        if (a.z < nz) a = b + (a - b) * ((b.z - nz) / (b.z - a.z)); else if (b.z < nz) b = a + (b - a) * ((a.z - nz) / (a.z - b.z));
        dl->AddLine(flat(a), flat(b), col, w);
    };
    if (S.map3Wires)
        for (auto& s : v.slots) {
            if (s.source < 0) continue;
            auto& o = v.slots[s.source];
            if (S.map3Body >= 0 && (s.body != S.map3Body || o.body != S.map3Body)) continue;
            bool hot = v.comps[s.comp].addr == S.selComp || v.comps[o.comp].addr == S.selComp;
            ImVec4 k = KindColor(s.kind); k.w = hot ? 1.f : S.selComp ? 0.2f : 0.55f;
            ImU32 col = ImGui::ColorConvertFloat4ToU32(k);
            V3 a{(float)o.pos.x, (float)o.pos.y, (float)o.pos.z}, b{(float)s.pos.x, (float)s.pos.y, (float)s.pos.z};
            line(a, b, col, hot ? 2.5f : 1.2f);
            V3 e = cam.view(b);
            if (e.z > nz) dl->AddCircleFilled(flat(e), hot ? 4.f : 2.f, col);
        }
    std::string over;
    if (pipes) over = PipesDraw(v, false, p0, p1, hov, line, [&](V3 q, ImVec2& o) { q = cam.view(q); if (q.z < nz) return false; o = flat(q); return true; });
    if (flight) {
        const Flight& f = MU.fl; float top = f.mass;                       // a tenth of the weight, so arrows of a hovering vehicle keep their length
        for (auto& l : now.loads) top = std::max(top, Flight::len(l.f)); for (auto& l : now.pushes) top = std::max(top, Flight::len(l.f));
        auto arrow = [&](V3 at, V3 force, ImU32 col, const std::string& tip) {
            const float n = Flight::len(force); if (n < top * .002f || n < 1) return;
            const V3 d = force * (1 / n), a = at * 4, b = a + d * (sqrtf(n / top) * f.span * 4 * .38f); const float w = 1.6f + 1.8f * sqrtf(n / top);
            line(a, b, IM_COL32(0, 0, 0, 150), w + 2); line(a, b, col, w);
            const V3 e = cam.view(b), s = cam.view(a); if (e.z < nz || s.z < nz) return;
            const ImVec2 q = flat(e), o = flat(s); ImVec2 u(q.x - o.x, q.y - o.y); const float l = sqrtf(u.x * u.x + u.y * u.y); if (l > 1) { u.x /= l; u.y /= l; const float h = 5 + w * 1.6f; dl->AddTriangleFilled(ImVec2(q.x + u.x * h, q.y + u.y * h), ImVec2(q.x - u.y * h * .6f, q.y + u.x * h * .6f), ImVec2(q.x + u.y * h * .6f, q.y - u.x * h * .6f), col); }
            const ImVec2 m = io.MousePos; const float t = l > 1 ? std::max(0.f, std::min(l, (m.x - o.x) * u.x + (m.y - o.y) * u.y)) : 0; const float dx = m.x - o.x - u.x * t, dy = m.y - o.y - u.y * t;
            if (hov && dx * dx + dy * dy < 49) over = tip + "\n" + Newtons(n);
        };
        auto mine = [&](int body) { return S.map3Body < 0 || S.map3Body == body; };
        for (auto& l : now.loads) if (mine(l.body)) {
            if (l.comp < 0 && MU.hullArrows) { const float up = Dot(l.f, now.air.up); arrow(l.at, l.f, fabsf(up) > Flight::len(l.f) * .7f ? up > 0 ? kLift : kDown : kDrag, "Hull faces looking " + FaceWords(l.face) + Fmt("\n%.1f m\xC2\xB2", f.hulls[l.body].area[l.face])); }
            if (l.comp >= 0 && MU.wingArrows) arrow(l.at, l.f, kFin, v.comps[l.comp].title());
        }
        if (MU.thrust) for (auto& p : f.pushes) if (mine(p.body)) {
            const V3 c = p.at * 4, d = p.dir * (1 / std::max(.01f, Flight::len(p.dir)));
            if (p.kind <= Flight::PROPELLER && p.radius > 0) {
                V3 s = Flight::cross(d, fabsf(d.y) < .9f ? V3{0, 1, 0} : V3{0, 0, 1}); s = s * (1 / Flight::len(s)); const V3 t = Flight::cross(d, s); V3 last;
                for (int i = 0; i <= 48; ++i) { const float a = i * .1308997f; V3 q = c + (s * cosf(a) + t * sinf(a)) * (p.radius * 4); if (i) line(last, q, IM_COL32(110, 175, 255, 170), 1.5f); last = q; }
            }
            if (fabsf(p.force) >= 1) arrow(p.at, p.dir * p.force, kPush, v.comps[p.comp].title() + "\n" + p.note);
            else line(c, c + d * (f.span * .3f), IM_COL32(110, 175, 255, 110), 1.5f);
        }
        if (MU.points || MU.bodies) {
            std::vector<ImVec4> used;
            auto mark = [&](V3 at, ImU32 col, const char* text) {
                const V3 e = cam.view(at * 4); if (e.z < nz) return;
                const ImVec2 q = flat(e); dl->AddCircleFilled(q, 7, IM_COL32(0, 0, 0, 190)); dl->AddCircleFilled(q, 5, col); ImVec2 t(q.x + 11, q.y - fs * .6f), ts = ImGui::CalcTextSize(text);
                for (auto& u : used) if (t.x < u.z && t.x + ts.x > u.x && t.y < u.w && t.y + ts.y > u.y) t.y = u.w + 2;
                used.push_back(ImVec4(t.x, t.y, t.x + ts.x, t.y + ts.y));
                dl->AddRectFilled(ImVec2(t.x - 3, t.y - 1), ImVec2(t.x + ts.x + 3, t.y + ts.y + 1), IM_COL32(10, 13, 18, 200), 3); dl->AddText(t, col, text);
            };
            if (MU.points) { mark(f.com, IM_COL32(250, 215, 70, 255), "Center of mass"); if (now.a.hasCenter) mark(now.a.center, kLift, "Center of lift"); if (now.thrust > 1) mark(now.thrustAt, kPush, "Center of thrust"); }
            if (MU.bodies) { const auto all = BodySums(v, now); for (int i = 0; i < (int)all.size() && i < 60; ++i) if (auto& b = all[i]; b.dry > 0) {
                const bool wet = b.wet - b.dry > .05f; if (wet) line(b.dryAt, b.wetAt, IM_COL32(110, 180, 255, 255), 1.5f);
                mark(b.dryAt * .25f, IM_COL32(255, 170, 90, 255), (BodyLabel(i) + Fmt(wet ? ": %.1f dry" : ": %.1f", b.dry)).c_str()); if (wet) mark(b.wetAt * .25f, IM_COL32(110, 180, 255, 255), (BodyLabel(i) + Fmt(": %.1f wet", b.wet)).c_str());
                if (b.hasLift) mark(b.liftAt * .25f, kLift, (BodyLabel(i) + ": lift " + Newtons(b.lift)).c_str());
            } }
        }
        const V3 c = f.com * 4; line(c, c + f.forward * (f.span * 2.6f), IM_COL32(255, 255, 255, 90), 1.5f);
    }
    // Compass: which way the vehicle's axes point.
    ImVec2 o(p0.x + 46, p1.y - 46);
    struct { V3 d; const char* n; ImU32 c; } axes[] = {{{1, 0, 0}, "X", IM_COL32(255, 100, 100, 255)}, {{0, 1, 0}, "Y", IM_COL32(110, 235, 110, 255)}, {{0, 0, 1}, "Z front", IM_COL32(100, 160, 255, 255)}};
    for (auto& a : axes) {
        ImVec2 e(o.x + Dot(a.d, cam.right()) * 30, o.y - Dot(a.d, cam.up()) * 30);
        dl->AddLine(o, e, a.c, 2); dl->AddText(ImVec2(e.x + 3, e.y - 8), a.c, a.n);
    }
    if (hov && !ImGui::IsMouseDown(ImGuiMouseButton_Right) && !ImGui::IsMouseDown(ImGuiMouseButton_Middle) && !(ImGui::IsMouseDragging(ImGuiMouseButton_Left, 5))) {
        V3i at;
        int c = gMap3.pick(cam, (io.MousePos.x - p0.x) / sz.x * 2 - 1, 1 - (io.MousePos.y - p0.y) / sz.y * 2, aspect, &at);
        if (!over.empty()) ImGui::SetTooltip("%s", over.c_str());
        else if (c >= 0) {
            auto& cp = v.comps[c];
            ImGui::SetTooltip("%s\n%s\nvoxel %d, %d, %d", cp.title().c_str(), cp.cls.c_str(), at.x, at.y, at.z);
        }
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && io.MouseDragMaxDistanceSqr[0] < 25) { if (pipes && PU.over >= 0) PU.pick = PU.pick == PU.over ? -1 : PU.over; else if (pipes && c < 0) PU.pick = -1; else if (c >= 0) SelectComp(v, c, true); }
    }
    auto note = [&, y = p0.y + 8](const std::string& t, ImVec4 c) mutable { dl->AddText(ImVec2(p0.x + 10, y), ImGui::GetColorU32(c), t.c_str()); y += fs + 4; };
    if (S.mapMeshes) {
        if (MU.busy && MU.shown.empty()) note("Loading the block models...", cDim);
        else if (MU.unknown) note(Fmt("%d block%s without a model in the game's folder: drawn as cubes", MU.unknown, MU.unknown == 1 ? "" : "s"), cDim);
        if (MU.full) note("Too much for one picture, some blocks are cubes. Pick a single body for all of it.", cWarn);
    }
    dl->PopClipRect();
    if (pipes) { ImGui::SameLine(0, 0); if (ImGui::BeginChild("pipes", ImVec2(side, sz.y), ImGuiChildFlags_AlwaysUseWindowPadding)) PipesPanel(v, false); ImGui::EndChild(); }
    if (flight) { ImGui::SameLine(0, 0); if (ImGui::BeginChild("fly", ImVec2(side, sz.y), ImGuiChildFlags_AlwaysUseWindowPadding)) FlightPanel(v, now); ImGui::EndChild(); }
}
