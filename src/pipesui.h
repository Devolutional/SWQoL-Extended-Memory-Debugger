// Pipe runs and shafts in the 3D views of the block map: drawn through the blocks, named by what is in them or what turns them, with the
// logic of the valves, pumps, clutches and engines on them. Works for the running game and for an open vehicle file. Included by main.cpp.
#pragma once
#include "vfile.h"
#include "pipes.h"

static Library gLib; static Places gPlaces; static std::string gGameKnown;
static struct {
    bool on = false, fluid = true, shaft = true, bare = false, names = true;
    std::shared_ptr<const PipeMap> map; const void* of = nullptr; size_t count = 0; std::shared_ptr<const BlockIndex> lib; const void* nets = nullptr;
    std::map<std::string, std::shared_ptr<const BlockShape>> shapes; std::map<u64, int> mirror; int missing = 0;
    int pick = -1, hover = -1, over = -1;   // chosen, under the mouse in the list, under the mouse in the picture
} PU;

static u32 RunColor(const PipeRun& r) {
    if (r.bare) return 0xFF6A6A6A; if (!r.torque) return FluidColor(r.fluid);
    static const u32 c[] = {0xFF3C96FF, 0xFF3CD2FF, 0xFF78A0FF, 0xFF2878D2, 0xFF50B4F0}; return r.from.empty() ? 0xFF9AA0B0 : c[(r.sources.empty() ? 0 : r.sources[0]) % 5];
}
static std::string FirstUp(std::string s) { if (!s.empty()) s[0] = (char)toupper((u8)s[0]); return s; }
static std::string RunTitle(const PipeRun& r) {
    if (r.bare) return "Not connected"; if (!r.torque) return r.live && r.box.total < .05f ? "Empty" + (r.fluid >= 0 ? ", for " + std::string(FluidText(r.fluid)) : "") : FirstUp(r.fluid < 0 ? "Unknown fluid" : FluidText(r.fluid));
    const std::string who = r.sources.size() > 1 ? r.from.substr(0, r.from.find(", ")) + Fmt(" and %d more", (int)r.sources.size() - 1) : r.from;
    return r.live ? Fmt("%.1f RPS", fabsf(r.rps) < .05f ? 0 : r.rps) + (who.empty() ? ", nothing drives it" : " from " + who) : who.empty() ? "Shaft, nothing drives it" : "Shaft from " + who;
}
// Both pressures when a pump holds them apart.
static std::string RunAtm(const PipeRun& r) { return r.high - r.low < .05f ? Fmt("%.1f atm", r.high) : Fmt("%.1f to %.1f atm", r.low, r.high); }
static std::string RunState(const PipeRun& r) { return r.live && !r.torque ? Fmt("%s, %s, %.0f\xC2\xB0""C", r.box.text(3).c_str(), RunAtm(r).c_str(), r.box.temp) : ""; }
// The slots that decide what a block does to a run, such as the switch of a valve: on/off and number inputs.
template <class F> static void RunLogic(const Vehicle& v, const PipeRun& r, F f) {
    std::vector<int> seen; auto one = [&](int comp) { if (std::find(seen.begin(), seen.end(), comp) != seen.end()) return; seen.push_back(comp); auto& c = v.comps[comp]; for (int i = c.slot0; i < c.slot0 + c.slotN; ++i) { auto& s = v.slots[i]; if (s.kind <= K_COMPOSITE && s.exists && (s.source >= 0 || !s.targets.empty())) f(comp, i); } };
    for (auto& e : r.ends) one(e.comp); for (auto& n : r.next) one(n.second);
}
static std::string RunTip(const Vehicle& v, const PipeRun& r, bool live) {
    std::string t = RunTitle(r); const std::string s = RunState(r); if (!s.empty()) t += "\n" + s;
    if (!r.torque && !r.from.empty()) t += "\n" + std::string(r.fluid < 0 ? "from " : "known from ") + r.from + (r.through >= 0 ? ", further along" : "");
    if (!r.ends.empty()) { t += "\n\nOn it"; std::map<std::string, int> n; for (auto& e : r.ends) ++n[e.slot >= 0 ? v.comps[e.comp].title() + " (" + v.slots[e.slot].label + ")" : v.comps[e.comp].title()]; int k = 0; for (auto& q : n) { if (++k > 9) { t += Fmt("\n  and %d more", (int)n.size() - 9); break; } t += "\n  " + q.first + (q.second > 1 ? Fmt(" x%d", q.second) : ""); } }
    std::string l; int k = 0; RunLogic(v, r, [&](int, int i) { auto& q = v.slots[i]; if (q.source < 0 || ++k > 8) return; l += "\n  " + SlotName(v, i) + (live ? " = " + ValText(SlotVal(i), q.kind) : "") + "  from  " + SlotName(v, q.source); }); if (!l.empty()) t += "\n\nLogic" + l + (k > 8 ? Fmt("\n  and %d more", k - 8) : "");
    return t;
}
// Traces the vehicle again when it changed, and adds what the game says every time there is something new.
static void PipesTick(const Vehicle& v, bool file) {
    auto idx = gLib.index(); const Nets* n = !file && S.live.veh.get() == &v ? S.live.nets.get() : nullptr; if (!idx) return;
    if (PU.of == &v && PU.count == v.comps.size() && PU.lib == idx && PU.nets == n) return;
    const bool other = PU.of != &v || PU.count != v.comps.size() || PU.lib != idx || !PU.map; if (PU.lib != idx) PU.shapes.clear();
    if (other || (n && !PU.nets)) {
        std::unordered_map<int, std::pair<int, float>> tank; if (n) for (auto& t : n->tanks) if (t.comp >= 0) { int b = 0; for (int i = 1; i < 13; ++i) if (t.box.amount[i] > t.box.amount[b]) b = i; tank[t.comp] = {t.box.total > .05f ? b : -1, t.box.total}; }
        PU.missing = 0; std::unordered_set<std::string> gone; std::map<u64, int> flips;
        auto shape = [&](const Comp& c) -> const BlockShape* { auto f = PU.shapes.find(c.def->key); if (f == PU.shapes.end()) f = PU.shapes.emplace(c.def->key, gLib.shape(c.def->key)).first; if (!f->second && gone.insert(c.def->key).second) ++PU.missing; return f->second.get(); };
        auto mir = [&](const Comp& c) { if (c.def->shape) return c.def->mirror; auto f = flips.find(c.def->addr); if (f != flips.end()) return f->second; return flips[c.def->addr] = S.proc ? S.proc->rd<int>(c.def->addr + BlockArt::DEF_MIRROR) : 0; };
        auto holds = [&](const Comp& c) -> std::pair<int, float> {
            if (!file) { auto f = tank.find((int)(&c - v.comps.data())); return f == tank.end() ? std::pair<int, float>{-1, 0} : f->second; }
            if (!PipeTracer::holds(*c.def->shape)) return {-1, 0}; const XNode* o = ((const XNode*)c.addr)->child("o"); return {o ? o->integer("fluid_type") : 0, o ? (float)o->num("fluid_fill", 0) : 0};
        };
        auto m = std::make_shared<PipeMap>(PipeTracer::trace(v, shape, mir, holds)); if (PU.map && PU.pick >= (int)m->runs.size()) PU.pick = -1; PU.map = m; PU.hover = PU.over = -1;
    }
    if (n) { auto m = std::make_shared<PipeMap>(*PU.map); PipeTracer::live(*m, v, *n); PU.map = m; }
    PU.of = &v; PU.count = v.comps.size(); PU.lib = idx; PU.nets = n;
}
static bool RunShown(const Vehicle& v, const PipeRun& r) { (void)v; return (r.bare ? PU.bare : r.torque ? PU.shaft : PU.fluid) && (r.ends.size() > 1 || !r.pipes.empty()) && (S.map3Body < 0 || r.body == S.map3Body); }

// Draws them over the picture. line(a, b, color, width) and spot(point, &screen) are those of the view. Returns the text for the mouse.
template <class L, class P> static std::string PipesDraw(const Vehicle& v, bool file, ImVec2 p0, ImVec2 p1, bool hov, L line, P spot) {
    if (!PU.map || PU.of != &v) return ""; auto& m = *PU.map; auto* dl = ImGui::GetWindowDrawList(); const float fs = ImGui::GetFontSize(); const ImVec2 mouse = ImGui::GetIO().MousePos;
    dl->AddRectFilled(p0, p1, IM_COL32(12, 14, 18, 165)); const int hot = PU.hover >= 0 ? PU.hover : PU.over >= 0 ? PU.over : PU.pick; int over = -1; float best = 81; std::string tip;
    struct Name { ImVec2 at; std::string text; u32 color; size_t size; bool hot; }; std::vector<Name> names;
    for (int pass = 0; pass < 2; ++pass) for (int i = 0; i < (int)m.runs.size(); ++i) {   // the one that counts goes on top
        auto& r = m.runs[i]; if ((i == hot) != (pass == 1) || !RunShown(v, r)) continue; u32 c = RunColor(r); if (hot >= 0 && i != hot) c = (c & 0xFFFFFF) | 0x50000000; const float w = i == hot ? 5.f : r.bare ? 1.5f : 3.2f;
        ImVec2 mid; float far_ = 1e30f; const ImVec2 want((p0.x + p1.x) / 2, (p0.y + p1.y) / 2); bool any = false; (void)want;
        for (auto& l : r.lines) line(l.first, l.second, (c & 0xFF000000) > 0x80000000 ? 0xB0000000 : 0x40000000, w + 2.5f);
        V3 mean; for (auto& l : r.lines) mean = mean + l.first * (1.f / r.lines.size());
        for (auto& l : r.lines) {
            line(l.first, l.second, c, w); ImVec2 a, b; if (!spot(l.first, a) || !spot(l.second, b)) continue; const V3 d = l.first - mean; const float n = Dot(d, d); if (n < far_) { far_ = n; mid = a; any = true; }
            if (hov) { const float x = b.x - a.x, y = b.y - a.y, k = std::max(0.f, std::min(1.f, ((mouse.x - a.x) * x + (mouse.y - a.y) * y) / std::max(.01f, x * x + y * y))), u = mouse.x - a.x - x * k, z = mouse.y - a.y - y * k; if (u * u + z * z < best) { best = u * u + z * z; over = i; } }
        }
        for (auto& e : r.ends) { ImVec2 a; if (spot({(float)e.cell.x, (float)e.cell.y, (float)e.cell.z}, a)) { const bool src = std::find(r.sources.begin(), r.sources.end(), e.comp) != r.sources.end(); dl->AddCircleFilled(a, src ? 7.f : 4.5f, c); if (src) dl->AddCircle(a, 9.5f, (c & 0xFF000000) | 0xFFFFFF, 0, 1.6f); } }
        if (any && PU.names && !r.bare && (hot < 0 || i == hot)) names.push_back({mid, RunTitle(r) + (r.live && !r.torque && r.box.total >= .05f ? "  " + RunAtm(r) : ""), c, r.pipes.size() + r.ends.size(), i == hot});
    }
    if (hot >= 0 && hot < (int)m.runs.size()) RunLogic(v, m.runs[hot], [&](int comp, int i) {   // the wires that switch what is on it, and those that read it
        auto one = [&](int out, int in) { auto &a = v.slots[out], &b = v.slots[in]; const u32 c = ImGui::ColorConvertFloat4ToU32(KindColor(b.kind)); line({(float)a.pos.x, (float)a.pos.y, (float)a.pos.z}, {(float)b.pos.x, (float)b.pos.y, (float)b.pos.z}, c, 1.8f); };
        if (v.slots[i].source >= 0) { one(v.slots[i].source, i); const int s = v.slots[i].source; ImVec2 q; if (spot({(float)v.slots[s].pos.x, (float)v.slots[s].pos.y, (float)v.slots[s].pos.z}, q) && names.size() < 60) names.push_back({q, SlotName(v, s) + (file ? "" : " = " + ValText(SlotVal(s), v.slots[s].kind)), ImGui::ColorConvertFloat4ToU32(KindColor(v.slots[s].kind)), 1, false}); }
        else for (int t : v.slots[i].targets) one(i, t); (void)comp; });
    std::sort(names.begin(), names.end(), [](const Name& a, const Name& b) { return a.hot != b.hot ? a.hot : a.size > b.size; }); std::vector<ImVec4> used;
    for (auto& n : names) {
        const ImVec2 z = ImGui::CalcTextSize(n.text.c_str()); const ImVec4 q(n.at.x + 9, n.at.y - fs * 1.3f, n.at.x + 17 + z.x, n.at.y - fs * 1.3f + z.y + 4); bool hit = q.z < p0.x || q.x > p1.x || q.w < p0.y || q.y > p1.y; for (auto& u : used) hit |= q.x < u.z && q.z > u.x && q.y < u.w && q.w > u.y; if (hit) continue; used.push_back(q);
        dl->AddRectFilled(ImVec2(q.x, q.y), ImVec2(q.z, q.w), IM_COL32(10, 13, 18, 225), 4); dl->AddRect(ImVec2(q.x, q.y), ImVec2(q.z, q.w), n.color, 4); dl->AddText(ImVec2(q.x + 4, q.y + 2), IM_COL32(235, 238, 242, 255), n.text.c_str());
    }
    PU.over = over; if (over >= 0 && PU.hover < 0) tip = RunTip(v, m.runs[over], !file);
    return tip;
}
// The list next to the picture.
static void PipesPanel(const Vehicle& v, bool file) {
    const float fs = ImGui::GetFontSize(); PU.hover = -1;
    ImGui::Checkbox("Fluids", &PU.fluid); Tip("Pipes that carry a fluid, in the color of what is in them."); ImGui::SameLine(); ImGui::Checkbox("Shafts", &PU.shaft); Tip("Pipes that pass on RPS. The ringed block turns them."); ImGui::SameLine(); ImGui::Checkbox("Loose", &PU.bare); Tip("Pipes with no block on them."); ImGui::SameLine(); ImGui::Checkbox("Names", &PU.names); Tip("What is in each run, written next to it.");
    if (!PU.map || PU.of != &v) { ImGui::TextColored(cDim, "%s", gLib.index() ? "Tracing..." : "Reading the game's blocks..."); return; } auto& m = *PU.map;
    if (PU.missing) { ImGui::TextColored(cWarn, "%d kind%s of block not found on this PC", PU.missing, PU.missing == 1 ? "" : "s"); Tip("Their pipe connections are not known, so runs through them end there."); }
    for (int kind = 0; kind < 2; ++kind) {
        if (kind ? !PU.shaft : !PU.fluid) continue; std::vector<int> l; for (int i = 0; i < (int)m.runs.size(); ++i) if (!m.runs[i].bare && m.runs[i].torque == (kind == 1) && RunShown(v, m.runs[i])) l.push_back(i);
        std::sort(l.begin(), l.end(), [&](int a, int b) { auto &x = m.runs[a], &y = m.runs[b]; if (!kind && x.fluid != y.fluid) return (u32)x.fluid < (u32)y.fluid; return x.pipes.size() + x.ends.size() > y.pipes.size() + y.ends.size(); });
        ImGui::Spacing(); Heading(kind ? "Shafts" : "Fluids"); if (l.empty()) ImGui::TextColored(cDim, "None");
        for (int i : l) {
            auto& r = m.runs[i]; ImGui::PushID(i); const ImVec2 q = ImGui::GetCursorScreenPos(); ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(q.x, q.y + 2), ImVec2(q.x + fs * .45f, q.y + fs), RunColor(r), 3); ImGui::SetCursorPosX(ImGui::GetCursorPosX() + fs * .8f);
            if (ImGui::Selectable(RunTitle(r).c_str(), i == PU.pick)) PU.pick = i == PU.pick ? -1 : i; if (ImGui::IsItemHovered()) PU.hover = i; Tip("%s", RunTip(v, r, !file).c_str());
            if (i == PU.pick) {
                ImGui::Indent(fs * .8f); const std::string s = RunState(r); if (!s.empty()) ImGui::TextWrapped("%s", s.c_str()); ImGui::TextColored(cDim, "%d pipes, %d connections", (int)r.pipes.size(), (int)r.ends.size());
                std::vector<int> done; auto go = [&](int comp) { if (file) { extern void BuSelect(u64); BuSelect(v.comps[comp].addr); } else SelectComp(v, comp, true); };
                for (auto& e : r.ends) { if (std::find(done.begin(), done.end(), e.slot) != done.end() && e.slot >= 0) continue; done.push_back(e.slot); if (Link(e.slot >= 0 ? SlotName(v, e.slot) : v.comps[e.comp].title(), 1000 + (int)done.size())) go(e.comp); for (auto& p : r.push) if (p.first == e.comp) { ImGui::SameLine(); ImGui::TextColored(cDim, r.torque ? "%+.2f" : "%+.2f l/tick", r.torque ? p.second : -p.second); Tip(r.torque ? "How hard it pushes the shaft (+) or holds it back (-)." : "What it puts into the pipes (+) or takes out (-)."); break; } }
                int k = 0; RunLogic(v, r, [&](int, int t) { auto& q = v.slots[t]; if (q.source < 0) return; if (!k++) { ImGui::Spacing(); ImGui::TextColored(cDim, "Logic"); } ImGui::PushID(t); if (Link(q.label.empty() ? "input" : q.label, 1)) go(q.comp); Tip("%s", SlotName(v, t).c_str()); if (!file) { ImGui::SameLine(); ValueCell(SlotVal(t), q.kind); } ImGui::Indent(fs); if (Link("from " + SlotName(v, q.source), 2)) go(v.slots[q.source].comp); ImGui::Unindent(fs); ImGui::PopID(); });
                for (auto& n : r.next) { ImGui::PushID(5000 + n.first); if (Link("Goes on behind " + v.comps[n.second].title(), 3)) PU.pick = n.first; ImGui::PopID(); }
                ImGui::Unindent(fs * .8f); ImGui::Spacing();
            }
            ImGui::PopID();
        }
    }
}
