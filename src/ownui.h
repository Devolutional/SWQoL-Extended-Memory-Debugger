// Whose vehicle is whose. Included by worldui.h.
#pragma once

// From what the game itself stores: spawned at a workbench, crewed by NPCs, fixed to the map, belongs to an addon.
static int GroupOf(const World& w, const Ref& y, const WVeh& v) {
    if (y.owns(v.id)) return OWN_YOU;
    if (v.crewAi > 0) return OWN_NPC;
    if (v.bench) return OWN_PLAYER;
    if (v.isStatic) return OWN_BASE;
    if (!v.mission.empty()) return OWN_ADDON;
    return OWN_OTHER;
}
static std::string AddonName(std::string p) {
    for (char& c : p) if (c == '\\') c = '/';
    while (!p.empty() && p.back() == '/') p.pop_back();
    size_t s = p.rfind('/'); return s == std::string::npos ? p : p.substr(s + 1);
}
static std::string OwnerText(const World& w, const WVeh& v, int group) {
    std::string a; for (auto& q : v.authors) if (!q.second.empty() && a.find(q.second) == std::string::npos) a += (a.empty() ? "" : ", ") + q.second;
    std::string crew = v.crewAi ? Fmt("%d NPC%s aboard", v.crewAi, v.crewAi == 1 ? "" : "s") : "", in = v.crewPlayers ? "player aboard" : "";
    std::string m = v.mission.empty() ? "" : "addon " + AddonName(v.mission);
    std::string r; auto add = [&](const std::string& s) { if (!s.empty()) r += (r.empty() ? "" : ", ") + s; };
    if (group == OWN_YOU || group == OWN_PLAYER) add(a.empty() ? "spawned at a workbench" : "by " + a); else if (group == OWN_BASE) add("fixed to the map");
    add(crew); add(in); add(m);
    return r.empty() ? "spawned by a script" : r;
}
static VehOwner OwnerOf(int id) {
    VehOwner o; W.wantWorld = true;
    if (!gWorld || id < 0) return o;
    static const World* of = nullptr; static double at = -1; static Ref y;   // once per frame is enough
    if (of != gWorld.get() || at != ImGui::GetTime()) { of = gWorld.get(); at = ImGui::GetTime(); y = You(*gWorld); }
    if (auto* v = gWorld->veh(id)) { o.group = GroupOf(*gWorld, y, *v); o.who = OwnerText(*gWorld, *v, o.group); }
    return o;
}

// Every vehicle of the world, loaded or not, on the left of the Overview.
static struct { char find[64] = ""; bool loaded = false; int sort = 0; } OV;
static void WorldVehicles() {
    if (!NeedWorld()) return;
    const World& w = *gWorld; const Ref y = You(w); const float fs = ImGui::GetFontSize();
    ImGui::SetNextItemWidth(-fs * 6.2f); ImGui::InputTextWithHint("##of", "Find a vehicle, owner or ID", OV.find, sizeof OV.find);
    ImGui::SameLine(); ImGui::SetNextItemWidth(-1); static const char* by[] = {"Nearest", "Name", "ID"}; if (ImGui::BeginCombo("##os", by[OV.sort])) { for (int i = 0; i < 3; ++i) if (ImGui::Selectable(by[i], OV.sort == i)) OV.sort = i; ImGui::EndCombo(); } Tip("Order inside each group.");
    std::vector<const WVeh*> l[OWN_COUNT]; int total = 0;
    for (auto& v : w.vehs) {
        if (OV.loaded && !v.loaded) continue;
        const int g = GroupOf(w, y, v);
        if (!Match(v.title() + " " + OwnerText(w, v, g) + " " + v.tags + " " + kOwnNames[g], OV.find)) continue;
        l[g].push_back(&v); ++total;
    }
    ImGui::Checkbox("Loaded only", &OV.loaded); Tip("Only vehicles close enough to a player to be simulated. The others are just stored, so their blocks can't be shown.");
    ImGui::SameLine(); ImGui::TextColored(cDim, "%d of %d", total, (int)w.vehs.size());
    ImGui::BeginChild("wv");
    for (int g = 0; g < OWN_COUNT; ++g) {
        if (l[g].empty()) continue;
        std::sort(l[g].begin(), l[g].end(), [&](const WVeh* a, const WVeh* b) { if (OV.sort == 1) { int c = _stricmp(a->title().c_str(), b->title().c_str()); if (c) return c < 0; } else if (OV.sort == 0 && y.ok) { double p = Dist(a->pos, y.pos), q = Dist(b->pos, y.pos); if (p != q) return p < q; } return a->id < b->id; });
        ImGui::PushStyleColor(ImGuiCol_Text, kOwnColors[g]);
        const bool open = ImGui::CollapsingHeader(Fmt("%s (%d)###g%d", kOwnNames[g], (int)l[g].size(), g).c_str(), g <= OWN_NPC || total < 40 ? ImGuiTreeNodeFlags_DefaultOpen : 0);
        ImGui::PopStyleColor(); Tip("%s", kOwnTips[g]);
        if (!open) continue;
        ImGuiListClipper cl; cl.Begin((int)l[g].size(), ImGui::GetTextLineHeight() * 2 + fs * 0.35f + ImGui::GetStyle().ItemSpacing.y);
        while (cl.Step()) for (int i = cl.DisplayStart; i < cl.DisplayEnd; ++i) {
            const WVeh& v = *l[g][i]; ImGui::PushID(v.id);
            const bool sel = S.live.veh && S.live.veh->id == v.id; const float lh = ImGui::GetTextLineHeight(), width = ImGui::GetContentRegionAvail().x; const ImVec2 p = ImGui::GetCursorScreenPos();
            if (ImGui::Selectable("##v", sel, 0, ImVec2(0, lh * 2 + fs * 0.35f))) Goto(v);
            if (ImGui::BeginPopupContextItem("vm")) {
                if (ImGui::MenuItem("Show on map")) ShowOnMap(SEL_VEH, v.addr, v.pos);
                if (g != OWN_YOU && ImGui::MenuItem("Mark as mine")) { gYou.star.insert(v.id); gYou.notMine.erase(v.id); }
                if (g == OWN_YOU && ImGui::MenuItem("Not mine")) { gYou.notMine.insert(v.id); gYou.star.erase(v.id); }
                SaveMenu(v.id, v.title(), v.loaded);
                if (ImGui::MenuItem("Copy ID")) Copy(std::to_string(v.id));
                if (ImGui::MenuItem("Show in memory")) OpenMemory(v.addr);
                ImGui::EndPopup();
            }
            const std::string who = OwnerText(w, v, g), away = y.ok ? Metres(Dist(v.pos, y.pos)) : ""; const float fw = ImGui::CalcTextSize(away.c_str()).x;
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s\n%s\nGroup %d, team %d%s%s\n%s", v.title().c_str(), who.c_str(), v.group, v.team, v.tags.empty() ? "" : "\nTags: ", v.tags.c_str(), v.loaded ? "Loaded. Click to see its blocks." : "Not loaded: too far from every player.");
            auto* dl = ImGui::GetWindowDrawList(); ImGui::PushClipRect(p, ImVec2(p.x + width - fw - fs * 0.8f, p.y + lh * 2 + fs * 0.35f), true);
            dl->AddText(ImVec2(p.x + fs * 0.4f, p.y + 1), ImGui::GetColorU32(v.loaded ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : cDim), v.title().c_str());
            dl->AddText(ImVec2(p.x + fs * 0.4f, p.y + lh + 2), ImGui::GetColorU32(cDim), who.c_str());
            ImGui::PopClipRect(); dl->AddText(ImVec2(p.x + width - fw - fs * 0.4f, p.y + 1), ImGui::GetColorU32(cDim), away.c_str());
            ImGui::PopID();
        }
    }
    if (!total) ImGui::TextColored(cDim, "%s", w.vehs.empty() ? "No vehicles in this world." : "Nothing matches.");
    ImGui::EndChild();
}
