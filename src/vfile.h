// Vehicle and microcontroller files: reading them, changing them block by block, and writing them back.
#pragma once
#include "defs.h"

struct McKind { const char* name; const char* title; u8 in, out; };   // kinds of the first input and output, see Kind
static const McKind kMcKinds[] = {
    {"not", "NOT", 0, 0}, {"and", "AND", 0, 0}, {"or", "OR", 0, 0}, {"xor", "XOR", 0, 0}, {"nand", "NAND", 0, 0}, {"nor", "NOR", 0, 0}, {"add", "Add", 1, 1}, {"subtract", "Subtract", 1, 1}, {"multiply", "Multiply", 1, 1}, {"divide", "Divide", 1, 1},
    {"function", "Function, 3 inputs", 1, 1}, {"clamp", "Clamp", 1, 1}, {"threshold", "Threshold", 1, 0}, {"memory", "Memory register", 0, 1}, {"abs", "Absolute", 1, 1}, {"constant_number", "Constant number", 1, 1}, {"constant_bool", "Constant on", 0, 0}, {"greater_than", "Greater than", 1, 0}, {"less_than", "Less than", 1, 0}, {"property_slider", "Property slider", 1, 1},
    {"property_selector", "Property dropdown", 1, 1}, {"numerical_junction", "Numerical junction", 1, 1}, {"numerical_switchbox", "Numerical switchbox", 1, 1}, {"pid_controller", "PID controller", 1, 1}, {"sr_latch", "SR latch", 0, 0}, {"jk_flip_flop", "JK flip-flop", 0, 0}, {"capacitor", "Capacitor", 0, 0}, {"blinker", "Blinker", 0, 0}, {"push_to_toggle", "Push to toggle", 0, 0}, {"composite_read_bool", "Composite read, on/off", 2, 0},
    {"composite_write_bool", "Composite write, on/off", 2, 2}, {"composite_read_f32", "Composite read, number", 2, 1}, {"composite_write_f32", "Composite write, number", 2, 2}, {"property_toggle", "Property toggle", 0, 0}, {"property_number", "Property number", 1, 1}, {"delta", "Delta", 1, 1}, {"function_8_inputs", "Function, 8 inputs", 1, 1}, {"up_down", "Up/down counter", 0, 1}, {"modulo", "Modulo", 1, 1}, {"advanced_pid", "Advanced PID controller", 1, 1},
    {"composite_write_f32_large", "Composite write, numbers", 2, 2}, {"composite_write_bool_large", "Composite write, on/offs", 2, 2}, {"equal", "Equal", 1, 0}, {"property_output_number", "Tooltip number", 1, 1}, {"property_output_bool", "Tooltip on/off", 0, 0}, {"function_1_input", "Function, 1 input", 1, 1}, {"function_bool_4_inputs", "Logic function, 4 inputs", 0, 0}, {"function_bool_8_inputs", "Logic function, 8 inputs", 0, 0}, {"pulse", "Pulse", 0, 0}, {"ton", "Timer TON", 0, 0},
    {"tof", "Timer TOF", 0, 0}, {"rto", "Timer RTO", 0, 0}, {"rtf", "Timer RTF", 0, 0}, {"composite_switchbox", "Composite switchbox", 2, 2}, {"number_to_composite_binary", "Number to composite bits", 1, 2}, {"composite_binary_to_number", "Composite bits to number", 2, 1}, {"lua_script", "Lua script", 2, 2}, {"video_switchbox", "Video switchbox", 3, 3}, {"property_text", "Property text", 1, 1}, {"audio_switchbox", "Audio switchbox", 4, 4}};
static const char* const kBridgeKinds[] = {"on/off input", "on/off output", "number input", "number output", "composite input", "composite output", "video input", "video output", "audio input", "audio output"};
// The numbers node types have in files.
inline Kind FileKind(int t) { static const Kind k[] = {K_BOOL, K_NUMBER, K_TORQUE, K_FLUID, K_ELECTRIC, K_COMPOSITE, K_VIDEO, K_AUDIO, K_ROPE}; return t >= 0 && t < 9 ? k[t] : K_UNKNOWN; }

// ---- a board: <microprocessor> of its own file, or <microprocessor_definition> in a vehicle
struct McFile {
    struct Elem { XNode *object, *twin; int id, type; bool bridge; std::string label; float x, y; std::vector<std::pair<int, int>> from; };  // twin: the game saves every element twice. from: element and output each input is wired to
    static std::vector<Elem> elements(XNode* mp) {
        std::vector<Elem> r; XNode* g = mp->child("group"); if (!g) return r;
        std::map<int, std::string> label; if (auto* n = mp->child("nodes")) for (auto& k : n->kids) if (auto* q = k->child("node")) label[k->integer("component_id")] = q->get("label");
        const char* const lists[2][2] = {{"components_bridge", "component_bridge_states"}, {"components", "component_states"}};
        for (int side = 0; side < 2; ++side) {
            XNode *l = g->child(lists[side][0]), *t = g->child(lists[side][1]); if (!l) continue; int i = 0;
            for (auto& c : l->kids) {
                if (c->tag != "c") continue;
                Elem e{}; e.object = c->child("object"); if (t) e.twin = t->child(("c" + std::to_string(i)).c_str()); ++i; if (!e.object) continue;
                e.id = e.object->integer("id"); e.type = c->integer("type"); e.bridge = side == 0; if (e.bridge) e.label = label[e.id];
                if (auto* q = e.object->child("pos")) { e.x = q->num("x"); e.y = q->num("y"); }
                for (auto& k : e.object->kids) if (k->tag.compare(0, 2, "in") == 0 && k->tag != "int" && k->raw("component_id")) e.from.push_back({k->integer("component_id"), k->integer("node_index")});
                r.push_back(std::move(e));
            }
        }
        return r;
    }
    static std::string kind(const Elem& e) { return e.bridge ? (e.type >= 0 && e.type < 10 ? kBridgeKinds[e.type] : "input/output") : e.type >= 0 && e.type < 60 ? kMcKinds[e.type].title : Fmt("type %d", e.type); }
    static void set(Elem& e, const std::string& key, const std::string& value) { e.object->set(key, value); if (e.twin) e.twin->set(key, value); }
    static int problemsOf(const std::vector<Elem>& l) { std::map<int, int> n; for (auto& e : l) n[e.id]++; int bad = 0; for (auto& e : l) for (auto& f : e.from) bad += !n.count(f.first); return bad; }
};

inline u32 FileColor(const std::string& s, u32 def) { if (s.empty() || s[0] == 'x') return def; const u32 v = strtoul(s.c_str(), nullptr, 16); return 0xFF000000u | (v & 0xFF) << 16 | (v & 0xFF00) | (v >> 16 & 0xFF); }
inline std::string ColorText(u32 c) { return Fmt("%02X%02X%02X", c & 0xFF, c >> 8 & 0xFF, c >> 16 & 0xFF); }

class VFile {
public:
    struct State { std::vector<std::vector<XPtr>> bodies; std::vector<XPtr> links; };   // blocks are never changed in place, so a state is a list of pointers
    std::string path, name, head; State now; bool dirty = false; int version = 0;
    std::vector<std::pair<State, std::string>> undo, redo;
    XPtr root; std::vector<XPtr> bodyNodes;     // everything around the blocks

    static std::string load(const std::string& path, VFile& f) {
        std::string s, e; if (!ReadAll(path, s)) return "The file can't be read.";
        e = parse(s, f); if (!e.empty()) return e;
        f.path = path; f.name = BareName(path); return {};
    }
    static std::string parse(const std::string& s, VFile& f) {
        std::string e; f = VFile(); f.root = XParser::parse(s, &e, &f.head); if (!f.root) return "Not a readable XML file: " + e;
        if (f.root->tag != "vehicle") return "This is not a vehicle: its first element is <" + f.root->tag + ">.";
        XNode* b = f.root->child("bodies"); if (!b) return "This vehicle has no bodies.";
        for (auto& k : b->kids) if (k->tag == "body") { f.bodyNodes.push_back(k); std::vector<XPtr> l; if (auto* c = k->child("components")) { for (auto& q : c->kids) if (q->tag == "c") l.push_back(q); c->kids.clear(); } f.now.bodies.push_back(std::move(l)); }
        if (auto* l = f.root->child("logic_node_links")) { for (auto& k : l->kids) if (k->tag == "logic_node_link") f.now.links.push_back(k); l->kids.clear(); }
        return {};
    }
    std::string text() const {
        for (size_t i = 0; i < bodyNodes.size(); ++i) bodyNodes[i]->need("components")->kids = i < now.bodies.size() ? now.bodies[i] : std::vector<XPtr>();
        XNode* l = root->need("logic_node_links"); l->kids = now.links;
        std::string o = head.empty() ? "<?xml version=\"1.0\" encoding=\"UTF-8\"?>" : head; const bool lines = root->child("bodies") && false; (void)lines;
        root->write(o);
        for (auto& b : bodyNodes) b->need("components")->kids.clear(); l->kids.clear(); return o;
    }

    // ---- changes. Call keep() first, then change `now`.
    void keep(const std::string& what) { undo.push_back({now, what}); if (undo.size() > 200) undo.erase(undo.begin()); redo.clear(); dirty = true; ++version; }
    bool back(bool again) { auto &from = again ? redo : undo, &to = again ? undo : redo; if (from.empty()) return false; to.push_back({now, from.back().second}); now = from.back().first; from.pop_back(); dirty = true; ++version; return true; }
    size_t blocks() const { size_t n = 0; for (auto& b : now.bodies) n += b.size(); return n; }

    static XNode* o(const XPtr& c) { return c->child("o"); }
    static std::string key(const XPtr& c) { return c->get("d", "01_block"); }
    static V3i pos(const XPtr& c) { V3i p; if (auto* q = o(c)) if (auto* v = q->child("vp")) p = {v->integer("x"), v->integer("y"), v->integer("z")}; return p; }
    static void setPos(XNode* ob, V3i p) { XNode* v = ob->need("vp"); v->attr.clear(); const char* n[] = {"x", "y", "z"}; for (int a = 0; a < 3; ++a) if ((&p.x)[a]) v->set(n[a], std::to_string((&p.x)[a])); }
    // Without "r" a block sits the way the game leaves it out for: this one, not the plain 1,0,0,0,1,0,0,0,1.
    static void rot(const XPtr& c, int r[9]) {
        static const int one[9] = {0, 0, 1, -1, 0, 0, 0, -1, 0}; memcpy(r, one, 36); auto* q = o(c); auto* s = q ? q->raw("r") : nullptr; if (!s) return;
        const char* p = s->c_str(); int v[9]; for (int i = 0; i < 9; ++i) { char* e; v[i] = (int)strtol(p, &e, 10); if (e == p) return; p = *e ? e + 1 : e; } memcpy(r, v, 36);
    }
    static std::string rotText(const int r[9]) { std::string s; for (int i = 0; i < 9; ++i) s += (i ? "," : "") + std::to_string(r[i]); return s; }
    static XPtr make(const BlockShape& d, V3i p, const int r[9], int mirror, u32 color) {
        auto c = std::make_shared<XNode>(); c->tag = "c"; if (d.key != "01_block") c->set("d", d.key); if (mirror) c->set("t", std::to_string(mirror));
        XNode* ob = c->need("o"); ob->set("r", rotText(r)); const std::string t = ColorText(color); ob->set("bc", t); ob->set("ac", "FFFFFF"); std::string sc = std::to_string(d.sides.size()); for (size_t i = 0; i < d.sides.size(); ++i) sc += "," + t; ob->set("sc", sc);
        setPos(ob, p); ob->need("vp"); if (!d.nodes.empty()) ob->need("logic_slots");
        return c;
    }
    static V3i spin(const int r[9], V3i p) { return {r[0] * p.x + r[3] * p.y + r[6] * p.z, r[1] * p.x + r[4] * p.y + r[7] * p.z, r[2] * p.x + r[5] * p.y + r[8] * p.z}; }
    static V3i flip(int m, V3i p) { return {m & 1 ? -p.x : p.x, m & 2 ? -p.y : p.y, m & 4 ? -p.z : p.z}; }

    // ---- the file as the same Vehicle the pages of a running game show. Addresses are those of the XML nodes.
    std::shared_ptr<const Vehicle> vehicle(Library& lib) {
        auto v = std::make_shared<Vehicle>(); v->addr = (u64)root.get(); v->name = name; v->id = -1; std::map<std::array<int, 4>, std::vector<int>> at;
        for (int b = 0; b < (int)now.bodies.size(); ++b) {
            Body bd; bd.addr = (u64)bodyNodes[b].get(); bd.id = bodyNodes[b]->integer("unique_id"); bd.m[0] = bd.m[5] = bd.m[10] = bd.m[15] = 1;
            for (auto& x : now.bodies[b]) {
                Comp c; c.addr = (u64)x.get(); c.body = b; c.pos = pos(x); rot(x, c.rot); const std::string k = key(x); const int mir = x->integer("t") & 7; auto d = def(lib, k, mir); c.def = d; c.cls = d->shape ? "" : "unknown block";
                const XNode* q = o(x);
                if (q) {
                    c.custom = q->get("custom_name"); auto p = std::make_shared<FilePaint>();
                    p->color[0] = FileColor(q->get("bc"), 0xFFFFFFFF); p->color[1] = FileColor(q->get("bc2"), p->color[0]); p->color[2] = FileColor(q->get("bc3"), p->color[0]); c.color = p->color[0]; p->blades = (u32)std::max(1, std::min(32, q->integer("blade_count", 4)));
                    auto list = [&](const char* k, bool count, std::vector<u32>& to) { auto* s = q->raw(k); if (!s || s->empty()) return; size_t i = 0; if (count) { i = s->find(','); if (i == std::string::npos) return; ++i; } for (;;) { const size_t e = s->find(',', i); to.push_back(FileColor(s->substr(i, e == std::string::npos ? e : e - i), 0xFFFFFFFF)); if (e == std::string::npos) break; i = e + 1; } };   // x: white
                    list("sc", true, p->faces); list("gc", false, p->grid);
                    c.paint = p;
                    if (auto* m = q->child("microprocessor_definition")) { Mc mc; mc.comp = (int)v->comps.size(); mc.name = m->get("name"); mc.desc = m->get("description"); mc.w = m->integer("width", 1); mc.l = m->integer("length", 1); c.mc = (int)v->mcs.size(); if (c.custom.empty()) c.custom = mc.name; v->mcs.push_back(mc); }
                }
                c.slot0 = (int)v->slots.size();
                auto slot = [&](const std::string& label, V3i p, int mode, int type) { Slot s; s.kind = FileKind(type); s.output = mode == 0; s.exists = true; s.comp = (int)v->comps.size(); s.body = b; s.label = label; s.pos = c.world(flip(mir, p)); s.addr = c.addr + v->slots.size() - c.slot0 + 1; at[{s.pos.x, s.pos.y, s.pos.z, type}].push_back((int)v->slots.size()); v->slots.push_back(s); };
                if (c.mc >= 0) { if (auto* m = q->child("microprocessor_definition")) if (auto* n = m->child("nodes")) for (auto& e : n->kids) if (auto* w = e->child("node")) { V3i p; if (auto* z = w->child("position")) p = {z->integer("x"), z->integer("y"), z->integer("z")}; slot(w->get("label"), p, w->integer("mode"), w->integer("type")); } }
                else if (d->shape) for (auto& n : d->shape->nodes) slot(n.label, n.at, n.mode, n.type);
                c.slotN = (int)v->slots.size() - c.slot0; bd.mass += CompMass(c, v->mcs); bd.voxels += (int)Footprint(c, v->mcs).size(); ++bd.comps; v->comps.push_back(std::move(c));
            }
            v->mass += bd.mass; v->bodies.push_back(bd);
        }
        linkEnds.assign(now.links.size(), {-1, -1});
        for (size_t i = 0; i < now.links.size(); ++i) {
            const int type = now.links[i]->integer("type"); int e[2] = {-1, -1};
            for (int s = 0; s < 2; ++s) if (auto* n = now.links[i]->child(s ? "voxel_pos_1" : "voxel_pos_0")) { auto f = at.find({n->integer("x"), n->integer("y"), n->integer("z"), type}); if (f != at.end()) for (int q : f->second) if (s == 0 || q != e[0]) { if (e[s] < 0 || (s == 1 && v->slots[q].output != v->slots[e[0] < 0 ? q : e[0]].output)) e[s] = q; } }
            linkEnds[i] = {e[0], e[1]}; if (e[0] < 0 || e[1] < 0) continue;
            int out = e[0], in = e[1]; if (!v->slots[out].output && v->slots[in].output) std::swap(out, in);
            v->slots[out].targets.push_back(in); if (v->slots[in].source < 0) v->slots[in].source = out; ++v->links;
        }
        return v;
    }
    std::vector<std::pair<int, int>> linkEnds;   // slots each wire joins, -1: nothing there

    static std::shared_ptr<const Def> def(Library& lib, const std::string& key, int mirror) {
        static std::map<std::pair<std::string, int>, std::shared_ptr<const Def>> cache; static std::shared_ptr<const BlockIndex> of;
        auto idx = lib.index(); if (idx != of) { of = idx; cache.clear(); }
        auto& q = cache[{key, mirror}]; if (q) return q;
        auto d = std::make_shared<Def>(); d->addr = (u64)d.get(); d->key = key; d->mirror = mirror; d->shape = lib.shape(key);
        if (d->shape) { d->name = d->shape->name; d->desc = d->shape->desc; d->mass = d->shape->mass; d->type = d->shape->type; for (auto& c : d->shape->cells) d->voxels.push_back(flip(mirror, c.at)); } else d->name = key + " (not installed)";
        if (d->voxels.empty()) d->voxels.push_back({0, 0, 0});
        return q = d;
    }
    // Finds a block again by its node: body and index.
    bool find(u64 addr, int& b, int& i) const { for (b = 0; b < (int)now.bodies.size(); ++b) for (i = 0; i < (int)now.bodies[b].size(); ++i) if ((u64)now.bodies[b][i].get() == addr) return true; return false; }
};
