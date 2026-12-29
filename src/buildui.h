// The Block map for a vehicle file: placing, removing, moving and painting blocks, and changing everything the file says
// about one. Included by main.cpp.
#pragma once
#include "deftypes.h"

#include "slotnames.inc"
// Names for the values under <logic_slots>. Blocks of mods are compared with the game's block that has the same nodes.
static const std::vector<std::string>& SlotNames(const Def& d) {
    static std::map<std::string, std::vector<std::string>> cache; static const std::vector<std::string> none; if (!d.shape) return none;
    auto it = cache.find(d.key); if (it != cache.end()) return it->second;
    auto split = [](const char* t, char by) { std::vector<std::string> r(1); for (; *t; ++t) if (*t == by) r.emplace_back(); else r.back() += *t; return r; };
    auto bare = [](const std::string& s) { const size_t i = s.find(" [$["); return i == std::string::npos ? s : s.substr(0, i); };
    auto& out = cache[d.key]; std::multiset<std::string> want; for (auto& n : d.shape->nodes) if (n.type <= 1 || (n.type >= 5 && n.type <= 7)) want.insert(bare(n.label));
    for (int pass = 0; pass < 2 && out.empty(); ++pass) for (auto& e : kSlotNames) { const auto keys = split(e[0], ' '); if (!pass) { if (std::find(keys.begin(), keys.end(), d.key) != keys.end()) { out = split(e[1], '|'); break; } continue; } auto s = gLib.shape(keys[0]); if (!s || s->type != d.shape->type) continue; auto l = split(e[1], '|'); std::multiset<std::string> have; for (auto& n : l) if (!n.empty()) have.insert(n); if (have == want) { out = l; break; } }
    return out;
}

enum BuildTool { BT_SELECT, BT_PLACE, BT_PAINT };
static struct BuildUi {
    VFile f; bool open = false, show = false; int seen = -1; std::shared_ptr<const Vehicle> v; std::shared_ptr<const BlockIndex> lib;
    std::vector<u64> sel; u64 xmlOf = 0; std::string xml, xmlError; int xmlVersion = -1;
    BuildTool tool = BT_SELECT; std::string place = "01_block", find; int rot[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, mirror = 0, category = -1, source = -2;   // source: -2 all, -1 the game, else a mod
    float color[3] = {1, 1, 1}; std::string newKey, newValue; u64 replaces = 0; int liveId = -1, after = -1; bool ask = false; std::string next; bool fit = false;
    int wireSlot = -1; std::string wireFind; std::string problems; int body = 0;
} BU;

static u32 PackColor(const float c[3]) { auto q = [](float x) { return (u32)std::max(0.f, std::min(255.f, x * 255 + .5f)); }; return 0xFF000000u | q(c[2]) << 16 | q(c[1]) << 8 | q(c[0]); }
static const Comp* BuComp(u64 a, int* at = nullptr) { if (BU.v) for (int i = 0; i < (int)BU.v->comps.size(); ++i) if (BU.v->comps[i].addr == a) { if (at) *at = i; return &BU.v->comps[i]; } return nullptr; }
static bool BuSelected(u64 a) { return std::find(BU.sel.begin(), BU.sel.end(), a) != BU.sel.end(); }
void BuSelect(u64 a) { BU.sel = {a}; }

// Rebuilds the picture after a change. Blocks that stayed keep their address, so the selection stays too.
static void BuRefresh() {
    auto ix = gLib.index(); if (BU.seen == BU.f.version && BU.lib == ix) return;
    if (BU.lib != ix) { MapStop(); MU.busy = MU.done = false; MU.built = {}; MU.art.clear(); MU.shown.clear(); }
    BU.lib = ix; BU.seen = BU.f.version; BU.v = BU.f.vehicle(gLib); gMap3.forget(); MU.shown.clear();
    std::unordered_set<u64> all; for (auto& c : BU.v->comps) all.insert(c.addr);
    BU.sel.erase(std::remove_if(BU.sel.begin(), BU.sel.end(), [&](u64 a) { return !all.count(a); }), BU.sel.end());
}
static void BuOpenNow(const std::string& path) {
    VFile f; const std::string e = VFile::load(path, f); if (!e.empty()) { Toast(FileName(path) + ": " + e); return; }
    BU.f = std::move(f); BU.open = BU.show = true; BU.seen = -1; BU.sel.clear(); BU.replaces = 0; BU.liveId = -1; BU.fit = true; BU.tool = BT_SELECT; BU.body = 0; S.map3d = true; S.map3Body = -1; S.map3Cut = 0; S.gotoTab = TAB_MAP;
}
static void BuOpen(const std::string& path) { if (BU.open && BU.f.dirty) { BU.ask = true; BU.next = path; BU.show = true; S.gotoTab = TAB_MAP; } else BuOpenNow(path); }
static bool BuSave(const std::string& path) {
    const std::string copy = BackUp(path), e = WriteAll(path, BU.f.text()); if (!e.empty()) { Toast(e); return false; }
    BU.f.path = path; BU.f.name = BareName(path); BU.f.dirty = false; Toast("Saved " + FileName(path) + (copy.empty() ? "" : ". The old one is " + copy)); return true;
}
static bool BuSaveAs() {
    const std::string p = AskFile(true, L"Stormworks vehicle\0*.xml\0", gPlaces.data + "\\vehicles", BU.f.name + ".xml", L"xml"); return !p.empty() && BuSave(p);
}

// ---- changes to blocks. Every one works on copies, so that undo is only a list of pointers.
static XPtr BuCopy(u64 a, int& b, int& i) { return BU.f.find(a, b, i) ? BU.f.now.bodies[b][i]->copy() : nullptr; }
static void BuPut(int b, int i, const XPtr& c, u64 old) { BU.f.now.bodies[b][i] = c; for (u64& s : BU.sel) if (s == old) s = (u64)c.get(); if (BU.xmlOf == old) BU.xmlOf = 0; }
// Changes every selected block of the same kind as the first, or only the first.
static void BuEdit(const std::string& what, const std::function<void(XNode*)>& f, bool all = false) {
    if (BU.sel.empty()) return; BU.f.keep(what); const auto sel = BU.sel; const Comp* one = BuComp(sel[0]); const std::string key = one ? one->def->key : "";
    std::unordered_set<u64> s(sel.begin(), sel.end());
    for (int b = 0; b < (int)BU.f.now.bodies.size(); ++b) for (int i = 0; i < (int)BU.f.now.bodies[b].size(); ++i) {
        const XPtr was = BU.f.now.bodies[b][i]; const u64 a = (u64)was.get(); if (!s.count(a) || (a != sel[0] && !all && VFile::key(was) != key)) continue;
        XPtr c = was->copy(); f(c.get()); BuPut(b, i, c, a);
    }
}
static XNode* LinkEnd(XNode* l, int s) { return l->child(s ? "voxel_pos_1" : "voxel_pos_0"); }
static void SetVoxel(XNode* n, V3i p) { n->attr.clear(); const char* k[] = {"x", "y", "z"}; for (int a = 0; a < 3; ++a) if ((&p.x)[a]) n->set(k[a], std::to_string((&p.x)[a])); }
// Moves the selected blocks with their wires: `way` gives the new place and rotation of a block.
static void BuMove(const std::string& what, const std::function<void(V3i&, int*)>& way) {
    if (BU.sel.empty()) return; BuRefresh(); BU.f.keep(what); auto v = BU.v; const auto ends = BU.f.linkEnds; std::unordered_set<u64> s(BU.sel.begin(), BU.sel.end());
    std::unordered_map<int, V3i> to;    // slot -> its new place
    int k = 0;
    for (int b = 0; b < (int)BU.f.now.bodies.size(); ++b) for (int i = 0; i < (int)BU.f.now.bodies[b].size(); ++i, ++k) {
        const u64 a = (u64)BU.f.now.bodies[b][i].get(); if (!s.count(a)) continue;
        Comp c = v->comps[k]; const Comp old = c; way(c.pos, c.rot); XPtr n = BU.f.now.bodies[b][i]->copy(); if (XNode* o = VFile::o(n)) { VFile::setPos(o, c.pos); o->set("r", VFile::rotText(c.rot)); }
        for (int q = c.slot0; q < c.slot0 + c.slotN; ++q) { const V3i d{v->slots[q].pos.x - old.pos.x, v->slots[q].pos.y - old.pos.y, v->slots[q].pos.z - old.pos.z}; const int* r = old.rot; const V3i local{r[0] * d.x + r[1] * d.y + r[2] * d.z, r[3] * d.x + r[4] * d.y + r[5] * d.z, r[6] * d.x + r[7] * d.y + r[8] * d.z}; to[q] = c.world(local); }
        BuPut(b, i, n, a);
    }
    for (size_t i = 0; i < BU.f.now.links.size() && i < ends.size(); ++i) {
        const int e[2] = {ends[i].first, ends[i].second}; if (!to.count(e[0]) && !to.count(e[1])) continue;
        XPtr l = BU.f.now.links[i]->copy(); for (int q = 0; q < 2; ++q) if (auto t = to.find(e[q]); t != to.end()) if (XNode* n = LinkEnd(l.get(), q)) SetVoxel(n, t->second);
        BU.f.now.links[i] = l;
    }
}
static void BuDelete() {
    if (BU.sel.empty()) return; BuRefresh(); BU.f.keep(Fmt("remove %d", (int)BU.sel.size())); auto v = BU.v; std::unordered_set<u64> s(BU.sel.begin(), BU.sel.end()); const auto ends = BU.f.linkEnds;
    std::vector<XPtr> links; for (size_t i = 0; i < BU.f.now.links.size(); ++i) { bool gone = false; if (i < ends.size()) for (int e : {ends[i].first, ends[i].second}) gone |= e >= 0 && s.count(v->comps[v->slots[e].comp].addr); if (!gone) links.push_back(BU.f.now.links[i]); }
    BU.f.now.links = links; for (auto& b : BU.f.now.bodies) b.erase(std::remove_if(b.begin(), b.end(), [&](const XPtr& c) { return s.count((u64)c.get()) != 0; }), b.end()); BU.sel.clear();
}
// Copies as text, so it can go into another file or another program.
static std::string BuClip() {
    BuRefresh(); auto v = BU.v; std::unordered_set<u64> s(BU.sel.begin(), BU.sel.end()); std::string o = "<blocks>"; for (auto& b : BU.f.now.bodies) for (auto& c : b) if (s.count((u64)c.get())) c->write(o);
    for (size_t i = 0; i < BU.f.now.links.size() && i < BU.f.linkEnds.size(); ++i) { auto e = BU.f.linkEnds[i]; if (e.first >= 0 && e.second >= 0 && s.count(v->comps[v->slots[e.first].comp].addr) && s.count(v->comps[v->slots[e.second].comp].addr)) BU.f.now.links[i]->write(o); }
    return o + "</blocks>";
}
static void BuPaste(const std::string& t, V3i by) {
    std::string e; XPtr x = t.find("<blocks") == std::string::npos ? nullptr : XParser::parse(t, &e); if (!x || x->tag != "blocks") { Toast("The clipboard has no copied blocks"); return; }
    BU.f.keep("paste"); if (BU.f.now.bodies.empty()) return; BU.sel.clear(); auto& body = BU.f.now.bodies[std::min<size_t>(BU.body, BU.f.now.bodies.size() - 1)];
    for (auto& c : x->kids) {
        if (c->tag == "c") { if (XNode* o = VFile::o(c)) { V3i p = VFile::pos(c); VFile::setPos(o, {p.x + by.x, p.y + by.y, p.z + by.z}); } body.push_back(c); BU.sel.push_back((u64)c.get()); }
        else if (c->tag == "logic_node_link") { for (int s = 0; s < 2; ++s) if (XNode* n = LinkEnd(c.get(), s)) SetVoxel(n, {n->integer("x") + by.x, n->integer("y") + by.y, n->integer("z") + by.z}); BU.f.now.links.push_back(c); }
    }
}
static void Turn90(int r[9], int axis) {   // a quarter turn of the block around an axis of the vehicle
    for (int c = 0; c < 3; ++c) { int* v = r + c * 3; const int a = (axis + 1) % 3, b = (axis + 2) % 3, x = v[a], y = v[b]; v[a] = -y; v[b] = x; }
}
static std::vector<V3i> BuCells(const Def& d, const int r[9], V3i p) { Comp c; memcpy(c.rot, r, 36); c.pos = p; std::vector<V3i> o; for (auto& q : d.voxels) o.push_back(c.world(q)); return o; }
static bool BuFree(const std::vector<V3i>& cells) { for (auto& q : cells) if (gMap3.blockAt(q) >= 0) return false; return true; }

static void BuTurn(int axis) {
    if (BU.tool == BT_PLACE) { Turn90(BU.rot, axis); return; }
    auto* c = BU.sel.empty() ? nullptr : BuComp(BU.sel[0]); if (!c) return; const V3i mid = c->pos;
    BuMove("turn", [=](V3i& p, int* r) { int d[3] = {p.x - mid.x, p.y - mid.y, p.z - mid.z}; const int a = (axis + 1) % 3, b = (axis + 2) % 3, x = d[a], y = d[b]; d[a] = -y; d[b] = x; p = {mid.x + d[0], mid.y + d[1], mid.z + d[2]}; Turn90(r, axis); });
}
static void BuNudge(V3i d) { BuMove("move", [=](V3i& p, int*) { p = {p.x + d.x, p.y + d.y, p.z + d.z}; }); }
static void BuPaint(u32 color, bool all) {
    const std::string t = ColorText(color);
    BuEdit("paint", [&](XNode* c) { XNode* o = c->child("o"); if (!o) return; o->set("bc", t); for (const char* k : {"bc2", "bc3"}) if (o->raw(k)) o->set(k, t); auto* s = o->raw("sc"); const int n = s ? atoi(s->c_str()) : 0; if (n > 0 && n < 5000) { std::string q = std::to_string(n); for (int i = 0; i < n; ++i) q += "," + t; o->set("sc", q); } }, all);
}
static std::string BuCheck() {   // blocks in the same place, wires that end nowhere, blocks that are not installed
    int twice = 0, loose = 0, unknown = 0; std::map<std::array<int, 3>, int> at; std::set<std::string> miss;
    for (int i = 0; i < (int)BU.v->comps.size(); ++i) { auto& c = BU.v->comps[i]; if (!c.def->shape) { ++unknown; miss.insert(c.def->key); } std::set<int> hit; for (auto& q : c.def->shape ? Footprint(c, BU.v->mcs) : c.def->voxels) { V3i p = c.world(q); auto r = at.insert({{p.x, p.y, p.z}, i}); if (!r.second && r.first->second != i) hit.insert(r.first->second); } twice += !hit.empty(); }
    for (auto& e : BU.f.linkEnds) loose += e.first < 0 || e.second < 0;
    std::string s = twice ? Fmt("%d blocks share a voxel with another", twice) : "no blocks in the same place"; s += loose ? Fmt("\n%d wires end where no node is", loose) : "\nevery wire ends on a node";
    if (unknown) { s += Fmt("\n%d blocks are not installed: ", unknown); int n = 0; for (auto& m : miss) { s += (n ? ", " : "") + m; if (++n == 12) { s += "..."; break; } } } return s;
}

// ---- opening the file of a vehicle in the running world
static void BuildFrom(const Vehicle& v) {
    std::string name = v.name; W.wantWorld = true; if (name.empty() && gWorld) if (auto* w = gWorld->veh(v.id)) name = w->name;
    std::vector<std::pair<int, std::string>> hits; const std::string dir = gPlaces.data + "\\vehicles";
    for (auto& e : ListFolder(dir)) { if (e.folder || !EndsWith(e.name, ".xml") || (!name.empty() && _stricmp(BareName(e.name).c_str(), name.c_str()))) continue; VFile f; if (VFile::load(dir + "\\" + e.name, f).empty() && (!name.empty() || f.blocks() == v.comps.size())) hits.push_back({abs((int)f.blocks() - (int)v.comps.size()), dir + "\\" + e.name}); }
    std::sort(hits.begin(), hits.end());
    if (hits.empty()) { SaveVehicle(v.id, name, true); return; }   // not saved here: take it from the world
    BuOpen(hits[0].second); if (!BU.ask) { BU.liveId = v.id; if (hits[0].first) Toast(Fmt("The file has %d blocks more or fewer than the vehicle in the world", hits[0].first)); }
}
static void BuInGame(bool replace) {
    const WVeh* old = replace && gWorld ? gWorld->veh(BU.liveId) : nullptr; std::string e; double m[16];
    if (replace && !old) { Toast("The vehicle is not in the world any more"); return; }
    if (old && S.proc) { S.proc->read(old->addr + WL::E_XFORM, m, sizeof m); }
    const int group = old ? old->group : 0; e = SpawnFile(BU.f.text(), BU.f.name, old ? m : nullptr, old ? .25 : 3);
    if (!e.empty()) { Toast(e); return; }
    if (old) { gSpawn.remove(group, gNpcTools.ops); BU.liveId = -1; BU.after = 0; for (auto& v : gWorld->vehs) BU.after = std::max(BU.after, v.id); Toast("Replacing it in the world"); } else Toast("Spawning it next to you");
}

// ---- the panel for the chosen block
static void BuProps() {
    const float fs = ImGui::GetFontSize(); int at = -1; const Comp* c = BU.sel.empty() ? nullptr : BuComp(BU.sel[0], &at);
    if (!c) { ImGui::PushStyleColor(ImGuiCol_Text, cDim); ImGui::TextUnformatted("No block selected"); ImGui::PopStyleColor(); ImGui::Spacing(); if (ImGui::BeginTable("keys", 2, ImGuiTableFlags_SizingFixedFit)) { static const char* const k[][2] = {{"Click", "select"}, {"Ctrl + click", "select more"}, {"Arrows, Page Up/Down", "move"}, {"X  Y  Z", "turn"}, {"Delete", "remove"}, {"Ctrl + C, V", "copy, paste"}, {"Ctrl + Z, Y", "undo, redo"}}; for (auto& q : k) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextUnformatted(q[0]); ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%s", q[1]); } ImGui::EndTable(); } ImGui::PushStyleColor(ImGuiCol_Text, cDim); ImGui::PopStyleColor(); return; }
    int b, i; if (!BU.f.find(BU.sel[0], b, i)) return; const XPtr node = BU.f.now.bodies[b][i]; const XNode* o = VFile::o(node); if (!o) { ImGui::TextUnformatted("This block has no data."); return; }
    const BlockDef* d = BU.lib ? BU.lib->find(c->def->key) : nullptr; int same = 0; for (u64 a : BU.sel) { auto* q = BuComp(a); same += q && q->def->key == c->def->key; }
    ImGui::PushFont(gHead); ImGui::TextWrapped("%s", c->title().c_str()); ImGui::PopFont();
    ImGui::TextColored(cDim, "%s, %s", c->def->key.c_str(), d ? BU.lib->from(*d).c_str() : "not installed"); if (!c->def->desc.empty()) Tip("%s", c->def->desc.c_str());
    if (BU.sel.size() > 1) ImGui::TextColored(cWarn, "%d blocks selected. Changes go to the %d of this kind.", (int)BU.sel.size(), same);
    if (ImGui::Button("Remove")) { BuDelete(); return; } ImGui::SameLine();
    if (ImGui::Button("Duplicate")) { const std::string t = BuClip(); V3i lo{INT_MAX, 0, 0}, hi{INT_MIN, 0, 0}; for (u64 a : BU.sel) if (auto* q = BuComp(a)) for (auto& w : Footprint(*q, BU.v->mcs)) { const V3i p = q->world(w); lo.x = std::min(lo.x, p.x); hi.x = std::max(hi.x, p.x); } BuPaste(t, {hi.x - lo.x + 1, 0, 0}); return; }
    ImGui::SameLine(); if (ImGui::Button("Select alike")) { BU.sel.clear(); BU.sel.push_back(c->addr); for (auto& q : BU.v->comps) if (q.addr != c->addr && q.def->key == c->def->key && (S.map3Body < 0 || q.body == S.map3Body)) BU.sel.push_back(q.addr); } Tip("All blocks of this kind, in the bodies that are shown.");
    if (d) { if (ImGui::Button("Place more of these")) { BU.tool = BT_PLACE; BU.place = c->def->key; memcpy(BU.rot, c->rot, 36); BU.mirror = c->def->mirror; } }
    // place
    static int p[3]; static bool typing = false; if (!typing) { p[0] = c->pos.x; p[1] = c->pos.y; p[2] = c->pos.z; } ImGui::SetNextItemWidth(-fs * 4); ImGui::InputInt3("Place", p); typing = ImGui::IsItemActive();
    if (ImGui::IsItemDeactivatedAfterEdit()) { const V3i m{p[0] - c->pos.x, p[1] - c->pos.y, p[2] - c->pos.z}; if (m.x || m.y || m.z) { BuNudge(m); return; } }
    ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Turn"); for (int a = 0; a < 3; ++a) { ImGui::SameLine(); if (ImGui::Button(a == 0 ? "X" : a == 1 ? "Y" : "Z", ImVec2(fs * 1.8f, 0))) { BuTurn(a); return; } }
    ImGui::SameLine(0, fs); ImGui::TextUnformatted("Flip"); for (int a = 0; a < 3; ++a) { ImGui::SameLine(); ImGui::PushID(100 + a); if (ImGui::Button(a == 0 ? "X" : a == 1 ? "Y" : "Z", ImVec2(fs * 1.8f, 0))) { ImGui::PopID(); BuEdit("flip", [&](XNode* n) { const int t = n->integer("t") ^ 1 << a; if (t) n->set("t", std::to_string(t)); else n->erase("t"); }); return; } ImGui::PopID(); } Tip("Mirrors the block along its own axis, like the game's flip.");
    static int chosenBody = -1; ImGui::SetNextItemWidth(-fs * 4); chosenBody = b;
    if (BU.v->bodies.size() > 1 && ImGui::BeginCombo("Body", Fmt("%d", BU.v->bodies[b].id).c_str())) { for (int q = 0; q < (int)BU.v->bodies.size(); ++q) if (ImGui::Selectable(Fmt("%d (%d blocks)", BU.v->bodies[q].id, BU.v->bodies[q].comps).c_str(), q == b) && q != b) { BU.f.keep("change body"); std::unordered_set<u64> s(BU.sel.begin(), BU.sel.end()); std::vector<XPtr> mv; for (auto& l : BU.f.now.bodies) l.erase(std::remove_if(l.begin(), l.end(), [&](const XPtr& x) { if (!s.count((u64)x.get())) return false; mv.push_back(x); return true; }), l.end()); auto& l = BU.f.now.bodies[q]; l.insert(l.end(), mv.begin(), mv.end()); ImGui::EndCombo(); return; } ImGui::EndCombo(); }

    static std::string hold; static u64 holdOf = 0; static std::string holdKey;   // text being typed
    auto edit = [&](const std::string& id, const std::string& now, float width) -> bool {   // true when done typing, the text is in `hold`
        const bool mine = holdOf == c->addr && holdKey == id; std::string shown = mine ? hold : now; ImGui::SetNextItemWidth(width);
        const bool enter = InputStr(("##" + id).c_str(), shown, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll); if (ImGui::IsItemActive()) { holdOf = c->addr; holdKey = id; hold = shown; }
        const bool done = enter || (ImGui::IsItemDeactivatedAfterEdit()); if (done) hold = shown; if ((done || (mine && !ImGui::IsItemActive()))) { holdOf = 0; } return done && shown != now;
    };
    const float left = fs * 8.5f;
    auto row = [&](const std::string& name, const char* tip = nullptr) { ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(name.c_str()); if (tip) Tip("%s", tip); ImGui::SameLine(left); };
    auto readable = [](std::string s) { if (s.compare(0, 2, "m_") == 0) s = s.substr(2); for (char& q : s) if (q == '_') q = ' '; if (!s.empty()) s[0] = (char)toupper((u8)s[0]); return s; };

    if (ImGui::CollapsingHeader("Properties", ImGuiTreeNodeFlags_DefaultOpen)) {
        row("Name"); if (edit("custom_name", o->get("custom_name"), -1)) { const std::string t = hold; BuEdit("name", [&](XNode* n) { XNode* q = n->child("o"); if (t.empty()) q->erase("custom_name"); else q->set("custom_name", t); }); return; }
        std::set<std::string> have{"custom_name"};
        for (auto& a : o->attr) {
            const std::string k = a.first; if (k == "r" || k == "bc" || k == "ac" || k == "sc" || k == "bc2" || k == "bc3" || k == "gc" || k == "gca" || k == "custom_name") continue; have.insert(k);
            ImGui::PushID(k.c_str()); row(readable(k), k.c_str()); const std::string now = XNode::unescape(a.second); bool done = false; std::string value;
            if (now == "true" || now == "false") { bool on = now == "true"; if (ImGui::Checkbox("##b", &on)) { done = true; value = on ? "true" : "false"; } } else if (edit(k, now, -fs * 2)) { done = true; value = hold; }
            ImGui::SameLine(); const bool drop = ImGui::SmallButton("x"); Tip("Takes it out of the file. The game then uses its default."); ImGui::PopID();
            if (done) { BuEdit(k, [&](XNode* n) { n->child("o")->set(k, value); }); return; }
            if (drop) { BuEdit("remove " + k, [&](XNode* n) { n->child("o")->erase(k); }); return; }
        }
        for (auto& q : o->kids) {   // the game keeps some numbers as an element with the typed text and the number
            if (q->tag.empty() || q->tag == "vp" || q->tag == "logic_slots" || q->tag == "microprocessor_definition" || !q->kids.empty()) continue; have.insert(q->tag); const std::string tag = q->tag;
            ImGui::PushID(tag.c_str()); row(readable(tag), tag.c_str()); const bool pair = q->raw("text") != nullptr;
            if (pair) { if (edit(tag, q->get("text"), -fs * 2)) { const std::string t = hold; ImGui::PopID(); BuEdit(tag, [&](XNode* n) { XNode* e = n->child("o")->need(tag.c_str()); e->set("text", t); char* z; const float f = strtof(t.c_str(), &z); if (z != t.c_str() && f != 0) e->set("value", Fmt("%.6g", f)); else e->erase("value"); }); return; } }
            else { std::string s; for (auto& a : q->attr) s += (s.empty() ? "" : "  ") + a.first + "=" + a.second; ImGui::TextColored(cDim, "%s", s.empty() ? "-" : s.c_str()); Tip("Change it in the XML below."); }
            ImGui::PopID();
        }
        // values blocks of this class can save
        const std::string cls = std::string("c_scene_vehicle_component_") + TypeClass(c->def->type); std::vector<const FieldDef*> more; for (auto& f : kFields) if (cls == f.cls && !have.count(f.name)) more.push_back(&f);
        ImGui::SetNextItemWidth(fs * 8.2f); if (ImGui::BeginCombo("##add", "Add a value")) {
            for (auto* f : more) if (ImGui::Selectable(readable(f->name).c_str())) { ImGui::EndCombo(); BuEdit(std::string("add ") + f->name, [&](XNode* n) { XNode* q = n->child("o"); if (f->type == FT_PROP) q->need(f->name)->set("text", "0"); else q->set(f->name, f->type == FT_BOOL ? "false" : f->type == FT_STR ? "" : "0"); }); return; }
            ImGui::Separator(); ImGui::SetNextItemWidth(fs * 9); InputStr("##nk", BU.newKey, 0, "another name"); ImGui::SameLine(); if (ImGui::Button("Add") && !BU.newKey.empty()) { std::string k; for (char q : BU.newKey) if (isalnum((u8)q) || q == '_') k += q; BU.newKey.clear(); ImGui::CloseCurrentPopup(); ImGui::EndCombo(); if (!k.empty()) BuEdit("add " + k, [&](XNode* n) { n->child("o")->set(k, "0"); }); return; }
            ImGui::EndCombo();
        }
        Tip("What the game leaves out because it is at its default. These names are the ones the game reads for this kind of block.");
    }
    if (c->mc >= 0 && ImGui::Button("Open its microcontroller")) { extern void McOpenFromBlock(u64); McOpenFromBlock(c->addr); }
    static const std::vector<std::string> nameless; const auto& names = c->mc < 0 ? SlotNames(*c->def) : nameless; std::vector<const XNode*> slots; if (const XNode* l = o->child("logic_slots")) for (auto& s : l->kids) if (s->tag == "slot") slots.push_back(s.get());
    while (slots.size() < names.size()) slots.push_back(nullptr);
    if (!slots.empty() && ImGui::CollapsingHeader("Internal state", ImGuiTreeNodeFlags_DefaultOpen)) {
        static bool every = false; int hidden = 0;
        for (int n = 0; n < (int)slots.size(); ++n) {
            const std::string label = n < (int)names.size() ? names[n] : "", now = slots[n] ? slots[n]->get("value") : ""; if (label.empty() && now.empty() && !every) { ++hidden; continue; } ImGui::PushID(n);
            row(label.empty() ? Fmt("Value %d", n + 1) : label, "What the block starts with when it spawns."); std::string value; bool done = false; int kind = K_UNKNOWN; for (int q = c->slot0; q < c->slot0 + c->slotN; ++q) if (BU.v->slots[q].label.compare(0, label.size(), label) == 0 && !label.empty()) { kind = BU.v->slots[q].kind; break; }
            if (kind >= K_COMPOSITE && kind != K_UNKNOWN && now.empty()) { ImGui::AlignTextToFramePadding(); ImGui::TextColored(cDim, "%s", KindName(kind)); ImGui::PopID(); continue; }
            const bool sw = now == "true" || now == "false" || (now.empty() && kind == K_BOOL);
            if (sw) { bool on = now == "true"; if (ImGui::Checkbox("##b", &on)) { done = true; value = on ? "true" : ""; } } else if (edit(Fmt("slot%d", n), now, -1)) { done = true; value = hold; }
            ImGui::PopID();
            if (done) { BuEdit("state", [&](XNode* q) { XNode* e = q->child("o")->need("logic_slots"); int m = 0; for (auto& z : e->kids) m += z->tag == "slot"; for (; m <= n; ++m) { e->kids.push_back(std::make_shared<XNode>()); e->kids.back()->tag = "slot"; } m = 0; for (auto& z : e->kids) if (z->tag == "slot" && m++ == n) { if (value.empty()) z->erase("value"); else z->set("value", value); } }); return; }
        }
        if (hidden || every) { ImGui::Checkbox(every ? "Show the unnamed ones" : Fmt("Show %d unnamed ones", hidden).c_str(), &every); Tip("Values the block uses inside, without a node."); }
    }
    if (c->slotN && ImGui::CollapsingHeader(Fmt("Wires (%d nodes)###w", c->slotN).c_str())) {
        for (int q = c->slot0; q < c->slot0 + c->slotN; ++q) {
            auto& s = BU.v->slots[q]; ImGui::PushID(q); ImGui::TextColored(KindColor(s.kind), "%s", s.output ? "out" : "in "); ImGui::SameLine(); ImGui::TextUnformatted(s.label.empty() ? KindName(s.kind) : s.label.c_str()); Tip("%s", KindName(s.kind));
            ImGui::SameLine(ImGui::GetContentRegionMax().x - fs * 4); if (ImGui::SmallButton("wire...")) { BU.wireSlot = q; BU.wireFind.clear(); ImGui::OpenPopup("wire"); }
            ImGui::SetNextWindowSize(ImVec2(fs * 26, fs * 22));
            if (ImGui::BeginPopup("wire")) {
                ImGui::TextColored(cDim, "Connect %s to", s.label.c_str()); ImGui::SetNextItemWidth(-1); if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere(); InputStr("##wf", BU.wireFind, 0, "Block or node");
                ImGui::BeginChild("wl"); int n = 0, go = -1; for (int t = 0; t < (int)BU.v->slots.size() && n < 300; ++t) { auto& r = BU.v->slots[t]; if (r.comp == at || r.kind != s.kind || (s.kind <= K_AUDIO && r.output == s.output)) continue; const std::string name = SlotName(*BU.v, t); if (!Match(name, BU.wireFind.c_str())) continue; ++n; ImGui::PushID(t); if (ImGui::Selectable(name.c_str())) go = t; if (ImGui::IsItemHovered()) ImGui::SetTooltip("at %d, %d, %d", r.pos.x, r.pos.y, r.pos.z); ImGui::PopID(); }
                if (!n) ImGui::TextColored(cDim, "Nothing fits."); ImGui::EndChild();
                if (go >= 0) {
                    auto& r = BU.v->slots[go]; ImGui::CloseCurrentPopup(); ImGui::EndPopup(); ImGui::PopID(); BU.f.keep("wire"); const int in = s.output ? go : q, out = s.output ? q : go;
                    if (s.kind <= K_AUDIO) for (size_t w = BU.f.linkEnds.size(); w-- > 0;) if (BU.f.linkEnds[w].first == in || BU.f.linkEnds[w].second == in) if (w < BU.f.now.links.size()) BU.f.now.links.erase(BU.f.now.links.begin() + w);   // an input takes one wire
                    static const int type[] = {0, 1, 5, 6, 7, 4, 3, 2, 8, 0}; auto l = std::make_shared<XNode>(); l->tag = "logic_node_link"; if (type[r.kind]) l->set("type", std::to_string(type[r.kind])); SetVoxel(l->need("voxel_pos_0"), BU.v->slots[out].pos); SetVoxel(l->need("voxel_pos_1"), BU.v->slots[in].pos); BU.f.now.links.push_back(l); return;
                }
                ImGui::EndPopup();
            }
            for (size_t w = 0; w < BU.f.linkEnds.size(); ++w) {
                auto e = BU.f.linkEnds[w]; if (e.first != q && e.second != q) continue; const int other = e.first == q ? e.second : e.first; ImGui::PushID((int)w); ImGui::Indent(fs);
                ImGui::SetNextItemAllowOverlap(); if (other >= 0 && Link(SlotName(*BU.v, other), 0)) { BU.sel = {BU.v->comps[BU.v->slots[other].comp].addr}; ImGui::Unindent(fs); ImGui::PopID(); ImGui::PopID(); return; } if (other < 0) ImGui::TextColored(cWarn, "ends nowhere");
                ImGui::SameLine(ImGui::GetContentRegionMax().x - fs * 2); const bool cut = ImGui::SmallButton("x"); Tip("Removes this wire."); ImGui::Unindent(fs); ImGui::PopID();
                if (cut) { ImGui::PopID(); BU.f.keep("remove a wire"); BU.f.now.links.erase(BU.f.now.links.begin() + w); return; }
            }
            ImGui::PopID();
        }
    }
    if (ImGui::CollapsingHeader("XML")) {
        if (BU.xmlOf != c->addr || BU.xmlVersion != BU.f.version) { BU.xmlOf = c->addr; BU.xmlVersion = BU.f.version; BU.xml = node->str(0); BU.xmlError.clear(); }
        if (InputBox("##xml", BU.xml, ImVec2(-1, fs * 18))) { std::string e; XPtr x = XParser::parse(BU.xml, &e); BU.xmlError = !x ? e : x->tag != "c" ? "it has to be one <c> element" : !x->child("o") ? "<o> is missing" : ""; }
        if (!BU.xmlError.empty()) ImGui::TextColored(cBad, "%s", BU.xmlError.c_str());
        ImGui::BeginDisabled(!BU.xmlError.empty()); const bool put = ImGui::Button("Use this XML"); ImGui::EndDisabled(); Tip("Replaces this block by what the text says.");
        if (put) if (XPtr x = XParser::parse(BU.xml)) { BU.f.keep("XML"); BuPut(b, i, x, c->addr); return; }
    }
}

// ---- the list of everything that can be placed
static void BuLibrary() {
    const float fs = ImGui::GetFontSize(); auto& L = *BU.lib; ImGui::SetNextItemWidth(-1); InputStr("##lf", BU.find, 0, "Search all blocks");
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x / 2 - 3); if (ImGui::BeginCombo("##lc", BU.category < 0 ? "All categories" : Category(BU.category))) { for (int k = -1; k < 16; ++k) if (ImGui::Selectable(k < 0 ? "All categories" : Category(k), k == BU.category)) BU.category = k; ImGui::EndCombo(); }
    ImGui::SameLine(0, 6); ImGui::SetNextItemWidth(-1); if (ImGui::BeginCombo("##lm", BU.source == -2 ? "Game and mods" : BU.source == -1 ? "Stormworks" : BU.source < (int)L.mods.size() ? L.mods[BU.source].name.c_str() : "?", ImGuiComboFlags_HeightLarge)) { for (int k = -2; k < (int)L.mods.size(); ++k) { if (k >= 0 && !L.mods[k].blocks) continue; ImGui::PushID(k); if (ImGui::Selectable(k == -2 ? "Game and mods" : k == -1 ? "Stormworks" : Fmt("%s (%d)", L.mods[k].name.c_str(), L.mods[k].blocks).c_str(), k == BU.source)) BU.source = k; ImGui::PopID(); } ImGui::EndCombo(); }
    static std::vector<int> list; static std::string was; const std::string key = Fmt("%p %d %d ", (const void*)&L, BU.category, BU.source) + BU.find;
    if (key != was) { was = key; list.clear(); for (int i = 0; i < (int)L.defs.size(); ++i) { auto& d = L.defs[i]; if ((BU.category >= 0 && d.category != BU.category) || (BU.source != -2 && d.mod != BU.source) || L.find(d.key) != &d || !Match(d.name + " " + d.key + " " + d.tags + " " + L.from(d), BU.find.c_str())) continue; list.push_back(i); } std::sort(list.begin(), list.end(), [&](int a, int b) { return _stricmp(L.defs[a].name.c_str(), L.defs[b].name.c_str()) < 0; }); }
    if (const BlockDef* d = L.find(BU.place)) { ImGui::TextColored(cAccent, "%s", d->name.c_str()); ImGui::TextColored(cDim, "%s, mass %g, $%g", L.from(*d).c_str(), d->mass, d->value); }
    ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Turn"); for (int a = 0; a < 3; ++a) { ImGui::SameLine(fs * (3 + a * 2.6f)); ImGui::PushID(a); if (ImGui::Button(a == 0 ? "X" : a == 1 ? "Y" : "Z", ImVec2(fs * 2.2f, 0))) Turn90(BU.rot, a); ImGui::PopID(); Tip("The keys X, Y and Z do the same."); }
    ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Flip"); for (int a = 0; a < 3; ++a) { ImGui::SameLine(fs * (3 + a * 2.6f)); bool on = BU.mirror >> a & 1; ImGui::PushID(9 + a); if (ImGui::Checkbox(a == 0 ? "X" : a == 1 ? "Y" : "Z", &on)) BU.mirror ^= 1 << a; ImGui::PopID(); }
    ImGui::BeginChild("ll", ImVec2(0, 0), ImGuiChildFlags_Borders); ImGuiListClipper cl; cl.Begin((int)list.size());
    while (cl.Step()) for (int i = cl.DisplayStart; i < cl.DisplayEnd; ++i) { auto& d = L.defs[list[i]]; ImGui::PushID(list[i]); if (ImGui::Selectable(d.name.c_str(), d.key == BU.place)) { BU.place = d.key; BU.tool = BT_PLACE; } if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) { ImGui::BeginTooltip(); ImGui::PushTextWrapPos(fs * 24); ImGui::Text("%s\n%s, %s", d.key.c_str(), Category(d.category), L.from(d).c_str()); if (!d.desc.empty()) ImGui::TextColored(cDim, "%s", d.desc.c_str()); ImGui::PopTextWrapPos(); ImGui::EndTooltip(); } ImGui::PopID(); }
    ImGui::EndChild();
}

static void BuildTab() {
    if (BU.after >= 0 && gWorld) { int n = INT_MAX; for (auto& v : gWorld->vehs) if (v.id > BU.after) n = std::min(n, v.id); if (n != INT_MAX) { BU.liveId = n; BU.after = -1; } }   // the vehicle that took the place of the old one
    const float fs = ImGui::GetFontSize(); if (!LibraryLine() && !BU.lib) return;
    BuRefresh(); const Vehicle& v = *BU.v; auto& io = ImGui::GetIO();
    // ---- file and tools
    ImGui::AlignTextToFramePadding(); ImGui::PushStyleColor(ImGuiCol_Text, cAccent); ImGui::TextUnformatted((BU.f.name + (BU.f.dirty ? " *" : "")).c_str()); ImGui::PopStyleColor(); Tip("%s", BU.f.path.empty() ? "not saved yet" : BU.f.path.c_str());
    ImGui::SameLine(0, fs); ImGui::BeginDisabled(!BU.f.dirty || BU.f.path.empty()); if (ImGui::Button("Save") || (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false) && !BU.f.path.empty() && BU.f.dirty)) BuSave(BU.f.path); ImGui::EndDisabled(); Tip("Ctrl+S. The file as it was stays next to it, ending in .bak.");
    ImGui::SameLine(); if (ImGui::Button("Save as...")) BuSaveAs();
    ImGui::SameLine(0, fs); ImGui::BeginDisabled(BU.f.undo.empty()); if (ImGui::Button("Undo")) BU.f.back(false); ImGui::EndDisabled(); if (!BU.f.undo.empty()) Tip("Ctrl+Z: %s", BU.f.undo.back().second.c_str());
    ImGui::SameLine(); ImGui::BeginDisabled(BU.f.redo.empty()); if (ImGui::Button("Redo")) BU.f.back(true); ImGui::EndDisabled();
    ImGui::SameLine(0, fs); const WVeh* there = BU.liveId >= 0 && gWorld ? gWorld->veh(BU.liveId) : nullptr;
    if (ImGui::Button(there ? "Replace in game" : "Spawn in game")) ImGui::OpenPopup("ingame");
    if (ImGui::BeginPopup("ingame")) {
        if (!ME.on) ImGui::TextColored(cDim, "Enable editing at the bottom of the window first."); EditNote();
        ImGui::BeginDisabled(!MemBlocked().empty()); if (there && ImGui::Button(Fmt("Take out %s and put this in its place", there->title().c_str()).c_str())) { BuInGame(true); ImGui::CloseCurrentPopup(); } if (ImGui::Button("Spawn it 12 m next to you")) { BuInGame(false); ImGui::CloseCurrentPopup(); } ImGui::EndDisabled(); ImGui::EndPopup();
    }
    ImGui::SameLine(0, fs); if (ImGui::Button("Check")) { BU.problems = BuCheck(); ImGui::OpenPopup("check"); } if (ImGui::BeginPopup("check")) { ImGui::TextUnformatted(BU.problems.c_str()); ImGui::EndPopup(); }
    ImGui::SameLine(0, fs); if (ImGui::Button("Close file")) { if (BU.f.dirty) { BU.ask = true; BU.next.clear(); } else { BU.open = BU.show = false; BU.v.reset(); BU.sel.clear(); gMap3.forget(); MU.shown.clear(); return; } }
    ImGui::SameLine(); if (ImGui::Button("Live vehicle")) { BU.show = false; gMap3.forget(); MU.shown.clear(); return; } Tip("Back to the vehicle in the running game. The file stays open.");
    if (BU.ask) { ImGui::OpenPopup("Not saved"); BU.ask = false; }
    if (ImGui::BeginPopupModal("Not saved", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("%s has changes that are not saved.", BU.f.name.c_str()); bool go = false;
        if (ImGui::Button("Save", ImVec2(fs * 7, 0))) go = BU.f.path.empty() ? BuSaveAs() : BuSave(BU.f.path); ImGui::SameLine(); if (ImGui::Button("Throw them away", ImVec2(fs * 9, 0))) go = true; ImGui::SameLine(); if (ImGui::Button("Cancel", ImVec2(fs * 6, 0))) ImGui::CloseCurrentPopup();
        if (go) { ImGui::CloseCurrentPopup(); ImGui::EndPopup(); if (BU.next.empty()) { BU.open = BU.show = false; BU.v.reset(); BU.sel.clear(); gMap3.forget(); } else BuOpenNow(BU.next); return; } ImGui::EndPopup();
    }
    auto tool = [&](const char* n, BuildTool t, const char* tip) { const bool on = BU.tool == t; if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_Header)); if (ImGui::Button(n)) BU.tool = t; if (on) ImGui::PopStyleColor(); Tip("%s", tip); ImGui::SameLine(); };
    tool("Select", BT_SELECT, "Click a block, Ctrl-click for more."); tool("Add blocks", BT_PLACE, "Click a face to put the chosen block there."); tool("Paint", BT_PAINT, "Click a block to paint it.");
    if (BU.tool != BT_SELECT) { ImGui::ColorEdit3("##col", BU.color, ImGuiColorEditFlags_NoInputs); ImGui::SameLine(); }
    if (BU.tool != BT_PLACE && !BU.sel.empty()) { if (ImGui::Button("Paint selected")) ImGui::OpenPopup("ps"); if (ImGui::BeginPopup("ps")) { ImGui::ColorPicker3("##p", BU.color, ImGuiColorEditFlags_NoSidePreview); if (ImGui::Button("Paint them")) { BuPaint(PackColor(BU.color), true); ImGui::CloseCurrentPopup(); } ImGui::EndPopup(); } ImGui::SameLine(); }
    if (v.bodies.size() > 1) { ImGui::SetNextItemWidth(fs * 9); if (ImGui::BeginCombo("##body", S.map3Body < 0 || S.map3Body >= (int)v.bodies.size() ? "All bodies" : Fmt("Body %d", v.bodies[S.map3Body].id).c_str())) { for (int i = -1; i < (int)v.bodies.size(); ++i) if (ImGui::Selectable(i < 0 ? "All bodies" : Fmt("Body %d (%d blocks)", v.bodies[i].id, v.bodies[i].comps).c_str(), i == S.map3Body)) { S.map3Body = i; if (i >= 0) BU.body = i; BU.fit = true; } ImGui::EndCombo(); } ImGui::SameLine(); }
    if (S.map3Body >= (int)v.bodies.size()) S.map3Body = -1;
    static const char* cuts[] = {"No cut", "Cut left/right", "Cut top", "Cut front"}; ImGui::SetNextItemWidth(fs * 7.5f); const bool newCut = ImGui::Combo("##cut", &S.map3Cut, cuts, 4); ImGui::SameLine();
    auto build = [&] { return gMap3.update(gDev, v, S.map3Body, S.map3Cut - 1, S.map3Layer, S.map3Paint, S.mapMeshes, [&](const Comp& c) { return Footprint(c, v.mcs); }, [&](const Comp& c) { return S.map3Paint ? c.color : ClassColor(c); }); };
    build();
    if (S.map3Cut) { const int a = S.map3Cut - 1, lo = (&gMap3.lo.x)[a], hi = (&gMap3.hi.x)[a]; if (newCut) S.map3Layer = (lo + hi) / 2; ImGui::SetNextItemWidth(fs * 7); ImGui::SliderInt("##cl", &S.map3Layer, lo, hi, "Layer %d"); ImGui::SameLine(); build(); }
    if (ImGui::Checkbox("Real shapes", &S.mapMeshes)) { gMap3.forget(); build(); } ImGui::SameLine(); ImGui::Checkbox("Paint##v", &S.map3Paint); ImGui::SameLine(); ImGui::Checkbox("Wires", &S.map3Wires); ImGui::SameLine(); ImGui::Checkbox("Pipes", &PU.on); Tip("Every pipe run and shaft, through the blocks: what is in it, what turns it, and the logic that controls it."); if (PU.on) PipesTick(v, true); ImGui::SameLine(); ImGui::Checkbox("Float check", &FL.on); Tip("Whether it floats, how it leans, how deep it sits and what the hull can still carry. For calm water, without fluids."); ImGui::SameLine();
    const bool fit = ImGui::Button("Fit") || BU.fit; BU.fit = false; if (fit && !gMap3.empty) FitCam(gMap3.lo, gMap3.hi);
    if (S.mapMeshes) MapShapes(v, gMap3.reset, BU.v);

    // ---- the picture, with the blocks to choose from on the left and the chosen block on the right
    const float wl = BU.tool == BT_PLACE ? fs * 15 : 0, wr = fs * 21; const ImVec2 room = ImGui::GetContentRegionAvail();
    if (wl) { ImGui::BeginChild("lib", ImVec2(wl, room.y)); BuLibrary(); ImGui::EndChild(); ImGui::SameLine(); }
    const ImVec2 p0 = ImGui::GetCursorScreenPos(), sz(ImGui::GetContentRegionAvail().x - wr - ImGui::GetStyle().ItemSpacing.x, room.y); if (sz.x < 80 || sz.y < 80) return;
    ImGui::InvisibleButton("bmap", sz, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle); const bool hov = ImGui::IsItemHovered(); Orbit& cam = S.cam;
    if (hov && io.MouseWheel) cam.dist = std::max(1.5f, std::min(20000.f, cam.dist * powf(0.85f, io.MouseWheel)));
    if (ImGui::IsItemActive()) {
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Left, 5)) { cam.yaw += io.MouseDelta.x * 0.008f; cam.pitch = std::max(-1.55f, std::min(1.55f, cam.pitch + io.MouseDelta.y * 0.008f)); }
        else if (ImGui::IsMouseDragging(ImGuiMouseButton_Right, 0) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0)) { const float k = 2 * cam.dist / cam.focal() / sz.y; cam.target = cam.target - cam.right() * (io.MouseDelta.x * k) + cam.up() * (io.MouseDelta.y * k); }
    }
    int one = -1; if (!BU.sel.empty()) BuComp(BU.sel[0], &one);
    auto* dl = ImGui::GetWindowDrawList(); const ImVec2 p1(p0.x + sz.x, p0.y + sz.y); if (auto* pic = gMap3.draw(gDev, gCtx, (int)sz.x, (int)sz.y, cam, one)) dl->AddImage((ImTextureID)(intptr_t)pic, p0, ImVec2(p0.x + (int)sz.x, p0.y + (int)sz.y)); else dl->AddText(ImVec2(p0.x + 10, p0.y + 10), ImGui::GetColorU32(cBad), gMap3.error.c_str());
    dl->PushClipRect(p0, p1, true); const float nz = cam.nearZ();
    auto flat = [&](V3 q) { const float k = cam.focal() / q.z * sz.y / 2; return ImVec2(p0.x + sz.x / 2 + q.x * k, p0.y + sz.y / 2 - q.y * k); };
    auto line = [&](V3 a, V3 b, ImU32 col, float w) { a = cam.view(a); b = cam.view(b); if (a.z < nz && b.z < nz) return; if (a.z < nz) a = b + (a - b) * ((b.z - nz) / (b.z - a.z)); else if (b.z < nz) b = a + (b - a) * ((a.z - nz) / (a.z - b.z)); dl->AddLine(flat(a), flat(b), col, w); };
    auto box = [&](V3 lo, V3 hi, ImU32 col, float w) { for (int i = 0; i < 8; ++i) for (int a = 0; a < 3; ++a) if (!(i >> a & 1)) { const int j = i | 1 << a; auto at = [&](int k) { return V3{k & 1 ? hi.x : lo.x, k & 2 ? hi.y : lo.y, k & 4 ? hi.z : lo.z}; }; line(at(i), at(j), col, w); } };
    auto span = [](const std::vector<V3i>& c, V3& lo, V3& hi) { lo = {1e9f, 1e9f, 1e9f}; hi = {-1e9f, -1e9f, -1e9f}; for (auto& q : c) for (int a = 0; a < 3; ++a) { (&lo.x)[a] = std::min((&lo.x)[a], (&q.x)[a] - .5f); (&hi.x)[a] = std::max((&hi.x)[a], (&q.x)[a] + .5f); } };
    if (S.map3Wires) for (auto& s : v.slots) if (s.source >= 0) { auto& o = v.slots[s.source]; const bool hot = one >= 0 && (s.comp == one || o.comp == one); ImVec4 k = KindColor(s.kind); k.w = hot ? 1.f : one >= 0 ? .2f : .55f; line({(float)o.pos.x, (float)o.pos.y, (float)o.pos.z}, {(float)s.pos.x, (float)s.pos.y, (float)s.pos.z}, ImGui::ColorConvertFloat4ToU32(k), hot ? 2.5f : 1.2f); }
    std::string pipe; if (PU.on) pipe = PipesDraw(v, true, p0, p1, hov && BU.tool == BT_SELECT, line, [&](V3 q, ImVec2& o) { q = cam.view(q); if (q.z < nz) return false; o = flat(q); return true; });
    int shown = 0; for (u64 a : BU.sel) { if (++shown > 400) break; if (auto* c = BuComp(a)) { std::vector<V3i> q; for (auto& w : Footprint(*c, v.mcs)) q.push_back(c->world(w)); V3 lo, hi; span(q, lo, hi); box(lo, hi, IM_COL32(255, 205, 70, 230), shown == 1 ? 2.f : 1.2f); } }
    // ---- mouse
    V3i cell, before; int hit = -1; const bool still = hov && !ImGui::IsMouseDown(ImGuiMouseButton_Right) && !ImGui::IsMouseDown(ImGuiMouseButton_Middle) && !ImGui::IsMouseDragging(ImGuiMouseButton_Left, 5), click = still && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && io.MouseDragMaxDistanceSqr[0] < 25;
    if (still) hit = gMap3.pick(cam, (io.MousePos.x - p0.x) / sz.x * 2 - 1, 1 - (io.MousePos.y - p0.y) / sz.y * 2, sz.x / sz.y, &cell, &before);
    std::string tip;
    if (still && BU.tool == BT_PLACE) {
        auto d = VFile::def(gLib, BU.place, BU.mirror); V3i at = before; const bool any = hit >= 0 || v.comps.empty(); if (v.comps.empty()) at = {0, 0, 0};
        if (any && d->shape) {
            const V3i way{before.x - cell.x, before.y - cell.y, before.z - cell.z}; auto cells = BuCells(*d, BU.rot, at); for (int k = 0; k < 40 && hit >= 0 && !BuFree(cells); ++k) { at = {at.x + way.x, at.y + way.y, at.z + way.z}; cells = BuCells(*d, BU.rot, at); }
            const bool ok = BuFree(cells); V3 lo, hi; if (cells.size() <= 60) for (auto& q : cells) box({q.x - .5f, q.y - .5f, q.z - .5f}, {q.x + .5f, q.y + .5f, q.z + .5f}, ok ? IM_COL32(110, 230, 130, 170) : IM_COL32(240, 90, 90, 200), 1.2f); span(cells, lo, hi); box(lo, hi, ok ? IM_COL32(110, 230, 130, 255) : IM_COL32(240, 90, 90, 255), 2);
            tip = d->name + Fmt("\nat %d, %d, %d", at.x, at.y, at.z);
            if (click && ok) { const int body = hit >= 0 ? v.comps[hit].body : std::min(BU.body, (int)BU.f.now.bodies.size() - 1); if (body >= 0) { BU.f.keep("add " + d->name); auto n = VFile::make(*d->shape, at, BU.rot, BU.mirror, PackColor(BU.color)); BU.f.now.bodies[body].push_back(n); BU.sel = {(u64)n.get()}; dl->PopClipRect(); return; } }
        }
    } else if (!pipe.empty()) { tip = pipe; if (click) { PU.pick = PU.pick == PU.over ? -1 : PU.over; BU.sel.clear(); }
    } else if (hit >= 0) {
        auto& c = v.comps[hit]; tip = c.title() + "\n" + c.def->key + Fmt("\nvoxel %d, %d, %d", cell.x, cell.y, cell.z);
        if (click && BU.tool == BT_PAINT) { const auto keep = BU.sel; BU.sel = {c.addr}; BuPaint(PackColor(BU.color), true); dl->PopClipRect(); return; }
        if (click) { if (io.KeyCtrl) { if (BuSelected(c.addr)) BU.sel.erase(std::find(BU.sel.begin(), BU.sel.end(), c.addr)); else BU.sel.insert(BU.sel.begin(), c.addr); } else BU.sel = {c.addr}; }
    } else if (click && !io.KeyCtrl) BU.sel.clear();
    if (!tip.empty()) ImGui::SetTooltip("%s", tip.c_str());
    ImVec2 o(p0.x + 46, p1.y - 46); struct { V3 d; const char* n; ImU32 c; } axes[] = {{{1, 0, 0}, "X", IM_COL32(255, 100, 100, 255)}, {{0, 1, 0}, "Y", IM_COL32(110, 235, 110, 255)}, {{0, 0, 1}, "Z front", IM_COL32(100, 160, 255, 255)}};
    for (auto& a : axes) { ImVec2 e(o.x + Dot(a.d, cam.right()) * 30, o.y - Dot(a.d, cam.up()) * 30); dl->AddLine(o, e, a.c, 2); dl->AddText(ImVec2(e.x + 3, e.y - 8), a.c, a.n); }
    dl->AddText(ImVec2(p0.x + 10, p0.y + 8), ImGui::GetColorU32(cDim), Fmt("%d blocks, %d bod%s, mass %.1f%s", (int)v.comps.size(), (int)v.bodies.size(), v.bodies.size() == 1 ? "y" : "ies", v.mass, S.mapMeshes && MU.busy ? ", loading models..." : "").c_str());
    FloatCorner(v, BU.v, ImVec2(p1.x, p0.y)); dl->PopClipRect();
    ImGui::SameLine(); ImGui::PushStyleColor(ImGuiCol_ChildBg, ThV(TC_PANEL)); ImGui::BeginChild("props", ImVec2(0, room.y), ImGuiChildFlags_Borders); ImGui::PopStyleColor(); if (PU.on && BU.sel.empty()) PipesPanel(v, true); else BuProps(); ImGui::EndChild();
    // ---- keys
    if (io.WantTextInput || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup)) return;
    if (io.KeyCtrl) {
        if (ImGui::IsKeyPressed(ImGuiKey_Z)) BU.f.back(io.KeyShift); if (ImGui::IsKeyPressed(ImGuiKey_Y)) BU.f.back(true);
        if (ImGui::IsKeyPressed(ImGuiKey_C, false) && !BU.sel.empty()) { ImGui::SetClipboardText(BuClip().c_str()); Toast(Fmt("%d blocks copied", (int)BU.sel.size())); }
        if (ImGui::IsKeyPressed(ImGuiKey_V, false)) if (auto* t = ImGui::GetClipboardText()) BuPaste(t, {0, 0, 0});
        if (ImGui::IsKeyPressed(ImGuiKey_A, false)) { BU.sel.clear(); for (auto& c : v.comps) if (S.map3Body < 0 || c.body == S.map3Body) BU.sel.push_back(c.addr); }
        return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) BuDelete();
    if (ImGui::IsKeyPressed(ImGuiKey_X, false)) BuTurn(0); else if (ImGui::IsKeyPressed(ImGuiKey_Y, false)) BuTurn(1); else if (ImGui::IsKeyPressed(ImGuiKey_Z, false)) BuTurn(2);
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { if (BU.tool != BT_SELECT) BU.tool = BT_SELECT; else BU.sel.clear(); }
    // arrows move along the axis of the vehicle that is closest to the screen's
    auto near_ = [](V3 d) { const float x = fabsf(d.x), z = fabsf(d.z); return x > z ? V3i{d.x > 0 ? 1 : -1, 0, 0} : V3i{0, 0, d.z > 0 ? 1 : -1}; }; const V3i r = near_(cam.right()), f = near_(cam.ahead()); auto neg = [](V3i a) { return V3i{-a.x, -a.y, -a.z}; };
    if (!BU.sel.empty()) for (auto& k : {std::pair<ImGuiKey, V3i>{ImGuiKey_RightArrow, r}, {ImGuiKey_LeftArrow, neg(r)}, {ImGuiKey_UpArrow, f}, {ImGuiKey_DownArrow, neg(f)}, {ImGuiKey_PageUp, V3i{0, 1, 0}}, {ImGuiKey_PageDown, V3i{0, -1, 0}}}) if (ImGui::IsKeyPressed(k.first)) { BuNudge(k.second); break; }
}
