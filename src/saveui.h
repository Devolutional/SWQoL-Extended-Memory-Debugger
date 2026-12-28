// Any vehicle in the world as a vehicle file, saved ones or not: to disk, or straight into the block editor. Included by main.cpp.
#pragma once
#include "vsave.h"

static VehicleSaver gSaver;
static struct { int id = -1; bool open = false; double at = 0; std::string name; } SV;

// open: into the block editor. Otherwise it asks where to put the file.
static void SaveVehicle(int id, const std::string& name, bool open) { if (SV.id >= 0) { Toast("Still writing the last one"); return; } SV = {id, open, ImGui::GetTime(), name.empty() ? Fmt("Vehicle %d", id) : name}; W.wantWorld = true; }
static void SaveDone(const std::string& text) {
    VFile f; const std::string e = VFile::parse(text, f); if (!e.empty()) { Toast(e); return; }
    int top = 0; bool modded = false; for (auto& b : f.bodyNodes) top = std::max(top, b->integer("unique_id")); auto ix = gLib.index();
    if (ix) for (auto& b : f.now.bodies) for (auto& c : b) if (auto* d = ix->find(VFile::key(c))) modded |= d->mod >= 0;
    if (!f.root->raw("bodies_id")) f.root->set("bodies_id", std::to_string(top)); if (modded) f.root->set("is_modded", "true"); f.name = SafeName(SV.name);
    if (SV.open) {
        if (BU.open && BU.f.dirty) { Toast("Save or close the file in the block editor first"); return; }
        BU.f = std::move(f); BU.f.dirty = true; BU.open = BU.show = true; BU.seen = -1; BU.sel.clear(); BU.replaces = 0; BU.liveId = SV.id; BU.fit = true; BU.tool = BT_SELECT; BU.body = 0; S.map3d = true; S.map3Body = -1; S.map3Cut = 0; S.gotoTab = TAB_MAP; return;
    }
    const std::string p = AskFile(true, L"Stormworks vehicle\0*.xml\0", gPlaces.data + "\\vehicles", f.name + ".xml", L"xml"); if (p.empty()) return;
    const std::string bad = WriteAll(p, f.text()); FU.read = false; Toast(bad.empty() ? Fmt("Saved %s, %d blocks. The game keeps no author names in the world, so the file has none.", FileName(p).c_str(), (int)f.blocks()) : bad);
}
static void SaveTick() {   // every frame
    if (SV.id < 0) return; W.wantWorld = true; auto stop = [](const std::string& e) { if (!e.empty()) Toast(e); SV.id = -1; };
    if (!S.proc || !S.snap) return stop("The game is not running."); if (!ME.on && gHand.busy()) gHand.poll(*S.proc);
    if (gSaver.waiting) { if (!gSaver.poll(gHand, *S.proc)) return; if (!ME.on) gHand.close(S.proc.get()); if (gSaver.error.empty()) SaveDone(gSaver.text); return stop(gSaver.error); }
    if (gHand.busy()) return; const u64 who = AnyCharacter(); if (!who && ImGui::GetTime() - SV.at < 6) return;
    for (auto& v : S.snap->vehicles) if (v->id == SV.id) { const std::string e = gSaver.start(gHand, *S.proc, *v, who, ImGui::GetTime()); if (!e.empty()) stop(e); return; }
    stop("This vehicle is not loaded. Go closer to it first.");
}
// Two entries for a menu about a vehicle.
static void SaveMenu(int id, const std::string& name, bool loaded) {
    if (ImGui::MenuItem("Save as vehicle file...", nullptr, false, loaded)) SaveVehicle(id, name, false); Tip("Writes the vehicle as it is in the world into an .xml you can load at a workbench: blocks, paint, properties, microcontrollers and wires. You need no saved copy of it.");
    if (ImGui::MenuItem("Open in the block editor", nullptr, false, loaded)) SaveVehicle(id, name, true); Tip("The same, without a file: look into it or change it, and save it from there.");
}
