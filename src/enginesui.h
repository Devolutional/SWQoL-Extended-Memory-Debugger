// Modular engines on the Torque page: what every cylinder pushes with, and why. Included by netsui.h.
// Read out of the game's own engine step (v1.15.33) and checked against a running engine.
#pragma once
namespace EL {
enum : u32 { DEF = 0x58, D_TYPE = 0x2CC0, D_CELLS = 0xB8, D_WEIGHT = 0x874, D_FREE = 0x878, C_SHAFT = 0x630, C_LINES = 0x638, C_AFR = 0x644, C_MIX = 0x648, C_EFF = 0x64C, C_BREATH = 0x650, C_AIR = 0x594, C_FUEL = 0x598,
    S_RPS = 0x124, S_WEIGHT = 0x128, S_FREE = 0x12C, S_TEMP = 0x130, L_FUEL = 0x88, L_AIR = 0x90, L_TEMP = 0xEC, L_MASS = 0xF0 };
}
static const double kEnginePush = 80000 * 4e-6;   // per cell and RPS: fuel burnt per tick times what the game makes of it
// How well a cylinder uses its fuel at this speed: 1 when slow, half at 50 RPS.
static double EngineCurve(double rps) { double x = rps * 0.02; return std::max(0.0, std::min(1.0, 4 * (x + 0.5) / ((x + 1) * (x + 1)) - 1)); }
static double EngineBest(double temp) { double t = std::max(0.0, std::min(1.0, temp / 100)), hi = 16 + 4 * t, lo = 12 - 2 * t; return hi - 0.6 * (hi - lo); }   // the air-fuel ratio with the most push
struct ECyl { int comp; u64 addr; int cells; float afr, mix, eff, breath; };
struct EngineGroup { u64 shaft = 0, lines = 0; float rps = 0, weight = 0, freeW = 0, temp = 0, fuel = 0, air = 0; std::vector<ECyl> cyl; std::vector<int> comps; int cells = 0; double push = 0, most = 0; };
static std::vector<EngineGroup> Engines(const Vehicle& v) {
    std::vector<EngineGroup> r; if (!S.proc) return r; const Proc& P = *S.proc; std::map<u64, int> at;
    for (int i = 0; i < (int)v.comps.size(); ++i) {
        auto& c = v.comps[i]; if (c.cls != "modular_engine") continue;
        const u64 s = P.ptr(c.addr + EL::C_SHAFT); if (!Proc::isPtr(s)) continue;
        auto it = at.find(s);
        if (it == at.end()) { it = at.emplace(s, (int)r.size()).first; EngineGroup g; g.shaft = s; g.rps = P.rd<float>(s + EL::S_RPS); g.weight = P.rd<float>(s + EL::S_WEIGHT); g.freeW = P.rd<float>(s + EL::S_FREE); g.temp = P.rd<float>(s + EL::S_TEMP); if (BadF(g.rps) || BadF(g.weight)) { at.erase(it); continue; } r.push_back(g); }
        auto& g = r[it->second]; g.comps.push_back(i);
        const u64 d = P.ptr(c.addr + EL::DEF), l = P.ptr(c.addr + EL::C_LINES); const int type = P.rd<int>(d + EL::D_TYPE), cells = P.rd<int>(d + EL::D_CELLS);
        if ((type != 1 && type != 22 && type != 27) || cells < 1 || cells > 1000) continue;
        ECyl k{i, c.addr, cells, P.rd<float>(c.addr + EL::C_AFR), P.rd<float>(c.addr + EL::C_MIX), P.rd<float>(c.addr + EL::C_EFF), P.rd<float>(c.addr + EL::C_BREATH)};
        if (Proc::isPtr(l)) { g.lines = l; g.fuel = P.rd<float>(l + EL::L_FUEL); g.air = P.rd<float>(l + EL::L_AIR); g.temp = P.rd<float>(l + EL::L_TEMP); }
        g.cells += cells; g.cyl.push_back(k);
        // fuel really burnt this tick, in the game's units of 10 l
        const double fuel = P.rd<float>(c.addr + EL::C_FUEL) / 10; const bool burns = g.rps >= 2 && k.mix > 0 && k.mix < 1;
        if (burns) g.push += fuel * 80000 * k.eff * k.breath;
        g.most += kEnginePush * cells * g.rps * EngineCurve(g.rps);
    }
    return r;
}
static void EngineTable() {   // what the parts can do at best
    ImGui::PushTextWrapPos(0);
    ImGui::TextColored(cDim, "Push at full fuel, the best mixture and an open exhaust: 0.32 x size x RPS x curve. Size is 1, 27 or 125 blocks, and the curve is 4(x + 0.5) / (x + 1)² - 1 with x = RPS / 50. It is the same unit as \"Drives it\" above: inertia times RPS gained per tick.");
    ImGui::PopTextWrapPos();
    if (ImGui::BeginTable("eb", 7, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
        for (auto* c : {"RPS", "Curve", "Cylinder 1x1", "Piston 3x3", "Piston 5x5", "Fuel, 1x1, l/s", "Loss per inertia"}) ImGui::TableSetupColumn(c); ImGui::TableHeadersRow();
        for (int n : {2, 5, 10, 15, 20, 30, 40, 50, 60}) { const double k = EngineCurve(n), p = kEnginePush * n * k; ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::Text("%d", n); ImGui::TableNextColumn(); ImGui::Text("%.2f", k); ImGui::TableNextColumn(); ImGui::Text("%.2f", p); ImGui::TableNextColumn(); ImGui::Text("%.0f", p * 27); ImGui::TableNextColumn(); ImGui::Text("%.0f", p * 125); ImGui::TableNextColumn(); ImGui::Text("%.4f", 4e-6 * n * 60 * 10); ImGui::TableNextColumn(); ImGui::Text("%.2f", n * 0.01); }
        ImGui::EndTable();
    }
    ImGui::PushTextWrapPos(0);
    ImGui::BulletText("Best at 50 RPS: 8 per 1x1 cylinder, 216 per 3x3 piston, 1000 per 5x5 piston."); 
    ImGui::BulletText("Above 60 RPS the fuel is cut, and below 2 RPS nothing burns, so it needs a starter.");
    ImGui::BulletText("Mixture: about 13.6 parts air to fuel when cold and 14 when hot (100 °C). Push drops with the square of the distance from it.");
    ImGui::BulletText("Every tick the engine loses 1%% of its speed. A flywheel's own inertia is free of that loss.");
    ImGui::BulletText("Inertia starts at 1, and the parts add: crankshaft 0.7, 3x1 8, 3x3 15, 5x5 25; cylinder 0.6, piston 3x3 12, 5x5 15; flywheel 150, 3x3 600, 5x5 2400.");
    ImGui::BulletText("A damaged cylinder pushes half as much, and one with 20 or more damage not at all.");
    ImGui::PopTextWrapPos();
}
