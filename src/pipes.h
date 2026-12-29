// Pipe runs and shafts of a vehicle, traced from the connection faces of its blocks, so that it works for a file as well as for a
// vehicle in the running game. Says what flows in each, or what turns it, and which logic controls the valves, pumps and gears on it.
#pragma once
#include <functional>
#include "map3d.h"
#include "defs.h"
#include "nets.h"

struct PipeEnd { int comp = -1, slot = -1; V3i cell, dir; };                      // where a run enters a block
struct PipeRun {
    bool torque = false, bare = false;                                          // bare: pipes with nothing on them
    int body = 0, fluid = -1;                              // fluid: index in kFluids, 13 coolant, -1 not known
    std::vector<std::pair<V3, V3>> lines; std::vector<int> pipes; std::vector<PipeEnd> ends;
    std::vector<std::pair<int, int>> next;                                      // other runs behind a block: run, block
    std::vector<int> sources;                                                   // blocks that put something in, or that turn it
    std::string from;                                                           // why the fluid is known, or what turns it
    int sure = 0;                                                               // how certain the fluid is, 0..6
    int through = -1;                                                           // known from this run on
    // from the running game
    bool live = false; float rps = 0; FluidBox box; float low = 0, high = 0;   // atm, on the two sides of its pumps
     std::vector<std::pair<int, float>> push;   // block and how much it pushes (torque) or lets in (litres per tick)
};
struct PipeMap { std::vector<PipeRun> runs; std::vector<int> ofComp[2]; };           // ofComp: run of a pipe block, by fluid and torque. -1: none, -2: a block between runs

inline V3i SideDir(int s) { static const V3i d[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}; return s >= 0 && s < 6 ? d[s] : V3i{0, 0, 0}; }
inline V3i MirrorBy(int m, V3i p) { return {m & 1 ? -p.x : p.x, m & 2 ? -p.y : p.y, m & 4 ? -p.z : p.z}; }
inline const char* FluidText(int f) { return f < 0 ? "not known" : f == 13 ? "coolant" : kFluids[f]; }
inline u32 FluidColor(int f) {   // ABGR
    static const u32 c[] = {0xFFF0A050, 0xFF38B8F0, 0xFF4080FF, 0xFFF4ECD8, 0xFF7A8796, 0xFF6050A0, 0xFFC8B428, 0xFFFFFFFF, 0xFF5078A0, 0xFF405A78, 0xFFFFE07A, 0xFFB0E0B0, 0xFFE0A0FF, 0xFFE8C878};
    return f < 0 || f > 13 ? 0xFFB478DC : c[f];
}

class PipeTracer {
public:
    // shape: the definition of a block. mirror: its flipped axes.
    static PipeMap trace(const Vehicle& v, const std::function<const BlockShape*(const Comp&)>& shape, const std::function<int(const Comp&)>& mirror, const std::function<std::pair<int, float>(const Comp&)>& tank) {
        PipeMap m; m.ofComp[0].assign(v.comps.size(), -1); m.ofComp[1] = m.ofComp[0];
        struct Open { V3i cell; int side, body, id; }; std::vector<Open> opens; std::unordered_map<u64, int> at; std::vector<int> up;   // openings, joined into groups
        struct Port { int comp, slot, trans; }; std::vector<Port> ports;                                                        // comp -1: a pipe block
        auto key = [](int body, V3i p, int side) { return (u64)(body & 0xFFFF) << 48 | (u64)((p.x + 8192) & 0x3FFF) << 34 | (u64)((p.y + 8192) & 0x3FFF) << 20 | (u64)((p.z + 8192) & 0x3FFF) << 6 | (u64)side; };
        std::vector<const BlockShape*> sh(v.comps.size()); std::vector<int> mir(v.comps.size());
        std::vector<std::vector<int>> portsOf(v.comps.size());
        for (int i = 0; i < (int)v.comps.size(); ++i) {
            auto& c = v.comps[i]; sh[i] = c.mc >= 0 ? nullptr : shape(c); if (!sh[i]) continue; mir[i] = mirror(c); int pipe = -1;
            for (auto& s : sh[i]->sides) {
                if (s.trans != 1 && s.trans != 2) continue; const bool t = s.trans == 1; const V3i cell = c.world(MirrorBy(mir[i], s.at)), q = MirrorBy(mir[i], SideDir(s.side));
                const V3i d{c.rot[0] * q.x + c.rot[3] * q.y + c.rot[6] * q.z, c.rot[1] * q.x + c.rot[4] * q.y + c.rot[7] * q.z, c.rot[2] * q.x + c.rot[5] * q.y + c.rot[8] * q.z}; int side = -1; for (int k = 0; k < 6; ++k) { const V3i e = SideDir(k); if (e.x == d.x && e.y == d.y && e.z == d.z) side = k; } if (side < 0) continue;
                int id;
                if (sh[i]->type == 6) { if (pipe < 0) { pipe = (int)ports.size(); ports.push_back({-1 - i, -1, 0}); up.push_back(pipe); } id = pipe; }   // any pipe takes a fluid as well as a shaft
                else {   // the port in this cell, or the closest one
                    int best = -1, gap = INT_MAX; const Kind want = t ? K_TORQUE : K_FLUID;
                    for (int k = c.slot0; k < c.slot0 + c.slotN; ++k) { auto& z = v.slots[k]; if (z.kind != want) continue; const int dist = abs(z.pos.x - cell.x) + abs(z.pos.y - cell.y) + abs(z.pos.z - cell.z); if (dist < gap) { gap = dist; best = k; } }
                    id = -1; if (best >= 0) for (int p : portsOf[i]) if (ports[p].slot == best) id = p;
                    if (id < 0) { id = (int)ports.size(); ports.push_back({i, best, s.trans}); up.push_back(id); portsOf[i].push_back(id); }
                }
                at[key(c.body, cell, side)] = (int)opens.size(); opens.push_back({cell, side, c.body, id});
            }
        }
        std::function<int(int)> root = [&](int a) { while (up[a] != a) a = up[a] = up[up[a]]; return a; };
        for (auto& o : opens) { const V3i e = SideDir(o.side); auto f = at.find(key(o.body, {o.cell.x + e.x, o.cell.y + e.y, o.cell.z + e.z}, o.side ^ 1)); if (f == at.end()) continue; const int q = opens[f->second].id; if (!ports[q].trans || !ports[o.id].trans || ports[q].trans == ports[o.id].trans) up[root(o.id)] = root(q); }
        // Pumps only push along what is in the pipes: both sides are one run, drawn through the pump.
        struct Across { int port; V3 a, b; }; std::vector<Across> across;
        for (int i = 0; i < (int)v.comps.size(); ++i) if (sh[i] && pump(*sh[i])) for (size_t a = 0; a < portsOf[i].size(); ++a) for (size_t b = a + 1; b < portsOf[i].size(); ++b) {
            auto &x = ports[portsOf[i][a]], &y = ports[portsOf[i][b]]; if (x.trans != 2 || y.trans != 2 || x.slot < 0 || y.slot < 0 || !Through(v.slots[x.slot].label, v.slots[y.slot].label)) continue;
            up[root(portsOf[i][a])] = root(portsOf[i][b]); auto at3 = [&](int s) { auto& p = v.slots[s].pos; return V3{(float)p.x, (float)p.y, (float)p.z}; }; across.push_back({portsOf[i][a], at3(x.slot), at3(y.slot)});
        }
        // Pipes with both a shaft and a fluid on them are two runs in the same place.
        std::vector<int> kinds(ports.size()); for (int p = 0; p < (int)ports.size(); ++p) kinds[root(p)] |= ports[p].trans;
        std::map<std::pair<int, bool>, int> runOf;
        auto runAt = [&](int p, bool torque) { const int g = root(p); auto f = runOf.find({g, torque}); if (f != runOf.end()) return f->second; const int n = (int)m.runs.size(); runOf[{g, torque}] = n; m.runs.emplace_back(); m.runs[n].torque = torque; m.runs[n].bare = !kinds[g]; return n; };
        auto runsOf = [&](int p) { std::vector<int> l; if (ports[p].trans) l.push_back(runAt(p, ports[p].trans == 1)); else { const int k = kinds[root(p)]; if (k != 1) l.push_back(runAt(p, false)); if (k & 1) l.push_back(runAt(p, true)); } return l; };
        for (int p = 0; p < (int)ports.size(); ++p) for (int n : runsOf(p)) if (ports[p].comp < 0) { const int c = -1 - ports[p].comp; m.runs[n].pipes.push_back(c); m.ofComp[m.runs[n].torque][c] = n; m.runs[n].body = v.comps[c].body; }
        for (auto& o : opens) {
            auto& p = ports[o.id]; for (int run : runsOf(o.id)) { PipeRun& r = m.runs[run]; const V3i e = SideDir(o.side); const V3 a{(float)o.cell.x, (float)o.cell.y, (float)o.cell.z}, b{a.x + e.x * .5f, a.y + e.y * .5f, a.z + e.z * .5f};
            r.lines.push_back({a, b}); r.body = o.body; if (p.comp >= 0) { r.ends.push_back({p.comp, p.slot, o.cell, e}); if (m.ofComp[r.torque][p.comp] == -1) m.ofComp[r.torque][p.comp] = -2; } }
        }
        for (int i = 0; i < (int)v.comps.size(); ++i) {   // a pipe through several cells, such as a long one, still draws in one piece
            auto& c = v.comps[i]; for (int t = 0; t < 2; ++t) { const int n = m.ofComp[t][i]; if (n < 0 || sh[i]->cells.size() < 2) continue; std::vector<V3> mid; for (auto& s : sh[i]->sides) if (s.trans == 1) { const V3i q = c.world(MirrorBy(mir[i], s.at)); mid.push_back({(float)q.x, (float)q.y, (float)q.z}); } for (size_t k = 1; k < mid.size(); ++k) m.runs[n].lines.push_back({mid[k - 1], mid[k]}); }
        }
        for (auto& c : across) if (c.a.x != c.b.x || c.a.y != c.b.y || c.a.z != c.b.z) m.runs[runAt(c.port, false)].lines.push_back({c.a, c.b});
        // ---- what passes from one run to the next: through valves, gearboxes and across joints
        auto link = [&](int a, int b, int comp) { if (a == b) return; for (auto& q : m.runs[a].next) if (q.first == b) return; m.runs[a].next.push_back({b, comp}); m.runs[b].next.push_back({a, comp}); };
        for (int i = 0; i < (int)v.comps.size(); ++i) for (size_t a = 0; a < portsOf[i].size(); ++a) for (size_t b = a + 1; b < portsOf[i].size(); ++b) {
            auto &x = ports[portsOf[i][a]], &y = ports[portsOf[i][b]]; if (x.trans != y.trans || x.slot < 0 || y.slot < 0) continue;
            if (sh[i]->type != 5 && Through(v.slots[x.slot].label, v.slots[y.slot].label)) link(runAt(portsOf[i][a], x.trans == 1), runAt(portsOf[i][b], x.trans == 1), i);
        }
        std::map<std::array<int, 3>, std::vector<int>> cellOf; for (int i = 0; i < (int)v.comps.size(); ++i) if (!portsOf[i].empty()) cellOf[{v.comps[i].pos.x, v.comps[i].pos.y, v.comps[i].pos.z}].push_back(i);
        for (int i = 0; i < (int)v.comps.size(); ++i) {   // the other half of a pivot, hinge or slider
            if (portsOf[i].empty() || sh[i]->child.empty()) continue; V3i q; if (sh[i]->xml) if (auto* n = sh[i]->xml->child("voxel_location_child")) q = {n->integer("x"), n->integer("y"), n->integer("z")};
            const V3i p = v.comps[i].world(MirrorBy(mir[i], q)); auto f = cellOf.find({p.x, p.y, p.z}); if (f == cellOf.end()) continue;
            for (int o : f->second) if (o != i && v.comps[o].def->key == sh[i]->child) for (int a : portsOf[i]) for (int b : portsOf[o]) if (ports[a].trans == ports[b].trans) link(runAt(a, ports[a].trans == 1), runAt(b, ports[a].trans == 1), i);
        }
        // ---- where it comes from
        for (auto& r : m.runs) {
            auto know = [&](int f, int sure, const std::string& why) { if (sure > r.sure) { r.sure = sure; r.fluid = f; r.from = why; } };
            for (auto& e : r.ends) {
                auto& c = v.comps[e.comp]; const int type = sh[e.comp]->type; const std::string label = e.slot >= 0 ? v.slots[e.slot].label : "", what = c.title(); const std::string desc = Desc(*sh[e.comp], label);
                if (r.torque) { if (type == 5 || type == 34 || type == 52 || type == 53 || (type == 31 && desc.find("power output") != std::string::npos)) if (std::find(r.sources.begin(), r.sources.end(), e.comp) == r.sources.end()) { r.sources.push_back(e.comp); r.from += (r.from.empty() ? "" : ", ") + what; } continue; }
                const std::pair<int, float> t = tank(c);
                if (t.first >= 0) { know(t.first, t.second > 0 ? 6 : 1, what); r.sources.push_back(e.comp); }
                if (label == "Air") know(3, 5, what); else if (label.find("Exhaust") != std::string::npos) know(4, 5, what); else if (label.find("Coolant") != std::string::npos) know(13, 2, what);
                else if (label == "Fuel") know(type == 5 || c.def->key.find("modular") != std::string::npos ? 1 : 2, 4, what); else if (label.find("Steam") != std::string::npos) know(7, 4, what);
                else if (label == "Hydrogen") know(12, 5, what); else if (label == "Oxygen") know(10, 5, what); else if (label.compare(0, 4, "Air ") == 0) know(3, 4, what);
                else if (desc.find("ocean") != std::string::npos || desc.find("exterior") != std::string::npos || desc.find("into the system") != std::string::npos) { if (r.fluid < 0 && r.from.empty()) r.from = "outside or a closed room, at " + what; }
            }
        }
        for (int pass = 0; pass < 3; ++pass) {   // carry it on through blocks that let it pass, the closest source first. An empty tank in a file says little, so what is known for certain goes first
            const bool turn = pass == 2; const int least = pass ? 1 : 2;
            std::vector<int> open; for (int i = 0; i < (int)m.runs.size(); ++i) if (turn ? m.runs[i].torque && !m.runs[i].sources.empty() : !m.runs[i].torque && m.runs[i].sure >= least) open.push_back(i);
            for (size_t k = 0; k < open.size(); ++k) for (auto& n : std::vector<std::pair<int, int>>(m.runs[open[k]].next)) { auto &a = m.runs[open[k]], &b = m.runs[n.first]; if (turn ? !b.from.empty() : b.sure >= least) continue; b.sure = a.sure; b.fluid = a.fluid; b.from = a.from; b.through = open[k]; open.push_back(n.first); }
        }
        return m;
    }
    // Adds what the running game says about each run.
    static void live(PipeMap& m, const Vehicle& v, const Nets& n) {
        std::unordered_map<int, int> fl, tq; for (int i = 0; i < (int)n.fluid.size(); ++i) for (auto& p : n.fluid[i].ports) if (p.ix >= 0) fl[p.ix] = i; for (int i = 0; i < (int)n.torque.size(); ++i) for (auto& p : n.torque[i].ports) if (p.ix >= 0) tq[p.ix] = i;
        for (auto& r : m.runs) {
            r.live = false; r.push.clear(); auto& of = r.torque ? tq : fl; std::vector<int> nets; for (auto& e : r.ends) { auto f = of.find(e.slot); if (f != of.end() && std::find(nets.begin(), nets.end(), f->second) == nets.end()) nets.push_back(f->second); } if (nets.empty()) continue; const int net = nets[0]; r.live = true;
            if (r.torque) { auto& t = n.torque[net]; r.rps = t.rps; for (auto& p : t.ports) if (p.ix >= 0 && fabsf(p.b) > 1e-4f) r.push.push_back({v.slots[p.ix].comp, p.b}); }
            else {   // the game keeps the pipes on each side of a pump apart, with a pressure of their own
                for (size_t k = 0; k < nets.size(); ++k) {
                    auto& f = n.fluid[nets[k]]; const float p = f.box.pressure(); if (!k) { r.box = f.box; r.low = r.high = p; } else { const float t = r.box.total + f.box.total; r.box.temp = t > 0 ? (r.box.temp * r.box.total + f.box.temp * f.box.total) / t : r.box.temp; r.box.total = t; r.box.cap += f.box.cap; for (int i = 0; i < 13; ++i) r.box.amount[i] += f.box.amount[i]; r.low = std::min(r.low, p); r.high = std::max(r.high, p); }
                    for (auto& q : f.ports) if (q.ix >= 0 && fabsf(q.a) > 1e-3f) r.push.push_back({v.slots[q.ix].comp, q.a});
                }
                if (r.box.total > .05f) { int b = 0; for (int i = 1; i < 13; ++i) if (r.box.amount[i] > r.box.amount[b]) b = i; r.fluid = b; }
            }
            std::sort(r.push.begin(), r.push.end(), [](auto& a, auto& b) { return fabsf(a.second) > fabsf(b.second); });
        }
    }

    // Everything that pumps from its inlet to its outlet, whatever drives it.
    static bool pump(const BlockShape& s) { auto f = s.attr.find("water_component_type"); const int w = f == s.attr.end() ? 0 : atoi(f->second.c_str()); return s.type == 25 || (s.type == 24 && (w == 14 || w == 22)) || s.name.find("Pump") != std::string::npos; }
    // Tanks, gas bottles and fluid spawners: the blocks with a fluid of their own.
    static bool holds(const BlockShape& s) { auto f = s.attr.find("water_component_type"); const int w = f == s.attr.end() ? 0 : atoi(f->second.c_str()); return s.type == 24 && (w == 7 || w == 8 || w == 20); }

private:
    static std::string Desc(const BlockShape& s, const std::string& label) { for (auto& n : s.nodes) if ((n.type == 2 || n.type == 3) && n.label == label) return n.desc; return ""; }
    // Whether two ports of one block are two ends of the same way.
    static bool Through(std::string a, std::string b) {
        auto cut = [](std::string s) { bool way = false; for (const char* w : {" In", " Out"}) { const size_t n = strlen(w); if (s.size() > n && s.compare(s.size() - n, n, w) == 0) { s.resize(s.size() - n); way = true; } } for (const char* w : {"In ", "Out "}) if (s.compare(0, strlen(w), w) == 0) { s = s.substr(strlen(w)); way = true; } return std::make_pair(s, way); };
        auto x = cut(a), y = cut(b); if (x.first == y.first) return true; if (x.second || y.second) return false;
        auto ab = [](const std::string& s) { return s.size() > 2 && s[s.size() - 2] == ' ' && (s.back() == 'A' || s.back() == 'B'); }; return ab(x.first) && ab(y.first) && x.first.substr(0, x.first.size() - 2) == y.first.substr(0, y.first.size() - 2);
    }
};
