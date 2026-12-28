// All blocks there are: the game's own (rom\data\definitions), and those of component mods, from the workshop and from
// %APPDATA%\Stormworks\data\mods. Mod blocks sit in .bin files, or as definitions next to their meshes.
//
// A .bin: u32 length of the rest, then either u32 1, key, or nothing (older ones: the key is the MD5 of all after the length); the definition
// as text with a 0 at the end; u16 number of files; each file: name with a 0 at the end, u32 size, bytes; older ones end with a 0.
#pragma once
#include <atomic>
#include <map>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include "files.h"
#include "xmldoc.h"

static const char* const kCategories[] = {"Blocks", "Vehicle control", "Mechanics", "Propulsion", "Specialist equipment", "Logic", "Displays", "Sensors", "Decorative", "Fluid", "Electric", "Jet engines", "Weapons", "Modular engine", "Industry", "Windows"};
inline const char* Category(int c) { return c >= 0 && c < 16 ? kCategories[c] : "Other"; }

struct Pack {  // a .bin, taken apart
    struct File { std::string name, bytes; };
    bool old = false; std::string key, xml, tail; std::vector<File> files;
    static std::string read(const std::string& d, const std::string& bare, Pack& p) {
        size_t o = 4; if (d.size() < 12) return "too short";
        auto str = [&](std::string& s) { size_t e = d.find('\0', o); if (e == std::string::npos) return false; s = d.substr(o, e - o); o = e + 1; return true; };
        p = Pack(); p.old = d.compare(4, 5, "<?xml") == 0 || d.compare(4, 11, "<definition") == 0;
        (void)bare; if (p.old) p.key = Md5(d.data() + 4, d.size() - 4); else { u32 v; memcpy(&v, &d[4], 4); if (v != 1) return Fmt("version %u, not known", v); o = 8; if (!str(p.key)) return "no key"; }
        if (!str(p.xml)) return "no definition";
        if (o + 2 > d.size()) return {};
        u16 n; memcpy(&n, &d[o], 2); o += 2;
        for (u16 i = 0; i < n; ++i) { File f; u32 k; if (!str(f.name) || o + 4 > d.size()) return "a file is cut off"; memcpy(&k, &d[o], 4); o += 4; if (k > d.size() - o) return "a file is cut off"; f.bytes = d.substr(o, k); o += k; p.files.push_back(std::move(f)); }
        p.tail = d.substr(o); return {};
    }
    std::string write() const {
        std::string d(4, 0); auto num = [&](const void* v, int n) { d.append((const char*)v, n); };
        if (!old) { u32 v = 1; num(&v, 4); d += key; d += '\0'; }
        d += xml; d += '\0'; u16 n = (u16)files.size(); num(&n, 2);
        for (auto& f : files) { d += f.name; d += '\0'; u32 k = (u32)f.bytes.size(); num(&k, 4); d += f.bytes; }
        d += tail; u32 all = (u32)d.size() - 4; memcpy(&d[0], &all, 4); return d;
    }
};

struct ModInfo { std::string id, name, author, desc, folder; bool local = false; int blocks = 0, scripts = 0, meshes = 0, sounds = 0; };
struct BlockDef {
    std::string key, name, desc, tags, child, script, path;
    int category = 0, type = 0, flags = 0, mod = -1;     // mod: -1 the game's own
    float mass = 0, value = 0; bool bin = false;
    std::vector<std::string> files;                      // names inside the .bin
};
struct FileSpot { std::string path; u64 at = 0; u32 size = 0; };  // size 0: the whole file
struct BlockIndex {
    std::string game; std::vector<ModInfo> mods; std::vector<BlockDef> defs;
    std::unordered_map<std::string, int> byKey;
    std::vector<std::unordered_map<std::string, FileSpot>> spots;   // per mod: name of a mesh, sound or script, small letters
    std::vector<std::string> troubles;
    const BlockDef* find(const std::string& key) const { auto i = byKey.find(key); return i == byKey.end() ? nullptr : &defs[i->second]; }
    std::string from(const BlockDef& d) const { return d.mod < 0 ? "Stormworks" : mods[d.mod].name; }
};
struct BlockShape {  // what a definition says about the space a block takes
    struct Cell { V3i at; int flags; }; struct Side { V3i at; int side, turn, shape, trans; };   // trans: 1 a shaft, 2 a pipe goes through this face
    struct Node { std::string label, desc; V3i at; int mode, type; };
    std::map<std::string, std::string> attr; std::vector<Cell> cells; std::vector<Side> sides; std::vector<Node> nodes; int type = 0; float mass = 0; std::string key, name, desc, child;
    XPtr xml;
};

class Library {
public:
    std::atomic<bool> busy{false}; std::atomic<int> done{0}, total{0};
    std::shared_ptr<const BlockIndex> index() { std::lock_guard<std::mutex> g(mu); return idx; }
    // Reads everything again when one of the folders changed, or when `again`.
    void open(const Places& p, bool again = false) {
        if (busy || (!again && p.game == at.game && p.workshop == at.workshop && p.data == at.data && index())) return;
        if (th.joinable()) th.join();
        at = p; busy = true; done = total = 0;
        th = std::thread([this, p] { auto n = build(p); { std::lock_guard<std::mutex> g(mu); idx = n; shapes.clear(); } busy = false; });
    }
    void stop() { quit = true; if (th.joinable()) th.join(); }
    ~Library() { stop(); }

    std::string text(const BlockDef& d) const {
        std::string s; if (!ReadAll(d.path, s)) return {};
        if (!d.bin) return s;
        Pack p; return Pack::read(s, BareName(d.path), p).empty() ? p.xml : "";
    }
    std::shared_ptr<const BlockShape> shape(const std::string& key) {
        std::shared_ptr<const BlockIndex> i; { std::lock_guard<std::mutex> g(mu); auto f = shapes.find(key); if (f != shapes.end()) return f->second; i = idx; }
        const BlockDef* d = i ? i->find(key) : nullptr;
        auto r = d ? parse(text(*d), key) : nullptr;
        std::lock_guard<std::mutex> g(mu); shapes[key] = r; return r;
    }
    static std::shared_ptr<const BlockShape> parse(const std::string& xml, const std::string& key) {
        XPtr x = XParser::parse(xml); if (!x || x->tag != "definition") return nullptr;
        auto r = std::make_shared<BlockShape>(); r->xml = x; r->key = key; r->type = x->integer("type"); r->mass = x->num("mass"); r->name = x->get("name"); r->child = x->get("child_name");
        for (auto& a : x->attr) r->attr[a.first] = XNode::unescape(a.second);
        auto pos = [](const XNode* n) { V3i v; if (n) v = {n->integer("x"), n->integer("y"), n->integer("z")}; return v; };
        for (const char* n : {"constraint_pos_parent", "force_dir", "dynamic_rotation_axes"}) if (auto* c = x->child(n)) { std::string s; for (auto& a : c->attr) s += " " + a.first + "=\"" + a.second + "\""; r->attr[n] = s; }
        if (auto* t = x->child("tooltip_properties")) r->desc = t->get("description");
        if (auto* l = x->child("voxels")) for (auto& v : l->kids) if (v->tag == "voxel") r->cells.push_back({pos(v->child("position")), v->integer("flags")});
        if (auto* l = x->child("surfaces")) for (auto& v : l->kids) if (v->tag == "surface") r->sides.push_back({pos(v->child("position")), v->integer("orientation"), v->integer("rotation"), v->integer("shape"), v->integer("trans_type")});
        if (auto* l = x->child("logic_nodes")) for (auto& v : l->kids) if (v->tag == "logic_node") r->nodes.push_back({v->get("label"), v->get("description"), pos(v->child("position")), v->integer("mode"), v->integer("type")});
        return r;
    }
    // A mesh, sound or script the way the game looks it up: in the mod of the block, then in the game's folder.
    std::string bytes(const std::string& key, std::string name) {
        auto i = index(); std::string s; if (!i || name.empty()) return s;
        for (char& c : name) if (c == '\\') c = '/';
        const BlockDef* d = i->find(key); const std::string low = Lower(name);
        auto get = [&](int m) { auto f = i->spots[m].find(low); if (f == i->spots[m].end()) return false; return ReadAll(f->second.path, s, f->second.at, f->second.size ? f->second.size : 256u << 20); };
        if (d && d->mod >= 0 && get(d->mod)) return s;
        std::string p = i->game + "\\rom\\" + name; for (char& c : p) if (c == '/') c = '\\';
        if (ReadAll(p, s)) return s;
        for (int m = 0; m < (int)i->spots.size(); ++m) if (get(m)) return s;    // mods may use each other's models
        s.clear(); return s;
    }

private:
    std::mutex mu; std::thread th; std::shared_ptr<const BlockIndex> idx; Places at; std::atomic<bool> quit{false};
    std::unordered_map<std::string, std::shared_ptr<const BlockShape>> shapes;

    static bool head(const std::string& s, BlockDef& d) {  // only the first element, without building a tree
        size_t a = s.find("<definition"); if (a == std::string::npos) return false; bool in = false; char q = 0; size_t e = a;
        for (; e < s.size(); ++e) { if (in) { if (s[e] == q) in = false; } else if (s[e] == '"' || s[e] == '\'') { in = true; q = s[e]; } else if (s[e] == '>') break; }
        if (e >= s.size()) return false;
        const std::string one = s.substr(a, e - a) + "/>"; std::string t = one; if (t.size() > 3 && t[t.size() - 3] == '/') t.erase(t.size() - 3, 1);
        XPtr x = XParser::parse(t); if (!x) return false;
        d.name = x->get("name"); d.category = x->integer("category"); d.type = x->integer("type"); d.flags = x->integer("flags"); d.mass = x->num("mass"); d.value = x->num("value"); d.tags = x->get("tags"); d.child = x->get("child_name"); d.script = x->get("lua_filename");
        size_t i = s.find("<tooltip_properties", e); if (i != std::string::npos) { size_t z = s.find("/>", i); if (z != std::string::npos) if (XPtr y = XParser::parse(std::string(s, i, z + 2 - i))) d.desc = y->get("description"); }
        return true;
    }
    // Reads the start of a .bin and the list of its files, not the files.
    static std::string bin(const std::string& path, BlockDef& d, std::vector<std::pair<std::string, FileSpot>>& files) {
        std::string s; u64 have = 24 << 10; if (!ReadAll(path, s, 0, have)) if (s.empty()) return "can't be read";
        const bool old = s.size() > 9 && (s.compare(4, 5, "<?xml") == 0 || s.compare(4, 11, "<definition") == 0);
        auto more = [&](u64 upTo) { if (s.size() >= upTo) return true; const size_t was = s.size(); std::string t; if (!ReadAll(path, t, 0, upTo + (256 << 10))) {} if (t.size() <= was) return false; s.swap(t); return s.size() >= upTo; };
        size_t o = old ? 4 : 8; d.key = "";
        auto str = [&](std::string& r) { size_t e; while ((e = s.find('\0', o)) == std::string::npos) if (!more(s.size() + 1)) return false; r = s.substr(o, e - o); o = e + 1; return true; };
        std::string xml; if (!old && !str(d.key)) return "no key"; if (!str(xml)) return "no definition";
        if (!head(xml, d)) return "the definition can't be read";
        d.bin = true; d.path = path; if (old) { std::string all; if (!ReadAll(path, all)) return "can't be read"; d.key = Md5(all.data() + 4, all.size() - 4); }
        if (!more(o + 2)) return {};
        u16 n; memcpy(&n, &s[o], 2); u64 at = o + 2;
        for (u16 i = 0; i < n; ++i) {   // hop from one file to the next
            std::string h; ReadAll(path, h, at, 600); size_t e = h.find('\0'); if (e == std::string::npos || e + 5 > h.size()) return "its files are cut off";
            u32 k; memcpy(&k, &h[e + 1], 4); const std::string name = h.substr(0, e); at += e + 5; files.push_back({name, {path, at, k}}); d.files.push_back(name); at += k;
        }
        return {};
    }
    static void walk(const std::string& folder, const std::string& rel, int depth, const std::function<void(const std::string&, const std::string&)>& f) {
        for (auto& e : ListFolder(folder)) { const std::string r = rel.empty() ? e.name : rel + "/" + e.name; if (e.folder) { if (depth < 6) walk(folder + "\\" + e.name, r, depth + 1, f); } else f(folder + "\\" + e.name, r); }
    }
    std::shared_ptr<const BlockIndex> build(const Places& p) {
        auto x = std::make_shared<BlockIndex>(); x->game = p.game;
        std::vector<std::pair<std::string, std::string>> own;
        const std::string dir = p.game + "\\rom\\data\\definitions"; for (auto& e : ListFolder(dir)) if (!e.folder && EndsWith(e.name, ".xml")) own.push_back({dir + "\\" + e.name, BareName(e.name)});
        std::vector<std::pair<std::string, bool>> mods;
        if (!p.workshop.empty()) for (auto& e : ListFolder(p.workshop)) if (e.folder && IsFile(p.workshop + "\\" + e.name + "\\mod.xml")) mods.push_back({p.workshop + "\\" + e.name, false});
        const std::string local = p.data + "\\mods"; if (!p.data.empty()) for (auto& e : ListFolder(local)) if (e.folder) mods.push_back({local + "\\" + e.name, true});
        total = (int)own.size() + (int)mods.size() * 12;
        for (auto& f : own) { if (quit) return x; ++done; std::string s; BlockDef d; if (!ReadAll(f.first, s) || !head(s, d)) { x->troubles.push_back(f.second + ": can't be read"); continue; } d.key = f.second; d.path = f.first; x->byKey[d.key] = (int)x->defs.size(); x->defs.push_back(std::move(d)); }
        for (auto& m : mods) {
            if (quit) return x;
            ModInfo i; i.folder = m.first; i.id = FileName(m.first); i.local = m.second; i.name = i.id; std::string s;
            if (ReadAll(m.first + "\\mod.xml", s)) if (XPtr r = XParser::parse(s)) { i.name = r->get("name", i.id.c_str()); i.author = r->get("author"); i.desc = r->get("desc"); }
            const int at = (int)x->mods.size(); x->spots.emplace_back(); auto& spots = x->spots.back();
            walk(m.first, "", 0, [&](const std::string& path, const std::string& rel) {
                if (quit) return; const std::string low = Lower(rel); BlockDef d; d.mod = at;
                std::vector<std::pair<std::string, FileSpot>> files; std::string bad;
                if (EndsWith(low, ".bin") && low.find("components/") != std::string::npos) bad = bin(path, d, files);
                else if (EndsWith(low, ".xml") && low.find("definitions/") != std::string::npos) { std::string t; if (!ReadAll(path, t) || !head(t, d)) bad = "can't be read"; d.key = BareName(path); d.path = path; }
                else { spots[low] = {path, 0, 0}; i.meshes += EndsWith(low, ".mesh"); i.sounds += EndsWith(low, ".ogg"); i.scripts += EndsWith(low, ".lua"); return; }
                if (!bad.empty()) { x->troubles.push_back(i.name + ", " + rel + ": " + bad); return; }
                for (auto& f : files) { const std::string n = Lower(f.first); spots[n] = f.second; i.meshes += EndsWith(n, ".mesh"); i.sounds += EndsWith(n, ".ogg"); i.scripts += EndsWith(n, ".lua"); }
                ++i.blocks; const int k = (int)x->defs.size(); if (!x->byKey.count(d.key)) x->byKey[d.key] = k; x->defs.push_back(std::move(d));
            });
            x->mods.push_back(i); done += 12;
        }
        return x;
    }
};
