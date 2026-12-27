// The Player page: everything the game stores about you, or about another player in your world. Included by main.cpp.
#pragma once

static void OpenToGuests();   // guestui.h
// Named fields of a character, as in the game's own save code (v1.15.33). Works for players and NPCs.
struct ObjField { const char* name; u32 off; int type; const char* tip; };
static const ObjField kObjFields[] = {
    {"pseudo_health", 0x3F4, MT_F32, "Health"}, {"pseudo_max_health", 0x3F8, MT_F32, "Most health it can have"}, {"pseudo_health_factor", 0x400, MT_F32, "Damage or healing still to be applied"}, {"pseudo_oxygen", 0x404, MT_F32, "Breath, 0 to 100"},
    {"pseudo_temp", 0x408, MT_F32, "Body warmth, 0 to 100"}, {"pseudo_dryness", 0x410, MT_F32, "0 soaked, 100 dry"}, {"pseudo_radiation", 0x414, MT_F32, "Radiation taken"}, {"pseudo_incapacitated_ticks", 0x418, MT_I32, "Ticks left to be revived. 36000 when up, 0 dead"},
    {"pseudo_damaged", 0x41C, MT_U8, "Was hurt just now"}, {"pseudo_debuffs", 0x420, MT_U32, "One bit per status icon: 1 burning, 2 no air, and others"}, {"time_alive", 0x424, MT_I32, "Ticks since it was spawned"}, {"lifespan", 0x428, MT_I32, nullptr},
    {"is_parachute_open", 0x3ED, MT_U8, nullptr}, {"is_parachute_active", 0x3EE, MT_U8, nullptr}, {"parachute_factor", 0x3F0, MT_F32, "How far it has opened"}, {"is_flashlight", 0x4D9, MT_U8, nullptr},
    {"char_outfit", 0x120, MT_I32, "Built-in clothes"}, {"char_color_seed", 0x124, MT_I32, "Picks the colors of the clothes"}, {"char_type", 0x128, MT_I32, "1 can be used by players, 2 can't"}, {"char_orientation", 0x12C, MT_I32, nullptr},
    {"is_ai", 0x3AD, MT_U8, nullptr}, {"survivor_discovered", 0x3AC, MT_U8, nullptr}, {"ai_team", 0x3D0, MT_I32, "Team"}, {"ai_target_teams", 0x3D4, MT_U32, "One bit per team it attacks"},
    {"fishing_float_movable_id", 0x4EC, MT_I32, nullptr}, {"fishing_hook_movable_id", 0x4F0, MT_I32, nullptr}, {"on_map", 0xA0, MT_U8, nullptr}, {"movable_scale", 0x50C, MT_F32, "Size"}};

static void ObjFields(const WObj& o) {
    static char find[48] = ""; const float fs = ImGui::GetFontSize();
    ImGui::SetNextItemWidth(fs * 13); ImGui::InputTextWithHint("##of", "Find a field", find, sizeof find); ImGui::SameLine(); ImGui::TextColored(cDim, "Names from the game's own save code");
    if (!S.proc || !ImGui::BeginTable("of", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable)) return;
    ImGui::TableSetupColumn("Field", ImGuiTableColumnFlags_WidthStretch, 2); ImGui::TableSetupColumn("Offset", ImGuiTableColumnFlags_WidthFixed, fs * 3.4f); ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 1.2f); ImGui::TableSetupColumn("Keep", ImGuiTableColumnFlags_WidthFixed, fs * 2.6f); ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
    ImGui::BeginDisabled(!MemBlocked().empty());
    for (auto& f : kObjFields) {
        if (!Match(std::string(f.name) + " " + (f.tip ? f.tip : ""), find)) continue;
        const u64 a = o.addr + f.off, id = o.addr + WL::O_ID; const std::string what = o.title() + " " + f.name; const bool h = MemHeld(a) != nullptr;
        ImGui::PushID(f.name); ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(f.name); if (f.tip) Tip("%s", f.tip);
        ImGui::TableNextColumn(); if (Link(Fmt("+%X", f.off), 0)) OpenMemory(a);
        ImGui::TableNextColumn(); ImGui::SetNextItemWidth(fs * 7);
        if (f.type == MT_F32) { float v = S.proc->rd<float>(a); if (ImGui::DragFloat("##v", &v, 0.5f, 0, 0, "%.6g", ImGuiSliderFlags_NoRoundToFormat)) MemSetT(a, f.type, v, what, 0, id, h); }
        else if (f.type == MT_U8) { bool v = S.proc->rd<u8>(a) != 0; if (ImGui::Checkbox("##v", &v)) MemSetT<u8>(a, f.type, v, what, 0, id, h); }
        else { int v = S.proc->rd<int>(a); if (TypeInt("##v", v)) MemSetT(a, f.type, v, what, 0, id, h); }
        ImGui::TableNextColumn(); MemKeep(a, f.type, f.type == MT_U8 ? 1 : 4, what, 0, id);
        ImGui::PopID();
    }
    ImGui::EndDisabled(); ImGui::EndTable();
}

static void TabPlayer() {
    if (!NeedWorld()) return;
    const World& w = *gWorld; const float fs = ImGui::GetFontSize(); const Ref y = You(w);
    static int peer = INT_MIN;
    const WPlayer* p = peer != INT_MIN ? w.player(peer) : nullptr;
    if (!p && w.mePeer >= 0) p = w.player(w.mePeer);
    if (!p && y.peer >= 0) p = w.player(y.peer);
    if (!p && !w.players.empty()) p = &w.players[0];
    ImGui::SetNextItemWidth(fs * 13);
    if (ImGui::BeginCombo("##pp", p ? (p->name + (p->peer == w.mePeer ? " (you)" : "")).c_str() : "No player")) { for (auto& q : w.players) { ImGui::PushID(q.peer); if (ImGui::Selectable(Fmt("%s%s, peer %d", q.name.c_str(), q.peer == w.mePeer ? " (you)" : "", q.peer).c_str(), p == &q)) peer = q.peer; ImGui::PopID(); } ImGui::EndCombo(); }
    ImGui::SameLine(); MemBar(false); OpenToGuests();
    const WObj* o = p && p->objId ? w.obj(p->objId) : nullptr;
    if (!p) { ImGui::Dummy(ImVec2(0, fs)); ImGui::TextColored(cDim, "No player is in this world."); return; }
    if (w.joined && MemBlocked().empty()) ImGui::TextColored(cWarn, W.own.pid ? "This is your own server. Health, breath, warmth, items and your position are sent to it. For the rest press Edit on the server." : "You are an admin on this server. Health, breath, warmth, items and your position are sent to it, the rest changes on your PC only.");

    ImGui::BeginChild("pl", ImVec2(ImGui::GetContentRegionAvail().x * 0.56f, 0));
    if (!o) ImGui::TextColored(cDim, "%s has no character in the world right now.", p->name.c_str());
    else {
        const u64 id = o->addr + WL::O_ID; const std::string who = p->name;
        ImGui::BeginDisabled(!MemBlocked().empty());
        if (ImGui::Button("Restore everything")) {
            for (u32 f : {0x404u, 0x408u, 0x410u}) MemSetT(o->addr + f, MT_F32, 100.f, who + " vitals", 0, id);
            MemSetT(o->addr + 0x414, MT_F32, 0.f, who + " radiation", 0, id); MemSetT(o->addr + WL::O_LIFE, MT_I32, (int)WL::LIFE_FULL, who + " time left", 0, id);
            MemSetT(o->addr + WL::O_HP, MT_F32, std::max(1.f, S.proc->rd<float>(o->addr + 0x3F8)), who + " HP", 0, id);
        }
        ImGui::EndDisabled(); Tip("Full health, breath and warmth, dry, no radiation.");
        ImGui::SameLine(); SettingBox(w, "No damage", 0x4B, "Turns the game's player_damage setting off. It counts for every player in the world.", true);
        ImGui::SameLine(); SettingBox(w, "Noclip", 0x38, "The game's no_clip setting: allows flying through things with the noclip key.");
        ImGui::SameLine(); SettingBox(w, "Endless ammo", 0x37, "The game's infinite_ammo setting.");
        NpcEdit(w, *o, y, p);
    }
    ImGui::EndChild(); ImGui::SameLine(); ImGui::BeginChild("pr");
    if (ImGui::BeginTabBar("pt")) {
        if (ImGui::BeginTabItem("Account and world")) {
            if (ImGui::BeginTable("pa", 2, ImGuiTableFlags_RowBg)) {
                ImGui::TableSetupColumn("k", ImGuiTableColumnFlags_WidthFixed, fs * 8); ImGui::TableSetupColumn("v", ImGuiTableColumnFlags_WidthStretch);
                auto row = [&](const char* k, const char* tip = nullptr) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextColored(cDim, "%s", k); if (tip) Tip("%s", tip); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); };
                auto text = [&](const char* k, const std::string& v, const char* tip = nullptr) { row(k, tip); ImGui::TextWrapped("%s", v.c_str()); };
                text("Name", p->name); text("Peer ID", std::to_string(p->peer), "The number addon scripts use for this player.");
                row("Steam ID"); if (p->steam) { if (Link(std::to_string(p->steam), 1)) Copy(std::to_string(p->steam)); Tip("Click to copy"); } else ImGui::TextColored(cDim, "none");
                const u64 pid = p->addr + WL::P_PEER; const bool off = W.guest > 0 || !MemBlocked().empty();
                row("Rights", "What server.addAdmin and server.addAuth set. Only the server can give them."); ImGui::BeginDisabled(off);
                { bool a = S.proc->rd<u8>(p->addr + WL::P_ADMIN) != 0, b = S.proc->rd<u8>(p->addr + WL::P_AUTH) != 0; if (ImGui::Checkbox("Admin", &a)) MemSetT<u8>(p->addr + WL::P_ADMIN, MT_U8, a, p->name + " admin", 0, pid); ImGui::SameLine(); if (ImGui::Checkbox("Authorised", &b)) MemSetT<u8>(p->addr + WL::P_AUTH, MT_U8, b, p->name + " auth", 0, pid); }
                ImGui::EndDisabled();
                if (w.moneyAt) {
                    ImGui::BeginDisabled(off);
                    row("Money", "Shared by everybody in the world."); { int v = S.proc->rd<int>(w.moneyAt); ImGui::SetNextItemWidth(fs * 8); if (TypeInt("##mo", v)) MemSetT(w.moneyAt, MT_I32, v, "money", 0); }
                    row("Research points", "Shared by everybody in the world."); { int v = S.proc->rd<int>(w.researchAt); ImGui::SetNextItemWidth(fs * 8); if (TypeInt("##re", v)) MemSetT(w.researchAt, MT_I32, v, "research points", 0); }
                    ImGui::EndDisabled();
                }
                if (o) {
                    auto* v = o->seatVehId >= 0 ? w.veh(o->seatVehId) : nullptr;
                    row("Sitting in"); if (v) { if (Link(v->title(), 2)) Goto(*v); ImGui::SameLine(); ImGui::TextColored(cDim, "%s", SeatName(o->seatType)); } else ImGui::TextColored(cDim, "on foot");
                    text("Position", Fmt("%.1f, %.1f, %.1f", o->pos.x, o->pos.y, o->pos.z)); text("Facing", Fmt("%.0f°", o->yaw));
                    auto* ac = o->aimChar >= 0 ? w.obj(o->aimChar) : nullptr; auto* av = o->aimVeh >= 0 ? w.veh(o->aimVeh) : nullptr;
                    text("Weapon points at", av ? av->title() : ac ? ac->title() : "nothing");
                    text("Character ID", std::to_string(o->id), "server.getPlayerCharacterID");
                }
                row("Memory"); if (ImGui::SmallButton("Player")) OpenMemory(p->addr); if (o) { ImGui::SameLine(); if (ImGui::SmallButton("Character")) OpenMemory(o->addr); if (o->body) { ImGui::SameLine(); if (ImGui::SmallButton("Body")) OpenMemory(o->body); Tip("The part that walks, swims and holds things."); } }
                ImGui::EndTable();
            }
            ImGui::SeparatorText("Vehicles"); int n = 0;
            for (auto& v : w.vehs) if (w.mine(v, *p)) { if (Link(v.title(), 1000 + v.id)) Goto(v); ++n; }
            if (!n) ImGui::TextColored(cDim, "none");
            ImGui::EndTabItem();
        }
        if (o && ImGui::BeginTabItem("All fields")) { ObjFields(*o); ImGui::EndTabItem(); }
        ImGui::EndTabBar();
    }
    ImGui::EndChild();
}
