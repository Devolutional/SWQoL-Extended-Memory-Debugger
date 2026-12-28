// Internal state of a block or microcontroller element: what it remembers from tick to tick, live and editable. Included by main.cpp.
#pragma once
struct StateField { std::string name, tip; u32 off = 0; FieldType type = FT_F32; bool named = false, byte = false; };

// Everything in the object that can be changed without breaking it: no pointers, no list sizes, no ports (those have their own controls).
static const std::vector<StateField>& StateFields(u64 obj) {
    static std::map<std::string, std::vector<StateField>> cache; static const void* of = nullptr; static const std::vector<StateField> none;
    if (!S.B) return none;
    if (of != CU.map.get()) { of = CU.map.get(); cache.clear(); }
    const std::string cls = S.B->cls(obj); if (cls.empty()) return none;
    auto it = cache.find(cls); if (it != cache.end()) return it->second;
    auto& l = cache[cls]; std::set<u32> used;
    for (auto& f : kFields) if (cls == f.cls) { StateField q; q.name = f.name; q.off = f.off + (f.type == FT_PROP ? 0x10 : 0); q.type = f.type == FT_PROP ? FT_F32 : f.type; q.named = true; q.tip = "Name from the game's own save code."; l.push_back(q); for (u32 i = 0; i < (f.type == FT_PROP ? 0x14u : f.type == FT_STR ? 0x10u : f.type == FT_BOOL ? 1u : 4u); ++i) used.insert(f.off + i); }
    const int c = ClassAt(obj); if (!ClsOk(c)) return l;
    auto& m = *CU.map; auto all = m.fields(c); std::set<int> ptr; int inside = 0;
    for (auto& f : all) if (f.type == cm::T_PTR || f.type == cm::T_I64) ptr.insert(f.off);
    for (auto& f : all) {
        if (f.type == cm::T_OBJ) { inside = std::max(inside, f.off + (f.obj >= 0 ? std::max<int>(8, m.cls[f.obj].size) : 8)); continue; }
        if (f.off < 8 || f.off < inside || used.count(f.off)) continue;
        if (f.type != cm::T_F32 && f.type != cm::T_I32 && f.type != cm::T_BOOL && f.type != cm::T_I8) continue;
        if (ptr.count(f.off - 4) || ptr.count(f.off - 8) || ptr.count(f.off - 12) || ptr.count(f.off - 16)) { if (f.type == cm::T_I32 && FieldName(c, f.off).empty()) continue; }   // capacity, start and length of a list or text
        StateField q; q.name = FieldName(c, f.off); q.named = !q.name.empty(); q.off = f.off; q.type = f.type == cm::T_F32 ? FT_F32 : f.type == cm::T_I32 ? FT_I32 : FT_BOOL; q.byte = f.type == cm::T_I8;
        if (q.name.find(": ") != std::string::npos || q.name == "id" || q.name.find("on the board") != std::string::npos) continue;   // sizes of lists and texts, and what or where an element is
        if (!q.name.compare(0, 5, "voxel") || !q.name.compare(0, 8, "rotation") || !q.name.compare(0, 4, "body") || !q.name.compare(0, 5, "paint") || !q.name.compare(0, 4, "glow")) continue;   // where it sits and its colors are not state
        if (!q.named) q.name = Fmt("+0x%X", f.off);
        std::string w = UserList(f, cm::A_WRITE, 4), r = UserList(f, cm::A_READ, 4); q.tip = (w.empty() ? "" : "Written by " + w) + (w.empty() || r.empty() ? "" : "\n") + (r.empty() ? "" : "Read by " + r);
        l.push_back(q);
    }
    std::stable_sort(l.begin(), l.end(), [](auto& a, auto& b) { return a.named > b.named; });
    return l;
}
static void StateTable(u64 obj, const std::string& title, float height) {
    if (!S.proc) return;
    auto& l = StateFields(obj); const float fs = ImGui::GetFontSize(); static char find[48] = ""; static bool unnamed = false, moving = false;
    if (l.empty()) { ImGui::TextColored(cDim, "%s", CU.map ? "Nothing to change here." : "Still reading the game's classes..."); return; }
    int named = 0; for (auto& f : l) named += f.named;
    ImGui::PushID("st"); ImGui::SetNextItemWidth(fs * 7); ImGui::InputTextWithHint("##f", "Find", find, sizeof find);
    if ((int)l.size() > named) { ImGui::SameLine(); ImGui::Checkbox(Fmt("Unnamed (%d)###un", (int)l.size() - named).c_str(), &unnamed); Tip("Values found in the game's code, which gives them no name. Turn on Changing to see what each one does while the block works."); }
    ImGui::SameLine(); if (ImGui::GetContentRegionAvail().x < ImGui::GetFontSize() * 6.5f) ImGui::NewLine(); ImGui::Checkbox("Changing", &moving); Tip("Only what changed in the last seconds.");
    if (!ME.on) { MemBar(false); }
    const bool can = MemBlocked().empty(); const u64 veh = S.live.veh ? S.live.veh->bodies[0].addr : 0; const double now = ImGui::GetTime();
    static std::map<std::string, bool> decimal; const std::string cls = S.B ? S.B->cls(obj) : "";   // by hand: read this value as a decimal, or as a whole number
    static std::unordered_map<u64, std::pair<u32, double>> last; static u64 of = 0; if (of != obj) { of = obj; last.clear(); }
    if (ImGui::BeginTable("t", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | (height ? ImGuiTableFlags_ScrollY : 0), ImVec2(0, height))) {
        ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 1); ImGui::TableSetupColumn("Now", ImGuiTableColumnFlags_WidthFixed, fs * 6.5f); ImGui::TableSetupColumn("Keep", ImGuiTableColumnFlags_WidthFixed, fs * 2.5f); ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
        int shown = 0;
        for (auto& f : l) {
            const u64 a = obj + f.off; u32 raw = 0; const int n = f.type == FT_BOOL ? 1 : 4; S.proc->read(a, &raw, n);
            auto it = last.find(a); if (it == last.end()) it = last.emplace(a, std::make_pair(raw, -100.0)).first; if (it->second.first != raw) it->second = {raw, now};
            const double age = now - it->second.second;
            if ((!f.named && !unnamed && !*find) || (moving && age > 3 && !MemHeld(a)) || !Match(f.name + " " + f.tip, find)) continue;
            // the code moves some decimals around as if they were whole numbers, so what is in there decides, or the user
            const std::string dk = cls + Fmt("+%X", f.off); FieldType type = f.type; const bool unsure = f.type == FT_I32 && !f.byte; if (unsure) { auto k = decimal.find(dk); if (k != decimal.end() ? k->second : LooksDecimal(raw)) { type = FT_F32; decimal[dk] = true; } }
            ++shown; ImGui::PushID((int)f.off); ImGui::TableNextRow(); ImGui::TableNextColumn(); if (can) ImGui::AlignTextToFramePadding();
            const std::string what = title + " " + f.name;
            ImGui::TextColored(age < 0.6 ? cGood : f.named ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : cDim, "%s", f.name.c_str()); Tip("+0x%X, %s\n%s", f.off, type == FT_F32 ? "decimal" : type == FT_I32 ? "whole number. Type a decimal, such as 0.25, to use it as one" : f.type == FT_STR ? "text" : f.byte ? "byte" : "on/off", f.tip.c_str());
            if (ImGui::BeginPopupContextItem("m")) { if (ImGui::MenuItem("Show in memory")) OpenMemory(a); if (unsure && ImGui::MenuItem("Decimal number", nullptr, type == FT_F32)) decimal[dk] = type != FT_F32; ImGui::EndPopup(); }
            ImGui::TableNextColumn(); const bool h = MemHeld(a) != nullptr; if (h) ImGui::PushStyleColor(ImGuiCol_Text, cWarn); ImGui::SetNextItemWidth(-1);
            float x; memcpy(&x, &raw, 4); const bool on = raw & 0xFF, byte = f.byte || (f.type == FT_BOOL && (raw & 0xFF) > 1);
            if (f.type == FT_STR) ImGui::TextWrapped("%s", S.B->text(a, 80).c_str());
            else if (!can) { if (type == FT_F32) ImGui::Text("%.6g", x); else if (type == FT_I32) ImGui::Text("%d", (int)raw); else if (byte) ImGui::Text("%d", raw & 0xFF); else ImGui::TextColored(on ? cGood : cDim, on ? "on" : "off"); }
            else if (type == FT_F32) { double t; if (TypeNumber("##v", Fmt("%.7g", x), t)) MemSetT(a, MT_F32, (float)t, what, obj, 0, h, veh); }
            else if (type == FT_I32) { double t; if (TypeNumber("##v", Fmt("%d", (int)raw), t)) { if (t != floor(t)) { decimal[dk] = true; MemSetT(a, MT_F32, (float)t, what, obj, 0, h, veh); } else MemSetT(a, MT_I32, (int)std::max(-2147483648.0, std::min(2147483647.0, t)), what, obj, 0, h, veh); } }
            else if (byte) { int i = raw & 0xFF; if (TypeInt("##v", i)) MemSetT<u8>(a, MT_U8, (u8)std::max(0, std::min(255, i)), what, obj, 0, h, veh); }
            else { bool b = on; if (ImGui::Checkbox("##v", &b)) MemSetT<u8>(a, MT_U8, b, what, obj, 0, h, veh); }
            if (h) ImGui::PopStyleColor();
            ImGui::TableNextColumn(); if (f.type != FT_STR) { ImGui::BeginDisabled(!can); MemKeep(a, type == FT_F32 ? MT_F32 : type == FT_I32 ? MT_I32 : MT_U8, n, what, obj, 0, veh); ImGui::EndDisabled(); }
            ImGui::PopID();
        }
        ImGui::EndTable();
        if (!shown) ImGui::TextColored(cDim, "%s", moving ? "Nothing is changing right now." : named ? "Nothing matches." : "The game has no names for these. Tick Unnamed to see them.");
    }
    ImGui::PopID();
}
// Opens the state of a block from any table.
static void StateButton(u64 obj, const std::string& title) {
    if (ImGui::Button("State")) ImGui::OpenPopup("state"); Tip("Internal state of this block.");
    const float fs = ImGui::GetFontSize(); ImGui::SetNextWindowSize(ImVec2(fs * 26, fs * 28), ImGuiCond_Appearing);
    if (ImGui::BeginPopup("state")) { ImGui::TextUnformatted(title.c_str()); StateTable(obj, title, ImGui::GetContentRegionAvail().y); ImGui::EndPopup(); }
}
