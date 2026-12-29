// The vehicle editor: overview along the top, the vehicle in 3D in the middle, everything about it in tabs on the right and the
// properties of the selected block below them. Included by main.cpp.
#pragma once

static struct { int tab = TAB_NODES; bool select = true, big = false; double pulse = 0; } ED;
struct EditorTab { int id; const char* name; };
static const EditorTab kEditorTabs[] = {{TAB_NODES, "Logic"}, {TAB_MC, "Microcontrollers"}, {TAB_FLUIDS, "Fluids"}, {TAB_ELECTRIC, "Electric"}, {TAB_TORQUE, "Torque"}, {TAB_PROBLEMS, "Problems"}, {TAB_COMPS, "Blocks"}};
static bool InEditor(int id) { if (id == TAB_OVERVIEW || id == TAB_MAP) return true; for (auto& t : kEditorTabs) if (t.id == id) return true; return false; }
static void EditorGoto(int id) {   // the pages of older versions are parts of the editor now
    if (id == TAB_MAP) ED.big = false; else if (id == TAB_OVERVIEW) PF.top = true; else { ED.tab = id; ED.select = true; PF.right = true; }
}
// A bar to drag between two parts. at: size of the part, in hundredths of the text height.
static void Splitter(const char* id, bool upright, int& size, int sign, int lo, int hi) {
    const float fs = ImGui::GetFontSize(), t = fs * .4f; ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0)); static float from = 0;
    ImGui::InvisibleButton(id, upright ? ImVec2(t, std::max(1.f, ImGui::GetContentRegionAvail().y)) : ImVec2(std::max(1.f, ImGui::GetContentRegionAvail().x), t)); ImGui::PopStyleVar();
    const bool on = ImGui::IsItemActive(), h = ImGui::IsItemHovered(); if (h || on) ImGui::SetMouseCursor(upright ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
    if (ImGui::IsItemActivated()) from = (float)size; if (on) { const ImVec2 d = ImGui::GetMouseDragDelta(0, 0); size = std::max(lo, std::min(hi, int(from + sign * (upright ? d.x : d.y) / fs * 100))); } if (ImGui::IsItemDeactivated()) SavePrefs();
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(); const ImU32 c = ImGui::GetColorU32(on ? ImGuiCol_SeparatorActive : h ? ImGuiCol_SeparatorHovered : ImGuiCol_Border);
    if (upright) ImGui::GetWindowDrawList()->AddLine(ImVec2((a.x + b.x) / 2, a.y), ImVec2((a.x + b.x) / 2, b.y), c, on || h ? 2.f : 1.f); else ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x, (a.y + b.y) / 2), ImVec2(b.x, (a.y + b.y) / 2), c, on || h ? 2.f : 1.f);
}
static void OverviewStrip(const Vehicle* v) {
    const float fs = ImGui::GetFontSize(); gPageNow = TAB_OVERVIEW;
    ImGui::BeginChild("ovl", ImVec2(std::max(fs * 16, ImGui::GetContentRegionAvail().x * .22f), 0)); WorldVehicles(); ImGui::EndChild(); ImGui::SameLine();
    ImGui::BeginChild("ovr"); if (v) VehicleOverview(*v); else ImGui::TextColored(cDim, "%s", gWorld && !gWorld->vehs.empty() ? "Click a loaded vehicle to open it." : S.status.c_str()); ImGui::EndChild();
}
static void EditorPanel(const Vehicle& v) {
    const float fs = ImGui::GetFontSize(); int bad = 0; for (auto& q : S.problems) bad += q.severity == 2; int c = -1; for (int i = 0; S.selComp && i < (int)v.comps.size(); ++i) if (v.comps[i].addr == S.selComp) c = i;
    const bool props = PF.inspector && c >= 0; const float all = ImGui::GetContentRegionAvail().y, low = props ? std::max(fs * 8, std::min(all - fs * 10, PF.props * fs / 100)) : 0;
    ImGui::BeginChild("tabs", ImVec2(0, all - low - (props ? fs * .4f : 0)));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(fs * .3f, ImGui::GetStyle().FramePadding.y));
    const bool bar = ImGui::BeginTabBar("right", ImGuiTabBarFlags_FittingPolicyResizeDown | ImGuiTabBarFlags_NoCloseWithMiddleMouseButton); ImGui::PopStyleVar();
    if (bar) {
        const int want = ED.select ? ED.tab : -1; ED.select = false;
        for (auto& t : kEditorTabs) {
            const std::string name = t.id == TAB_PROBLEMS && bad ? Fmt("Problems (%d)###%d", bad, t.id) : Fmt("%s###%d", t.name, t.id);
            if (!ImGui::BeginTabItem(name.c_str(), nullptr, want == t.id ? ImGuiTabItemFlags_SetSelected : 0)) continue;
            if (want < 0 || want == t.id) ED.tab = t.id; gPageNow = t.id; ImGui::BeginChild(t.name); EditScope copy(ED_COPY);
            switch (t.id) { case TAB_NODES: TabNodes(v); break; case TAB_MC: TabMc(v); break; case TAB_FLUIDS: TabFluids(v); break; case TAB_ELECTRIC: TabElectric(v); break; case TAB_TORQUE: TabTorque(v); break; case TAB_PROBLEMS: TabProblems(v); break; case TAB_COMPS: TabComps(v); break; }
            ImGui::EndChild(); ImGui::EndTabItem();
        }
        if (ImGui::TabItemButton(ED.big ? ">>" : "<<", ImGuiTabItemFlags_Trailing | ImGuiTabItemFlags_NoTooltip)) ED.big = !ED.big; Tip("%s", ED.big ? "Back to the 3D view with this panel at its side." : "Gives this panel the room of the 3D view, for wide tables and scripts.");
        ImGui::EndTabBar();
    }
    ImGui::EndChild();
    if (props) {
        int size = PF.props; Splitter("sp", false, PF.props, -1, 800, 6000); (void)size; gPageNow = TAB_COMPS;
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.075f, 0.084f, 0.098f, 1)); ImGui::BeginChild("props", ImVec2(0, 0), ImGuiChildFlags_Borders); ImGui::PopStyleColor(); EditScope copy(ED_COPY); Inspector(v); ImGui::EndChild();
    }
}
static void VehicleEditor(const std::shared_ptr<const Vehicle>& v) {
    const float fs = ImGui::GetFontSize(); if (BU.show && BU.open) { gPageNow = TAB_MAP; BuildTab(); return; }
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, fs * .1f));
    if (PF.top) { const float h = std::max(fs * 6, std::min(ImGui::GetContentRegionAvail().y - fs * 14, PF.topH * fs / 100)); ImGui::PopStyleVar(); ImGui::BeginChild("top", ImVec2(0, h)); OverviewStrip(v.get()); ImGui::EndChild(); ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, fs * .1f)); Splitter("st", false, PF.topH, 1, 600, 5000); }
    ImGui::PopStyleVar();
    if (!v) { ImGui::Dummy(ImVec2(0, fs)); ImGui::PushTextWrapPos(fs * 40); ImGui::TextColored(cDim, "%s", S.snap && S.snap->vehicles.empty() ? W.direct ? S.snap->empty ? "The world has vehicles, but none close enough to be loaded." : "No active vehicles. Spawn one and it will show up here." : "No active vehicles. Spawn one, stay near it, then press Search memory." : S.status.c_str()); ImGui::PopTextWrapPos(); return; }
    const ImVec2 room = ImGui::GetContentRegionAvail(); const float side = PF.right ? std::max(fs * 16, std::min(room.x - fs * 18, PF.sideW * fs / 100)) : 0; const bool big = ED.big && PF.right;
    if (!big) { gPageNow = TAB_MAP; ImGui::BeginChild("view", ImVec2(PF.right ? room.x - side - fs * .4f : 0, 0), 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse); TabMap(*v); ImGui::EndChild(); }
    if (PF.right) {
        if (!big) { ImGui::SameLine(0, 0); Splitter("sr", true, PF.sideW, -1, 1600, 9000); ImGui::SameLine(0, 0); }
        ImGui::BeginChild("panel", ImVec2(0, 0), 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse); EditorPanel(*v); ImGui::EndChild();
    }
}
// What the editor needs from the reader this frame. The fluids weigh in on the float check, a look at them every other second is enough.
static bool EditorNets() { return (ED.tab >= TAB_FLUIDS && ED.tab <= TAB_TORQUE && PF.right) || (S.map3d && !ED.big && (PU.on || (S.mapFlight && MU.bodies))) || (FL.on && fmod(ImGui::GetTime(), 2.0) < .3); }
