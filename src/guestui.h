// As a guest on somebody else's server: passes on what was just changed, if the game has a request for it. Included by main.cpp.
#pragma once

static std::string PostTick() { return !gPost.waiting() || !S.proc || !gWorld ? std::string() : gPost.tick(gHand, *S.proc, *gWorld, AnyCharacter()); }

// Whether a value of an object in the world reaches the server: health and what goes with it, and items.
static bool ObjectSent(u32 off) { return off == WL::O_HP || off == WL::O_LIFE || off == 0x404 || off == 0x408 || off == 0x41C || (off >= WL::O_ITEMS + NpcTools::SLOT_SIZE && off < WL::O_ITEMS + NpcTools::SLOTS * NpcTools::SLOT_SIZE); }

// a: what was written. obj: the object it belongs to, or 0. The new value is already in this PC's copy, so it is read from there.
static void MemPost(u64 a, u64 obj) {
    if (W.guest <= 0 || gEdit == ED_COPY || !S.proc || !gWorld) return;
    const Proc& P = *S.proc; const World& w = *gWorld;
    if (w.settings && a >= w.settings + 8 && a < w.settings + 0x60) {
        const u32 off = u32(a - w.settings); if (!Post::sendsSetting(off)) return;
        u8 b[0x28] = {}; int n; const u8* o = Post::settingOrder(&n); for (int i = 0; i < n; ++i) b[i] = P.rd<u8>(w.settings + o[i]) != 0;
        gPost.send("sync_creative_menu_settings", 0x48, 0x38, b, n, "Sent to the server");
        // three of them also have a request that says whether the server goes on changing the value
        const u8 runs = P.rd<u8>(a) == 0; if (off == 0x3F) gPost.one("set_weather_stepping", 0x2C, 0x18, runs, ""); if (off == 0x40) gPost.one("set_time_of_day_stepping", 0x32, 0x18, runs, ""); if (off == 0x41) gPost.one("set_wind_direction_stepping", 0x4A, 0x18, runs, "");
    } else if (a == w.scene + WL::S_DAYTICK) {
        gPost.one("set_time_of_day_percent", 0x31, 0x18, float(P.rd<u32>(a) / (std::max(1, w.dayLen) * 3600.0)), "Time of day sent to the server");
    } else if (a >= w.scene + WL::S_WEATHER + 0x90 && a < w.scene + WL::S_WEATHER + 0xA8) {
        const u64 k = w.scene + WL::S_WEATHER; const float v[3] = {P.rd<float>(k + 0x9C), P.rd<float>(k + 0x94), P.rd<float>(k + 0xA4)};   // rain, fog, wind
        gPost.send("set_weather_parameters", 0x2A, 0x20, v, sizeof v, "Weather sent to the server");
    } else if (a == w.scene + WL::S_WEATHER + 0xA8) gPost.one("set_wind_direction", 0x49, 0x18, P.rd<float>(a), "Wind sent to the server");
    else if (obj && a > obj && ObjectSent(u32(a - obj))) {
        const u32 off = u32(a - obj), id = P.rd<u32>(obj + WL::O_ID);
        if (off >= WL::O_ITEMS) {
            const int slot = (off - WL::O_ITEMS) / NpcTools::SLOT_SIZE; u8 b[8 + NpcTools::SLOT_SIZE]; memcpy(b, &id, 4); memcpy(b + 4, &slot, 4); P.read(obj + WL::O_ITEMS + slot * NpcTools::SLOT_SIZE, b + 8, NpcTools::SLOT_SIZE);
            gPost.send("sync_item_slot", 0x4C, 0x38, b, sizeof b, "Item sent to the server", id * 16 + slot);
        } else {
            struct { u32 id; u8 hurt, pad[3]; float hp; int life; float breath, warmth; } b{id, P.rd<u8>(obj + 0x41C), {}, P.rd<float>(obj + WL::O_HP), P.rd<int>(obj + WL::O_LIFE), P.rd<float>(obj + 0x404), P.rd<float>(obj + 0x408)};
            gPost.send("sync_character_health", 0x39, 0x28, &b, sizeof b, "Sent to the server", id);
        }
    }
}
// Your own place. The server answers with the same message as for a teleport on the map.
static void PostMove(const P3& to) { const double v[3] = {to.x, to.y, to.z}; gPost.send("teleport", 0x18, 0x28, v, sizeof v, "Asked the server to move you"); }

// ---- your own server, when it runs on this PC: the editor can work on it directly, where every change is the real one
static void PickVehicle(const Vehicle& v);   // shell.h
static struct { DWORD from = 0; int veh = -1; bool edit = false; double at = 0; } SW;
static void SwitchTo(DWORD pid) {
    if (!S.proc || !pid) return;
    SW.from = S.proc->pid; SW.edit = ME.on; SW.veh = S.live.veh ? S.live.veh->id : -1; SW.at = ImGui::GetTime();
    Tr.stop(); MemClose(); ME.done.clear();   // puts everything back that is held in the process it leaves
    W.wantPid = pid;
}
static void ServerButton() {
    if (!S.proc) return;
    if (const DWORD own = W.own.pid) { ImGui::SameLine(); ImGui::PushStyleColor(ImGuiCol_Text, cGood); if (ImGui::SmallButton("Edit on the server")) { W.gamePid = S.proc->pid; W.meSteam = W.youSteam.load(); SwitchTo(own); } ImGui::PopStyleColor(); Tip("The server you joined runs on this PC, so it is yours. This goes from your game to the server: vehicles, NPCs, money and everything else can be changed there, for everybody."); }
    else if (const DWORD game = W.gamePid; game && game != S.proc->pid) { ImGui::SameLine(); ImGui::PushStyleColor(ImGuiCol_Text, cGood); if (ImGui::SmallButton("Back to the game")) { W.gamePid = 0; SwitchTo(game); } ImGui::PopStyleColor(); Tip("You are editing your server. This goes back to what your own game sees."); }
}
// After the switch: editing stays on, and the same vehicle is picked again.
static void SwitchTick() {
    if (!SW.from) return;
    if (ImGui::GetTime() - SW.at > 30) { SW.from = 0; return; }
    if (!S.proc || S.proc->pid == SW.from || S.proc->pid != W.wantPid) return;
    if (SW.edit) { SW.edit = false; const std::string e = MemOpen(); if (!e.empty()) Toast(e); }
    if (SW.veh >= 0 && S.snap) for (auto& v : S.snap->vehicles) if (v->id == SW.veh && !v->bodies.empty()) { PickVehicle(*v); SW.veh = -1; break; }
    if (SW.veh < 0) SW.from = 0;
}

// ---- the host's side: everybody who joins may edit
static struct { bool on = false; DWORD pid = 0; std::map<int, u64> given; double at = 0; Rights rights; } HO;   // given: peer -> Steam ID
static std::string OpenTick() {
    if (HO.pid && (!S.proc || S.proc->pid != HO.pid)) { HO.on = false; HO.pid = 0; HO.given.clear(); }
    if ((!HO.on && HO.given.empty()) || W.guest != 0 || gHand.busy() || ImGui::GetTime() - HO.at < 0.5) return "";
    W.wantWorld = true; HO.at = ImGui::GetTime(); if (!gWorld) return "";
    const World& w = *gWorld;
    for (auto i = HO.given.begin(); i != HO.given.end();) { auto* p = w.player(i->first); if (p && p->steam == i->second) ++i; else i = HO.given.erase(i); }   // left the game
    std::string e;
    if (HO.on) { for (auto& p : w.players) if (p.peer > 0 && !p.admin) { e = HO.rights.set(gHand, *S.proc, w, AnyCharacter(), p.peer, true, p.name + " may edit now"); if (e.empty()) HO.given[p.peer] = p.steam; break; } }
    else { const int peer = HO.given.begin()->first; auto* p = w.player(peer); e = HO.rights.set(gHand, *S.proc, w, AnyCharacter(), peer, false, (p ? p->name : "A guest") + " may not edit any more"); if (e.empty()) HO.given.erase(peer); }
    if (!e.empty()) { HO.on = false; HO.given.clear(); }
    return e;
}
static void OpenToGuests() {
    if (!S.proc || W.guest > 0) return;
    ImGui::SameLine(0, ImGui::GetFontSize()); bool on = HO.on;
    if (ImGui::Checkbox("Guests may edit", &on)) {
        if (on && !ME.on) { const std::string e = MemOpen(); if (!e.empty()) { Toast(e); return; } }
        HO.on = on; HO.pid = S.proc->pid;
    }
    Tip("Opens your world to everybody who joins: they become admins, and their own Live Editor unlocks by itself. Admins can also kick and ban in the chat, so use it with people you know.\n\nSwitching it off takes the rights back from those who got them this way. Closing the Live Editor or unticking Allow editing does not.");
    if (HO.on || !HO.given.empty()) { ImGui::SameLine(); ImGui::TextColored(cGood, "%d guest%s", (int)HO.given.size(), HO.given.size() == 1 ? "" : "s"); }
}
