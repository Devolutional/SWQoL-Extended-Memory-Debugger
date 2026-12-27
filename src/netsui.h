// The Fluids, Electric and Torque tabs of the selected vehicle. Included by main.cpp.
#pragma once
static struct {
    char find[64] = "";
    std::map<u64, std::deque<std::pair<double, float>>> stored;  // first battery port of a circuit -> stored energy over the last seconds
    u64 veh = 0;
} NU;

static std::string Litres(double l) { return FluidBox::LitreText((float)l); }
static bool NetFilter(const char* hint) {
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
    ImGui::InputTextWithHint("##nf", hint, NU.find, sizeof NU.find);
    return true;
}
static std::string PortName(const Vehicle& v, const NetPort& p) { return p.ix >= 0 ? SlotName(v, p.ix) : "port " + HexA(p.slot); }
static void BlockInputs(const Vehicle& v, int comp);
// Name of a port as a link that selects its block.
static void PortCell(const Vehicle& v, const NetPort& p) {
    ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::Indent(ImGui::GetFontSize());
    if (p.ix >= 0) { if (Link(PortName(v, p), p.ix)) SelectComp(v, v.slots[p.ix].comp, true); auto& c = v.comps[v.slots[p.ix].comp]; Tip("%s\nVoxel %d, %d, %d", PortName(v, p).c_str(), c.pos.x, c.pos.y, c.pos.z); } else ImGui::TextUnformatted(PortName(v, p).c_str());
    if (p.ix >= 0) { ImGui::PushID(p.ix); BlockInputs(v, v.slots[p.ix].comp); ImGui::PopID(); }
    ImGui::Unindent(ImGui::GetFontSize());
}
template <class N> static bool NetMatch(const Vehicle& v, const N& n, const std::string& more = "") {
    if (!NU.find[0]) return true;
    std::string s = more; for (auto& p : n.ports) s += " " + PortName(v, p);
    return Match(s, NU.find);
}
static void WatchRaw(const std::string& name, u64 owner, u64 value, float scale) {  // owner: a pointer that changes when the value is gone
    Watch w; w.uid = ++S.watchUid; w.name = name; w.slot.kind = K_NUMBER; w.slot.addr = value - L::S_VALUE; w.scale = scale;
    w.addr = owner; w.vt = S.proc ? S.proc->ptr(owner) : 0;
    std::lock_guard<std::mutex> g(W.mu);
    W.watches.push_back(w); Toast("Watching " + name);
}
static bool NetRow(const std::string& name, u64 addr, u64 owner, const char* plot, u64 value, float scale) {
    ImGui::TableNextRow(); ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(ImGuiCol_Header, 0.75f)); ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, 0);
    ImGui::TableNextColumn(); if (ME.on) ImGui::AlignTextToFramePadding();
    bool open = ImGui::TreeNodeEx((void*)(intptr_t)addr, ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_NoTreePushOnOpen, "%s", name.c_str());
    if (ImGui::BeginPopupContextItem()) {
        if (owner && ImGui::MenuItem(Fmt("Plot its %s", plot).c_str())) WatchRaw(name + " " + plot, owner + NL::S_NET, value, scale);  // for as long as the port stays in it
        if (ImGui::MenuItem("Open in memory")) OpenMemory(addr);
        ImGui::EndPopup();
    }
    return open;
}
static void Bar(float f, ImU32 c, const std::string& t) {
    ImVec2 p = ImGui::GetCursorScreenPos(), z(ImGui::GetContentRegionAvail().x, ImGui::GetTextLineHeight()), ts = ImGui::CalcTextSize(t.c_str());
    auto* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, ImVec2(p.x + z.x, p.y + z.y), IM_COL32(44, 52, 64, 255), 3);
    if (f > 0.003f) d->AddRectFilled(p, ImVec2(p.x + z.x * std::min(1.f, f), p.y + z.y), c, 3);
    ImGui::PushClipRect(p, ImVec2(p.x + z.x, p.y + z.y), true);
    d->AddText(ImVec2(p.x + std::max(4.f, (z.x - ts.x) / 2), p.y), ImGui::GetColorU32(ImGuiCol_Text), t.c_str());
    ImGui::PopClipRect();
    ImGui::Dummy(z);
}
static const ImU32 kFluidBar = IM_COL32(46, 104, 168, 255);
static void Loose(const Vehicle& v, const std::vector<int>& l, const char* what, const char* tip) {
    if (l.empty()) return;
    ImGui::Spacing();
    bool open = ImGui::CollapsingHeader(Fmt("%s (%d)###loose", what, (int)l.size()).c_str()); Tip("%s", tip);
    if (open) for (int i : l) { if (!Match(SlotName(v, i), NU.find)) continue; if (Link(SlotName(v, i), i)) SelectComp(v, v.slots[i].comp, true); }
}
static const Nets* NeedNets(const Vehicle& v) {
    W.wantNets = true;
    if (S.live.nets && S.live.veh.get() == &v) return S.live.nets.get();
    ImGui::TextColored(cDim, v.addr ? "Reading..." : "This vehicle is not part of the running world, so nothing flows in it.");
    return nullptr;
}
static const ImGuiTableFlags kNetTable = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp;
static void Cols(std::initializer_list<std::pair<const char*, float>> c) {
    for (auto& k : c) ImGui::TableSetupColumn(k.first, ImGuiTableColumnFlags_WidthStretch, k.second);
    ImGui::TableHeadersRow();
}

#include "enginesui.h"

// ---- changing things. Everything here lasts as long as the vehicle does, unless the game moves on by itself.
static bool CanEdit() { return MemBlocked().empty(); }
static void NetBar() { MemBar(false); if (AnyHeld()) { ImGui::SameLine(); LetGoButton(); } }
// The on/off, number and composite inputs of a block: throttle, clutch, valve, relay...
static void BlockInputs(const Vehicle& v, int comp) {
    if (!ME.on || comp < 0) return;
    auto& c = v.comps[comp]; int n = 0; bool held = false;
    for (int i = c.slot0; i < c.slot0 + c.slotN; ++i) { auto& s = v.slots[i]; if (s.exists && !s.output && s.kind <= K_COMPOSITE) { ++n; held |= gHand.pins.count(s.addr) > 0; } }
    if (!n) return;
    ImGui::SameLine(); if (held) ImGui::PushStyleColor(ImGuiCol_Text, cWarn); if (ImGui::SmallButton("Inputs")) ImGui::OpenPopup("bi"); if (held) ImGui::PopStyleColor(); Tip("Set what goes into this block, such as its throttle, clutch or switch.");
    if (!ImGui::BeginPopup("bi")) return;
    ImGui::TextUnformatted(c.title().c_str());
    if (ImGui::BeginTable("bt", 2, ImGuiTableFlags_SizingFixedFit)) {
        for (int i = c.slot0; i < c.slot0 + c.slotN; ++i) { auto& s = v.slots[i]; if (!s.exists || s.output || s.kind > K_COMPOSITE) continue; ImGui::PushID(i); ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(s.label.c_str()); ImGui::TableNextColumn(); SlotEdit(s, SlotVal(i)); ImGui::PopID(); }
        ImGui::EndTable();
    }
    ImGui::EndPopup();
}
// Contents of a pipe run, tank or room.
static void FluidEdit(const Vehicle& v, const FluidBox& b, const std::string& name, u64 owner, u64 idAt) {
    if (!ME.on || !S.proc) return;
    ImGui::SameLine(); if (ImGui::SmallButton("Change")) ImGui::OpenPopup("fe");
    if (!ImGui::BeginPopup("fe")) return;
    const float fs = ImGui::GetFontSize(); const u64 veh = v.bodies[0].addr; const u64 at = b.addr + NL::C_FLUIDS; struct { float f[13], total, temp; } c{}; S.proc->read(at, &c, sizeof c);
    ImGui::TextUnformatted(name.c_str()); ImGui::SameLine(); ImGui::TextColored(cDim, "holds %s", Litres(b.cap).c_str());
    ImGui::BeginDisabled(!CanEdit());
    MemEdit* h = MemHeld(at);
    auto put = [&] { c.total = 0; for (float x : c.f) c.total += x; MemSet(at, MT_BYTES, &c, sizeof c, name + " contents", owner, idAt, h != nullptr, veh); };
    static int kind = 1; ImGui::SetNextItemWidth(fs * 9); if (ImGui::BeginCombo("##k", kFluids[kind])) { for (int i = 0; i < 13; ++i) if (ImGui::Selectable(kFluids[i], i == kind)) kind = i; ImGui::EndCombo(); }
    ImGui::SameLine(); if (ImGui::Button("Fill")) { memset(c.f, 0, sizeof c.f); c.f[kind] = b.cap / 10 * (IsGas(kind) ? 1 : 0.99f); put(); } Tip("Only this fluid, full.");
    ImGui::SameLine(); if (ImGui::Button("Empty")) { memset(c.f, 0, sizeof c.f); put(); }
    ImGui::SameLine(); bool keep = h != nullptr; if (ImGui::Checkbox("Keep", &keep)) { if (h) { h->hold = false; h = nullptr; } else MemSet(at, MT_BYTES, &c, sizeof c, name + " contents", owner, idAt, true, veh); } Tip("Puts the contents back every frame, so it never runs empty or fills up.");
    if (ImGui::BeginTable("ft", 2, ImGuiTableFlags_SizingFixedFit)) {
        for (int i = 0; i < 13; ++i) { ImGui::PushID(i); ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextColored(c.f[i] > 0 ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : cDim, "%s", kFluids[i]); ImGui::TableNextColumn(); float l = c.f[i] * 10; ImGui::SetNextItemWidth(fs * 9); if (ImGui::DragFloat("##l", &l, std::max(0.05f, b.cap / 400), 0, 1e7f, "%.2f l", ImGuiSliderFlags_NoRoundToFormat | ImGuiSliderFlags_AlwaysClamp)) { c.f[i] = l / 10; put(); } ImGui::PopID(); }
        ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("temperature"); ImGui::TableNextColumn(); ImGui::SetNextItemWidth(fs * 9); if (ImGui::DragFloat("##t", &c.temp, 0.5f, -273, 5000, "%.1f °C", ImGuiSliderFlags_AlwaysClamp)) put();
        ImGui::EndTable();
    }
    ImGui::EndDisabled(); ImGui::EndPopup();
}
// A shaft takes its speed from everything on it, so all of its ports get the new speed too.
static void ShaftEdit(const Vehicle& v, const TorqueNet& t, int i) {
    ImGui::BeginDisabled(!CanEdit()); const u64 net = t.ports[0].slot + NL::S_NET, veh = v.bodies[0].addr; const std::string what = Fmt("Shaft %d RPS", i + 1);
    MemEdit* h = MemHeld(t.addr + NL::T_SPEED); bool keep = h != nullptr; float x = t.rps; if (h) memcpy(&x, h->now.data(), 4);
    auto put = [&](bool hold) { for (auto& p : t.ports) MemSetT(p.slot + NL::TS_SPEED, MT_F32, x, what + ", port", p.slot, 0, hold, veh); MemSetT(t.addr + NL::T_SPEED, MT_F32, x, what, 0, net, hold, veh); };
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() - 4); if (ImGui::DragFloat("##r", &x, 0.2f, 0, 0, "%.2f")) put(keep);
    Tip("Spins the shaft to this speed. What is on it then speeds it up or slows it down again, unless you keep it.");
    ImGui::SameLine(0, 4); if (ImGui::Checkbox("##keep", &keep)) { if (keep) put(true); else { for (auto& p : t.ports) if (auto* e = MemHeld(p.slot + NL::TS_SPEED)) e->hold = false; if (auto* e = MemHeld(t.addr + NL::T_SPEED)) e->hold = false; } } Tip("Keeps the shaft at this speed.");
    ImGui::EndDisabled();
}
static void EnginesView(const Vehicle& v) {
    auto l = Engines(v); if (l.empty()) return;
    ImGui::Spacing(); if (!ImGui::CollapsingHeader(Fmt("Modular engines (%d)###me", (int)l.size()).c_str(), ImGuiTreeNodeFlags_DefaultOpen)) return;
    const float fs = ImGui::GetFontSize(); const u64 veh = v.bodies[0].addr; int n = 0;
    for (auto& g : l) {
        ImGui::PushID((void*)(intptr_t)g.shaft); ++n; const u64 owner = v.comps[g.comps[0]].addr;
        const double loss = 0.01 * std::max(0.f, g.weight - g.freeW) * g.rps;
        ImGui::AlignTextToFramePadding(); ImGui::TextColored(cAccent, "Engine %d", n); ImGui::SameLine();
        ImGui::TextColored(cDim, "%d cylinder%s, inertia %.1f%s", (int)g.cyl.size(), g.cyl.size() == 1 ? "" : "s", g.weight, g.freeW > 0 ? Fmt(", %.0f of it flywheel", g.freeW).c_str() : "");
        if (ImGui::BeginTable("eg", 6, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg)) {
            for (auto* c : {"RPS", "Push now", "Most at this RPS", "Loss", "Net", "Temperature"}) ImGui::TableSetupColumn(c); ImGui::TableHeadersRow(); ImGui::TableNextRow();
            ImGui::TableNextColumn(); if (ME.on) { ImGui::BeginDisabled(!CanEdit()); float x = g.rps; ImGui::SetNextItemWidth(fs * 5); if (ImGui::DragFloat("##r", &x, 0.2f, 0, 0, "%.2f")) MemSetT(g.shaft + EL::S_RPS, MT_F32, x, Fmt("engine %d RPS", n), owner, 0, MemHeld(g.shaft + EL::S_RPS) != nullptr, veh); ImGui::SameLine(); MemKeep(g.shaft + EL::S_RPS, MT_F32, 4, Fmt("engine %d RPS", n), owner, 0, veh); ImGui::EndDisabled(); } else ImGui::Text("%.2f", g.rps);
            ImGui::TableNextColumn(); ImGui::TextColored(g.push > 0.001 ? cGood : cDim, "%.2f", g.push); Tip("Inertia times the RPS it gains in one tick. Compare it with the numbers of the shafts above.");
            ImGui::TableNextColumn(); ImGui::Text("%.2f", g.most); Tip("With full fuel, the best mixture and an open exhaust.");
            ImGui::TableNextColumn(); ImGui::TextColored(cWarn, "%.2f", loss); Tip("The engine's own friction: 1%% of its speed every tick, except for the flywheel.");
            ImGui::TableNextColumn(); ImGui::Text("%+.2f", g.push - loss); Tip("What is left to speed it up or to drive the clutch: %+.2f RPS a second without a load.", g.weight > 0 ? (g.push - loss) / g.weight * 60 : 0);
            ImGui::TableNextColumn(); if (ME.on && g.lines) { ImGui::BeginDisabled(!CanEdit()); float x = g.temp; ImGui::PushID("t"); ImGui::SetNextItemWidth(fs * 5); if (ImGui::DragFloat("##t", &x, 0.2f, -100, 2000, "%.1f °C")) MemSetT(g.lines + EL::L_TEMP, MT_F32, x, Fmt("engine %d temperature", n), owner, 0, MemHeld(g.lines + EL::L_TEMP) != nullptr, veh); ImGui::SameLine(); MemKeep(g.lines + EL::L_TEMP, MT_F32, 4, Fmt("engine %d temperature", n), owner, 0, veh); ImGui::PopID(); ImGui::EndDisabled(); } else ImGui::TextColored(g.temp > 115 ? cBad : g.temp > 100 ? cWarn : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%.1f °C", g.temp); Tip("Takes damage above 115 °C.");
            ImGui::EndTable();
        }
        if (!g.cyl.empty()) {
            float mix = 0, afr = 0, breath = 0; int fed = 0; for (auto& c : g.cyl) { breath += c.breath; if (c.afr > 0) { ++fed; mix += c.mix; afr += c.afr; } } if (fed) { mix /= fed; afr /= fed; } breath /= g.cyl.size();  // those without fuel have no mixture
            const double best = EngineBest(g.temp); std::string why;
            if (g.rps < 2) why = "Not burning: below 2 RPS, it needs the starter"; else if (g.fuel <= 0.001f) why = "No fuel: the fuel throttle is at 0"; else if (g.rps > 58 && fed < (int)g.cyl.size()) why = "At its limit: fuel is cut above 60 RPS"; else if (afr <= 0) why = "No air reaches the cylinders"; else if (mix <= 0) why = "Not burning: far too much air"; else if (mix >= 1) why = "Not burning: far too much fuel"; else if (fabs(afr - best) > 0.8) why = afr > best ? "Runs lean: less air or more fuel gives more push" : "Runs rich: more air or less fuel gives more push";
            ImGui::TextColored(cDim, "Fuel throttle %.0f%%, air throttle %.0f%%, air to fuel %.1f (best %.1f), exhaust %.0f%% open", g.fuel * 100, g.air * 100, afr, best, breath * 100);
            if (!why.empty()) ImGui::TextColored(cWarn, "%s", why.c_str());
        }
        if (ImGui::TreeNode("Parts")) {
            for (int c : g.comps) { auto& k = v.comps[c]; ImGui::PushID(c); const u64 d = S.proc->ptr(k.addr + EL::DEF); if (Link(k.title(), 0)) SelectComp(v, c, true); BlockInputs(v, c); ImGui::SameLine(); ImGui::TextColored(cDim, "inertia %.4g", S.proc->rd<float>(d + EL::D_WEIGHT)); ImGui::PopID(); }
            ImGui::TreePop();
        }
        ImGui::PopID(); ImGui::Spacing();
    }
    if (ImGui::TreeNode("How much force modular engines give")) { EngineTable(); ImGui::TreePop(); }
}

static void TabFluids(const Vehicle& v) {
    auto* n = NeedNets(v); if (!n) return;
    float pipe = 0, tank = 0, room = 0;
    for (auto& f : n->fluid) pipe += f.box.total; for (auto& t : n->tanks) tank += t.box.total; for (auto& r : n->rooms) room += r.box.total;
    NetBar(); NetFilter("Block, port or fluid");
    ImGui::SameLine(); ImGui::AlignTextToFramePadding();
    ImGui::TextColored(cDim, "%s in %d pipe runs, %s in tanks, %s in rooms", Litres(pipe).c_str(), (int)n->fluid.size(), Litres(tank).c_str(), Litres(room).c_str());
    ImGui::BeginChild("fl");
    if (ImGui::CollapsingHeader("Pipe runs", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (n->fluid.empty()) ImGui::TextColored(cDim, "No pipes with a port at both ends.");
        else if (ImGui::BeginTable("pr", 5, kNetTable)) {
            Cols({{"Run, connected port", 3.1f}, {"Contents", 2.8f}, {"Filled", 1.5f}, {"Pressure", 1.f}, {"Flow", 1.4f}});
            int i = 0;
            for (auto& f : n->fluid) {
                ++i;
                if (!NetMatch(v, f, f.box.text(13))) continue;
                bool open = NetRow(Fmt("Run %d", i), f.box.addr, f.ports.empty() ? 0 : f.ports[0].slot, "contents in litres", f.box.addr + NL::C_TOTAL, 10);
                Tip("Every run holds %s, no matter how many pipes it has.\nTemperature %.1f °C. Right-click to plot it.", Litres(f.box.cap).c_str(), f.box.temp);
                ImGui::TableNextColumn(); ImGui::TextUnformatted(f.box.text().c_str()); if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", f.box.text(13).c_str());
                { ImGui::PushID((void*)(intptr_t)f.box.addr); FluidEdit(v, f.box, Fmt("Run %d", i), 0, f.ports.empty() ? 0 : f.ports[0].slot + NL::S_NET); ImGui::PopID(); }
                ImGui::TableNextColumn(); Bar(f.box.fill(), kFluidBar, Fmt("%.1f of %.0f l", f.box.total, f.box.cap));
                ImGui::TableNextColumn(); ImGui::Text("%.1f atm", f.box.pressure());
                ImGui::TableNextColumn();
                if (open) for (auto& p : f.ports) {
                    PortCell(v, p);
                    ImGui::TableSetColumnIndex(4); float q = p.a * 60;
                    if (fabsf(q) < 0.05f) ImGui::TextColored(cDim, "still"); else ImGui::TextColored(q > 0 ? cGood : cWarn, q > 0 ? "takes %.1f l/s" : "gives %.1f l/s", fabsf(q));
                }
            }
            ImGui::EndTable();
        }
    }
    auto boxes = [&](const char* id, auto& list, auto name) {
        if (!ImGui::BeginTable(id, 5, kNetTable)) return;
        Cols({{"Where", 3.1f}, {"Contents", 2.8f}, {"Filled", 1.5f}, {"Pressure", 1.f}, {"Temperature", 1.4f}});
        int k = 0;
        for (auto& t : list) {
            ImGui::PushID(++k);
            std::string nm = name(t, k);
            if (Match(nm + " " + t.box.text(13), NU.find)) {
                ImGui::TableNextRow(); ImGui::TableNextColumn();
                if (Link(nm, 0)) { int c = [&](auto& q) { if constexpr (std::is_same_v<std::decay_t<decltype(q)>, Tank>) return q.comp; else return q.comps.empty() ? -1 : q.comps[0]; }(t); if (c >= 0) SelectComp(v, c, true); }
                if (ImGui::BeginPopupContextItem("m")) { if (ImGui::MenuItem("Open in memory")) OpenMemory(t.box.addr); ImGui::EndPopup(); }
                ImGui::TableNextColumn(); ImGui::TextUnformatted(t.box.text().c_str()); if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", t.box.text(13).c_str());
                { u64 own = 0; if constexpr (std::is_same_v<std::decay_t<decltype(t)>, Tank>) { if (t.comp >= 0) own = v.comps[t.comp].addr; } FluidEdit(v, t.box, nm.substr(0, nm.find('\n')), own, 0); }
                ImGui::TableNextColumn(); Bar(t.box.fill(), kFluidBar, Fmt(t.box.cap < 100 ? "%.1f of %.0f l" : "%.0f of %.0f l", t.box.total, t.box.cap)); if (ImGui::IsItemHovered()) ImGui::SetTooltip("%.2f %%", t.box.fill() * 100);
                ImGui::TableNextColumn(); ImGui::Text("%.1f atm", t.box.pressure());
                ImGui::TableNextColumn(); ImGui::Text("%.1f °C", t.box.temp);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    };
    ImGui::Spacing();
    if (!n->tanks.empty() && ImGui::CollapsingHeader(Fmt("Tanks and blocks that hold fluid (%d)###tk", (int)n->tanks.size()).c_str(), ImGuiTreeNodeFlags_DefaultOpen))
        boxes("tt", n->tanks, [&](const Tank& t, int) { auto& c = v.comps[t.comp]; return c.title() + Fmt("  %d, %d, %d", c.pos.x, c.pos.y, c.pos.z); });
    ImGui::Spacing();
    if (!n->rooms.empty() && ImGui::CollapsingHeader(Fmt("Rooms and custom tanks (%d)###rm", (int)n->rooms.size()).c_str(), ImGuiTreeNodeFlags_DefaultOpen))
        boxes("rt", n->rooms, [&](const Room& r, int k) { std::string s = Fmt("Room %d  at %d, %d, %d", k, (r.lo.x + r.hi.x) / 2, (r.lo.y + r.hi.y) / 2, (r.lo.z + r.hi.z) / 2); for (int c : r.comps) s += "\n" + v.comps[c].title(); return s; });
    Loose(v, n->loose[0], "Fluid ports connected to nothing", "These ports lead nowhere: no pipe, or a pipe without another port at its end. Nothing flows through them.");
    ImGui::EndChild();
}

static void TabElectric(const Vehicle& v) {
    auto* n = NeedNets(v); if (!n) return;
    W.wantWorld = true;  // for the infinite batteries setting
    NetBar();
    if (NU.veh != v.addr) { NU.stored.clear(); NU.veh = v.addr; }
    NetFilter("Block or port");
    ImGui::SameLine(); ImGui::AlignTextToFramePadding();
    bool endless = gWorld && gWorld->setting(0x33);
    ImGui::TextColored(endless ? cWarn : cDim, endless ? "Infinite batteries is on in the game settings: everything has full power" : "%d circuits", n->circuits);
    ImGui::BeginChild("el");
    const double now = ImGui::GetTime();
    for (int c = 0; c < n->circuits; ++c) {
        std::vector<const ElecNet*> nets; bool show = false;
        double have = 0, cap = 0; float seen = 0; u64 key = 0; int stores = 0;
        for (auto& e : n->electric) if (e.circuit == c) {
            nets.push_back(&e); show |= NetMatch(v, e);
            for (auto& p : e.ports) { seen = std::max(seen, p.a); if (p.stores && p.c > 1) { have += p.b * p.c; cap += p.c; ++stores; if (!key) key = p.slot; } }
        }
        if (!show) continue;
        double rate = 0; bool known = false;
        if (key) {
            auto& h = NU.stored[key];
            if (!W.paused && (h.empty() || now - h.back().first > 0.2)) h.push_back({now, (float)have});
            while (h.size() > 2 && now - h.front().first > 8) h.pop_front();
            if (h.size() > 2 && h.back().first - h.front().first > 2) { known = true; rate = (h.back().second - h.front().second) / (h.back().first - h.front().first); }
        }
        ImGui::PushID(c);
        std::string head = Fmt("Circuit %d", c + 1);
        if (stores) head += Fmt("   %.1f%% charged", have / cap * 100); else head += seen > 0 ? Fmt("   %.1f%% power, no battery", seen * 100) : "   no power";
        ImGui::Spacing();
        bool open = ImGui::CollapsingHeader((head + "###c").c_str(), ImGuiTreeNodeFlags_DefaultOpen);
        if (ImGui::BeginPopupContextItem("cm")) { if (key && ImGui::MenuItem("Plot its power in percent")) WatchRaw(Fmt("Circuit %d power %%", c + 1), key, key + NL::ES_SEEN, 100); if (ImGui::MenuItem("Open in memory")) OpenMemory(nets[0]->addr); ImGui::EndPopup(); }
        if (open) {
            if (stores) {
                std::string t = Fmt("%d batter%s, %.0f of %.0f units", stores, stores == 1 ? "y" : "ies", have, cap);
                double mag = fabs(rate) / cap * 6000;  // percent per minute
                if (known) t += mag < 0.005 ? ", steady" : rate < 0 ? Fmt(", draining %.2f%% a minute, empty in %s", mag, have / -rate > 5940 ? Fmt("%.1f h", have / -rate / 3600).c_str() : Fmt("%.0f min", have / -rate / 60).c_str()) : Fmt(", charging %.2f%% a minute", mag);
                ImGui::TextColored(known && rate < 0 && have / -rate < 600 ? cWarn : cDim, "%s", t.c_str());
                Tip("Measured over the last seconds.");
                if (ME.on) { ImGui::BeginDisabled(!CanEdit()); for (float x : {1.f, 0.f}) { ImGui::SameLine(); if (ImGui::SmallButton(x > 0 ? "Charge all" : "Drain all")) for (auto* e : nets) for (auto& p : e->ports) if (p.stores && p.c > 1) MemSetT(p.slot + NL::ES_CHARGE, MT_F32, x, PortName(v, p) + " charge", p.slot, 0, false, v.bodies[0].addr); } ImGui::EndDisabled(); }
            } else if (seen <= 0) ImGui::TextColored(cWarn, "Nothing feeds this circuit.");
            if (nets.size() > 1) ImGui::TextColored(cDim, "%d separate wirings joined by closed relays or breakers", (int)nets.size());
            if (ImGui::BeginTable("et", 4, kNetTable)) {
                Cols({{"Port", 3.5f}, {"Role", 1.6f}, {"Charge", 1.5f}, {"Power it gets", 1.2f}});
                for (auto* e : nets) for (auto& p : e->ports) {
                    PortCell(v, p);
                    ImGui::TableNextColumn(); bool bat = p.stores && p.c > 1;
                    if (p.link >= 0) ImGui::TextColored(cAccent, "Joined, closed"); else ImGui::TextUnformatted(bat ? "Battery" : !p.stores ? "Uses power" : Has(PortName(v, p), "Electric In") ? "Takes power on" : "Source");
                    ImGui::TableNextColumn(); if (bat && ME.on && p.ix >= 0) { ImGui::PushID(p.ix); ImGui::BeginDisabled(!CanEdit()); const std::string what = PortName(v, p) + " charge"; const u64 a = p.slot + NL::ES_CHARGE; float x = p.b * 100; ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() - 4); if (ImGui::SliderFloat("##c", &x, 0, 100, "%.1f %%")) MemSetT(a, MT_F32, x / 100, what, p.slot, 0, MemHeld(a) != nullptr, v.bodies[0].addr); ImGui::SameLine(0, 4); MemKeep(a, MT_F32, 4, what, p.slot, 0, v.bodies[0].addr); ImGui::EndDisabled(); ImGui::PopID(); } else if (bat) Bar(p.b, p.b < .2f ? IM_COL32(160, 62, 52, 255) : IM_COL32(128, 104, 24, 255), Fmt("%.1f%% of %.0f", p.b * 100, p.c));
                    ImGui::TableNextColumn(); ImGui::TextColored(p.a <= 0 ? cBad : p.a < .3f ? cWarn : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%.1f%%", p.a * 100);
                }
                ImGui::EndTable();
            }
        }
        ImGui::PopID();
    }
    if (n->electric.empty()) ImGui::TextColored(cDim, "No electric wires on this vehicle.");
    Loose(v, n->loose[2], "Electric ports without a wire", "These blocks have no electric connection and get no power.");
    ImGui::EndChild();
}

static void TabTorque(const Vehicle& v) {
    auto* n = NeedNets(v); if (!n) return;
    std::unordered_map<int, int> where; for (int i = 0; i < (int)n->torque.size(); ++i) for (auto& p : n->torque[i].ports) if (p.ix >= 0) where[p.ix] = i;
    NetBar(); NetFilter("Block or port");
    ImGui::SameLine(); ImGui::AlignTextToFramePadding(); ImGui::TextColored(cDim, "%d shafts", (int)n->torque.size());
    Tip("A shaft is everything that turns together: the ports joined by pipes. Clutches and gearboxes sit between two shafts.");
    ImGui::BeginChild("tq");
    if (n->torque.empty()) ImGui::TextColored(cDim, "No power pipes with a port at both ends.");
    else if (ImGui::BeginTable("tt", 4, kNetTable)) {
        Cols({{"Shaft, connected port", 2.6f}, {"RPS", .8f}, {"Inertia", .8f}, {"What it does", 3.9f}});
        for (int i = 0; i < (int)n->torque.size(); ++i) {
            auto& t = n->torque[i];
            if (!NetMatch(v, t)) continue;
            bool open = NetRow(Fmt("Shaft %d", i + 1), t.addr, t.ports.empty() ? 0 : t.ports[0].slot, "RPS", t.addr + NL::T_SPEED, 1);
            Tip("Right-click to plot it.");
            ImGui::TableNextColumn();
            if (ME.on && !t.ports.empty()) { ImGui::PushID((void*)(intptr_t)t.addr); ShaftEdit(v, t, i); ImGui::PopID(); }
            else ImGui::TextColored(fabsf(t.rps) > .01f ? cGood : cDim, "%.2f", t.rps);
            ImGui::TableNextColumn(); ImGui::Text("%.2f", t.inertia); Tip("How hard it is to change its speed. Every shaft starts at 1, and the blocks on it and behind a closed clutch add to it.");
            ImGui::TableNextColumn();
            if (open) for (auto& p : t.ports) {
                PortCell(v, p);
                ImGui::TableSetColumnIndex(2); if (p.a != 0) ImGui::Text("%.2f", p.a); else ImGui::TextColored(cDim, "-");
                ImGui::TableSetColumnIndex(3);
                if (p.link >= 0) {
                    auto it = where.find(p.link); std::string to = it == where.end() ? "a shaft that is not connected" : Fmt("shaft %d at %.2f RPS", it->second + 1, n->torque[it->second].rps);
                    std::string how = p.c <= .001f ? "Open, separate from " : Fmt("%.1f%% engaged with ", p.c * 100);
                    if (fabsf(p.d - 1) > .001f && p.d != 0) to += Fmt(", ratio %.3g", p.d);
                    ImGui::TextColored(p.c <= .001f ? cDim : cAccent, "%s", (how + to).c_str());
                } else if (fabsf(p.b) < .0005f) ImGui::TextColored(cDim, p.a == 0 ? "Only measures or passes on" : "Turns along");
                else ImGui::TextColored(p.b > 0 ? cGood : cWarn, "%s, %.3f", p.b > 0 ? "Drives it" : "Slows it", fabsf(p.b));
                if (p.link < 0) Tip("Push per tick: its inertia times the speed it tries to add. Compare the numbers with each other, the game has no unit for them.");
            }
        }
        ImGui::EndTable();
    }
    EnginesView(v);
    Loose(v, n->loose[1], "Power ports connected to nothing", "No pipe, or a pipe without another power port at its end.");
    ImGui::EndChild();
}
