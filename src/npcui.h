// Changing an NPC on the NPCs page. Included by worldui.h.
#pragma once

static struct { u32 of = 0; double pos[3] = {}; char find[64] = ""; } NE;

// player: the player whose character this is. It has no AI, but the vital signs matter.
static void PostMove(const P3& to);
static void NpcEdit(const World& w, const WObj& listed, const Ref& you, const WPlayer* player = nullptr) {
    if (!S.proc || !S.B) return;
    const Proc& P = *S.proc; const float fs = ImGui::GetFontSize(); gNpcTools.find(P);
    const std::string why = MemBlocked(); const bool guest = W.guest > 0;
    if (!why.empty() && !(ME.on && W.guest == 1)) ImGui::TextColored(cDim, ME.on ? "%s" : "Enable editing at the bottom of the window to change these.", why.c_str());
    // straight from the game, so a change shows at once
    const u64 at = listed.addr, id = at + WL::O_ID;
    if (P.rd<u32>(id) != listed.id) { ImGui::TextColored(cDim, player ? "This character is gone." : "This NPC is gone."); return; }
    WObj o = listed; o.hp = P.rd<float>(at + WL::O_HP); const int life = P.rd<int>(at + WL::O_LIFE), use = P.rd<int>(at + WL::O_INTERACT); const bool ai = P.rd<u8>(at + WL::O_AI) != 0;
    const u64 body = NpcTools::character(P, o); const std::string who = player ? player->name : o.title();
    if (NE.of != o.id) { NE.of = o.id; NE.pos[0] = o.pos.x; NE.pos[1] = o.pos.y; NE.pos[2] = o.pos.z; }

    auto say = [](const std::string& e) { if (!e.empty()) Toast(e); };
    // Health and what goes with it. Through the game while it is loaded, so other players see it too.
    auto setData = [&](float hp, bool usable, bool isAi) {
        if (guest) { MemSetT(at + WL::O_HP, MT_F32, hp, who + " HP", 0, id); return; }
        if (body && !gHand.busy() && gNpcTools.data(gHand, P, w, o, hp, usable, isAi).empty()) {
            const u8 a = isAi; const int u = usable ? 1 : 2; MemNote(at + WL::O_HP, MT_F32, &hp, 4, who + " HP", id); MemNote(at + WL::O_AI, MT_U8, &a, 1, who + " AI", id); if (use) MemNote(at + WL::O_INTERACT, MT_I32, &u, 4, who + " can be used", id);
            return;
        }
        MemSetT(at + WL::O_HP, MT_F32, hp, who + " HP", 0, id); MemSetT<u8>(at + WL::O_AI, MT_U8, isAi, who + " AI", 0, id);
        if (use) MemSetT(at + WL::O_INTERACT, MT_I32, usable ? 1 : 2, who + " can be used", 0, id);
    };
    auto keep = [&](u64 a, int type, size_t n, const std::string& what) {
        MemEdit* h = MemHeld(a); bool on = h != nullptr;
        ImGui::TableNextColumn();
        if (ImGui::Checkbox("##keep", &on)) { if (h) h->hold = false; else { std::vector<u8> b(n); if (P.read(a, b.data(), n)) MemSet(a, type, b.data(), n, what, 0, id, true); } }
        Tip("Keeps writing this value, against addons and the game changing it.");
    };
    auto row = [&](const char* name, const char* tip = nullptr) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextColored(cDim, "%s", name); if (tip) Tip("%s", tip); ImGui::TableNextColumn(); };
    auto held = [&](u64 a) { return MemHeld(a) != nullptr; };

    ImGui::BeginDisabled(!why.empty());
    if (ImGui::BeginTable("ne", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthFixed, fs * 7.5f); ImGui::TableSetupColumn("Change", ImGuiTableColumnFlags_WidthStretch); ImGui::TableSetupColumn("Keep", ImGuiTableColumnFlags_WidthFixed, fs * 2.6f);
        ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();

        ImGui::PushID("hp"); row("Health");
        { static float typed = 0; static bool typing = false; float v = typing ? typed : o.hp; ImGui::SetNextItemWidth(fs * 5);
          if (ImGui::DragFloat("##v", &v, 0.5f, 0, 100, "%.0f HP")) { typed = v; }
          if (ImGui::IsItemActive()) typing = true; else if (typing) typing = false;
          if (ImGui::IsItemDeactivatedAfterEdit()) { if (held(at + WL::O_HP)) MemSetT(at + WL::O_HP, MT_F32, typed, who + " HP", 0, id, true); else setData(typed, use != 2, ai); }
          ImGui::SameLine(); if (ImGui::Button("Heal")) { MemSetT(at + WL::O_LIFE, MT_I32, (int)WL::LIFE_FULL, who + " time left", 0, id); setData(100, use != 2, ai); } Tip("Full health. Also brings back an NPC that is down or dead.");
          ImGui::SameLine(); if (ImGui::Button("Knock out")) setData(0, use != 2, ai); Tip("0 HP: down, but can be revived.");
          ImGui::SameLine(); if (ImGui::Button("Kill")) { setData(0, use != 2, ai); MemSetT(at + WL::O_LIFE, MT_I32, 0, who + " time left", 0, id); }
          keep(at + WL::O_HP, MT_F32, 4, who + " HP"); }
        ImGui::PopID();

        ImGui::PushID("life"); row("Revivable for", "How long it can still be revived once it is down. At 0 it is dead. 600 seconds while it is up.");
        { float s = life / 60.f; ImGui::SetNextItemWidth(fs * 5); if (ImGui::DragFloat("##v", &s, 1, 0, WL::LIFE_FULL / 60.f, life <= 0 ? "dead" : "%.0f s")) MemSetT(at + WL::O_LIFE, MT_I32, (int)(s * 60), who + " time left", 0, id, held(at + WL::O_LIFE)); keep(at + WL::O_LIFE, MT_I32, 4, who + " time left"); }
        ImGui::PopID();

        if (player) {
            static const struct { const char* name; u32 off; float hi; const char* fmt; const char* tip; } v[] = {
                {"Most health", 0x3F8, 1000, "%.0f", "Health can't go above this. Normally 100."}, {"Breath", 0x404, 100, "%.0f %%", "Goes down under water and in thin air. At 0 you take damage."},
                {"Warmth", 0x408, 100, "%.0f %%", "Goes down in cold and rain."}, {"Dryness", 0x410, 100, "%.0f %%", "0 is soaked."}, {"Radiation", 0x414, 100, "%.1f", "0 is clean."}};
            for (auto& q : v) { const u64 a = at + q.off; const std::string what = who + " " + q.name; float x = P.rd<float>(a); ImGui::PushID(q.name); row(q.name, q.tip); ImGui::SetNextItemWidth(fs * 10); if (ImGui::SliderFloat("##v", &x, 0, q.hi, q.fmt, ImGuiSliderFlags_NoRoundToFormat)) MemSetT(a, MT_F32, x, what, 0, id, held(a)); keep(a, MT_F32, 4, what); ImGui::PopID(); }
        }
        if (!player && guest) { row("AI and target"); ImGui::TextColored(cDim, "only the host can change these"); }
        if (!player && !guest) {
        ImGui::PushID("ai"); row("AI", "Whether its AI runs, and whether players can pick it up or talk to it.");
        { bool a = ai, u = use != 2; if (ImGui::Checkbox("On", &a)) setData(o.hp, u, a); ImGui::SameLine(0, fs); ImGui::BeginDisabled(!use); if (ImGui::Checkbox("Can be used by players", &u)) setData(o.hp, u, a); ImGui::EndDisabled(); keep(at + WL::O_AI, MT_U8, 1, who + " AI"); }
        ImGui::PopID();

        ImGui::PushID("state"); row("AI state", "The same number as server.setAIState. What it means depends on the seat.");
        { int st = P.rd<int>(at + WL::O_AISTATE); const std::string what = who + " AI state"; const bool h = held(at + WL::O_AISTATE);
          ImGui::SetNextItemWidth(fs * 12);
          if (ImGui::BeginCombo("##v", Fmt("%d  %s", st, AiStateName(o.seatType, st).c_str()).c_str())) { for (int i = 0; i < 5; ++i) if (ImGui::Selectable(Fmt("%d  %s", i, AiStateName(o.seatType, i).c_str()).c_str(), i == st)) MemSetT(at + WL::O_AISTATE, MT_I32, i, what, 0, id, h); ImGui::EndCombo(); }
          ImGui::SameLine(); ImGui::SetNextItemWidth(fs * 3); if (TypeInt("##n", st)) MemSetT(at + WL::O_AISTATE, MT_I32, st, what, 0, id, h); Tip("Any other number, then Enter.");
          keep(at + WL::O_AISTATE, MT_I32, 4, what); }
        ImGui::PopID();
        ImGui::PushID("phase"); row("Attack phase", "What a pilot is doing during a gun run: 1 turning in, 2 attacking. The game changes it by itself.");
        { int ph = P.rd<int>(at + WL::O_AIPHASE); ImGui::SetNextItemWidth(fs * 5); if (ImGui::InputInt("##v", &ph, 1, 1)) MemSetT(at + WL::O_AIPHASE, MT_I32, ph, who + " phase", 0, id, held(at + WL::O_AIPHASE)); keep(at + WL::O_AIPHASE, MT_I32, 4, who + " phase"); }
        ImGui::PopID();

        ImGui::PushID("target"); row("Target", "What server.setAITargetVehicle and setAITargetCharacter set. Gunners, designators and pilots use it. Armed NPCs on foot pick their own from the teams they attack.");
        { int t[2]; P.read(at + WL::O_TGTVEH, t, 8); const std::string what = who + " target";
          auto set = [&](int veh, int chr) { int v[2] = {veh, chr}; MemSet(at + WL::O_TGTVEH, MT_BYTES, v, 8, what, 0, id, held(at + WL::O_TGTVEH)); };
          auto* tv = t[0] >= 0 ? w.veh(t[0]) : nullptr; auto* tc = t[1] >= 0 ? w.obj(t[1]) : nullptr;
          std::string now = tv ? tv->title() : tc ? tc->title() : t[0] >= 0 ? Fmt("vehicle %d (gone)", t[0]) : t[1] >= 0 ? Fmt("character %d (gone)", t[1]) : "nothing";
          if (tc && tc->id == you.obj && you.ok) now = "you";
          ImGui::SetNextItemWidth(fs * 15);
          if (ImGui::BeginCombo("##v", now.c_str(), ImGuiComboFlags_HeightLarge)) {
              if (ImGui::IsWindowAppearing()) { NE.find[0] = 0; ImGui::SetKeyboardFocusHere(); }
              ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##f", "Find a vehicle, player or NPC", NE.find, sizeof NE.find);
              if (Match("nothing", NE.find) && ImGui::Selectable("nothing", t[0] < 0 && t[1] < 0)) set(-1, -1);
              if (you.ok && you.obj && Match("you " + you.name, NE.find) && ImGui::Selectable(("you (" + you.name + ")").c_str(), t[1] == (int)you.obj)) set(-1, (int)you.obj);
              bool head = false;
              for (auto& v : w.vehs) if (Match(v.title(), NE.find)) { if (!head) { ImGui::SeparatorText("Vehicles"); head = true; } ImGui::PushID(v.id); if (ImGui::Selectable(Fmt("%s, %s", v.title().c_str(), Metres(Dist(v.pos, o.pos)).c_str()).c_str(), t[0] == v.id)) set(v.id, -1); ImGui::PopID(); }
              head = false; int n = 0;
              for (auto& c : w.objs) if (c.person() && c.id != o.id && !(you.ok && c.id == you.obj) && Match(c.title(), NE.find) && n++ < 300) { if (!head) { ImGui::SeparatorText("Characters"); head = true; } ImGui::PushID((int)c.id); if (ImGui::Selectable(Fmt("%s, %s", c.title().c_str(), Metres(Dist(c.pos, o.pos)).c_str()).c_str(), t[1] == (int)c.id)) set(-1, (int)c.id); ImGui::PopID(); }
              ImGui::EndCombo();
          }
          keep(at + WL::O_TGTVEH, MT_BYTES, 8, what); }
        ImGui::PopID();

        ImGui::PushID("dest"); row("Destination", "Where \"path to destination\" goes: x, height, z. The same as server.setAITarget.");
        { double d[3]; P.read(at + WL::O_DEST, d, 24); const std::string what = who + " destination"; auto set = [&](double x, double y, double z) { double v[3] = {x, y, z}; MemSet(at + WL::O_DEST, MT_BYTES, v, 24, what, 0, id, held(at + WL::O_DEST)); };
          ImGui::SetNextItemWidth(fs * 15); if (ImGui::DragScalarN("##v", ImGuiDataType_Double, d, 3, 1, nullptr, nullptr, "%.1f")) set(d[0], d[1], d[2]);
          ImGui::SameLine(); ImGui::BeginDisabled(!you.ok); if (ImGui::Button("To me")) set(you.pos.x, you.pos.y, you.pos.z); ImGui::EndDisabled();
          if (M.marker) { ImGui::SameLine(); if (ImGui::Button("To marker")) set(M.mark.x, d[1], M.mark.z); Tip("The marker on the World map. Height stays."); }
          keep(at + WL::O_DEST, MT_BYTES, 24, what); }
        ImGui::PopID();

        }
        if (!guest) {
        ImGui::PushID("team"); row("Team");
        { int t = P.rd<int>(at + WL::O_TEAM); ImGui::SetNextItemWidth(fs * 5); if (ImGui::InputInt("##v", &t, 1, 1)) MemSetT(at + WL::O_TEAM, MT_I32, std::max(0, std::min(31, t)), who + " team", 0, id, held(at + WL::O_TEAM)); if (you.ok) { ImGui::SameLine(); ImGui::TextColored(cDim, "you are on team %d", you.team); } keep(at + WL::O_TEAM, MT_I32, 4, who + " team"); }
        ImGui::PopID();
        if (!player) { ImGui::PushID("hostile"); row("Attacks teams", "Every team it is hostile to. The same as server.setAICharacterTargetTeam.");
        { u32 h = P.rd<u32>(at + WL::O_HOSTILE), was = h; for (int i = 0; i < 8; ++i) { if (i) ImGui::SameLine(0, 3); bool on = h >> i & 1; ImGui::PushID(i); if (on) ImGui::PushStyleColor(ImGuiCol_Button, ThMix(TC_BACK, TC_BAD, .5f)); if (ImGui::Button(Fmt("%d", i).c_str(), ImVec2(fs * 1.7f, 0))) h ^= 1u << i; if (on) ImGui::PopStyleColor(); ImGui::PopID(); }
          if (h >> 8) { ImGui::SameLine(); ImGui::TextColored(cDim, "and higher ones"); }
          if (h != was) MemSetT(at + WL::O_HOSTILE, MT_I32, h, who + " attacks teams", 0, id, held(at + WL::O_HOSTILE)); keep(at + WL::O_HOSTILE, MT_I32, 4, who + " attacks teams"); }
        ImGui::PopID(); }

        }
        const bool own = player && player->peer == w.mePeer;
        if (!guest || own) { ImGui::PushID("pos"); row("Position", player ? "x, height, z. Moving is sent to the player's game, like server.setPlayerPos." : "x, height, z. Moving goes through the game's own server.setObjectPos.");
        { ImGui::BeginDisabled(!body);
          auto go = [&](P3 to) { if (guest) PostMove(to); else say(player ? gNpcTools.movePlayer(gHand, P, w, o, *player, to) : gNpcTools.move(gHand, P, w, o, to)); NE.pos[0] = to.x; NE.pos[1] = to.y; NE.pos[2] = to.z; };
          ImGui::SetNextItemWidth(fs * 15); ImGui::DragScalarN("##v", ImGuiDataType_Double, NE.pos, 3, 0.5f, nullptr, nullptr, "%.1f");
          ImGui::SameLine(); if (ImGui::Button("Move")) go({NE.pos[0], NE.pos[1], NE.pos[2]});
          if (ImGui::Button("Now")) { NE.pos[0] = o.pos.x; NE.pos[1] = o.pos.y; NE.pos[2] = o.pos.z; } Tip("Fill in where it is now: %.1f, %.1f, %.1f", o.pos.x, o.pos.y, o.pos.z);
          if (!player || player->peer != you.peer) { ImGui::SameLine(); ImGui::BeginDisabled(!you.ok); if (ImGui::Button("Bring to me")) go({you.pos.x + 1.5, you.pos.y + 0.5, you.pos.z}); ImGui::EndDisabled(); }
          if (M.marker) { ImGui::SameLine(); if (ImGui::Button("To marker")) { NE.pos[0] = M.mark.x; NE.pos[2] = M.mark.z; } Tip("Fills in the marker of the World map. Set the height, then press Move."); }
          ImGui::EndDisabled(); if (!body) { ImGui::SameLine(); ImGui::TextColored(cDim, "not loaded, go closer"); } ImGui::TableNextColumn(); }
        ImGui::PopID(); }

        if (!gNpcTools.items.empty()) for (int s = 1; s < NpcTools::SLOTS; ++s) {
            struct { int id; float charge; int count; u8 on; } it{}; const u64 a = at + WL::O_ITEMS + s * NpcTools::SLOT_SIZE; P.read(a, &it, 13);
            ImGui::PushID(s); row(NpcTools::slotName(s), s == 1 ? "What it carries. A weapon needs its ammo as the number behind it." : nullptr);
            auto set = [&](int item, bool on, int count, float charge) {
                struct { int id; float charge; int count; u8 on; } v{item, charge, count, on};
                if (body && !guest) { std::string e = gNpcTools.item(gHand, P, w, o, s, item, on, count, charge); say(e); if (e.empty() && s < 10) MemNote(a, MT_BYTES, &v, 13, who + " " + NpcTools::slotName(s), id); return; } MemSet(a, MT_BYTES, &v, 13, who + " " + NpcTools::slotName(s), 0, id);
            };
            ImGui::BeginDisabled(s == 10 && (!body || guest));
            ImGui::SetNextItemWidth(fs * 11);
            if (ImGui::BeginCombo("##i", gNpcTools.itemName(it.id).c_str(), ImGuiComboFlags_HeightLarge)) {
                static char find[64]; if (ImGui::IsWindowAppearing()) { find[0] = 0; ImGui::SetKeyboardFocusHere(); }
                ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##f", "Find", find, sizeof find);
                for (int i = 0; i < (int)gNpcTools.items.size(); ++i) if ((!i || NpcTools::fits(gNpcTools.items[i].kind, s)) && Match(gNpcTools.items[i].name, find)) { ImGui::PushID(i); if (ImGui::Selectable(gNpcTools.items[i].name.c_str(), i == it.id)) set(i, false, i ? std::max(it.count, 1) : 0, i ? 100.f : 0); ImGui::PopID(); }
                ImGui::EndCombo();
            }
            if (it.id) {
                ImGui::SameLine(); ImGui::SetNextItemWidth(fs * 3.2f); int n = it.count; if (TypeInt("##c", n)) set(it.id, it.on, n, it.charge); Tip("Whole number of the item: ammo, uses, or a radio's channel. Enter sets it.");
                ImGui::SameLine(); ImGui::SetNextItemWidth(fs * 3.6f); float c = it.charge; if (TypeFloat("##g", c)) set(it.id, it.on, it.count, c); Tip("Decimal number of the item: battery charge or what is left in it. Enter sets it.");
                ImGui::SameLine(); bool on = it.on; if (ImGui::Checkbox("On", &on)) set(it.id, on, it.count, it.charge);
            }
            ImGui::EndDisabled(); ImGui::TableNextColumn();
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::EndDisabled();
}
