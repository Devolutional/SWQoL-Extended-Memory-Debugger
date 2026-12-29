// SWQoL + Memory Live Editor: live, read-only view of vehicles, blocks, logic nodes and microcontrollers.
#include <array>
#include <cstdarg>
#include "worker.h"
#include "http.h"
#include "update.h"
#include "cli.h"
#include "inject.h"
#include "blockart.h"
#include "flight.h"
#include "hull.h"
#include "trace.h"
#include "overlaylink.h"
#include "perf.h"
#include "tileart.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include <d3d11.h>
#include <shellapi.h>
#include <set>
#include <climits>
#include <functional>

static Worker W;
static HttpHub H;
static Snapshot gEmpty;

// ---------------------------------------------------------------- UI state
struct UI {
    std::shared_ptr<const Snapshot> snap;
    Live live;
    std::shared_ptr<Proc> proc;
    std::shared_ptr<Builder> B;
    std::string status;
    bool error = false;

    u64 selComp = 0, selSlot = 0;
    int selMc = -1;
    u64 selElem = 0;
    int gotoTab = -1;
    bool scrollComp = false, scrollSlot = false;
    char vehFilter[64] = "", compFilter[128] = "", slotFilter[128] = "", elemFilter[128] = "", probFilter[128] = "";
    bool hideBlocks = true, onlyLinked = false, onlyActive = false;
    int kindFilter = 0;
    // map
    int mapBody = 0, mapAxis = 0, mapLayer = 0;
    bool dataVehicle = false; bool mapAll = true, mapPaint = false, mapWires = true, map3Paint = true, map3Wires = false, mapMeshes = true, mapFlight = false;
    float mapZoom = 0;
    ImVec2 mapPan{0, 0};
    bool map3d = true;
    int map3Body = -1, map3Cut = 0, map3Layer = 0;  // -1: all bodies. cut: 0 none, else 1 + axis
    u64 map3Of = 0;                                 // vehicle the camera was set up for
    Orbit cam;
    // memory view
    char memAddr[32] = "";
    int memSize = 0x400;
    std::vector<u8> memPrev;
    std::vector<double> memChanged;
    u64 memLast = 0;
    std::vector<u64> memBack;
    // problems
    std::vector<Problem> problems;
    double problemsAt = 0;
    bool showInfo = false;
    std::string toast;
    double toastUntil = 0;
    int watchUid = 0;
    int dataPage = -1;
} S;

enum { TAB_OVERVIEW, TAB_COMPS, TAB_NODES, TAB_MC, TAB_MAP, TAB_PROBLEMS, TAB_WATCH, TAB_MEMORY, TAB_HTTP, TAB_WORLD, TAB_NPCS, TAB_DATA, TAB_RADIOS, TAB_FLUIDS, TAB_ELECTRIC, TAB_TORQUE, TAB_CLASSES, TAB_CALLS, TAB_PLAYER, TAB_PERF, TAB_OVERLAY, TAB_FILES, TAB_MODS, TAB_MAKE };

static ImVec4 cAccent(0.43f, 0.69f, 1.0f, 1);  // follows the settings
static ImFont *gMono = nullptr, *gHead = nullptr, *gSmall = nullptr;
static const ImVec4 cDim(0.56f, 0.60f, 0.65f, 1), cGood(0.45f, 0.85f, 0.55f, 1), cWarn(0.98f, 0.75f, 0.30f, 1), cBad(0.98f, 0.42f, 0.42f, 1);
static ImVec4 KindColor(int k) {  // same colors the game uses for its node types
    static const ImVec4 c[] = {{0.95f, 0.33f, 0.33f, 1}, {0.45f, 0.85f, 0.40f, 1}, {0.80f, 0.50f, 0.95f, 1}, {0.95f, 0.65f, 0.85f, 1}, {0.35f, 0.85f, 0.80f, 1},
                               {0.98f, 0.85f, 0.30f, 1}, {0.35f, 0.65f, 1.0f, 1}, {0.98f, 0.60f, 0.25f, 1}, {0.75f, 0.70f, 0.60f, 1}, {0.6f, 0.6f, 0.6f, 1}};
    return c[std::min(k, 9)];
}

static bool Has(const std::string& s, const char* f) {
    if (!*f) return true;
    return std::search(s.begin(), s.end(), f, f + strlen(f), [](char a, char b) { return tolower((u8)a) == tolower((u8)b); }) != s.end();
}
// every space separated word must appear
static bool Match(const std::string& s, const char* filter) {
    std::string w;
    for (const char* p = filter;; ++p) {
        if (*p && *p != ' ') { w += *p; continue; }
        if (!w.empty() && !Has(s, w.c_str())) return false;
        w.clear();
        if (!*p) return true;
    }
}
static std::string ValText(const Val& v, Kind k) {
    if (!v.ok) return k >= K_VIDEO ? "" : "-";
    if (k == K_BOOL) return v.num ? "ON" : "off";
    if (k == K_NUMBER) return Fmt("%.6g", v.num);
    int nb = 0, nn = 0;
    std::string s;
    for (int i = 0; i < 32; ++i) { nb += v.mask >> i & 1; if (v.ch[i] != 0) { nn++; if (nn <= 3) s += Fmt(" N%d=%.4g", i + 1, v.ch[i]); } }
    return nb || nn ? Fmt("%d num, %d on ", nn, nb) + s : "all zero";
}
static bool Active(const Val& v, Kind k) {
    if (!v.ok) return false;
    if (k != K_COMPOSITE) return v.num != 0;
    if (v.mask) return true;
    for (float f : v.ch) if (f != 0) return true;
    return false;
}
static ImVec4 ValColor(const Val& v, Kind k) {
    if (v.ok && (k == K_NUMBER && BadF(v.num))) return cBad;
    if (v.ok && k == K_COMPOSITE) for (float f : v.ch) if (BadF(f)) return cBad;
    if (k == K_BOOL) return v.num ? cGood : cDim;
    return Active(v, k) ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : cDim;
}
// The next control on the same line if it fits, else on a new one.
static void Flow(const char* text, float extra = 0) { ImGui::SameLine(); if (ImGui::GetContentRegionAvail().x < ImGui::CalcTextSize(text).x + ImGui::GetStyle().FramePadding.x * 2 + extra) ImGui::NewLine(); }
static void Toast(const std::string& s) { S.toast = s; S.toastUntil = ImGui::GetTime() + 5; }
static void Tip(const char* f, ...) {
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) return;
    va_list a; va_start(a, f);
    ImGui::BeginTooltip(); ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28); ImGui::TextV(f, a); ImGui::PopTextWrapPos(); ImGui::EndTooltip();
    va_end(a);
}
static void Heading(const char* s) { if (gHead) ImGui::PushFont(gHead); ImGui::TextUnformatted(s); if (gHead) ImGui::PopFont(); }
static bool Link(const std::string& s, int id) {
    ImGui::PushID(id);
    ImGui::PushStyleColor(ImGuiCol_Text, cAccent);
    bool r = ImGui::Selectable(s.c_str(), false, 0, ImVec2(0, 0));
    ImGui::PopStyleColor();
    ImGui::PopID();
    return r;
}
static std::string HexA(u64 a) { return Fmt("0x%llX", (unsigned long long)a); }

static void OpenMemory(u64 a) {
    if (S.memAddr[0]) S.memBack.push_back(strtoull(S.memAddr, nullptr, 16));
    snprintf(S.memAddr, sizeof S.memAddr, "%llX", (unsigned long long)a);
    S.gotoTab = TAB_MEMORY;
}
static void SelectComp(const Vehicle& v, int i, bool scroll) {
    S.selComp = v.comps[i].addr;
    S.scrollComp = scroll;
    if (v.comps[i].mc >= 0) { S.selMc = v.comps[i].mc; S.selElem = 0; }
}

static void AddWatch(const std::string& name, const Slot* s, const McPin* p, int channel) {
    Watch w;
    w.uid = ++S.watchUid;
    w.name = name;
    w.isPin = p != nullptr;
    if (s) w.slot = *s;
    if (p) w.pin = *p;
    w.addr = p ? p->addr : s->addr;
    w.vt = S.proc ? S.proc->ptr(w.addr) : 0;
    w.channel = channel;
    std::lock_guard<std::mutex> g(W.mu);
    W.watches.push_back(w);
    Toast("Watching " + name);
}
static void WatchMenu(const std::string& name, const Slot* s, const McPin* p) {
    Kind k = p ? p->kind : s->kind;
    if (k > K_COMPOSITE) { ImGui::TextDisabled("This signal type has no value to plot"); return; }
    if (k != K_COMPOSITE) { if (ImGui::MenuItem("Add to watch list")) AddWatch(name, s, p, 0); return; }
    if (ImGui::BeginMenu("Watch number channel")) { for (int i = 1; i <= 32; ++i) if (ImGui::MenuItem(Fmt("Number %d", i).c_str())) AddWatch(name + Fmt(" [N%d]", i), s, p, i); ImGui::EndMenu(); }
    if (ImGui::BeginMenu("Watch on/off channel")) { for (int i = 1; i <= 32; ++i) if (ImGui::MenuItem(Fmt("On/Off %d", i).c_str())) AddWatch(name + Fmt(" [B%d]", i), s, p, -i); ImGui::EndMenu(); }
}
static void CompositeTable(const Val& v) {
    if (!ImGui::BeginTable("cmp", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg)) return;
    for (int c = 0; c < 2; ++c) { ImGui::TableSetupColumn("Ch"); ImGui::TableSetupColumn("On"); ImGui::TableSetupColumn("Number", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 6); }
    ImGui::TableHeadersRow();
    for (int r = 0; r < 16; ++r) {
        ImGui::TableNextRow();
        for (int c = 0; c < 2; ++c) {
            int i = r + c * 16;
            bool b = v.mask >> i & 1;
            ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%d", i + 1);
            ImGui::TableNextColumn(); ImGui::TextColored(b ? cGood : cDim, b ? "ON" : "-");
            ImGui::TableNextColumn(); ImGui::TextColored(BadF(v.ch[i]) ? cBad : v.ch[i] != 0 ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : cDim, "%.6g", v.ch[i]);
        }
    }
    ImGui::EndTable();
}
static void ValueCell(const Val& v, Kind k) {
    ImGui::TextColored(ValColor(v, k), "%s", ValText(v, k).c_str());
    if (k == K_COMPOSITE && v.ok && ImGui::IsItemHovered()) { ImGui::BeginTooltip(); CompositeTable(v); ImGui::EndTooltip(); }
}
static const Val& SlotVal(int i) { static Val none; return i >= 0 && i < (int)S.live.slots.size() ? S.live.slots[i] : none; }
static std::string SlotName(const Vehicle& v, int i) {
    const Slot& s = v.slots[i];
    return v.comps[s.comp].title() + " / " + (s.label.empty() ? "(internal)" : s.label);
}

// ---------------------------------------------------------------- export
static std::wstring ExportPath(const std::string& name) {
    wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH);
    std::wstring d(p); d = d.substr(0, d.find_last_of(L"\\/")) + L"\\exports";
    CreateDirectoryW(d.c_str(), nullptr);
    return d + L"\\" + std::wstring(name.begin(), name.end());
}
static void SaveFile(const std::string& name, const std::string& data) {
    std::wstring p = ExportPath(name);
    FILE* f = _wfopen(p.c_str(), L"wb");
    if (!f) { Toast("Could not write " + Narrow(p.c_str())); return; }
    fwrite(data.data(), 1, data.size(), f);
    fclose(f);
    Toast("Saved " + Narrow(p.c_str()));
}
static std::string Stamp() { SYSTEMTIME t; GetLocalTime(&t); return Fmt("%04d%02d%02d-%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond); }
static std::string NodesCsv(const Vehicle& v) {
    std::string o = "component,definition,label,type,direction,x,y,z,value,connected_to,address\r\n";
    for (size_t i = 0; i < v.slots.size(); ++i) {
        auto& s = v.slots[i];
        if (!s.exists) continue;
        std::string c;
        if (s.source >= 0) c = SlotName(v, s.source);
        for (int t : s.targets) c += (c.empty() ? "" : "; ") + SlotName(v, t);
        auto& cp = v.comps[s.comp];
        o += Csv(cp.title()) + "," + Csv(cp.def->key) + "," + Csv(s.label) + "," + KindName(s.kind) + "," + (s.output ? "out" : "in") + Fmt(",%d,%d,%d,", s.pos.x, s.pos.y, s.pos.z) + Csv(ValText(SlotVal((int)i), s.kind)) + "," + Csv(c) + "," + HexA(s.addr) + "\r\n";
    }
    return o;
}

// ---------------------------------------------------------------- in-game overlay
static OverlayLoader& Ov = *new OverlayLoader;  // its thread runs until the process ends
static void OverlayPopup(const OverlayLoader::View& v) {
    const float wrap = ImGui::GetFontSize() * 26;
    ImGui::PushTextWrapPos(wrap);

    ImGui::Spacing();
    switch (v.state) {
        case OverlayLoader::NO_GAME: ImGui::TextColored(cWarn, Ov.autoLoad ? "Waiting for Stormworks to start." : "Start Stormworks first."); break;
        case OverlayLoader::STARTING: ImGui::TextColored(cWarn, "Waiting for the game to finish starting."); break;
        case OverlayLoader::LOADING: ImGui::TextColored(cWarn, "Loading..."); break;
        case OverlayLoader::RUNNING: ImGui::TextColored(cGood, "Running."); ImGui::TextColored(cDim, "~ opens its menu in the game"); break;
        case OverlayLoader::OLD:
        case OverlayLoader::FAILED: ImGui::TextColored(cBad, "%s", v.error.c_str()); break;
        case OverlayLoader::NOT_LOADED: ImGui::TextColored(cDim, "Not loaded in this game."); break;
    }
    ImGui::PopTextWrapPos();
    if (v.state == OverlayLoader::FAILED || v.state == OverlayLoader::NOT_LOADED) {
        ImGui::BeginDisabled(Ov.loadNow);
        if (ImGui::Button(v.state == OverlayLoader::FAILED ? "Try again" : "Load now", ImVec2(ImGui::GetFontSize() * 8, 0))) Ov.loadNow = true;
        ImGui::EndDisabled();
    }
    ImGui::Separator();
    bool on = Ov.autoLoad;
    if (ImGui::Checkbox("Load automatically", &on)) Ov.setAuto(on);
    Tip("Loads the overlay once per game start, as soon as the game has finished starting. After you unload it there, it stays unloaded until you press Load now or restart the game.");
}

// ---------------------------------------------------------------- vehicle list
static std::string VehName(const Vehicle& v) {
    if (!v.name.empty()) return v.name;
    return v.id >= 0 ? Fmt("Vehicle %d", v.id) : v.addr ? std::string("Unlisted vehicle") : Fmt("Body %d", v.bodies[0].id);
}
// Who a vehicle belongs to (ownui.h)
enum { OWN_YOU, OWN_PLAYER, OWN_NPC, OWN_BASE, OWN_ADDON, OWN_OTHER, OWN_COUNT };
static const char* const kOwnNames[] = {"Yours", "Other players", "NPC", "Base and map", "Addons and missions", "Other"};
static const char* const kOwnTips[] = {"You sit in it, or it was spawned at a workbench with your name on it. Right-click a vehicle to correct this by hand.", "Spawned at a workbench by somebody else.", "Has NPCs in its seats.", "Fixed to the map: bases, docks, buildings.", "Belongs to an addon or a mission, without a crew.", "Spawned by a script, or not known."};
static const ImVec4 kOwnColors[] = {ImVec4(0.38f, 0.82f, 1, 1), ImVec4(0.55f, 0.72f, 1, 1), ImVec4(1, 0.72f, 0.35f, 1), ImVec4(0.62f, 0.84f, 0.6f, 1), ImVec4(0.8f, 0.68f, 1, 1), ImVec4(0.7f, 0.73f, 0.78f, 1)};
struct VehOwner { int group = OWN_OTHER; std::string who; };
static VehOwner OwnerOf(int id);
static void VehicleList() {
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##vf", "Name, ID, microcontroller or owner", S.vehFilter, sizeof S.vehFilter);
    if (!S.snap) { ImGui::TextWrapped("%s", S.status.c_str()); return; }
    if (S.snap->vehicles.empty()) ImGui::TextWrapped(W.direct ? S.snap->empty ? "The world has vehicles, but none close enough to be loaded." : "No active vehicles. Spawn one and it will show up here." : "No active vehicles. Spawn one, stay near it, then press F5.");
    bool pick = false;
    ImGui::BeginChild("vl");
    auto* dl = ImGui::GetWindowDrawList();
    std::vector<std::pair<VehOwner, std::shared_ptr<const Vehicle>>> all; for (auto& q : S.snap->vehicles) all.push_back({OwnerOf(q->id), q});
    std::stable_sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.first.group < b.first.group; });
    int group = -1;
    for (auto& e : all) {
        auto& v = e.second;
        std::string mcs;
        for (auto& m : v->mcs) if (!m.name.empty() && mcs.find(m.name) == std::string::npos) mcs += (mcs.empty() ? "" : ", ") + m.name;
        std::string head = VehName(*v);
        if (!Match(head + Fmt(" %d ", v->id) + mcs + " " + kOwnNames[e.first.group], S.vehFilter)) continue;
        if (group != e.first.group) { group = e.first.group; ImGui::TextColored(kOwnColors[group], "%s", kOwnNames[group]); Tip("%s", kOwnTips[group]); }
        bool sel = S.live.veh && S.live.veh->bodies[0].addr == v->bodies[0].addr;
        ImGui::PushID((void*)v->bodies[0].addr);
        ImVec2 p = ImGui::GetCursorScreenPos();
        float lh = ImGui::GetTextLineHeight();
        if (ImGui::Selectable("##v", sel, 0, ImVec2(0, lh * 2 + 8))) { W.selVeh = v->bodies[0].addr; W.selMc = -1; S.selMc = -1; S.selComp = 0; S.selElem = 0; S.mapZoom = 0; S.mapBody = 0; S.problemsAt = 0; pick = true; }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
            ImGui::BeginTooltip();
            ImGui::Text("%s", head.c_str()); ImGui::TextColored(cDim, "%s  |  %s", v->id >= 0 ? Fmt("ID %d", v->id).c_str() : "Not in the world's vehicle list: open in the editor, or a preview", HexA(v->addr).c_str());
            ImGui::TextColored(cDim, "%d bodies, %d blocks, %d wires, mass %.1f", (int)v->bodies.size(), (int)v->comps.size(), v->links, v->mass);
            if (!e.first.who.empty()) ImGui::TextColored(cDim, "%s", e.first.who.c_str());
            for (auto& m : v->mcs) ImGui::BulletText("%s", m.name.c_str());
            ImGui::EndTooltip();
        }
        ImGui::PushClipRect(p, ImVec2(p.x + ImGui::GetContentRegionAvail().x, p.y + lh * 2 + 8), true);
        dl->AddText(ImVec2(p.x + 6, p.y + 3), ImGui::GetColorU32(ImGuiCol_Text), head.c_str());
        std::string n = Fmt("%d blocks", (int)v->comps.size());
        dl->AddText(ImVec2(p.x + ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(n.c_str()).x - 6, p.y + 3), ImGui::GetColorU32(cDim), n.c_str());
        dl->AddText(ImVec2(p.x + 6, p.y + lh + 5), ImGui::GetColorU32(cDim), mcs.empty() ? "no microcontrollers" : mcs.c_str());
        ImGui::PopClipRect();
        ImGui::PopID();
    }
    ImGui::EndChild();
    if (pick) ImGui::CloseCurrentPopup();
}

// ---------------------------------------------------------------- tabs
static void Stat(const char* label, const std::string& val, float w) {
    const float fs = ImGui::GetFontSize(); ImVec2 p = ImGui::GetCursorScreenPos(), sz(w, fs * 3.3f); auto* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), ImGui::GetColorU32(ImGuiCol_TableHeaderBg), 6);
    dl->AddText(ImVec2(p.x + fs * 0.7f, p.y + fs * 0.4f), ImGui::GetColorU32(cDim), label);
    if (gHead) ImGui::PushFont(gHead); dl->AddText(ImVec2(p.x + fs * 0.7f, p.y + fs * 1.55f), ImGui::GetColorU32(ImGuiCol_Text), val.c_str()); if (gHead) ImGui::PopFont();
    ImGui::Dummy(sz);
}
static void CrewTable(const Vehicle& v);
#include "radarui.h"
static void SaveVehicle(int id, const std::string& name, bool open); static void SaveMenu(int id, const std::string& name, bool loaded);
static void VehicleEdit(const Vehicle& v); static void VehicleOnMap(const Vehicle& v);
#include "pipesui.h"
static void VehicleOverview(const Vehicle& v) {
    const float gap = ImGui::GetStyle().ItemSpacing.x, w = (ImGui::GetContentRegionAvail().x - gap * 6) / 7;
    int nodes = 0; for (auto& s : v.slots) nodes += s.exists;
    Stat("Vehicle ID", v.id >= 0 ? Fmt("%d", v.id) : "-", w); ImGui::SameLine();
    Stat("Blocks", Fmt("%d", (int)v.comps.size()), w); ImGui::SameLine();
    Stat("Bodies", Fmt("%d", (int)v.bodies.size()), w); ImGui::SameLine();
    Stat("Total mass", Fmt("%.1f", v.mass), w); ImGui::SameLine();
    Stat("Nodes", Fmt("%d", nodes), w); ImGui::SameLine();
    Stat("Wires", Fmt("%d", v.links), w); ImGui::SameLine();
    Stat("Controllers", Fmt("%d", (int)v.mcs.size()), w);
    const float all = ImGui::GetContentRegionAvail().x, fs = ImGui::GetFontSize(); const bool wide = all > fs * 44; const float col = wide ? (all - gap * 2) / 3 : 0;   // next to each other where there is room
    ImGui::BeginChild("ob", ImVec2(col, wide ? 0 : fs * 11));
    if (ImGui::Button("Save as file...")) SaveVehicle(v.id, v.name, false); Tip("Writes the vehicle as it is in the world into a vehicle file you can load at a workbench. You need no saved copy of it.");
    ImGui::SameLine(); if (ImGui::Button("Show on map")) VehicleOnMap(v); Tip("Goes to it on the World map.");
    ImGui::SeparatorText("Bodies");
    const ImGuiTableFlags tf = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY;
    float hh = wide ? 0 : std::min<float>((float)v.bodies.size() + 1.6f, 9) * ImGui::GetFrameHeight();
    if (ImGui::BeginTable(wide ? "bodiesw" : "bodies", wide ? 5 : 8, tf, ImVec2(0, hh))) {
        const std::pair<const char*, float> cols[] = {{"Body ID", 0.8f}, {"Blocks", 0.7f}, {"Voxels", 0.7f}, {"Mass", 0.8f}, {"Position x, y, z", 2.2f}, {"m/s", 0.7f}, {"Up vector", 1.6f}, {"Address", 1.6f}};
        for (int i = 0; i < 8; ++i) if (!wide || (i != 2 && i < 6)) ImGui::TableSetupColumn(wide && !i ? "ID" : cols[i].first, ImGuiTableColumnFlags_WidthStretch, !wide ? cols[i].second : i == 0 ? .5f : i == 1 ? .95f : i == 3 ? .85f : i == 4 ? 2.5f : .65f);
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < S.live.bodies.size() && i < v.bodies.size(); ++i) {
            auto& b = S.live.bodies[i];
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); if (wide) { if (Link(Fmt("%d", b.id), 100 + (int)i)) OpenMemory(b.addr); Tip("%d voxels, up %.2f, %.2f, %.2f\nClick to see it in memory, at %s.", b.voxels, b.m[4], b.m[5], b.m[6], HexA(b.addr).c_str()); } else ImGui::Text("%d", b.id);
            ImGui::TableNextColumn(); ImGui::Text("%d", v.bodies[i].comps);
            if (!wide) { ImGui::TableNextColumn(); ImGui::Text("%d", b.voxels); }
            ImGui::TableNextColumn(); ImGui::Text("%.1f", b.mass);
            ImGui::TableNextColumn(); ImGui::Text(wide ? "%.0f, %.0f, %.0f" : "%.2f, %.2f, %.2f", b.m[12], b.m[13], b.m[14]); if (wide) Tip("%.2f, %.2f, %.2f", b.m[12], b.m[13], b.m[14]);
            ImGui::TableNextColumn(); ImGui::Text("%.2f", b.speed()); Tip("Velocity %.2f, %.2f, %.2f m/s\nRotation %.3f, %.3f, %.3f rad/s", b.lin[0], b.lin[1], b.lin[2], b.ang[0], b.ang[1], b.ang[2]);
            if (wide) continue; ImGui::TableNextColumn(); ImGui::Text("%.2f, %.2f, %.2f", b.m[4], b.m[5], b.m[6]);
            ImGui::TableNextColumn(); if (Link(HexA(b.addr), (int)i)) OpenMemory(b.addr);
        }
        ImGui::EndTable();
    }
    ImGui::EndChild(); if (wide) ImGui::SameLine(); ImGui::BeginChild("om", ImVec2(col, wide ? 0 : fs * 11));
    const float y0 = ImGui::GetCursorPosY(); CrewTable(v); RadarOverview(v); if (ImGui::GetCursorPosY() == y0) { ImGui::SeparatorText("On board"); ImGui::PushTextWrapPos(0); ImGui::TextColored(cDim, "Nobody sits in it, and no radar has it in sight."); ImGui::PopTextWrapPos(); }
    ImGui::EndChild(); if (wide) ImGui::SameLine(); ImGui::BeginChild("oh", ImVec2(0, wide ? 0 : fs * 16));
    ImGui::SeparatorText("What it is made of");
    std::map<std::string, std::array<double, 2>> cnt;
    for (auto& c : v.comps) { auto& e = cnt[c.def->name.empty() ? c.cls : c.def->name]; e[0]++; e[1] += c.def->mass; }
    std::vector<std::pair<std::string, std::array<double, 2>>> l(cnt.begin(), cnt.end());
    std::sort(l.begin(), l.end(), [](auto& a, auto& b) { return a.second[0] > b.second[0]; });
    if (ImGui::BeginTable("hist", 4, tf, ImVec2(0, 0))) {
        ImGui::TableSetupColumn("Block type", ImGuiTableColumnFlags_WidthStretch, 1.6f); ImGui::TableSetupColumn("Count", ImGuiTableColumnFlags_WidthFixed, fs * 2.8f); ImGui::TableSetupColumn("Mass", ImGuiTableColumnFlags_WidthFixed, fs * 3.6f); ImGui::TableSetupColumn("Share", ImGuiTableColumnFlags_WidthStretch, .9f);
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        int id = 0;
        for (auto& e : l) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); if (Link(e.first, id++)) { snprintf(S.compFilter, sizeof S.compFilter, "%s", e.first.c_str()); S.hideBlocks = false; S.gotoTab = TAB_COMPS; }
            ImGui::TableNextColumn(); ImGui::Text("%.0f", e.second[0]);
            ImGui::TableNextColumn(); ImGui::Text("%.1f", e.second[1]);
            ImGui::TableNextColumn(); float f = (float)(e.second[0] / v.comps.size()); ImGui::ProgressBar(f, ImVec2(-1, ImGui::GetTextLineHeight()), Fmt(f < .0995f ? "%.1f%%" : "%.0f%%", f * 100).c_str());
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
}

static int gSortCol = 0; static bool gSortAsc = true;
static void TabComps(const Vehicle& v) {
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 20);
    ImGui::InputTextWithHint("##cf", "Search name, definition, type or custom name", S.compFilter, sizeof S.compFilter);
    Flow("Hide plain blocks", ImGui::GetFrameHeight()); ImGui::Checkbox("Hide plain blocks", &S.hideBlocks);
    Tip("Hides structural blocks, wedges and pyramids.");
    std::vector<int> rows;
    for (int i = 0; i < (int)v.comps.size(); ++i) {
        auto& c = v.comps[i];
        if (S.hideBlocks && c.cls == "block" && c.addr != S.selComp) continue;
        if (*S.compFilter && !Match(c.title() + " " + c.def->key + " " + c.cls, S.compFilter)) continue;
        rows.push_back(i);
    }
    ImGui::SameLine(); ImGui::TextColored(cDim, "%d of %d", (int)rows.size(), (int)v.comps.size());
    const bool slim = ImGui::GetContentRegionAvail().x < ImGui::GetFontSize() * 50;   // at the side of the 3D view: name, custom name and place are enough, the rest is one right-click on the header away
    if (!ImGui::BeginTable(slim ? "compsS" : "comps", 8, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Sortable | ImGuiTableFlags_Hideable | ImGuiTableFlags_Reorderable)) return;
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 3);
    ImGui::TableSetupColumn("Custom name", ImGuiTableColumnFlags_WidthStretch, 2);
    ImGui::TableSetupColumn("Engine class", ImGuiTableColumnFlags_WidthStretch | (slim ? ImGuiTableColumnFlags_DefaultHide : 0), 1.6f);
    ImGui::TableSetupColumn("Definition", ImGuiTableColumnFlags_WidthStretch | (slim ? ImGuiTableColumnFlags_DefaultHide : 0), 2);
    ImGui::TableSetupColumn("Body", ImGuiTableColumnFlags_WidthStretch | (slim ? ImGuiTableColumnFlags_DefaultHide : 0), 0.7f);
    ImGui::TableSetupColumn("Voxel", ImGuiTableColumnFlags_WidthStretch, 1.3f);
    ImGui::TableSetupColumn("Mass", ImGuiTableColumnFlags_WidthStretch | (slim ? ImGuiTableColumnFlags_DefaultHide : 0), 0.7f);
    ImGui::TableSetupColumn("Address", ImGuiTableColumnFlags_WidthStretch | (slim ? ImGuiTableColumnFlags_DefaultHide : 0), 1.6f);
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableHeadersRow();
    if (auto* sp = ImGui::TableGetSortSpecs()) if (sp->SpecsCount) { gSortCol = sp->Specs[0].ColumnIndex; gSortAsc = sp->Specs[0].SortDirection == ImGuiSortDirection_Ascending; }
    auto cmp = [&](int a, int b) -> int {
        auto &x = v.comps[a], &y = v.comps[b];
        switch (gSortCol) {
            case 0: return x.def->name.compare(y.def->name);
            case 1: return x.custom.compare(y.custom);
            case 2: return x.cls.compare(y.cls);
            case 3: return x.def->key.compare(y.def->key);
            case 4: return x.body - y.body;
            case 5: return x.pos.y != y.pos.y ? x.pos.y - y.pos.y : x.pos.z != y.pos.z ? x.pos.z - y.pos.z : x.pos.x - y.pos.x;
            case 6: return x.def->mass < y.def->mass ? -1 : x.def->mass > y.def->mass;
            default: return x.addr < y.addr ? -1 : x.addr > y.addr;
        }
    };
    std::stable_sort(rows.begin(), rows.end(), [&](int a, int b) { int r = cmp(a, b); return gSortAsc ? r < 0 : r > 0; });
    ImGuiListClipper cl;
    cl.Begin((int)rows.size());
    int want = -1;
    if (S.scrollComp) for (int r = 0; r < (int)rows.size(); ++r) if (v.comps[rows[r]].addr == S.selComp) want = r;
    if (want >= 0) cl.IncludeItemByIndex(want);
    while (cl.Step())
        for (int r = cl.DisplayStart; r < cl.DisplayEnd; ++r) {
            auto& c = v.comps[rows[r]];
            ImGui::PushID(rows[r]);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (ImGui::Selectable(c.def->name.empty() ? c.cls.c_str() : c.def->name.c_str(), c.addr == S.selComp, ImGuiSelectableFlags_SpanAllColumns)) SelectComp(v, rows[r], false);
            if (r == want) { ImGui::SetScrollHereY(0.4f); S.scrollComp = false; }
            ImGui::TableNextColumn(); ImGui::TextUnformatted(c.custom.c_str());
            ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%s", c.cls.c_str());
            ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%s", c.def->key.c_str());
            ImGui::TableNextColumn(); ImGui::Text("%d", v.bodies[c.body].id);
            ImGui::TableNextColumn(); ImGui::Text("%d, %d, %d", c.pos.x, c.pos.y, c.pos.z);
            ImGui::TableNextColumn(); ImGui::Text("%.4g", c.def->mass);
            ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%s", HexA(c.addr).c_str());
            ImGui::PopID();
        }
    ImGui::EndTable();
}

// Changing values, further down (memui.h, mcui.h)
static bool EditOn(); static void MemBar(bool table); static void SlotEdit(const Slot& s, const Val& now); static void LetGoButton(); static bool AnyHeld(); static void StateButton(u64 obj, const std::string& title);
static void TabNodes(const Vehicle& v) {
    MemBar(false); if (AnyHeld()) { ImGui::SameLine(); LetGoButton(); }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 17);
    ImGui::InputTextWithHint("##sf", "Search block or node label", S.slotFilter, sizeof S.slotFilter);
    ImGui::SameLine(); ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
    const char* kinds[] = {"All types", "On/Off", "Number", "Composite", "Video", "Audio", "Electric", "Fluid", "Torque", "Rope"};
    ImGui::Combo("##kind", &S.kindFilter, kinds, 10, 10);
    Flow("Wired only", ImGui::GetFrameHeight()); ImGui::Checkbox("Wired only", &S.onlyLinked);
    Flow("Active only", ImGui::GetFrameHeight()); ImGui::Checkbox("Active only", &S.onlyActive);
    Tip("Only nodes that are currently on or not zero.");
    std::vector<int> rows;
    for (int i = 0; i < (int)v.slots.size(); ++i) {
        auto& s = v.slots[i];
        if (!s.exists || (S.kindFilter && s.kind != S.kindFilter - 1)) continue;
        if (S.onlyLinked && s.source < 0 && s.targets.empty()) continue;
        if (S.onlyActive && !Active(SlotVal(i), s.kind)) continue;
        if (*S.slotFilter && !Match(SlotName(v, i), S.slotFilter)) continue;
        rows.push_back(i);
    }
    ImGui::SameLine(); ImGui::TextColored(cDim, "%d nodes", (int)rows.size());
    const bool edit = EditOn();
    const bool slim = ImGui::GetContentRegionAvail().x < ImGui::GetFontSize() * (edit ? 62 : 46);
    if (!ImGui::BeginTable(slim ? edit ? "nodesSE" : "nodesS" : edit ? "nodesE" : "nodes", edit ? 7 : 6, ImGuiTableFlags_Hideable | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Sortable)) return;
    ImGui::TableSetupColumn("Block", ImGuiTableColumnFlags_WidthStretch, 2);
    ImGui::TableSetupColumn("Node", ImGuiTableColumnFlags_WidthStretch, 1.8f);
    ImGui::TableSetupColumn("Dir", ImGuiTableColumnFlags_WidthFixed, 38);
    ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthStretch | (slim ? ImGuiTableColumnFlags_DefaultHide : 0), 0.9f);
    ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 2);
    ImGui::TableSetupColumn("Connected to", ImGuiTableColumnFlags_WidthStretch | (slim && edit ? ImGuiTableColumnFlags_DefaultHide : 0), slim ? 1.8f : 2.6f);
    if (edit) ImGui::TableSetupColumn("Change", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoSort, ImGui::GetFontSize() * 16.5f);
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableHeadersRow();
    if (auto* sp = ImGui::TableGetSortSpecs()) if (sp->SpecsCount) {
        int col = sp->Specs[0].ColumnIndex; bool asc = sp->Specs[0].SortDirection == ImGuiSortDirection_Ascending;
        auto key = [&](int i) -> std::string { auto& s = v.slots[i]; return col == 0 ? v.comps[s.comp].title() : col == 1 ? s.label : col == 3 ? std::string(1, 'a' + s.kind) : col == 5 ? (s.source >= 0 ? SlotName(v, s.source) : s.targets.empty() ? "~" : SlotName(v, s.targets[0])) : s.output ? "b" : "a"; };
        if (col == 4) std::stable_sort(rows.begin(), rows.end(), [&](int a, int b) { float x = SlotVal(a).num, y = SlotVal(b).num; return asc ? x < y : x > y; });
        else {
            std::vector<std::pair<std::string, int>> ks;
            for (int r : rows) ks.push_back({key(r), r});
            std::stable_sort(ks.begin(), ks.end(), [&](auto& a, auto& b) { return asc ? a.first < b.first : a.first > b.first; });
            for (size_t i = 0; i < ks.size(); ++i) rows[i] = ks[i].second;
        }
    }
    int want = -1;
    if (S.scrollSlot) for (int r = 0; r < (int)rows.size(); ++r) if (v.slots[rows[r]].addr == S.selSlot) want = r;
    ImGuiListClipper cl;
    cl.Begin((int)rows.size());
    if (want >= 0) cl.IncludeItemByIndex(want);
    while (cl.Step())
        for (int r = cl.DisplayStart; r < cl.DisplayEnd; ++r) {
            int i = rows[r];
            auto& s = v.slots[i];
            ImGui::PushID(i);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (ImGui::Selectable(v.comps[s.comp].title().c_str(), s.addr == S.selSlot, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap)) { S.selSlot = s.addr; SelectComp(v, s.comp, true); }
            if (r == want) { ImGui::SetScrollHereY(0.4f); S.scrollSlot = false; }
            if (ImGui::BeginPopupContextItem("m")) { WatchMenu(SlotName(v, i), &s, nullptr); if (ImGui::MenuItem("Show in memory")) OpenMemory(s.addr); ImGui::EndPopup(); }
            ImGui::TableNextColumn(); ImGui::TextUnformatted(s.label.c_str());
            ImGui::TableNextColumn(); ImGui::TextColored(cDim, s.output ? "out" : "in");
            ImGui::TableNextColumn(); ImGui::TextColored(KindColor(s.kind), "%s", KindName(s.kind));
            ImGui::TableNextColumn(); ValueCell(SlotVal(i), s.kind);
            ImGui::TableNextColumn();
            int other = s.source >= 0 ? s.source : s.targets.empty() ? -1 : s.targets[0];
            if (other >= 0) {
                std::string t = std::string(s.source >= 0 ? "from " : "to ") + SlotName(v, other) + (s.targets.size() > 1 ? Fmt("  (+%d more)", (int)s.targets.size() - 1) : "");
                if (Link(t, 1)) { S.selSlot = v.slots[other].addr; S.scrollSlot = true; SelectComp(v, v.slots[other].comp, true); *S.slotFilter = 0; S.kindFilter = 0; S.onlyActive = false; }
            } else if (s.kind <= K_AUDIO) ImGui::TextColored(cDim, "-");
            if (edit) { ImGui::TableNextColumn(); StateButton(v.comps[s.comp].addr, v.comps[s.comp].title()); ImGui::SameLine(); SlotEdit(s, SlotVal(i)); }
            ImGui::PopID();
        }
    ImGui::EndTable();
}

// ---------------------------------------------------------------- block map
struct MapCache {
    const Vehicle* v = nullptr;
    int body = -1, axis = -1, layer = 0;
    bool all = false;
    int u0 = 0, v0 = 0, w = 0, h = 0, l0 = 0, l1 = 0;
    std::vector<int> cell, depth;
} gMap;
static void MapAxes(V3i p, int axis, int& u, int& w, int& d) {  // top, side, front
    if (axis == 0) { u = p.x; w = -p.z; d = p.y; }
    else if (axis == 1) { u = p.z; w = -p.y; d = p.x; }
    else { u = p.x; w = -p.y; d = -p.z; }
}
static ImU32 ClassColor(const Comp& c) {
    if (c.cls == "block") return IM_COL32(96, 104, 116, 255);
    u32 h = 2166136261u;
    for (char x : c.cls) h = (h ^ (u8)x) * 16777619u;
    float r, g, b;
    ImGui::ColorConvertHSVtoRGB((h % 360) / 360.f, 0.62f, 0.92f, r, g, b);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, b, 1));
}
static ID3D11Device* gDev; static ID3D11DeviceContext* gCtx; static IDXGISwapChain* gSwap; static ID3D11RenderTargetView* gRtv;
static Map3D gMap3;
static void Map2DOr3D() {
    static const char* n[] = {"3D view", "Top view", "Side view", "Front view"}; int at = S.map3d ? 0 : S.mapAxis + 1; ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6.6f);
    if (ImGui::Combo("##dim", &at, n, 4)) { S.map3d = at == 0; if (at) { S.mapAxis = at - 1; S.mapZoom = 0; } } Tip("In 3D, or flat from one side.");
}
static void BuildFrom(const Vehicle& v); static bool BuildOpen(); static void BuildShow();
#include "mapui.h"
static void TabMap(const Vehicle& v) {
    if (S.map3d) { TabMap3D(v); return; }
    S.mapBody = std::min(std::max(S.mapBody, 0), (int)v.bodies.size() - 1);
    float fs = ImGui::GetFontSize();
    Map2DOr3D(); Flow("", fs * 11);
    ImGui::SetNextItemWidth(fs * 11);
    if (ImGui::BeginCombo("##body", Fmt("Body %d (%d blocks)", v.bodies[S.mapBody].id, v.bodies[S.mapBody].comps).c_str())) {
        for (int i = 0; i < (int)v.bodies.size(); ++i) if (ImGui::Selectable(Fmt("Body %d (%d blocks)", v.bodies[i].id, v.bodies[i].comps).c_str(), i == S.mapBody)) { S.mapBody = i; S.mapZoom = 0; }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    MapCache& M = gMap;
    if (M.v != &v || M.body != S.mapBody || M.axis != S.mapAxis || M.layer != S.mapLayer || M.all != S.mapAll) {
        bool newView = M.v != &v || M.body != S.mapBody || M.axis != S.mapAxis;
        int u1 = -99999, v1 = -99999; M.u0 = M.v0 = M.l0 = 99999; M.l1 = -99999;
        std::vector<std::array<int, 4>> pts;
        for (int i = 0; i < (int)v.comps.size(); ++i) {
            auto& c = v.comps[i];
            if (c.body != S.mapBody) continue;
            for (auto& q : Footprint(c, v.mcs)) {
                int a, b, d; MapAxes(c.world(q), S.mapAxis, a, b, d);
                pts.push_back({{a, b, d, i}});
                M.u0 = std::min(M.u0, a); u1 = std::max(u1, a); M.v0 = std::min(M.v0, b); v1 = std::max(v1, b); M.l0 = std::min(M.l0, d); M.l1 = std::max(M.l1, d);
            }
        }
        if (pts.empty() || u1 - M.u0 > 4000 || v1 - M.v0 > 4000) { M.w = M.h = 0; M.cell.clear(); }
        else {
            if (newView) S.mapLayer = (M.l0 + M.l1) / 2;
            M.w = u1 - M.u0 + 1; M.h = v1 - M.v0 + 1;
            M.cell.assign((size_t)M.w * M.h, -1); M.depth.assign((size_t)M.w * M.h, -999999);
            for (auto& p : pts) {
                if (!S.mapAll && p[2] != S.mapLayer) continue;
                size_t k = (size_t)(p[1] - M.v0) * M.w + (p[0] - M.u0);
                if (p[2] >= M.depth[k]) { M.depth[k] = p[2]; M.cell[k] = p[3]; }
            }
        }
        M.v = &v; M.body = S.mapBody; M.axis = S.mapAxis; M.layer = S.mapLayer; M.all = S.mapAll;
    }
    if (!S.mapAll) { ImGui::SetNextItemWidth(fs * 9); ImGui::SliderInt("##layer", &S.mapLayer, M.l0, M.l1, "Layer %d"); Flow("All layers", fs * 1.6f); }
    ImGui::Checkbox("All layers", &S.mapAll); Flow("Paint", fs * 1.6f);
    ImGui::Checkbox("Paint", &S.mapPaint); Flow("Wires", fs * 1.6f);
    ImGui::Checkbox("Wires", &S.mapWires); Flow("Fit");
    if (ImGui::Button("Fit")) S.mapZoom = 0;
    ImVec2 p0 = ImGui::GetCursorScreenPos(), sz = ImGui::GetContentRegionAvail();
    if (sz.x < 50 || sz.y < 50) return;
    ImGui::InvisibleButton("map", sz, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    bool hov = ImGui::IsItemHovered();
    auto* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, ImVec2(p0.x + sz.x, p0.y + sz.y), IM_COL32(14, 17, 22, 255), 4);
    if (!M.w) return;
    if (S.mapZoom <= 0) {
        S.mapZoom = std::min(40.f, std::min(sz.x / (M.w + 2), sz.y / (M.h + 2)));
        S.mapPan = ImVec2((sz.x - M.w * S.mapZoom) / 2, (sz.y - M.h * S.mapZoom) / 2);
    }
    ImGuiIO& io = ImGui::GetIO();
    if (hov && io.MouseWheel) {
        float z = std::max(0.5f, std::min(80.f, S.mapZoom * powf(1.2f, io.MouseWheel)));
        ImVec2 m(io.MousePos.x - p0.x, io.MousePos.y - p0.y);
        S.mapPan = ImVec2(m.x - (m.x - S.mapPan.x) * z / S.mapZoom, m.y - (m.y - S.mapPan.y) * z / S.mapZoom);
        S.mapZoom = z;
    }
    if (ImGui::IsItemActive() && (ImGui::IsMouseDragging(ImGuiMouseButton_Right, 0) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0) || ImGui::IsMouseDragging(ImGuiMouseButton_Left, 5))) { S.mapPan.x += io.MouseDelta.x; S.mapPan.y += io.MouseDelta.y; }
    float z = S.mapZoom, ox = p0.x + S.mapPan.x, oy = p0.y + S.mapPan.y;
    dl->PushClipRect(p0, ImVec2(p0.x + sz.x, p0.y + sz.y), true);
    int xa = std::max(0, (int)((p0.x - ox) / z)), xb = std::min(M.w - 1, (int)((p0.x + sz.x - ox) / z)), ya = std::max(0, (int)((p0.y - oy) / z)), yb = std::min(M.h - 1, (int)((p0.y + sz.y - oy) / z));
    float gap = z >= 5 ? 1.f : 0.f;
    for (int y = ya; y <= yb; ++y)
        for (int x = xa; x <= xb;) {
            int c = M.cell[(size_t)y * M.w + x], d = M.depth[(size_t)y * M.w + x], x1 = x + 1;
            if (gap == 0) while (x1 <= xb && M.cell[(size_t)y * M.w + x1] == c) ++x1;  // merge runs when zoomed far out
            if (c >= 0) {
                ImU32 col = S.mapPaint ? (v.comps[c].color | 0xFF000000u) : ClassColor(v.comps[c]);
                if (S.mapAll && M.l1 > M.l0) {
                    float f = 0.45f + 0.55f * (d - M.l0) / (M.l1 - M.l0);
                    ImVec4 q = ImGui::ColorConvertU32ToFloat4(col); col = ImGui::ColorConvertFloat4ToU32(ImVec4(q.x * f, q.y * f, q.z * f, 1));
                }
                dl->AddRectFilled(ImVec2(ox + x * z, oy + y * z), ImVec2(ox + x1 * z - gap, oy + (y + 1) * z - gap), col);
                if (v.comps[c].addr == S.selComp) dl->AddRect(ImVec2(ox + x * z - 1, oy + y * z - 1), ImVec2(ox + x1 * z + 1, oy + (y + 1) * z + 1), IM_COL32(255, 255, 255, 255), 0, 0, 2);
            }
            x = x1;
        }
    auto at = [&](V3i p) { int a, b, d; MapAxes(p, S.mapAxis, a, b, d); return ImVec2(ox + (a - M.u0 + 0.5f) * z, oy + (b - M.v0 + 0.5f) * z); };
    if (S.mapWires)
        for (auto& s : v.slots) {
            if (s.source < 0 || s.body != S.mapBody || v.slots[s.source].body != S.mapBody) continue;
            auto& o = v.slots[s.source];
            bool hot = v.comps[s.comp].addr == S.selComp || v.comps[o.comp].addr == S.selComp;
            ImVec4 k = KindColor(s.kind); k.w = hot ? 1.f : S.selComp ? 0.35f : 0.8f;
            ImVec2 a = at(o.pos), b = at(s.pos);
            dl->AddLine(a, b, ImGui::ColorConvertFloat4ToU32(k), hot ? 2.5f : 1.3f);
            dl->AddCircleFilled(b, hot ? 4.f : 2.5f, ImGui::ColorConvertFloat4ToU32(k));
        }
    if (hov) {
        int x = (int)floorf((io.MousePos.x - ox) / z), y = (int)floorf((io.MousePos.y - oy) / z);
        if (x >= 0 && y >= 0 && x < M.w && y < M.h) {
            int c = M.cell[(size_t)y * M.w + x];
            if (c >= 0) {
                auto& cp = v.comps[c];
                ImGui::SetTooltip("%s\n%s\nvoxel %d, %d, %d", cp.title().c_str(), cp.cls.c_str(), cp.pos.x, cp.pos.y, cp.pos.z);
                if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && io.MouseDragMaxDistanceSqr[0] < 25) SelectComp(v, c, true);
            }
        }
    }
    dl->PopClipRect();
}

static void TabProblems(const Vehicle& v) {
    double t = ImGui::GetTime();
    if ((S.problemsAt == 0 || t - S.problemsAt > 2) && S.B && !W.paused) {
        auto B = S.B;
        S.problems = FindProblems(v, [&](const Slot& s) { return SlotVal((int)(&s - v.slots.data())); }, [&](const McPin& p) { return B->pinValue(p); });
        S.problemsAt = t;
    }
    int n[3] = {};
    for (auto& p : S.problems) n[p.severity]++;
    ImGui::TextColored(n[2] ? cBad : cGood, n[2] == 1 ? "%d error" : "%d errors", n[2]); ImGui::SameLine();
    ImGui::TextColored(n[1] ? cWarn : cDim, n[1] == 1 ? "%d warning" : "%d warnings", n[1]); ImGui::SameLine();
    ImGui::Checkbox(Fmt("Show %d notes (unconnected inputs)", n[0]).c_str(), &S.showInfo);
    ImGui::SameLine(); ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##pf", "Filter", S.probFilter, sizeof S.probFilter);
    if (!n[2] && !n[1] && !S.showInfo) { ImGui::Dummy(ImVec2(0, 10)); ImGui::TextColored(cDim, "No NaN or infinite values, overlapping blocks or mismatched wires right now. Checked every 2 seconds."); return; }
    ImGui::BeginChild("pl");
    std::vector<int> rows;
    for (int i = 0; i < (int)S.problems.size(); ++i) if ((S.problems[i].severity || S.showInfo) && Match(S.problems[i].what, S.probFilter)) rows.push_back(i);
    ImGuiListClipper cl; cl.Begin((int)rows.size());
    while (cl.Step()) for (int r = cl.DisplayStart; r < cl.DisplayEnd; ++r) {
        auto& p = S.problems[rows[r]];
        ImGui::PushID(r);
        ImGui::TextColored(p.severity == 2 ? cBad : p.severity ? cWarn : cDim, p.severity == 2 ? "ERROR" : p.severity ? "WARN " : "note ");
        ImGui::SameLine(ImGui::GetFontSize() * 4);
        if (ImGui::Selectable(p.what.c_str())) {
            if (p.comp >= 0 && p.comp < (int)v.comps.size()) SelectComp(v, p.comp, true);
            if (p.mc >= 0 && p.mc < (int)v.mcs.size()) { S.selMc = p.mc; if (p.elem >= 0 && p.elem < (int)v.mcs[p.mc].elems.size()) S.selElem = v.mcs[p.mc].elems[p.elem].addr; S.gotoTab = TAB_MC; }
            else if (p.slot >= 0 && p.slot < (int)v.slots.size()) { S.selSlot = v.slots[p.slot].addr; S.scrollSlot = true; S.gotoTab = TAB_NODES; }
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
}

static void TabWatch() {
    std::lock_guard<std::mutex> g(W.mu);
    if (W.watches.empty()) { ImGui::PushTextWrapPos(ImGui::GetFontSize() * 40); ImGui::TextColored(cDim, "Nothing watched yet. Right-click any node or microcontroller element and choose \"Add to watch list\" to plot it here."); ImGui::PopTextWrapPos(); return; }
    if (ImGui::Button("Export CSV")) {
        std::string o; size_t n = 0;
        for (auto& w : W.watches) { o += (o.empty() ? "" : ",") + Csv(w.name); n = std::max(n, w.hist.size()); }
        for (size_t r = 0; r < n; ++r) { o += "\r\n"; for (size_t k = 0; k < W.watches.size(); ++k) { auto& h = W.watches[k].hist; if (k) o += ","; size_t skip = n - h.size(); if (r >= skip) o += Fmt("%.7g", h[r - skip]); } }
        SaveFile("watch-" + Stamp() + ".csv", o + "\r\n");
    }
    ImGui::SameLine(); if (ImGui::Button("Clear all")) { W.watches.clear(); return; }
    int kill = -1;
    ImGui::BeginChild("wl");
    for (int i = 0; i < (int)W.watches.size(); ++i) {
        auto& w = W.watches[i];
        ImGui::PushID(w.uid);
        ImGui::Separator();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(w.name.c_str()); ImGui::SameLine();
        if (w.alive) ImGui::TextColored(cAccent, "%.6g", w.last); else ImGui::TextColored(cBad, "object is gone (despawned or edited)");
        ImGui::SameLine(); ImGui::TextColored(cDim, "min %.5g  max %.5g", w.mn, w.mx);
        ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::GetFontSize() * 9);
        if (ImGui::SmallButton("Reset")) { w.hist.clear(); w.any = false; }
        ImGui::SameLine(); if (ImGui::SmallButton("Remove")) kill = i;
        std::vector<float> h(w.hist.begin(), w.hist.end());
        if (h.size() > 1) {
            float lo = *std::min_element(h.begin(), h.end()), hi = *std::max_element(h.begin(), h.end()), pad = std::max((hi - lo) * 0.1f, 1e-3f);
            ImGui::PlotLines("##p", h.data(), (int)h.size(), 0, nullptr, lo - pad, hi + pad, ImVec2(-1, ImGui::GetFontSize() * 5));
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
    if (kill >= 0) W.watches.erase(W.watches.begin() + kill);
}

// ---------------------------------------------------------------- raw memory
static std::string Describe(u64 q) {
    if (!S.proc) return {};
    if (auto* c = S.proc->classOf(q)) return "class " + c->cls;
    if (q >= S.proc->base && q < S.proc->base + S.proc->imgSize) return Fmt("%s+0x%llX", S.proc->exe.c_str(), (unsigned long long)(q - S.proc->base));
    if (!Proc::isPtr(q)) return {};
    u64 v;
    if (!S.proc->read(q, &v, 8)) return {};
    if (auto* c = S.proc->classOf(v)) return "-> " + c->cls;
    char t[48] = {}; S.proc->read(q, t, 47);
    int n = 0; while (t[n] >= 32 && t[n] < 127) ++n;
    if (n >= 3 && (t[n] == 0 || n == 47)) return "-> \"" + std::string(t, n) + "\"";
    return "-> data";
}
#include "memui.h"
#include "codeui.h"
#include "stateui.h"
#include "mcui.h"
static bool SidePanelOn();
static void TabMemory() {
    ImGui::AlignTextToFramePadding(); ImGui::Text("Address"); ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 11);
    ImGui::InputText("##a", S.memAddr, sizeof S.memAddr, ImGuiInputTextFlags_CharsHexadecimal);
    ImGui::SameLine(); ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
    static const int sizes[] = {0x100, 0x400, 0x1000, 0x4000};
    if (ImGui::BeginCombo("##s", Fmt("%d bytes", S.memSize).c_str())) { for (int s : sizes) if (ImGui::Selectable(Fmt("%d bytes", s).c_str(), s == S.memSize)) S.memSize = s; ImGui::EndCombo(); }
    ImGui::SameLine(); ImGui::BeginDisabled(S.memBack.empty());
    if (ImGui::Button("Back")) { snprintf(S.memAddr, sizeof S.memAddr, "%llX", (unsigned long long)S.memBack.back()); S.memBack.pop_back(); }
    ImGui::EndDisabled();
    if (auto v = S.live.veh) {  // shortcuts, and never start on an empty page
        auto go = [&](u64 to) { if (*S.memAddr) S.memBack.push_back(strtoull(S.memAddr, nullptr, 16)); snprintf(S.memAddr, sizeof S.memAddr, "%llX", (unsigned long long)to); };
        u64 veh = v->addr ? v->addr : v->bodies[0].addr;
        if (!*S.memAddr && !ImGui::IsAnyItemActive()) go(veh);
        ImGui::SameLine(0, ImGui::GetFontSize());
        if (ImGui::Button("Vehicle")) go(veh);
        ImGui::SameLine(); if (ImGui::Button("Main body")) go(v->bodies[0].addr);
        ImGui::SameLine(); ImGui::BeginDisabled(!S.selComp); if (ImGui::Button("Selected block")) go(S.selComp); ImGui::EndDisabled();
    }
    if (!ME.on) { ImGui::SameLine(0, ImGui::GetFontSize()); if (ImGui::GetContentRegionAvail().x < ImGui::GetFontSize() * 8) ImGui::NewLine(); }
    MemBar(true);
    u64 a = strtoull(S.memAddr, nullptr, 16) & ~7ull;
    if (!S.proc || !a) { ImGui::TextColored(cDim, "Select a vehicle, use the Memory button on any object, or type an address."); return; }
    std::vector<u8> d(S.memSize);
    u8 probe;
    if (!S.proc->read(a, &probe, 1)) { ImGui::TextColored(cBad, "This address is not readable."); return; }
    static size_t edits = 0; const bool fresh = edits != ME.done.size(); edits = ME.done.size();  // show own changes while paused
    if (W.paused && !fresh && S.memLast == a && S.memPrev.size() == d.size()) d = S.memPrev;
    else S.proc->readLoose(a, d.data(), d.size());
    double t = ImGui::GetTime();
    if (S.memLast != a || S.memPrev.size() != d.size()) S.memChanged.assign(d.size() / 4, -10);
    else for (size_t i = 0; i < d.size() / 4; ++i) if (memcmp(&d[i * 4], &S.memPrev[i * 4], 4)) S.memChanged[i] = t;
    S.memPrev = d; S.memLast = a;
    std::string head = Describe(a); if (auto* c = S.proc->classOf(S.proc->ptr(a))) head = c->cls;
    std::map<u32, std::string> names;
    for (auto& f : kFields) if (head == f.cls) names[f.off] = f.name;
    if (head.find("vehicle_component_") != std::string::npos) for (auto& n : std::initializer_list<std::pair<u32, const char*>>{{0x18, "voxel x, y"}, {0x20, "voxel z"}, {0x28, "body"}, {0x30, "rotation"}, {0x58, "definition"}, {0x60, "colors"}, {0xA8, "custom name"}, {0xB8, "logic slots"}, {0xD0, "fluid slots"}, {0xE8, "torque slots"}, {0x100, "electric slots"}}) names[n.first] = n.second;
    if (S.live.veh && a == S.live.veh->addr) { head = "vehicle"; for (auto& n : std::initializer_list<std::pair<u32, const char*>>{{0x0, "bodies"}, {NL::V_FLUID, "pipe runs"}, {NL::V_TORQUE, "shafts"}, {NL::V_ELECTRIC, "electric networks"}}) names[n.first] = n.second; }
    if (head == "c_scene_vehicle_component_water") for (auto& n : std::initializer_list<std::pair<u32, const char*>>{{NL::W_ROOM, "room"}, {NL::W_TANK + NL::C_CAP, "capacity / 10 l"}, {NL::W_TANK + NL::C_TOTAL, "contents / 10 l"}, {NL::W_TANK + NL::C_TEMP, "temperature"}}) names[n.first] = n.second;
    // which functions use which bytes
    Objects();
    const int oc = ClassAt(a); if (oc >= 0 && CU.map->cls[oc].name.compare(0, 26, "c_scene_vehicle_component_") == 0) for (auto it = names.begin(); it != names.end();) it = it->first < 0x130 ? names.erase(it) : std::next(it); std::unordered_map<int, std::vector<const cm::Field*>> used; std::map<int, float> running;
    if (oc >= 0) {
        auto& m = *CU.map;
        for (auto& f : FieldsOf(oc)) { if (f.off >= S.memSize) break; used[f.off / 8].push_back(&f); std::string n = f.obj >= 0 ? ClsShort(f.obj) : FieldName(oc, f.off); if (n.compare(0, 5, "paint") == 0 || n.compare(0, 4, "glow") == 0) { if (f.off & 3) continue; n = n.substr(0, n.rfind(' ')); } if (!n.empty()) names[f.off] = n; }
        if (CU.result) { auto it = CU.result->byObject.find(a); if (it != CU.result->byObject.end()) for (int i : it->second) { auto& x = CU.result->recs[i]; int f = m.slotFn(x.cls, x.slot); if (x.rate > 0 && f >= 0) running[f] += x.rate; }
            if (!m.cls[oc].vt) for (auto& x : CU.result->recs) if (x.hot && CU.objName.count(x.self)) { int c = m.fnOf((u32)(x.from - S.proc->base)); if (c >= 0 && m.fns[c].cls == oc) running[c] = std::max(running[c], x.rate); } }
        // what a running function calls on the same object runs too
        for (int round = 0; round < 3; ++round) for (auto& q : std::map<int, float>(running)) for (auto& c : m.fns[q.first].calls) if (c.self == 1) { auto t = m.fnAt.find(c.to); if (t != m.fnAt.end()) running.emplace(t->second, q.second); }
        Objects();
        if (!SidePanelOn()) { Heading(ClsShort(oc).c_str()); ImGui::SameLine(); ImGui::AlignTextToFramePadding(); if (ImGui::SmallButton("Open class")) OpenClass(oc); if (ImGui::CollapsingHeader("Functions running on it", ImGuiTreeNodeFlags_DefaultOpen)) CallsOn(a, 7); }
        if (m.cls[oc].size > S.memSize) ImGui::TextColored(cDim, "The object has %d bytes. Show more to see all of it.", m.cls[oc].size);
    } else ImGui::Text("%s", head.c_str());
    if (gMono) ImGui::PushFont(gMono);
    if (ImGui::BeginTable("mem", oc >= 0 ? 7 : 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable)) {
        ImGui::TableSetupColumn("Offset", ImGuiTableColumnFlags_WidthStretch, 0.9f); ImGui::TableSetupColumn("Hex", ImGuiTableColumnFlags_WidthStretch, 2.3f);
        ImGui::TableSetupColumn("Int32 x2", ImGuiTableColumnFlags_WidthStretch, 2.2f); ImGui::TableSetupColumn("Float x2", ImGuiTableColumnFlags_WidthStretch, 1.8f);
        ImGui::TableSetupColumn("Field", ImGuiTableColumnFlags_WidthStretch, 2.3f); ImGui::TableSetupColumn("Points to", ImGuiTableColumnFlags_WidthStretch, 1.7f);
        if (oc >= 0) ImGui::TableSetupColumn("Used by", ImGuiTableColumnFlags_WidthStretch, 3.0f);
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        ImGuiListClipper cl; cl.Begin((int)d.size() / 8);
        while (cl.Step()) for (int r = cl.DisplayStart; r < cl.DisplayEnd; ++r) {
            u64 q; int i2[2]; float f2[2];
            memcpy(&q, &d[r * 8], 8); memcpy(i2, &d[r * 8], 8); memcpy(f2, &d[r * 8], 8);
            ImGui::TableNextRow();
            float age = (float)(t - std::max(S.memChanged[r * 2], S.memChanged[r * 2 + 1]));
            if (age < 1) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ImGui::GetColorU32(ImVec4(0.98f, 0.75f, 0.3f, 0.35f * (1 - age))));
            ImGui::TableNextColumn(); const float y0 = ImGui::GetCursorScreenPos().y - ImGui::GetStyle().CellPadding.y; ImGui::TextColored(cDim, "+%03X", r * 8);
            const u64 at = a + r * 8;
            ImGui::PushID(r);
            ImGui::TableNextColumn(); MemCell(at, MT_HEX8, &d[r * 8], q ? Fmt("%016llX", (unsigned long long)q) : "0", !q, -1);
            auto pair = [&](int type, const std::string& x, const std::string& y) {
                ImGui::TableNextColumn();
                if (!ME.on) { ImGui::TextColored(q ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : cDim, "%s, %s", x.c_str(), y.c_str()); return; }
                float sp = ImGui::GetStyle().ItemSpacing.x, w = (ImGui::GetContentRegionAvail().x - sp) / 2;
                MemCell(at, type, &d[r * 8], x, !i2[0], w); ImGui::SameLine(0, sp); MemCell(at + 4, type, &d[r * 8 + 4], y, !i2[1], w);
            };
            pair(MT_I32, Fmt("%d", i2[0]), Fmt("%d", i2[1]));
            auto ff = [](float f) { return f != 0 && (fabsf(f) < 1e-6f || fabsf(f) > 1e9f || BadF(f)) ? std::string("-") : Fmt("%.5g", f); };
            pair(MT_F32, ff(f2[0]), ff(f2[1]));
            ImGui::TableNextColumn();
            std::string nm; for (int k = 0; k < 8; ++k) { auto it = names.find(r * 8 + k); if (it != names.end()) nm += (nm.empty() ? "" : ", ") + it->second; }
            ImGui::TextColored(cGood, "%s", nm.c_str());
            ImGui::TableNextColumn();
            std::string s = Describe(q);
            if (s.compare(0, 2, "->") == 0) { if (Link(s, r)) OpenMemory(q); } else ImGui::TextColored(cDim, "%s", s.c_str());
            if (oc >= 0) {
                ImGui::TableNextColumn();
                auto u = used.find(r);
                if (u != used.end()) {
                    std::map<int, u8> fl; for (auto* f : u->second) for (auto& x : f->users) fl[x.fn] |= x.flags;
                    std::string hot, cold; int nh = 0, nc = 0; std::set<std::string> seen;
                    for (auto& x : fl) { bool h = running.count(x.first); std::string n = FnName(x.first); if (!seen.insert(n).second) continue; if (x.second & cm::A_WRITE) n += "*"; int& k = h ? nh : nc; std::string& o = h ? hot : cold; if (k++ < (h ? 3 : 2)) o += (o.empty() ? "" : ", ") + n; }
                    if (nh > 3) hot += Fmt(" +%d", nh - 3);
                    if (nc > 2) cold += Fmt(" +%d", nc - 2);
                    ImGui::BeginGroup();
                    if (!hot.empty()) { ImGui::TextColored(cGood, "%s", hot.c_str()); if (!cold.empty()) ImGui::SameLine(); }
                    if (!cold.empty()) ImGui::TextColored(cDim, "%s", cold.c_str());
                    ImGui::EndGroup();
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
                        ImGui::BeginTooltip(); int n = 0;
                        for (auto* f : u->second) for (auto& x : f->users) { if (n++ > 30) break; auto h = running.find(x.fn); ImGui::TextColored(cDim, "+%03X", f->off); ImGui::SameLine(ImGui::GetFontSize() * 3.5f); ImGui::TextColored(x.flags & cm::A_WRITE ? cWarn : cDim, "%s", x.flags & cm::A_WRITE ? x.flags & cm::A_READ ? "read, write" : "write" : x.flags & cm::A_READ ? "read" : "address"); ImGui::SameLine(ImGui::GetFontSize() * 10); ImGui::TextColored(h != running.end() ? cGood : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%s%s", FnFull(x.fn).c_str(), h != running.end() ? Fmt("   %.0f/s", h->second).c_str() : ""); }
                        ImGui::TextColored(cDim, "* writes it. Green runs on this object now, while recording. Click to open one."); ImGui::EndTooltip();
                    }
                    if (ImGui::IsItemClicked()) ImGui::OpenPopup("us");
                    if (gMono) ImGui::PopFont();
                    if (ImGui::BeginPopup("us")) { for (auto& x : fl) { ImGui::PushID(x.first); if (ImGui::MenuItem(FnFull(x.first).c_str(), x.second & cm::A_WRITE ? "writes" : "reads")) OpenFn(x.first); ImGui::PopID(); } ImGui::EndPopup(); }
                    if (gMono) ImGui::PushFont(gMono);
                }
            }
            if (ImGui::IsMouseReleased(1) && ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(ImVec2(0, y0), ImVec2(1e6f, y0 + ImGui::GetTextLineHeight() + 2 * ImGui::GetStyle().CellPadding.y), false)) { ME.popAddr = at; ME.popOff = 0; ME.popHold = false; ME.popOpen = ME.popFill = true; ME.popErr.clear(); }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (gMono) ImGui::PopFont();
    MemPopup();
}

// ---------------------------------------------------------------- HTTP listeners
struct HttpPort { int port; std::string from; };
static struct {
    int side = HTTP_SERVER;
    bool jump = true;            // bring the tab of `side` to the front
    int selOf[2] = {0, 0};       // listener id per side
    char port[8] = "8080", name[64] = "", filter[128] = "", reply[8192] = "", test[256] = "/test?speed=12.5&gear=3";
    int replyFor = 0;
    u64 selReq = 0;
    bool follow = true, freeze = false;
    std::string err, testReply;
    double scanAt = -100, addonAt = -100;
    std::vector<HttpPort> found[2];   // ports used by addon and microcontroller scripts
    std::vector<HttpReq> frozen;
} HU;
static const char* SideFn[2] = {"server.httpGet", "async.httpGet"};

// Ports written as a plain number in server.httpGet(...) or async.httpGet(...) calls.
static void PortsIn(const std::string& script, int side, const std::string& from, std::vector<HttpPort>& out) {
    const std::string fn = SideFn[side];
    for (size_t p = 0; (p = script.find(fn, p)) != std::string::npos;) {
        p += fn.size();
        auto skip = [&](size_t q) { while (q < script.size() && isspace((u8)script[q])) ++q; return q; };
        size_t q = skip(p);
        if (q >= script.size() || script[q] != '(') continue;
        q = skip(q + 1);
        size_t d = q;
        while (d < script.size() && isdigit((u8)script[d])) ++d;
        size_t c = skip(d);
        if (d == q || d - q > 5 || c >= script.size() || script[c] != ',') continue;
        int port = atoi(script.substr(q, d - q).c_str());
        bool have = port < 1 || port > 65535;
        for (auto& f : out) have |= f.port == port;
        if (!have) out.push_back({port, from});
    }
}
// Microcontrollers are read from the game's memory, addons from the player's missions folder.
static void MmPorts(std::vector<HttpPort>& out);   // mcmakeui.h: the board in the MC creator
static void FindScriptPorts(double t) {
    HU.found[HTTP_CLIENT].clear(); MmPorts(HU.found[HTTP_CLIENT]);
    if (S.snap) for (auto& v : S.snap->vehicles) for (auto& m : v->mcs) for (auto& e : m.elems) PortsIn(e.script, HTTP_CLIENT, m.name, HU.found[HTTP_CLIENT]);

    static std::mutex am; static std::vector<HttpPort> ready; static std::atomic<bool> busy{false};
    { std::lock_guard<std::mutex> g(am); HU.found[HTTP_SERVER] = ready; }
    if (busy || t - HU.addonAt < 10) return;
    HU.addonAt = t; busy = true;
    std::thread([] {
        std::vector<HttpPort> out;
        wchar_t base[MAX_PATH] = L"";
        GetEnvironmentVariableW(L"APPDATA", base, MAX_PATH);
        std::wstring dir = std::wstring(base) + L"\\Stormworks\\data\\missions\\";
        WIN32_FIND_DATAW f;
        HANDLE h = FindFirstFileW((dir + L"*").c_str(), &f);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || f.cFileName[0] == '.') continue;
                FILE* in = _wfopen((dir + f.cFileName + L"\\script.lua").c_str(), L"rb");
                if (!in) continue;
                std::string d; char b[16384];
                for (size_t n; (n = fread(b, 1, sizeof b, in)) > 0 && d.size() < (8u << 20);) d.append(b, n);
                fclose(in);
                char name[MAX_PATH * 3] = "";
                WideCharToMultiByte(CP_UTF8, 0, f.cFileName, -1, name, sizeof name, nullptr, nullptr);
                PortsIn(d, HTTP_SERVER, name, out);
            } while (FindNextFileW(h, &f));
            FindClose(h);
        }
        { std::lock_guard<std::mutex> g(am); ready = out; }
        busy = false;
    }).detach();
}
static std::string Ago(double s) { return s < 1 ? "now" : s < 60 ? Fmt("%.0f s ago", s) : s < 3600 ? Fmt("%.0f min ago", s / 60) : Fmt("%.1f h ago", s / 3600); }

static HttpPort gHttpAdd{0, ""};
static int gHttpRemove = 0;
static void HttpSidePanel(int side) {
    int& picked = HU.selOf[side];
    if (gHttpAdd.port) { HU.err = H.add(side, gHttpAdd.port, gHttpAdd.from); gHttpAdd.port = 0; }
    if (gHttpRemove) { H.remove(gHttpRemove); gHttpRemove = 0; picked = 0; }
    float fs = ImGui::GetFontSize();
    double t = HttpHub::now();
    if (t - HU.scanAt > 2) { HU.scanAt = t; FindScriptPorts(t); }

    // ---- left: listeners
    ImGui::BeginChild("hl", ImVec2(fs * 15, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
    ImGui::TextColored(cDim, "Add listener");
    ImGui::SetNextItemWidth(fs * 4);
    bool go = ImGui::InputTextWithHint("##port", "Port", HU.port, sizeof HU.port, ImGuiInputTextFlags_CharsDecimal | ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-fs * 3.6f);
    go |= ImGui::InputTextWithHint("##name", "Name (optional)", HU.name, sizeof HU.name, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    go |= ImGui::Button("Add", ImVec2(-1, 0));
    if (go) {
        HU.err = H.add(side, atoi(HU.port), HU.name);
        if (HU.err.empty()) { HU.name[0] = 0; std::lock_guard<std::mutex> g(H.mu); picked = H.listeners.back().id; }
    }
    if (!HU.err.empty()) { ImGui::PushStyleColor(ImGuiCol_Text, cBad); ImGui::TextWrapped("%s", HU.err.c_str()); ImGui::PopStyleColor(); }
    ImGui::Separator();

    std::lock_guard<std::mutex> g(H.mu);
    bool head = false, none = true;
    HttpPort addFound{0, ""};
    for (auto& f : HU.found[side]) {
        bool have = false;
        for (auto& l : H.listeners) have |= l.port == f.port && l.side == side;
        if (have) continue;
        if (!head) { ImGui::TextColored(cDim, side == HTTP_SERVER ? "Used by your addons" : "Used by loaded scripts"); head = true; }
        ImGui::PushID(f.port);
        if (ImGui::SmallButton("Add")) addFound = f;
        ImGui::SameLine(); ImGui::Text("%d", f.port); ImGui::SameLine(); ImGui::TextColored(cDim, "%s", f.from.c_str());
        ImGui::PopID();
    }
    if (head) ImGui::Separator();
    HttpListener *L = nullptr, *first = nullptr;
    for (auto& l : H.listeners) {
        if (l.side != side) continue;
        none = false;
        if (!first) first = &l;
        ImGui::PushID(l.id);
        bool on = l.on;
        if (ImGui::Checkbox("##on", &on)) { l.on = on; H.changed(); }
        Tip(on ? "Turn this listener off" : "Turn this listener on");
        ImGui::SameLine();
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x, lh = ImGui::GetTextLineHeight();
        if (ImGui::Selectable("##l", picked == l.id, 0, ImVec2(0, lh * 2 + 6))) { picked = l.id; HU.selReq = 0; HU.testReply.clear(); }
        auto* d = ImGui::GetWindowDrawList();
        ImGui::PushClipRect(p, ImVec2(p.x + w, p.y + lh * 2 + 8), true);
        d->AddCircleFilled(ImVec2(p.x + 9, p.y + 3 + lh / 2), 4, ImGui::GetColorU32(l.error ? cBad : l.open ? cGood : cDim));
        d->AddText(ImVec2(p.x + 20, p.y + 2), ImGui::GetColorU32(ImGuiCol_Text), (std::to_string(l.port) + (l.name.empty() ? "" : "  " + l.name)).c_str());
        std::string sub = l.error ? "port in use" : !l.on ? "off" : Fmt("%llu requests, %.1f/s", (unsigned long long)l.count, l.rate(t));
        d->AddText(ImVec2(p.x + 20, p.y + lh + 4), ImGui::GetColorU32(l.error ? cBad : cDim), sub.c_str());
        ImGui::PopClipRect();
        ImGui::PopID();
        if (picked == l.id) L = &l;
    }
    if (none) ImGui::TextWrapped("No listeners yet. Add the port your %s uses in %s(port, request).", side == HTTP_SERVER ? "addon" : "microcontroller", SideFn[side]);
    if (!L && first) { L = first; picked = L->id; }
    ImGui::EndChild();
    ImGui::SameLine();

    // ---- right: the selected listener
    ImGui::BeginChild("hr");
    int removeId = 0;
    if (!L) {
        ImGui::Dummy(ImVec2(0, 8));
        ImGui::TextColored(cDim, "%s", side == HTTP_SERVER ? "For addon scripts: server.httpGet" : "For microcontroller scripts: async.httpGet"); Tip("Every request shows up here. Your reply arrives in the script's httpReply(port, request, reply).");
    } else {
        ImGui::Text("http://localhost:%d", L->port); ImGui::SameLine();
        ImGui::TextColored(L->error ? cBad : L->open ? cGood : cDim, "%s", L->state.empty() ? "Starting" : L->state.c_str());
        if (L->error) Tip("Close the other program or use a different port. This keeps retrying every 3 seconds.");
        if (ImGui::SmallButton("Copy Lua")) {
            ImGui::SetClipboardText(Fmt(side == HTTP_SERVER
                ? "t=0\nfunction onTick(game_ticks)\n t=t+1\n if t%%30==0 then\n  server.httpGet(%d,\"/data?players=\"..#server.getPlayers()..\"&time=\"..server.getTimeMillisec())\n end\nend\nfunction httpReply(port,request,reply)\n -- reply holds the text set in the listener\nend\n"
                : "t=0\nfunction onTick()\n t=t+1\n if t%%30==0 then\n  async.httpGet(%d,\"/data?a=\"..input.getNumber(1)..\"&b=\"..input.getNumber(2))\n end\nend\nfunction httpReply(port,request,reply)\n -- reply holds the text set in the listener\nend\n", L->port).c_str());
            Toast("Lua example copied");
        }
        Tip(side == HTTP_SERVER ? "Copies a small addon script that sends two numbers to this port twice a second." : "Copies a small microcontroller script that sends two numbers to this port twice a second.");
        ImGui::SameLine(); if (ImGui::SmallButton("Clear data")) { L->count = 0; L->recent.clear(); L->latest.clear(); L->dropped = 0; int id = L->id; auto& log = H.log[side]; log.erase(std::remove_if(log.begin(), log.end(), [&](const HttpReq& r) { return r.listener == id; }), log.end()); HU.frozen.clear(); HU.selReq = 0; }
        ImGui::SameLine(); if (ImGui::SmallButton("Remove listener")) removeId = L->id;
        HttpListener* twin = H.twin(*L);
        ImGui::SameLine();
        ImGui::BeginDisabled(twin != nullptr);
        bool move = ImGui::SmallButton(side == HTTP_SERVER ? "Move to Client" : "Move to Server");
        ImGui::EndDisabled();
        if (twin) {
            // Both sides use this port. The game marks its requests in no way, so the path has to tell them apart.
            static int pathFor = 0; static char path[128];
            if (pathFor != L->id) { snprintf(path, sizeof path, "%s", L->path.c_str()); pathFor = L->id; }
            const char* them = side == HTTP_SERVER ? "client" : "server";
            bool rest = L->path.empty() && !twin->path.empty();
            ImGui::AlignTextToFramePadding();
            if (rest) ImGui::TextColored(cDim, "The %s side takes %s on this port. This one gets the rest, or only", them, twin->path.c_str());
            else ImGui::TextColored(L->path.empty() ? cWarn : cDim, "The %s side uses this port too. Paths for this listener start with", them);
            Tip("The game sends addon and microcontroller requests in exactly the same way. Give one of the two listeners a path, for example /addon. The other one gets the rest.");
            ImGui::SameLine(); ImGui::SetNextItemWidth(fs * 8);
            if (ImGui::InputTextWithHint("##path", side == HTTP_SERVER ? "/addon" : "/vehicle", path, sizeof path)) { L->path = path; H.changed(); }
        } else {
            auto uses = [&](int s) -> const HttpPort* { for (auto& f : HU.found[s]) if (f.port == L->port) return &f; return nullptr; };
            if (auto* f = uses(1 - side)) {
                const char *who = side == HTTP_SERVER ? "microcontroller" : "addon", *where = side == HTTP_SERVER ? "Client" : "Server";
                ImGui::PushStyleColor(ImGuiCol_Text, cWarn);
                if (uses(side)) ImGui::TextWrapped("The %s \"%s\" uses this port too. Add the port on the %s side as well to keep the two apart.", who, f->from.c_str(), where);
                else ImGui::TextWrapped("The %s \"%s\" uses this port with %s, so it belongs on the %s side.", who, f->from.c_str(), SideFn[1 - side], where);
                ImGui::PopStyleColor();
            }
        }
        if (move) { int id = L->id; if (H.move(*L)) { HU.selOf[1 - side] = id; HU.side = 1 - side; HU.jump = true; } }

        if (ImGui::CollapsingHeader("Reply and test")) {
            if (HU.replyFor != L->id) { snprintf(HU.reply, sizeof HU.reply, "%s", L->reply.c_str()); HU.replyFor = L->id; }
            ImGui::TextColored(cDim, "Text sent back to the game");
            if (ImGui::InputTextMultiline("##reply", HU.reply, sizeof HU.reply, ImVec2(-1, fs * 4))) { L->reply = HU.reply; H.changed(); }
            ImGui::SetNextItemWidth(-fs * 6);
            ImGui::InputText("##test", HU.test, sizeof HU.test);
            ImGui::SameLine();
            static std::atomic<bool> busy{false};
            static std::mutex tm; static std::string result; static bool fresh = false;
            ImGui::BeginDisabled(busy || !L->open);
            if (ImGui::Button("Send test", ImVec2(-1, 0))) {
                busy = true;
                std::string target = HU.test[0] == '/' ? HU.test : std::string("/") + HU.test;
                if (twin && target.compare(0, L->path.size(), L->path)) target = L->path + target;   // so that it lands here
                std::thread([port = L->port, target] { std::string r = HttpTest(port, target); { std::lock_guard<std::mutex> q(tm); result = r; fresh = true; } busy = false; }).detach();
            }
            ImGui::EndDisabled();
            { std::lock_guard<std::mutex> q(tm); if (fresh) { HU.testReply = result; fresh = false; } }
            if (!HU.testReply.empty()) { ImGui::TextColored(cDim, "Reply received:"); ImGui::SameLine(); ImGui::TextWrapped("%s", HU.testReply.c_str()); }
        }

        if (ImGui::BeginTabBar("ht")) {
            if (ImGui::BeginTabItem("Requests")) {
                ImGui::SetNextItemWidth(fs * 13);
                ImGui::InputTextWithHint("##hf", "Filter", HU.filter, sizeof HU.filter);
                ImGui::SameLine();
                if (ImGui::Checkbox("Freeze", &HU.freeze)) HU.frozen.assign(H.log[side].begin(), H.log[side].end());
                Tip("Holds the list still so you can read it. New requests are still received.");
                ImGui::SameLine(); ImGui::Checkbox("Follow newest", &HU.follow);
                std::vector<const HttpReq*> rows;
                auto take = [&](const HttpReq& r) { if (r.listener == L->id && Match(r.target + " " + r.body, HU.filter)) rows.push_back(&r); };
                if (HU.freeze) for (auto& r : HU.frozen) take(r); else for (auto& r : H.log[side]) take(r);
                ImGui::SameLine(); ImGui::TextColored(cDim, "%d shown", (int)rows.size());
                ImGui::SameLine();
                if (ImGui::SmallButton("Save CSV")) {
                    std::string o = "time,method,path,parameters,body\r\n";
                    for (auto* r : rows) { std::string q; for (auto& p : r->params) q += (q.empty() ? "" : "&") + p.first + "=" + p.second; o += r->clock + "," + Csv(r->method) + "," + Csv(r->path) + "," + Csv(q) + "," + Csv(r->body) + "\r\n"; }
                    SaveFile(Fmt("http-%s-%d-", side == HTTP_SERVER ? "server" : "client", L->port) + Stamp() + ".csv", o);
                }
                const HttpReq* sel = nullptr;
                for (auto* r : rows) if (r->id == HU.selReq) sel = r;
                float av = ImGui::GetContentRegionAvail().y;
                if (ImGui::BeginTable("reqs", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY, ImVec2(0, sel ? av * 0.55f : av))) {
                    ImGui::TableSetupColumn("Time", ImGuiTableColumnFlags_WidthFixed, fs * 6);
                    ImGui::TableSetupColumn("Method", ImGuiTableColumnFlags_WidthFixed, fs * 3.4f);
                    ImGui::TableSetupColumn("Path", ImGuiTableColumnFlags_WidthStretch, 1);
                    ImGui::TableSetupColumn("Parameters", ImGuiTableColumnFlags_WidthStretch, 2.6f);
                    ImGui::TableSetupScrollFreeze(0, 1);
                    ImGui::TableHeadersRow();
                    ImGuiListClipper cl; cl.Begin((int)rows.size());
                    while (cl.Step()) for (int i = cl.DisplayStart; i < cl.DisplayEnd; ++i) {
                        auto& r = *rows[i];
                        ImGui::PushID((int)r.id);
                        ImGui::TableNextRow(); ImGui::TableNextColumn();
                        if (ImGui::Selectable(r.clock.c_str(), r.id == HU.selReq, ImGuiSelectableFlags_SpanAllColumns | (ImGuiSelectableFlags)ImGuiSelectableFlags_SelectOnClick)) { HU.selReq = r.id == HU.selReq ? 0 : r.id; if (HU.selReq) HU.follow = false; }
                        ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%s", r.method.c_str());
                        ImGui::TableNextColumn(); ImGui::TextUnformatted(r.path.c_str());
                        ImGui::TableNextColumn();
                        std::string q; for (auto& p : r.params) { if (q.size() > 300) break; q += (q.empty() ? "" : "  ") + p.first + "=" + p.second; }
                        if (q.empty() && !r.body.empty()) q = Fmt("body, %d bytes", (int)r.body.size());
                        ImGui::TextUnformatted(q.c_str());
                        ImGui::PopID();
                    }
                    if (HU.follow && !HU.freeze) ImGui::SetScrollY(ImGui::GetScrollMaxY() + 100);
                    ImGui::EndTable();
                }
                if (sel) {
                    ImGui::AlignTextToFramePadding(); ImGui::TextColored(cDim, "%s, %d characters", sel->clock.c_str(), (int)sel->target.size());
                    ImGui::SameLine(); if (ImGui::SmallButton("Copy URL")) { ImGui::SetClipboardText(sel->target.c_str()); Toast("URL copied"); }
                    ImGui::BeginChild("rd", ImVec2(0, 0), ImGuiChildFlags_Borders);
                    ImGui::TextWrapped("%s %s", sel->method.c_str(), sel->target.c_str());
                    if (!sel->params.empty() && ImGui::BeginTable("rp", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
                        ImGui::TableSetupColumn("k"); ImGui::TableSetupColumn("v", ImGuiTableColumnFlags_WidthStretch);
                        for (auto& p : sel->params) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextColored(cAccent, "%s", p.first.c_str()); ImGui::TableNextColumn(); ImGui::TextWrapped("%s", p.second.c_str()); }
                        ImGui::EndTable();
                    }
                    if (!sel->body.empty()) { ImGui::SeparatorText("Body"); ImGui::TextWrapped("%s", sel->body.c_str()); }
                    ImGui::EndChild();
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Latest values")) {
                if (L->latest.empty()) ImGui::TextColored(cDim, "No parameters received yet. Values sent as /path?name=value show up here with a live plot.");
                if (L->dropped) ImGui::TextColored(cWarn, "Only the first 1000 parameter names are kept.");
                if (!L->latest.empty() && ImGui::BeginTable("lv", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY)) {
                    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.2f);
                    ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 1.4f);
                    ImGui::TableSetupColumn("History", ImGuiTableColumnFlags_WidthStretch, 2.4f);
                    ImGui::TableSetupColumn("Min / max", ImGuiTableColumnFlags_WidthStretch, 1.4f);
                    ImGui::TableSetupColumn("Updated", ImGuiTableColumnFlags_WidthStretch, 0.9f);
                    ImGui::TableSetupScrollFreeze(0, 1);
                    ImGui::TableHeadersRow();
                    std::vector<std::pair<const std::string*, const HttpLatest*>> rows;
                    for (auto& e : L->latest) rows.push_back({&e.first, &e.second});
                    ImGuiListClipper cl; cl.Begin((int)rows.size());
                    while (cl.Step()) for (int i = cl.DisplayStart; i < cl.DisplayEnd; ++i) {
                        auto& x = *rows[i].second;
                        ImGui::PushID(i);
                        ImGui::TableNextRow(ImGuiTableRowFlags_None, fs * 2);
                        ImGui::TableNextColumn(); ImGui::TextUnformatted(rows[i].first->c_str());
                        ImGui::TableNextColumn(); ImGui::TextColored(x.number ? cAccent : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%s", x.text.c_str());
                        ImGui::TableNextColumn();
                        if (x.number && x.hist.size() > 1) {
                            std::vector<float> h(x.hist.begin(), x.hist.end());
                            float lo = *std::min_element(h.begin(), h.end()), hi = *std::max_element(h.begin(), h.end()), pad = std::max((hi - lo) * 0.1f, 1e-3f);
                            ImGui::PlotLines("##h", h.data(), (int)h.size(), 0, nullptr, lo - pad, hi + pad, ImVec2(-1, fs * 1.8f));
                        }
                        ImGui::TableNextColumn(); if (!x.hist.empty()) ImGui::TextColored(cDim, "%.5g / %.5g", x.mn, x.mx);
                        ImGui::TableNextColumn(); ImGui::TextColored(t - x.at > 5 ? cWarn : cDim, "%s", Ago(t - x.at).c_str());
                        ImGui::PopID();
                    }
                    ImGui::EndTable();
                }
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::EndChild();
    // add/remove take the lock themselves, so they run after it is released
    gHttpAdd = addFound; gHttpRemove = removeId;
}
static void TabHttp() {
    static bool opened = false;
    if (!opened) {                   // start on the side that is in use
        opened = true;
        std::lock_guard<std::mutex> g(H.mu);
        bool used[2] = {};
        for (auto& l : H.listeners) used[l.side] = true;
        if (used[HTTP_CLIENT] && !used[HTTP_SERVER]) HU.side = HTTP_CLIENT;
    }
    if (!ImGui::BeginTabBar("sides")) return;
    static const char* names[2] = {"Server (addon)", "Client (microcontroller)"};
    for (int side = 0; side < 2; ++side) {
        if (!ImGui::BeginTabItem(names[side], nullptr, HU.jump && HU.side == side ? ImGuiTabItemFlags_SetSelected : 0)) continue;
        if (HU.jump) { if (HU.side == side) HU.jump = false; }
        else if (HU.side != side) { HU.side = side; HU.selReq = 0; HU.freeze = false; HU.frozen.clear(); HU.testReply.clear(); HU.err.clear(); }
        HttpSidePanel(side);
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}

// ---------------------------------------------------------------- inspector (right side)
static void Inspector(const Vehicle& v) {
    const Comp* c = nullptr;
    int ci = -1;
    for (int i = 0; i < (int)v.comps.size(); ++i) if (v.comps[i].addr == S.selComp) { c = &v.comps[i]; ci = i; }
    if (!c) { ImGui::TextWrapped("Select a block in the list, the node table or the map to see its live state."); return; }
    if (gHead) ImGui::PushFont(gHead); ImGui::TextWrapped("%s", c->title().c_str()); if (gHead) ImGui::PopFont();
    ImGui::TextColored(cDim, "%s, class %s", c->def->key.c_str(), c->cls.c_str());
    if (!c->def->desc.empty()) { ImGui::PushStyleColor(ImGuiCol_Text, cDim); ImGui::TextWrapped("%s", c->def->desc.c_str()); ImGui::PopStyleColor(); }
    if (ImGui::SmallButton("Memory")) OpenMemory(c->addr);
    ImGui::SameLine(); if (ImGui::SmallButton("Map")) { S.mapBody = c->body; S.mapZoom = 0; S.gotoTab = TAB_MAP; }
    if (c->mc >= 0) { ImGui::SameLine(); if (ImGui::SmallButton("Controller")) { S.selMc = c->mc; S.gotoTab = TAB_MC; } }
    ImGui::SameLine(); if (ImGui::SmallButton("Class")) { int k = ClassAt(c->addr); if (k >= 0) OpenClass(k); else Toast(CU.map ? "Class not found" : "Still reading the game's classes"); }
    if (ImGui::BeginTable("kv", 2, ImGuiTableFlags_SizingFixedFit)) {
        auto row = [](const char* k, const std::string& s) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%s", k); ImGui::TableNextColumn(); ImGui::TextUnformatted(s.c_str()); };
        row("Address", HexA(c->addr));
        row("Body", Fmt("%d", v.bodies[c->body].id));
        row("Voxel", Fmt("%d, %d, %d", c->pos.x, c->pos.y, c->pos.z));
        row("Rotation", Fmt("%d %d %d / %d %d %d / %d %d %d", c->rot[0], c->rot[1], c->rot[2], c->rot[3], c->rot[4], c->rot[5], c->rot[6], c->rot[7], c->rot[8]));
        row("Size", Fmt("%d voxel%s, mass %.4g", (int)Footprint(*c, v.mcs).size(), Footprint(*c, v.mcs).size() == 1 ? "" : "s", c->def->mass));
        ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextColored(cDim, "Paint"); ImGui::TableNextColumn();
        ImVec4 col = ImGui::ColorConvertU32ToFloat4(c->color); ImGui::ColorButton("##col", ImVec4(col.x, col.y, col.z, 1), ImGuiColorEditFlags_NoBorder, ImVec2(30, ImGui::GetTextLineHeight()));
        ImGui::EndTable();
    }
    static bool internal = false;
    int shown = 0, hidden = 0;
    for (int i = c->slot0; i < c->slot0 + c->slotN; ++i) (v.slots[i].exists ? shown : hidden)++;
    if (shown + hidden) {
        ImGui::SeparatorText("Nodes");
        if (hidden) ImGui::Checkbox(Fmt("Show %d unused internal slots", hidden).c_str(), &internal);
        for (int i = c->slot0; i < c->slot0 + c->slotN; ++i) {
            auto& s = v.slots[i];
            if (!s.exists && !internal) continue;
            ImGui::PushID(i);
            ImGui::TextColored(KindColor(s.kind), s.output ? "out" : "in "); ImGui::SameLine();
            bool open = ImGui::TreeNodeEx("n", (s.addr == S.selSlot ? ImGuiTreeNodeFlags_DefaultOpen : 0) | ImGuiTreeNodeFlags_SpanAvailWidth, "%s", s.exists ? s.label.c_str() : Fmt("(internal %s)", KindName(s.kind)).c_str());
            if (ImGui::BeginPopupContextItem("sm")) { WatchMenu(SlotName(v, i), &s, nullptr); if (ImGui::MenuItem("Show in memory")) OpenMemory(s.addr); ImGui::EndPopup(); }
            if (s.kind <= K_COMPOSITE) { ImGui::SameLine(); if (s.exists) ValueCell(SlotVal(i), s.kind); else if (S.B) ValueCell(S.B->slotValue(s), s.kind); }
            else { ImGui::SameLine(); ImGui::TextColored(cDim, "%s", KindName(s.kind)); }
            if (ME.on && s.exists && s.kind <= K_COMPOSITE) { ImGui::Indent(); SlotEdit(s, SlotVal(i)); ImGui::Unindent(); }
            if (open) {
                if (s.source >= 0 && Link("from " + SlotName(v, s.source), 0)) { S.selSlot = v.slots[s.source].addr; SelectComp(v, v.slots[s.source].comp, true); }
                for (int k = 0; k < (int)s.targets.size(); ++k) if (Link("to " + SlotName(v, s.targets[k]), k + 1)) { S.selSlot = v.slots[s.targets[k]].addr; SelectComp(v, v.slots[s.targets[k]].comp, true); }
                if (s.kind <= K_AUDIO && s.source < 0 && s.targets.empty()) ImGui::TextColored(cDim, "not connected");
                if (s.kind == K_COMPOSITE) CompositeTable(SlotVal(i));
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    }
    if (c->cls == "radar") { ReadRadars(); ImGui::SeparatorText("Targets on its composite"); if (!RadarTable(v, false, c->addr)) ImGui::TextColored(cDim, "none right now"); }
    if (S.B) {
        ImGui::SeparatorText("Internal state"); Tip("What this block remembers from tick to tick. Changes last until the game sets the value again, so tick Keep if it goes back.");
        StateTable(c->addr, c->title(), 0);
    }
    ImGui::SeparatorText("Functions running on it");
    CallsOn(c->addr, 12);
    (void)ci;
}

#include "worldui.h"
#include "dataui.h"
#include "radioui.h"
#include "netsui.h"
#include "playerui.h"
#include "perfui.h"
#include "filesui.h"
#include "guestui.h"
#include "buildui.h"
#include "formulas.h"
#include "mcfileui.h"
#include "luadefs.h"
#include "luaedit.h"
#include "openui.h"
#include "modsui.h"
#include "saveui.h"
static void VehicleEdit(const Vehicle& v) { if (BuildOpen()) { Toast("A file is open in the block editor. Close it first."); BuildShow(); } else BuildFrom(v); }
static void VehicleOnMap(const Vehicle& v) { if (gWorld) for (auto& k : gWorld->vehs) if (k.id == v.id) { ShowOnMap(SEL_VEH, k.addr, k.pos); return; } Toast("It is not in the world's list"); }
static bool BuildOpen() { return BU.open; }
static void BuildShow() { BU.show = true; gMap3.forget(); MU.shown.clear(); }

#include "hints.h"
#include "shell.h"
#include "mcmakeui.h"
static bool SidePanelOn() { return PF.inspector; }  // the Memory page always has something to show there

// ---------------------------------------------------------------- frame
static void Frame() {
    {
        std::lock_guard<std::mutex> g(W.mu);
        S.snap = W.snap; S.live = W.live; S.proc = W.proc; S.B = W.builder; S.status = W.status; S.error = W.error;
    }
    PullWorld();
    SwitchTick();
    MemHold(); SaveTick();
    OverlayTick();
    PlacesTick();
    if (!MU.art.lib) MU.art.lib = &gLib;
    if (!gDropped.empty()) { const std::string p = gDropped[0]; gDropped.clear(); OpenAny(p); }
    CodeTick();
    CodeGo();
    TraceTick();
    gArt.frame(gDev); MmBehind();
    if (S.gotoTab >= 0) { if (InEditor(S.gotoTab)) { gPage = TAB_OVERVIEW; EditorGoto(S.gotoTab); } else gPage = PageOf(S.gotoTab).id; S.gotoTab = -1; }
    const Page& pg = PageOf(gPage);
    const float fs = ImGui::GetFontSize();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const bool narrow = PF.narrow || vp->WorkSize.x < fs * 66;
    const float side = narrow ? fs * 3.3f : fs * 11.6f, foot = fs * 1.7f;
    ImGui::SetNextWindowPos(vp->WorkPos); ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0)); ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::Begin("main", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::BeginChild("side", ImVec2(side, vp->WorkSize.y - foot), 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse); 
    ImGui::PopStyleVar(2); Sidebar(side, narrow); ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0)); ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::SetCursorPos(ImVec2(side, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(fs * 0.9f, fs * 0.6f));
    ImGui::BeginChild("body", ImVec2(vp->WorkSize.x - side, vp->WorkSize.y - foot), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    Header(pg);
    auto v = S.live.veh;
    const bool file = gPage == TAB_OVERVIEW && BU.show && BU.open;
    W.wantNets = gPage == TAB_OVERVIEW && !file && EditorNets();
    bool chosen = gPage == TAB_MEMORY; if (v && S.selComp) for (auto& c : v->comps) chosen |= c.addr == S.selComp;
    const bool inspector = pg.inspector && PF.inspector && chosen && gPage != TAB_OVERVIEW;   // the vehicle editor has a place of its own for it
    const float right = inspector ? fs * 20 + ImGui::GetStyle().ItemSpacing.x : 0;
    ImGui::BeginChild("mid", ImVec2(ImGui::GetContentRegionAvail().x - right, 0));
    switch (gPage) {
        case TAB_OVERVIEW: VehicleEditor(v); break;
        case TAB_MAKE: TabMake(); break;
        case TAB_FILES: TabFiles(); break;
        case TAB_MODS: TabMods(); break;
        case TAB_WATCH: TabWatch(); break;
        case TAB_MEMORY: TabMemory(); break;
        case TAB_HTTP: TabHttp(); break;
        case TAB_PERF: TabPerf(); break;
        case TAB_OVERLAY: TabOverlay(); break;
        case TAB_WORLD: TabWorld(); break;
        case TAB_NPCS: TabNpcs(); break;
        case TAB_DATA: TabData(); break;
        case TAB_RADIOS: TabRadios(); break;
        case TAB_CLASSES: TabClasses(); break;
        case TAB_CALLS: TabCalls(); break;
        case TAB_PLAYER: TabPlayer(); break;
    }
    W.selMc = S.selMc;
    ImGui::EndChild();
    if (inspector) {
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.075f, 0.084f, 0.098f, 1));
        ImGui::BeginChild("insp", ImVec2(0, 0), ImGuiChildFlags_Borders);
        ImGui::PopStyleColor();
        if (gPage == TAB_MEMORY && MemSide()) {} else if (v) { EditScope copy(ED_COPY); Inspector(*v); } else ImGui::TextColored(cDim, "No block selected");
        ImGui::EndChild();
    }
    ImGui::EndChild();
    ImGui::SetCursorPos(ImVec2(0, vp->WorkSize.y - foot));
    ImGui::BeginChild("status", ImVec2(vp->WorkSize.x, foot), 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    StatusBar(foot);
    ImGui::EndChild();
    QuickJump();
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && GImGui->OpenPopupStack.Size) ImGui::ClosePopupToLevel(0, true);
    if (ImGui::GetTime() < S.toastUntil) {
        ImVec2 sz = ImGui::CalcTextSize(S.toast.c_str());
        ImVec2 p(vp->WorkPos.x + side + (vp->WorkSize.x - side - sz.x) / 2, vp->WorkPos.y + vp->WorkSize.y - foot - fs * 3);
        auto* d = ImGui::GetForegroundDrawList();
        d->AddRectFilled(ImVec2(p.x - 16, p.y - 10), ImVec2(p.x + sz.x + 16, p.y + sz.y + 10), IM_COL32(44, 49, 57, 250), 7);
        d->AddText(p, IM_COL32(232, 236, 241, 255), S.toast.c_str());
    }
    ImGui::End();
}

// ---------------------------------------------------------------- Direct3D 11 window
static UINT gRW, gRH;
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
static void MakeRtv() { ID3D11Texture2D* b = nullptr; gSwap->GetBuffer(0, IID_PPV_ARGS(&b)); if (b) { gDev->CreateRenderTargetView(b, nullptr, &gRtv); b->Release(); } }
static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (ImGui_ImplWin32_WndProcHandler(h, m, w, l)) return 1;
    if (m == WM_SIZE && w != SIZE_MINIMIZED) { gRW = LOWORD(l); gRH = HIWORD(l); return 0; }
    if (m == WM_GETMINMAXINFO) { ((MINMAXINFO*)l)->ptMinTrackSize = {1000, 600}; return 0; }
    if (m == WM_DROPFILES) { HDROP d = (HDROP)w; for (UINT i = 0, n = DragQueryFileW(d, 0xFFFFFFFF, nullptr, 0); i < n; ++i) { wchar_t p[4096]; if (DragQueryFileW(d, i, p, 4096)) gDropped.push_back(Narrow(p)); } DragFinish(d); return 0; }
    if (m == WM_CLOSE && McUnsaved() && MessageBoxW(h, L"The microcontroller you are working on is not saved. Close anyway?", L"SWQoL + Memory Live Editor", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return 0;
    if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int) {
    int argc = 0; LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring dump, inject; DWORD pid = 0; int startTab = -1;
    for (int i = 1; i < argc; ++i) {
        if (!wcscmp(argv[i], L"--dump") && i + 1 < argc) dump = argv[++i];
        else if (!wcscmp(argv[i], L"--inject")) inject = i + 1 < argc && argv[i + 1][0] != L'-' ? argv[++i] : OverlayPath();
        else if (!wcscmp(argv[i], L"--pid") && i + 1 < argc) pid = _wtoi(argv[++i]);
        else if (!wcscmp(argv[i], L"--tab") && i + 1 < argc) startTab = _wtoi(argv[++i]);
        else if (!wcscmp(argv[i], L"--game") && i + 1 < argc) gGameKnown = Narrow(argv[++i]);
        else if (!wcscmp(argv[i], L"--open") && i + 1 < argc) gDropped.push_back(Narrow(argv[++i]));
        else if (!wcscmp(argv[i], L"--page") && i + 1 < argc) S.dataPage = _wtoi(argv[++i]);
    }
    if (!dump.empty()) return RunDump(dump, pid);
    if (!inject.empty()) {
        auto ps = FindStormworks();
        if (!pid && !ps.empty() && !_stricmp(ps[0].exe.c_str(), "stormworks64.exe")) pid = ps[0].pid;
        std::string e = pid ? InjectOverlay(pid, inject) : "Stormworks is not running.";
        if (AttachConsole(ATTACH_PARENT_PROCESS)) { FILE* f; freopen_s(&f, "CONOUT$", "w", stdout); }
        printf("%s\n", e.empty() ? "Overlay loaded." : e.c_str()); fflush(stdout);
        return e.empty() ? 0 : 1;
    }
    W.wantPid = pid; S.gotoTab = startTab;

    ImGui_ImplWin32_EnableDpiAwareness();
    float scale = ImGui_ImplWin32_GetDpiScaleForMonitor(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY));
    WNDCLASSEXW wc = {sizeof wc, CS_CLASSDC, WndProc, 0, 0, inst, LoadIconW(inst, MAKEINTRESOURCEW(1)), LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr, L"SWMemDebugger", nullptr};
    RegisterClassExW(&wc);
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"SWQoL + Memory Live Editor", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, (int)(1500 * scale), (int)(880 * scale), nullptr, nullptr, inst, nullptr);
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.OutputWindow = hwnd; sd.SampleDesc.Count = 1; sd.Windowed = TRUE;
    D3D_FEATURE_LEVEL fl, want[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, want, 2, D3D11_SDK_VERSION, &sd, &gSwap, &gDev, &fl, &gCtx);
    if (FAILED(hr)) hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, want, 2, D3D11_SDK_VERSION, &sd, &gSwap, &gDev, &fl, &gCtx);
    if (FAILED(hr)) { MessageBoxW(nullptr, L"Direct3D 11 could not be started.", L"SWQoL + Memory Live Editor", MB_ICONERROR); return 1; }
    MakeRtv(); gWindow = hwnd; DragAcceptFiles(hwnd, TRUE);
    ShowWindow(hwnd, SW_SHOWDEFAULT); UpdateWindow(hwnd);

    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr; io.ConfigDragClickToInputText = true;   // a click on any number starts typing
    GImGui->TestEngineHookItems = true; GSwItemHook = HintItem;
    gDpi = scale;
    LoadPrefs(); UpdateStart();
    Fonts(gDpi * PF.scale / 100); Theme(gDpi * PF.scale / 100);
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(gDev, gCtx);
    W.start();
    H.start();
    Ov.start();
    gArt.start();
    for (bool run = true; run;) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); if (msg.message == WM_QUIT) run = false; }
        if (!run) break;
        if (IsIconic(hwnd)) { Sleep(50); continue; }
        if (gRW) { if (gRtv) { gRtv->Release(); gRtv = nullptr; } gSwap->ResizeBuffers(0, gRW, gRH, DXGI_FORMAT_UNKNOWN, 0); gRW = 0; MakeRtv(); }
        if (gRestyle) { gRestyle = false; Restyle(); }
        ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame();
        gPageNow = gPage; Frame(); HintShow();
        ImGui::Render();
        const float bg[4] = {0.059f, 0.067f, 0.078f, 1};
        gCtx->OMSetRenderTargets(1, &gRtv, nullptr); gCtx->ClearRenderTargetView(gRtv, bg);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        gSwap->Present(1, 0);
        if (GetForegroundWindow() != hwnd) Sleep(30);  // stay light while the game has focus
    }
    CodeEnd();
    MemClose();
    W.stop();
    H.stop();
    gArt.stop();
    FW.stop(); OL.close();
    MapStop(); FloatStop(); World3DRelease(); gLib.stop(); if (FU.net.joinable()) FU.net.join(); gSpawn.close(); if (MM.fetch.joinable()) MM.fetch.join(); MM.sim.close(); MO.view.release();
    gMap3.release();
    ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext();
    if (gRestart) { wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH); std::wstring exe = HomeFolder() + L"\\" + upd::kFiles[0]; if (!upd::Exists(exe)) exe = p; ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, HomeFolder().c_str(), SW_SHOWNORMAL); }
    return 0;
}
