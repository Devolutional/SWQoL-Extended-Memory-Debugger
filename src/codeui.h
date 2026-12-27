// The Classes and Calls pages: what the game's classes are made of, and which of their functions run. Included by main.cpp.
#pragma once
using cm::CodeMap;

// Names for functions that are only numbers in the exe. Each was checked on the running game or in its code.
struct KnownFn { const char* cls; int slot; const char* name; const char* note; };
static const KnownFn kKnownFns[] = {
    {"c_scene_vehicle_component_base", 1, "set_definition", "Stores the block's definition at +0x58. First call when a vehicle is built."},
    {"c_scene_vehicle_component_base", 3, "set_up", "Runs once when a vehicle is built, after set_definition."},
    {"c_scene_vehicle_component_base", 4, "set_damage", "Stores the damage at +0x8, 50 at most."},
    {"c_scene_vehicle_component_base", 6, "class_id", "A fixed number for each block class."},
    {"c_scene_vehicle_component_base", 76, "load_settings", "Reads the saved properties and makes the ports. Runs once when a vehicle is built."},
    {"c_scene_vehicle_component_base", 67, "property_text", "Texts of the block's property menu."},
    {"c_scene_vehicle_component_base", 80, "surface_count", "Number of visible surfaces, from the definition."},
    {"c_scene_vehicle_component_base", 83, "mass", "Mass from the definition. Microcontrollers: width x length."},
    {"c_scene_vehicle_component_dynamic_base", 105, "step", "Every tick: the block's own work. Called by the vehicle for each block that needs it."},
    {"c_scene_vehicle_component_dynamic_base", 106, "step_2", "Also every tick, only for some blocks such as connectors, rope hooks and rotors."},
    {"c_scene_vehicle_component_dynamic_base", 108, "logic_port_count", ""},
    {"c_scene_vehicle_component_dynamic_base", 109, "logic_port", "The port with this number."},
    {"c_scene_vehicle_component_dynamic_base", 110, "fluid_port_count", ""},
    {"c_scene_vehicle_component_dynamic_base", 111, "fluid_port", "The port with this number."},
    {"c_scene_vehicle_component_dynamic_base", 112, "torque_port_count", ""},
    {"c_scene_vehicle_component_dynamic_base", 113, "torque_port", "The port with this number."},
    {"c_scene_vehicle_component_dynamic_base", 114, "electric_port_count", ""},
    {"c_scene_vehicle_component_dynamic_base", 115, "electric_port", "The port with this number."},
    {"c_scene_vehicle_component_dynamic_base", 116, "rope_port_count", ""},
    {"c_scene_vehicle_component_dynamic_base", 117, "rope_port", "The port with this number."},
    {"c_scene_vehicle_component_dynamic_base", 121, "on_spawn", "Runs once when the vehicle enters the world. Buttons go to their default here."},
    {"c_scene_vehicle_component_dynamic_base", 123, "count_down_electric", "Every tick: counts down how long each electric port stays switched off."},
    {"c_scene_vehicle_component_dynamic_base", 124, "switch_off_electric", "Adds ticks to how long every electric port stays switched off."},
    {"c_scene_vehicle_component_dynamic_base", 131, "hover_text", "Text the player sees when looking at the block."},
    {"c_scene_vehicle_component_dynamic_base", 132, "start_sounds", "Runs once when the vehicle enters the world."},
    {"c_scene_vehicle_component_dynamic_base", 133, "on_remove", "Runs once when the vehicle leaves the world. Lua: onRemoveFromSimulation."},
    {"c_scene_vehicle_component_dynamic_base", 135, "press", "Presses or releases a button."},
    {"c_scene_vehicle_component_dynamic_base", 137, "is_pressed", ""},
    {"c_scene_vehicle_component_dynamic_base", 140, "render", "Draws screens and moving parts. Lua: onDraw."},
    {"c_scene_vehicle_component_dynamic_base", 142, "is_lit", ""},
    {"c_scene_vehicle_component_dynamic_base", 145, "save_state", "Reads or writes the values that change while the vehicle is out, such as charge or position."},
    {"c_microprocessor_component_base", 0, "class_id", "A fixed number for each kind of element."},
    {"c_microprocessor_component_base", 5, "load_save", "Reads or writes the element's settings and wires."},
    {"c_microprocessor_component_base", 10, "step", "Every tick: works out the element. Lua: onTick."},
    {"c_microprocessor_component_base", 12, "property_menu", "Builds the element's menu in the microcontroller editor."},
};
// Functions outside of any class, found by which of the blocks' functions they call.
struct KnownCaller { std::vector<int> calls; const char* name; const char* note; };
static const KnownCaller kKnownCallers[] = {
    {{105}, "step_vehicle", "Every tick, for each vehicle: calls step on its blocks."},
    {{106, 123}, "step_vehicle_2", "Every tick, for each vehicle: calls step_2 and count_down_electric on its blocks."},
    {{104}, "step_networks", "Every tick, for each vehicle: works out its pipe runs, shafts and circuits, and calls the blocks on them."},
    {{121, 132}, "add_to_world", "Runs once for a new vehicle: calls on_spawn and start_sounds on its blocks."},
    {{133}, "remove_from_world", "Runs once when a vehicle leaves the world: calls on_remove on its blocks."},
    {{140}, "render_vehicle", "Calls render on the blocks of a vehicle."},
};
struct KnownField { const char* cls; u32 off; const char* name; };
static const KnownField kKnownFields[] = {
    {"c_scene_vehicle_component_base", 0x8, "damage"}, {"c_scene_vehicle_component_base", 0x18, "voxel x"}, {"c_scene_vehicle_component_base", 0x1C, "voxel y"}, {"c_scene_vehicle_component_base", 0x20, "voxel z"}, {"c_scene_vehicle_component_base", 0x28, "body"},
    {"c_scene_vehicle_component_base", 0x58, "definition"}, {"c_scene_vehicle_component_base", 0x70, "surface colors"}, {"c_scene_vehicle_component_base", 0x78, "surface colors: count"},
    {"c_scene_vehicle_component_dynamic_base", 0xA8, "custom name"}, {"c_scene_vehicle_component_dynamic_base", 0xB0, "custom name: length"},
    {"c_scene_vehicle_component_extended_base", 0xB8, "logic ports"}, {"c_scene_vehicle_component_extended_base", 0xC8, "logic ports: count"}, {"c_scene_vehicle_component_extended_base", 0xD0, "fluid ports"}, {"c_scene_vehicle_component_extended_base", 0xE0, "fluid ports: count"},
    {"c_scene_vehicle_component_extended_base", 0xE8, "torque ports"}, {"c_scene_vehicle_component_extended_base", 0xF8, "torque ports: count"}, {"c_scene_vehicle_component_extended_base", 0x100, "electric ports"}, {"c_scene_vehicle_component_extended_base", 0x110, "electric ports: count"},
    {"c_scene_vehicle_component_extended_base", 0x118, "rope ports"}, {"c_scene_vehicle_component_extended_base", 0x128, "rope ports: count"},
    {"vehicle", 0x0, "bodies"}, {"vehicle", 0x8, "bodies: room"}, {"vehicle", 0xC, "bodies: first"}, {"vehicle", 0x10, "bodies: count"}, {"vehicle", 0x50, "wires"}, {"vehicle", 0x60, "wires: count"}, {"vehicle", 0x68, "pipe runs"}, {"vehicle", 0x78, "pipe runs: count"}, {"vehicle", 0x80, "shafts"}, {"vehicle", 0x90, "shafts: count"}, {"vehicle", 0x98, "electric networks"}, {"vehicle", 0xA8, "electric networks: count"},
    {"vehicle", 0x190, "transform (4x4 double)"}, {"vehicle", 0x1F0, "position x"}, {"vehicle", 0x1F8, "position y"}, {"vehicle", 0x200, "position z"}, {"vehicle", 0x294, "id of the heaviest body"}, {"vehicle", 0x29C, "mass"}, {"vehicle", 0x2C8, "name"},
    {"vehicle_body", 0x0, "transform (4x4 double)"}, {"vehicle_body", 0x60, "position x"}, {"vehicle_body", 0x68, "position y"}, {"vehicle_body", 0x70, "position z"}, {"vehicle_body", 0x1F8, "vehicle"}, {"vehicle_body", 0x270, "transform for drawing (4x4 float)"}, {"vehicle_body", 0x350, "voxels"}, {"vehicle_body", 0x398, "blocks"}, {"vehicle_body", 0x3A8, "blocks: count"}, {"vehicle_body", 0x3B0, "blocks that do something"}, {"vehicle_body", 0x3C0, "blocks that do something: count"}, {"vehicle_body", 0x6C0, "physics object"}, {"vehicle_body", 0x6D4, "mass"}, {"vehicle_body", 0xF28, "rooms"}, {"vehicle_body", 0xF38, "rooms: count"}, {"vehicle_body", 0x1424, "body id"},
    {"c_microprocessor_component_base", 0x8, "id"}, {"c_microprocessor_component_base", 0xC, "x on the board"}, {"c_microprocessor_component_base", 0x10, "y on the board"}, {"c_microprocessor_component_base", 0x20, "outputs"}, {"c_microprocessor_component_base", 0x38, "inputs"},
    {"c_scene_vehicle_component_microprocessor", 0x168, "board name"}, {"c_scene_vehicle_component_microprocessor", 0x178, "board description"}, {"c_scene_vehicle_component_microprocessor", 0x188, "board width"}, {"c_scene_vehicle_component_microprocessor", 0x18C, "board length"}, {"c_scene_vehicle_component_microprocessor", 0x258, "elements"},
};

static struct CodeState {
    std::shared_ptr<CodeMap> map;            // the finished one
    std::shared_ptr<CodeMap> next; std::thread th; std::atomic<bool> done{false}; DWORD pid = 0; std::string error;
    int recovered = 0, foreign = 0;
    std::map<std::pair<int, int>, std::string> casts;      // (class, slot) of "is it one of these?" functions
    std::map<std::pair<int, int>, const KnownFn*> known;
    std::unordered_map<int, const KnownCaller*> callers; std::set<std::pair<int, int>> dtors;
    std::map<std::string, std::string> user;               // names given by the user
    std::unordered_map<u64, int> clsAt;                    // live function table -> class
    // page
    int cls = -1, fn = -1, mode = 0, tab = 0, wantTab = -1; bool scroll = false;
    char filter[96] = "", ffilter[96] = "", namebuf[96] = "";
    bool inherited = false, trivial = false; u64 object = 0;
    std::vector<std::pair<int, int>> back;
    struct { bool on = false; int cls = -1, fn = -1; } go;   // where to go next. Done between frames, so no page changes while it is being drawn
    // objects of the vehicle on display
    const void* objOf = nullptr; std::map<int, std::vector<u64>> objects; std::unordered_map<u64, std::string> objName; std::unordered_map<u64, int> objComp, plain;
    // caches
    int fieldsOf = -1; std::vector<cm::Field> fields;
    int asmOf = -1; struct Line { u32 rva; std::string code, note; int fn; }; std::vector<Line> lines;
    // calls page
    bool wantBlocks = true, wantParts = true, wantPorts = false, wantRest = false, byBlock = false, onlyMine = false, onlyNow = false, checks = false; char cfilter[96] = "";
    std::shared_ptr<const Tracer::Result> result; u64 resultPid = 0;
} CU;
static Tracer& Tr = *new Tracer;

static std::string NamesPath() { wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH); std::string s = Narrow(p); return s.substr(0, s.find_last_of("\\/")) + "\\function_names.txt"; }
static FILE* OpenUtf8(const std::string& p, const wchar_t* mode) { int n = MultiByteToWideChar(CP_UTF8, 0, p.c_str(), -1, nullptr, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, p.c_str(), -1, &w[0], n); return _wfopen(w.c_str(), mode); }
static void LoadNames() {
    if (FILE* f = OpenUtf8(NamesPath(), L"rb")) { char l[512]; while (fgets(l, sizeof l, f)) { std::string s(l); while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back(); size_t t = s.find('\t'); if (t != std::string::npos && t + 1 < s.size()) CU.user[s.substr(0, t)] = s.substr(t + 1); } fclose(f); }
}
static void SaveNames() { if (FILE* f = OpenUtf8(NamesPath(), L"wb")) { for (auto& n : CU.user) fprintf(f, "%s\t%s\n", n.first.c_str(), n.second.c_str()); fclose(f); } else Toast("Could not save function_names.txt"); }

// Once per frame: analyses the exe of the attached game in the background.
static void CodeTick() {
    static bool first = true; if (first) { first = false; LoadNames(); }
    if (CU.done) {
        CU.th.join(); CU.done = false;
        if (CU.next->ready) {
            CU.map = CU.next; CU.fields.clear(); CU.fieldsOf = CU.asmOf = -1; CU.cls = CU.fn = -1; CU.back.clear(); CU.go.on = false; CU.object = 0; CU.result = nullptr; Tr.forget(); CU.casts.clear(); CU.known.clear(); CU.callers.clear(); CU.dtors.clear(); CU.clsAt.clear(); CU.objOf = nullptr;
            auto& m = *CU.map;
            for (auto& k : kKnownFns) { int c = m.classNamed(k.cls); if (c >= 0) CU.known[{c, k.slot}] = &k; }
            for (int c = 0; c < (int)m.cls.size(); ++c) if (m.cls[c].vt && S.proc) CU.clsAt[S.proc->base + m.cls[c].vt] = c;
            // "return this" in some classes and 0 in the others: a question about the object's class
            std::map<std::pair<int, int>, std::pair<int, int>> q;
            for (int c = 0; c < (int)m.cls.size(); ++c) for (int s = 0; s < (int)m.cls[c].slots.size(); ++s) {
                int f = m.slotFn(c, s); if (f < 0) continue;
                auto& b = m.fns[f].brief; if (b.empty()) continue;
                std::pair<int, int> key{m.slotOrigin(c, s), s};
                if (b == "returns itself") { auto it = q.find(key); if (it == q.end()) q[key] = {c, 1}; else if (it->second.first >= 0) { int o = -1; for (int k : m.chain(it->second.first)) if (m.isA(c, k)) { o = k; break; } it->second.first = o; } }
            }
            for (auto& f : m.fns) if (f.kind == cm::FN_DTOR && f.slot >= 0 && f.cls >= 0) CU.dtors.insert({m.slotOrigin(f.cls, f.slot), f.slot});
            for (auto& k : kKnownCallers) { int hit = -1, n = 0; for (int i = 0; i < (int)m.fns.size(); ++i) { auto& f = m.fns[i]; if (f.callers.empty()) continue; size_t h = 0; for (int s : k.calls) for (auto& v : f.vcalls) if (v.field != -1 && v.slot == s) { ++h; break; } if (h == k.calls.size()) { ++n; if (hit < 0 || f.end - f.rva > m.fns[hit].end - m.fns[hit].rva) hit = i; } } if (hit >= 0 && n < 4) CU.callers[hit] = &k; }
            {   // the board's step calls the function that goes through its elements
                static const KnownCaller board{{}, "step_microcontroller", "Every tick, for each board: calls step on its elements, in order."};
                int f = m.slotFn(m.classNamed("c_scene_vehicle_component_microprocessor"), 105);
                if (f >= 0) for (auto& c : m.fns[f].calls) { auto t = m.fnAt.find(c.to); if (t != m.fnAt.end()) for (auto& v : m.fns[t->second].vcalls) if (v.field != -1 && v.slot == 10) CU.callers[t->second] = &board; }
            }
            for (auto& x : q) if (x.second.first >= 0) CU.casts[x.first] = "as_" + Builder::strip(Builder::strip(m.cls[x.second.first].name, "c_scene_vehicle_component_"), "c_");
            if (CU.recovered) Toast(Fmt("Put back %d function table entries that an earlier recording had left behind", CU.recovered));
        } else CU.error = CU.next->error;
        CU.next.reset();
    }
    if (!S.proc) { if (!CU.next && CU.pid) { CU.pid = 0; Tr.stop(); } return; }
    if (CU.pid == S.proc->pid || CU.next) return;
    if (Tr.on()) Tr.stop();
    CU.pid = S.proc->pid; CU.error.clear(); CU.map.reset(); CU.result.reset(); Tr.drop();
    wchar_t p[MAX_PATH * 2]; DWORD n = MAX_PATH * 2;
    if (!QueryFullProcessImageNameW(S.proc->h, 0, p, &n)) { CU.error = "Could not find the game's exe"; return; }
    std::string path = Narrow(p); auto proc = S.proc;
    CU.next = std::make_shared<CodeMap>();
    CU.th = std::thread([proc, path] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        auto& m = *CU.next;
        if (m.load(path)) { if (m.stamp != proc->stamp) m.error = "The exe on disk is another version than the running game. Restart the game."; else { m.run(); CU.recovered = Tracer::recover(*proc, m, &CU.foreign) + Hand::recover(*proc); } }
        CU.done = true;
    });
}
static void CodeEnd() { if (CU.next) { CU.next->stop = true; if (CU.th.joinable()) CU.th.join(); } Tr.stop(); }

// ---- names
static std::string ClsShort(const std::string& n) {
    if (n.compare(0, 27, "c_microprocessor_component_") == 0) return "element_" + n.substr(27); return Builder::strip(Builder::strip(n, "c_scene_vehicle_"), "c_"); }
static std::string ClsShort(int c) { return c < 0 || !CU.map ? std::string() : ClsShort(CU.map->cls[c].name); }
static std::string FnKey(int i) {
    auto& m = *CU.map; auto& f = m.fns[i];
    if (f.slot >= 0 && f.cls >= 0) return m.cls[m.slotOrigin(f.cls, f.slot)].name + Fmt("#%d", f.slot);
    return Fmt("%08X:%X", m.stamp, f.rva);
}
static std::string SlotName(int c, int slot) {  // empty when nobody knows
    auto& m = *CU.map; int o = m.slotOrigin(c, slot);
    auto u = CU.user.find(m.cls[o].name + Fmt("#%d", slot)); if (u != CU.user.end()) return u->second;
    auto k = CU.known.find({o, slot}); if (k != CU.known.end()) return k->second->name;
    auto t = CU.casts.find({o, slot}); if (t != CU.casts.end()) return t->second;
    return CU.dtors.count({o, slot}) ? "destructor" : "";
}
static std::string SlotLabel(int c, int slot) { std::string s = SlotName(c, slot); return s.empty() ? Fmt("fn_%d", slot) : s; }
static bool IsCheck(int c, int slot) { return CU.casts.count({CU.map->slotOrigin(c, slot), slot}); }
static std::string FnName(int i) {
    auto& f = CU.map->fns[i];
    if (f.slot >= 0 && f.cls >= 0) return SlotLabel(f.cls, f.slot);
    auto u = CU.user.find(FnKey(i)); if (u != CU.user.end()) return u->second;
    auto a = CU.callers.find(i); if (a != CU.callers.end()) return a->second->name;
    return f.kind == cm::FN_CTOR ? "constructor" : f.kind == cm::FN_DTOR ? "destructor" : Fmt("sub_%X", f.rva);
}
static std::string FnFull(int i) { if (i < 0) return "?"; auto& f = CU.map->fns[i]; return (f.cls >= 0 ? ClsShort(f.cls) + "::" : "") + FnName(i); }
static std::string FnSig(const cm::Fn& f, const std::string& name) {
    std::string s = std::string(f.ret ? cm::TypeName(f.ret) : "void") + (f.ret && !f.retSure ? "?" : "") + " " + name + "(";
    int from = f.cls >= 0 || f.kind == cm::FN_VIRTUAL ? 1 : 0;
    for (int i = from; i < f.args; ++i) s += (i > from ? ", " : "") + std::string(cm::TypeName(f.arg[i]));
    return s + ")";
}
static std::string FieldName(int c, u32 off) {
    auto& m = *CU.map;
    for (int k : m.chain(c)) {
        auto& n = m.cls[k].name;
        auto u = CU.user.find(n + Fmt("+%X", off)); if (u != CU.user.end()) return u->second;
        for (auto& f : kFields) if (f.off == off && n == f.cls) return f.name;
        for (auto& f : kKnownFields) if (f.off == off && n == f.cls) return f.name;
    }
    int b = m.classNamed("c_scene_vehicle_component_base");
    if (b >= 0 && m.isA(c, b)) { static const char* rgb[] = {"red", "green", "blue", "alpha"}; if (off >= 0x30 && off < 0x54) return Fmt("rotation %d", (off - 0x30) / 4 + 1); if (off >= 0x60 && off < 0x70) return (off < 0x6C ? Fmt("paint %d ", (off - 0x60) / 4 + 1) : std::string("glow ")) + rgb[off & 3]; }
    return off || !m.cls[c].vt ? "" : "function table";
}
static const std::vector<cm::Field>& FieldsOf(int c) {
    if (CU.fieldsOf != c) { CU.fieldsOf = c; CU.fields = CU.map->fields(c); }
    return CU.fields;
}
static int ClassAt(u64 object) { if (!CU.map || !S.proc) return -1; auto pl = CU.plain.find(object); if (pl != CU.plain.end()) return pl->second; auto it = CU.clsAt.find(S.proc->ptr(object)); return it == CU.clsAt.end() ? -1 : it->second; }

static bool FnOk(int f) { return CU.map && f >= 0 && f < (int)CU.map->fns.size(); }
static bool ClsOk(int c) { return CU.map && c >= 0 && c < (int)CU.map->cls.size(); }
static void OpenClass(int c, int fn = -1, bool jump = true) {
    CU.go.on = true; CU.go.cls = c; CU.go.fn = fn;
    if (jump) S.gotoTab = TAB_CLASSES;
}
static void OpenFn(int fn) { if (FnOk(fn)) OpenClass(CU.map->fns[fn].cls >= 0 ? CU.map->fns[fn].cls : CU.cls, fn); }
static void CodeBack() { CU.go.on = true; CU.go.cls = CU.go.fn = -2; }
static void CodeGo() {
    if (!CU.go.on) return;
    CU.go.on = false; int c = CU.go.cls, fn = CU.go.fn; const bool back = c == -2;
    if (back) { if (CU.back.empty()) return; c = CU.back.back().first; fn = CU.back.back().second; CU.back.pop_back(); }
    else if ((CU.cls >= 0 || CU.fn >= 0) && (CU.cls != c || CU.fn != fn)) { CU.back.push_back({CU.cls, CU.fn}); if (CU.back.size() > 200) CU.back.erase(CU.back.begin()); }
    if (!ClsOk(c)) c = -1;
    if (!FnOk(fn)) fn = -1;
    if (CU.cls != c) { CU.object = 0; CU.ffilter[0] = 0; }
    CU.cls = c; CU.fn = fn; CU.scroll = true; if (fn >= 0) CU.wantTab = 1;
}

// Which objects of the vehicle belong to which class.
static void Objects() {
    auto v = S.live.veh;
    if (CU.objOf == v.get() || !CU.map || !S.proc) return;
    CU.objOf = v.get(); CU.objects.clear(); CU.objName.clear(); CU.objComp.clear(); CU.plain.clear();
    if (!v) return;
    auto add = [&](u64 a, const std::string& n, int comp) { int c = ClassAt(a); if (c >= 0) CU.objects[c].push_back(a); CU.objName[a] = n; CU.objComp[a] = comp; };
    { int a = CU.map->classNamed("vehicle"), b = CU.map->classNamed("vehicle_body");
      if (a >= 0 && v->addr) { CU.plain[v->addr] = a; CU.objects[a].push_back(v->addr); CU.objName[v->addr] = VehName(*v); }
      if (b >= 0) for (auto& x : v->bodies) { CU.plain[x.addr] = b; CU.objects[b].push_back(x.addr); CU.objName[x.addr] = Fmt("Body %d", x.id); } }
    for (int i = 0; i < (int)v->comps.size(); ++i) add(v->comps[i].addr, v->comps[i].title(), i);
    for (auto& mc : v->mcs) for (auto& e : mc.elems) add(e.addr, (e.io.empty() ? e.cls + Fmt(" #%d", e.id) : e.io) + " in " + mc.name, mc.comp);
    for (int i = 0; i < (int)v->slots.size(); ++i) if (v->slots[i].exists) add(v->slots[i].addr, SlotName(*v, i), v->slots[i].comp);
}

static std::string LiveValue(u64 a, const cm::Field& f) {
    if (!S.proc) return {};
    switch (f.type) {
        case cm::T_F32: return Fmt("%.6g", S.proc->rd<float>(a)); case cm::T_F64: return Fmt("%.8g", S.proc->rd<double>(a));
        case cm::T_BOOL: { int b = S.proc->rd<u8>(a); return b == 0 ? "off" : b == 1 ? "on" : Fmt("%d", b); }
        case cm::T_I8: return Fmt("%d", S.proc->rd<u8>(a)); case cm::T_I16: return Fmt("%d", S.proc->rd<int16_t>(a)); case cm::T_I32: return Fmt("%d", S.proc->rd<int>(a));
        case cm::T_I64: case cm::T_PTR: { u64 q = S.proc->ptr(a); if (!q) return "0"; std::string d = Describe(q); return d.empty() || d == "-> data" ? HexA(q) : d; }
        case cm::T_VEC: { float v[4] = {}; S.proc->read(a, v, 16); return Fmt("%.4g, %.4g, %.4g, %.4g", v[0], v[1], v[2], v[3]); }
    }
    return {};
}
static const ImVec4& TypeColor(int t) {
    static const ImVec4 num(0.56f, 0.80f, 0.98f, 1), flt(0.55f, 0.88f, 0.62f, 1), ptr(0.86f, 0.70f, 0.98f, 1), bol(0.98f, 0.80f, 0.45f, 1), obj(0.98f, 0.62f, 0.55f, 1);
    return t == cm::T_F32 || t == cm::T_F64 || t == cm::T_VEC ? flt : t == cm::T_PTR ? ptr : t == cm::T_BOOL || t == cm::T_I8 ? bol : t == cm::T_OBJ ? obj : t == cm::T_NONE ? cDim : num;
}
static bool CodeReady() {
    if (CU.map) return true;
    if (!CU.error.empty()) ImGui::TextColored(cBad, "%s", CU.error.c_str());
    else if (CU.next) { ImGui::TextColored(cDim, "Reading the game's classes and functions"); ImGui::ProgressBar(CU.next->progress, ImVec2(ImGui::GetFontSize() * 18, 0)); }
    else ImGui::TextColored(cDim, "%s", S.status.c_str());
    return false;
}
static std::string UserList(const cm::Field& f, u8 flag, int most) {
    std::string s; int n = 0; std::set<std::string> seen;
    for (auto& u : f.users) if (u.flags & flag) { std::string k = FnName(u.fn); if (!seen.insert(k).second) continue; if (n++ < most) s += (s.empty() ? "" : ", ") + k; }
    return n > most ? s + Fmt(" +%d", n - most) : s;
}
// Hovering or clicking a list of functions.
static void UserMenu(const cm::Field& f, const char* id) {
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort) && !f.users.empty()) {
        ImGui::BeginTooltip();
        int n = 0; for (auto& u : f.users) { if (n++ > 24) { ImGui::TextColored(cDim, "and %d more", (int)f.users.size() - 25); break; } ImGui::TextColored(u.flags & cm::A_WRITE ? cWarn : cDim, u.flags & cm::A_WRITE ? u.flags & cm::A_READ ? "read, write" : "write" : u.flags & cm::A_READ ? "read" : "address"); ImGui::SameLine(ImGui::GetFontSize() * 6); ImGui::TextUnformatted(FnFull(u.fn).c_str()); }
        ImGui::TextColored(cDim, "Click to open one"); ImGui::EndTooltip();
    }
    if (ImGui::IsItemClicked() && !f.users.empty()) ImGui::OpenPopup(id);
    if (ImGui::BeginPopup(id)) { for (auto& u : f.users) { ImGui::PushID(u.fn); if (ImGui::MenuItem(FnFull(u.fn).c_str(), u.flags & cm::A_WRITE ? "writes" : "reads")) OpenFn(u.fn); ImGui::PopID(); } ImGui::EndPopup(); }
}

// ---- saving a class as text
static std::string ClassText(int c) {
    auto& m = *CU.map; auto& k = m.cls[c]; std::string o = "// " + k.name;
    for (int b : m.chain(c)) if (b != c) o += " : " + m.cls[b].name;
    o += Fmt("\r\n// size 0x%X, function table at +0x%X, %d functions in it\r\nstruct %s {\r\n", k.size, k.vt, (int)k.slots.size(), k.name.c_str());
    for (auto& f : m.fields(c)) { std::string n = FieldName(c, f.off); o += Fmt("    /* +0x%04X */ %-8s %s;", f.off, f.type == cm::T_OBJ && f.obj >= 0 ? m.cls[f.obj].name.c_str() : cm::TypeName(f.type), n.empty() ? Fmt("field_%X", f.off).c_str() : ("\"" + n + "\"").c_str()); std::string w = UserList(f, cm::A_WRITE, 4), r = UserList(f, cm::A_READ, 4); if (!r.empty()) o += "  // read by " + r; if (!w.empty()) o += (r.empty() ? "  // " : "; ") + std::string("written by ") + w; o += "\r\n"; }
    o += "};\r\n";
    for (int i : k.fns) { auto s = m.signature(i); o += Fmt("%s+0x%X  ", S.proc ? S.proc->exe.c_str() : "", s.rva) + (s.slot >= 0 ? Fmt("[%d] ", s.slot) : "") + FnSig(s, k.name + "::" + FnName(i)) + (s.brief.empty() ? "" : "  // " + s.brief) + "\r\n"; }
    return o + "\r\n";
}

// ---- code of one function
static void Disassemble(int fi) {
    if (CU.asmOf == fi) return;
    CU.asmOf = fi; CU.lines.clear();
    auto& m = *CU.map; auto& f = m.fns[fi];
    ZydisDecoder d; ZydisDecoderInit(&d, ZYDIS_MACHINE_MODE_LONG_64, ZYDIS_STACK_WIDTH_64);
    ZydisFormatter fm; ZydisFormatterInit(&fm, ZYDIS_FORMATTER_STYLE_INTEL);
    ZydisFormatterSetProperty(&fm, ZYDIS_FORMATTER_PROP_FORCE_SIZE, ZYAN_TRUE);
    ZydisDecodedInstruction in; ZydisDecodedOperand op[ZYDIS_MAX_OPERAND_COUNT]; char b[160];
    for (u32 pc = f.rva; pc < f.end && CU.lines.size() < 20000;) {
        if (ZYAN_FAILED(ZydisDecoderDecodeFull(&d, &m.img[pc], std::min<u32>(15, f.end - pc), &in, op))) { ++pc; continue; }
        CodeState::Line l{pc, "", "", -1};
        ZydisFormatterFormatInstruction(&fm, &in, op, in.operand_count_visible, b, sizeof b, pc, nullptr); l.code = b;
        for (const char* w : {"xmmword ptr ", "ymmword ptr ", "qword ptr ", "dword ptr "}) { size_t q = l.code.find(w); if (q != std::string::npos) l.code.erase(l.code.find("ptr ", q), 4); }
        { size_t q = l.code.find("0x0"); if (q != std::string::npos) { size_t e = q + 2; while (e + 1 < l.code.size() && l.code[e] == '0' && isxdigit((unsigned char)l.code[e + 1])) ++e; l.code.erase(q + 2, e - q - 2); } }
        for (int k = 0; k < in.operand_count_visible; ++k) {
            auto& o = op[k]; u32 next = pc + in.length;
            if (o.type == ZYDIS_OPERAND_TYPE_IMMEDIATE && o.imm.is_relative) { u32 t = next + (int)o.imm.value.s; if (t < f.rva || t >= f.end) { auto it = m.fnAt.find(t); if (it != m.fnAt.end()) { l.fn = it->second; l.note = FnFull(l.fn); } } }
            if (o.type != ZYDIS_OPERAND_TYPE_MEMORY) continue;
            int disp = o.mem.disp.has_displacement ? (int)o.mem.disp.value : 0;
            if (o.mem.base == ZYDIS_REGISTER_RIP) {
                u32 t = next + disp; auto im = m.imports.find(t); auto ct = m.clsAt.find(t);
                if (im != m.imports.end()) l.note = im->second;
                else if (ct != m.clsAt.end()) l.note = "function table of " + ClsShort(ct->second);
                else if (std::find(f.strings.begin(), f.strings.end(), t) != f.strings.end()) l.note = "\"" + m.str(t, 60) + "\"";
                else if (o.element_type == ZYDIS_ELEMENT_TYPE_FLOAT32 && o.size == 32 && t + 4 < m.img.size()) { float v; memcpy(&v, &m.img[t], 4); l.note = Fmt("%g", v); }
                else if (o.element_type == ZYDIS_ELEMENT_TYPE_FLOAT64 && o.size == 64 && t + 8 < m.img.size()) { double v; memcpy(&v, &m.img[t], 8); l.note = Fmt("%g", v); }
            } else if (disp > 0 && f.cls >= 0 && o.mem.base != ZYDIS_REGISTER_RSP && o.mem.base != ZYDIS_REGISTER_RBP)
                for (auto& a : f.acc) if (!a.arg && a.off == disp) { std::string n = FieldName(f.cls, disp); if (!n.empty()) l.note = n; break; }
        }
        CU.lines.push_back(std::move(l));
        pc += in.length;
    }
}

static void FnLink(int fi, const std::string& extra, int id) { if (Link(FnFull(fi) + extra, id)) OpenFn(fi); }
static void Rename(const std::string& key, const char* what) {
    if (ImGui::IsWindowAppearing()) { auto u = CU.user.find(key); snprintf(CU.namebuf, sizeof CU.namebuf, "%s", u == CU.user.end() ? "" : u->second.c_str()); ImGui::SetKeyboardFocusHere(); }
    ImGui::TextColored(cDim, "Your own name for this %s. Empty puts the old one back.", what);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
    if (ImGui::InputText("##n", CU.namebuf, sizeof CU.namebuf, ImGuiInputTextFlags_EnterReturnsTrue) | ImGui::Button("Save name")) { std::string s = CU.namebuf; for (char& c : s) if (c == '\t') c = ' '; if (s.empty()) CU.user.erase(key); else CU.user[key] = s; SaveNames(); CU.asmOf = -1; ImGui::CloseCurrentPopup(); }
}

// Everything about one function.
static void FnPanel(int fi) {
    if (!FnOk(fi)) return;
    auto& m = *CU.map; const cm::Fn f = m.signature(fi); const cm::Fn& own = m.fns[fi];
    Heading(FnName(fi).c_str());
    ImGui::TextColored(cDim, "%s", f.cls >= 0 ? m.cls[f.cls].name.c_str() : f.shared ? "Shared: several classes use this same code" : "Belongs to no class");
    ImGui::PushTextWrapPos(0);
    if (gMono) ImGui::PushFont(gMono); ImGui::TextUnformatted(FnSig(f, FnName(fi)).c_str()); if (gMono) ImGui::PopFont();
    if (f.slot >= 0) { auto k = CU.known.find({m.slotOrigin(f.cls, f.slot), f.slot}); if (k != CU.known.end() && *k->second->note) ImGui::TextUnformatted(k->second->note); }
    { auto a = CU.callers.find(fi); if (a != CU.callers.end()) ImGui::TextUnformatted(a->second->note); }
    if (!f.brief.empty()) ImGui::Text("This version %s.", f.brief.c_str());
    ImGui::PopTextWrapPos();
    if (ImGui::SmallButton("Name it")) ImGui::OpenPopup("nm");
    if (ImGui::BeginPopup("nm")) { Rename(FnKey(fi), "function"); ImGui::EndPopup(); }
    ImGui::SameLine(); if (ImGui::SmallButton("Copy address")) ImGui::SetClipboardText(Fmt("%s+0x%X", S.proc ? S.proc->exe.c_str() : "", f.rva).c_str());
    Tip("%s+0x%X, now at %s", S.proc ? S.proc->exe.c_str() : "", f.rva, S.proc ? HexA(S.proc->base + f.rva).c_str() : "-");
    ImGui::SameLine(); ImGui::TextColored(cDim, "+0x%X, %u bytes%s", f.rva, f.end - f.rva, f.slot >= 0 ? Fmt(", No. %d", f.slot).c_str() : "");

    if (ImGui::BeginTabBar("fp")) {
        if (ImGui::BeginTabItem("Data")) {
            ImGui::BeginChild("fd");
            ImGui::SeparatorText("Parameters");
            if (ImGui::BeginTable("pa", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
                for (int i = 0; i < f.args; ++i) {
                    ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextColored(cDim, i == 0 && f.cls >= 0 ? "object" : "%d", f.cls >= 0 ? i : i + 1);
                    ImGui::TableNextColumn(); ImGui::TextColored(TypeColor(f.arg[i]), "%s", f.arg[i] ? cm::TypeName(f.arg[i]) : "not used");
                    ImGui::TableNextColumn();
                    if (i || f.cls < 0) { std::string s; int n = 0; for (auto& a : own.acc) if (a.arg == i && a.type) { if (n++ < 6) s += (s.empty() ? "" : ", ") + Fmt("+0x%X %s", a.off, cm::TypeName(a.type)); } if (n > 6) s += Fmt(" and %d more", n - 6); if (n) ImGui::TextColored(cDim, "points to %s", s.c_str()); else { static const char* in[] = {"rcx", "rdx", "r8", "r9"}; bool fl = f.arg[i] == cm::T_F32 || f.arg[i] == cm::T_F64; ImGui::TextColored(cDim, "%s", i > 3 ? Fmt("on the stack, +0x%X", 0x28 + (i - 4) * 8).c_str() : fl ? Fmt("in xmm%d", i).c_str() : Fmt("in %s", in[i]).c_str()); } }
                    else ImGui::TextColored(cDim, "the %s", ClsShort(f.cls).c_str());
                }
                ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextColored(cDim, "returns"); ImGui::TableNextColumn(); ImGui::TextColored(TypeColor(f.ret), "%s", f.ret ? cm::TypeName(f.ret) : "nothing"); ImGui::TableNextColumn(); if (f.ret && !f.retSure) ImGui::TextColored(cDim, "a guess, no caller found that uses it");
                ImGui::EndTable();
            }
            int n = 0; for (auto& a : own.acc) n += !a.arg;
            if (f.cls >= 0 && n) {
                ImGui::SeparatorText(Fmt("Fields it uses (%d)", n).c_str());
                if (ImGui::BeginTable("fu", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
                    for (auto& a : own.acc) if (!a.arg) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextColored(cDim, "+%03X", a.off); ImGui::TableNextColumn(); ImGui::TextColored(TypeColor(a.type), "%s", cm::TypeName(a.type)); ImGui::TableNextColumn(); ImGui::TextUnformatted(FieldName(f.cls, a.off).c_str()); ImGui::TableNextColumn(); ImGui::TextColored(a.flags & cm::A_WRITE ? cWarn : cDim, "%s", a.flags & cm::A_WRITE ? a.flags & cm::A_READ ? "reads, writes" : "writes" : a.flags & cm::A_READ ? "reads" : "address"); }
                    ImGui::EndTable();
                }
            }
            if (!own.strings.empty()) { ImGui::SeparatorText("Texts in it"); for (u32 s : own.strings) ImGui::BulletText("%s", m.str(s, 120).c_str()); }
            ImGui::EndChild(); ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Calls")) {
            ImGui::BeginChild("fc");
            auto r = CU.result; std::map<int, std::pair<double, int>> from; double rate = 0; u64 cnt = 0; std::set<u64> objs; const TraceRec* ex = nullptr;
            if (r) for (auto& x : r->recs) if (m.slotFn(x.cls, x.slot) == fi) { rate += x.rate; cnt += x.count; objs.insert(x.self); auto& q = from[S.proc && x.from > S.proc->base ? m.fnOf((u32)(x.from - S.proc->base)) : -1]; q.first += x.rate; q.second += x.count; if (!ex || x.count > ex->count) ex = &x; }
            ImGui::SeparatorText("Recorded");
            if (!r) { ImGui::TextWrapped(f.slot >= 0 ? "Start a recording on the Calls page to see how often it runs, on what, and who calls it." : "Only functions in a function table can be recorded."); }
            else if (!cnt) ImGui::TextColored(cDim, f.slot >= 0 ? "Not called during the recording" : "Only functions in a function table can be recorded");
            else {
                ImGui::Text("%llu calls on %d objects, %.0f per second", (unsigned long long)cnt, (int)objs.size(), rate);
                int id = 0; for (auto& q : from) { ImGui::TextColored(cDim, "from"); ImGui::SameLine(); FnLink(q.first, Fmt("   %d calls", q.second.second), 9000 + id++); }
                if (ex && f.args > 1) { std::string s; for (int i = 1; i < f.args && i < 4; ++i) { bool fl = f.arg[i] == cm::T_F32, db = f.arg[i] == cm::T_F64; if (!f.arg[i]) continue; s += (s.empty() ? "" : ", ") + (fl && i < 3 ? Fmt("%g", ex->fs[i - 1]) : db && i < 3 ? Fmt("%g", ex->f[i - 1]) : f.arg[i] == cm::T_PTR ? HexA(ex->arg[i - 1]) : f.arg[i] == cm::T_BOOL ? Fmt("%d", (int)(ex->arg[i - 1] & 0xFF)) : f.arg[i] == cm::T_I32 ? Fmt("%d", (int)ex->arg[i - 1]) : fl || db ? "?" : HexA(ex->arg[i - 1])); } if (!s.empty()) { ImGui::TextColored(cDim, "last with"); ImGui::SameLine(); ImGui::TextWrapped("%s", s.c_str()); } }
            }
            ImGui::SeparatorText(Fmt("It calls (%d)", (int)(own.calls.size() + own.vcalls.size() + own.imports.size())).c_str());
            int id = 0;
            for (auto& c : own.calls) { auto t = m.fnAt.find(c.to); if (t != m.fnAt.end()) FnLink(t->second, c.self == 1 ? "   on itself" : c.self == 2 ? Fmt("   on +0x%X", c.off) : "", id++); }
            for (auto& c : own.vcalls) {
                if (c.field == -1 && f.cls >= 0 && c.slot < (int)m.cls[f.cls].slots.size()) FnLink(m.slotFn(f.cls, c.slot), "   on itself, own version of the class", 3000 + id++);
                else { std::string n = c.slot >= 88 ? [&] { int b = m.classNamed("c_scene_vehicle_component_dynamic_base"); return b >= 0 && c.slot < (int)m.cls[b].slots.size() ? "block's " + SlotLabel(b, c.slot) : std::string(); }() : std::string(); ImGui::BulletText("%s%s", n.empty() ? Fmt("table place %d of ", c.slot).c_str() : (n + " of ").c_str(), c.field >= 0 ? Fmt("the object at +0x%X", c.field).c_str() : "another object"); }
            }
            for (u32 i : own.imports) ImGui::BulletText("%s", m.imports.at(i).c_str());
            ImGui::SeparatorText(Fmt("Called by (%d)", (int)own.callers.size()).c_str());
            if (own.callers.empty()) ImGui::TextColored(cDim, f.slot >= 0 ? "Only through the function table" : "Nothing calls it directly");
            for (int k = 0; k < (int)own.callers.size() && k < 300; ++k) FnLink(own.callers[k], "", 6000 + k);
            ImGui::EndChild(); ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Code")) {
            Disassemble(fi);
            if (gMono) ImGui::PushFont(gMono);
            if (ImGui::BeginTable("as", 3, ImGuiTableFlags_ScrollY | ImGuiTableFlags_ScrollX | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg)) {
                ImGuiListClipper cl; cl.Begin((int)CU.lines.size());
                while (cl.Step()) for (int i = cl.DisplayStart; i < cl.DisplayEnd; ++i) {
                    auto& l = CU.lines[i]; ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%X", l.rva);
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(l.code.c_str());
                    ImGui::TableNextColumn(); if (l.fn >= 0) { if (Link(l.note, i)) OpenFn(l.fn); } else ImGui::TextColored(cGood, "%s", l.note.c_str());
                }
                ImGui::EndTable();
            }
            if (gMono) ImGui::PopFont();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
}

// ---- the page
static void ClassRow(int c, int depth, int count, const char* strip = nullptr) {
    ImGui::PushID(c);
    ImVec2 p = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x;
    if (ImGui::Selectable("##c", CU.cls == c)) OpenClass(c, -1, false);
    Tip("%s\n%d functions in its table, size %s", CU.map->cls[c].name.c_str(), (int)CU.map->cls[c].slots.size(), CU.map->cls[c].size ? Fmt("0x%X", CU.map->cls[c].size).c_str() : "unknown");
    auto* dl = ImGui::GetWindowDrawList(); float x = p.x + 4 + depth * ImGui::GetFontSize() * 0.8f;
    ImGui::PushClipRect(p, ImVec2(p.x + w - (count ? 40 : 0), p.y + 100), true); dl->AddText(ImVec2(x, p.y), ImGui::GetColorU32(CU.map->cls[c].vt ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : cDim), (strip ? Builder::strip(CU.map->cls[c].name, strip) : ClsShort(c)).c_str()); ImGui::PopClipRect();
    if (count) { std::string n = Fmt("%d", count); dl->AddText(ImVec2(p.x + w - ImGui::CalcTextSize(n.c_str()).x - 4, p.y), ImGui::GetColorU32(cDim), n.c_str()); }
    ImGui::PopID();
}
static void TabClasses() {
    if (!CodeReady()) return;
    Objects();
    auto& m = *CU.map; const float fs = ImGui::GetFontSize();
    ImGui::BeginChild("cl", ImVec2(fs * 17, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
    ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##f", "Find a class or function", CU.filter, sizeof CU.filter);
    static const char* modes[] = {"On this vehicle", "All classes", "Inheritance"};
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##m", modes[CU.mode])) { for (int i = 0; i < 3; ++i) if (ImGui::Selectable(modes[i], i == CU.mode)) CU.mode = i; ImGui::EndCombo(); }
    ImGui::BeginChild("cll");
    auto count = [&](int c) { auto it = CU.objects.find(c); return it == CU.objects.end() ? 0 : (int)it->second.size(); };
    if (CU.filter[0]) {
        int n = 0;
        for (int c = 0; c < (int)m.cls.size(); ++c) if (Match(m.cls[c].name, CU.filter) && n++ < 400) ClassRow(c, 0, count(c));
        std::vector<int> fn; u32 at = 0; { std::string s = CU.filter; if (s.size() > 4 && s.compare(0, 4, "sub_") == 0) s = s.substr(4); else if (s.size() > 2 && s.compare(0, 2, "0x") == 0) s = s.substr(2); else s.clear(); if (!s.empty()) at = (u32)strtoul(s.c_str(), nullptr, 16); }
        if (at) { int f = m.fnOf(at); if (f >= 0) fn.push_back(f); }
        for (auto& k : CU.known) if (Match(k.second->name, CU.filter)) fn.push_back(m.slotFn(k.first.first, k.first.second));
        for (auto& k : CU.callers) if (Match(k.second->name, CU.filter)) fn.push_back(k.first);
        for (int i = 0; i < (int)m.fns.size() && fn.size() < 200; ++i) { bool hit = false; if (!CU.user.empty() && m.fns[i].slot < 0) { auto u = CU.user.find(FnKey(i)); hit = u != CU.user.end() && Match(u->second, CU.filter); } if (!hit && strlen(CU.filter) > 3) for (u32 s : m.fns[i].strings) if (Match(m.str(s, 80), CU.filter)) { hit = true; break; } if (hit) fn.push_back(i); }
        if (!fn.empty()) { ImGui::SeparatorText("Functions"); int id = 0; for (int f : fn) if (f >= 0) { if (Link(FnFull(f), 50000 + id++)) OpenFn(f); } Tip("By name, by address (0x...) or by a text the function contains"); }
        if (!n && fn.empty()) ImGui::TextColored(cDim, "Nothing found");
    } else if (CU.mode == 0) {
        if (CU.objects.empty()) ImGui::TextWrapped("%s", S.live.veh ? "No classes" : "No vehicle selected. Choose \"All classes\" to browse the whole game.");
        const char* pre[] = {"c_scene_vehicle_component_", "c_microprocessor_component_", ""}; const char* title[] = {"Blocks", "Microcontroller elements", "Ports", "Vehicle"};
        for (int g : {3, 0, 1, 2}) {
            bool head = false; std::vector<int> l;
            for (auto& o : CU.objects) { int k = !m.cls[o.first].vt ? 3 : m.cls[o.first].name.compare(0, 26, pre[0]) == 0 ? 0 : m.cls[o.first].name.compare(0, 27, pre[1]) == 0 ? 1 : 2; if (k == g) l.push_back(o.first); }
            std::sort(l.begin(), l.end(), [&](int a, int b) { return m.cls[a].name < m.cls[b].name; });
            for (int c : l) { if (!head) { ImGui::TextColored(cDim, "%s", title[g]); head = true; } ClassRow(c, 0, count(c), g < 2 ? pre[g] : g == 2 ? "c_vehicle_" : ""); }
        }
    } else {
        static std::vector<std::pair<int, int>> list; static const void* of = nullptr; static int mode = -1;
        if (of != &m || mode != CU.mode) {
            of = &m; mode = CU.mode; list.clear();
            std::vector<int> all; for (int c = 0; c < (int)m.cls.size(); ++c) if (m.cls[c].vt || !m.cls[c].derived.empty() || !m.cls[c].fns.empty()) all.push_back(c);
            std::sort(all.begin(), all.end(), [&](int a, int b) { return ClsShort(a) < ClsShort(b); });
            if (mode == 1) for (int c : all) list.push_back({c, 0});
            else { std::function<void(int, int)> go = [&](int c, int d) { list.push_back({c, d}); auto k = m.cls[c].derived; std::sort(k.begin(), k.end(), [&](int a, int b) { return m.cls[a].name < m.cls[b].name; }); if (d < 12) for (int x : k) go(x, d + 1); }; for (int c : all) if (m.cls[c].bases.empty()) go(c, 0); }
        }
        ImGuiListClipper cl; cl.Begin((int)list.size());
        while (cl.Step()) for (int i = cl.DisplayStart; i < cl.DisplayEnd; ++i) { ImGui::PushID(i); ClassRow(list[i].first, list[i].second, count(list[i].first)); ImGui::PopID(); }
    }
    ImGui::EndChild(); ImGui::EndChild();
    ImGui::SameLine();
    if (CU.cls < 0 && CU.fn < 0) {
        ImGui::BeginChild("cn"); Heading("Classes of the game");
        ImGui::Text("%d classes, %d functions, read from %s", (int)m.cls.size(), (int)m.fns.size(), S.proc ? S.proc->exe.c_str() : "the exe");
        ImGui::PushTextWrapPos(std::min(fs * 40, ImGui::GetContentRegionAvail().x));
        ImGui::TextColored(cDim, "Class names and inheritance come from the exe itself. Fields, parameters and types are worked out from what the code does with them, so a type can be off where the game hardly uses a value. Function names are known for the ones that matter most. The others are numbered, and you can name them.");
        if (CU.foreign) ImGui::TextColored(cWarn, "%d function table entries are changed by another mod.", CU.foreign);
        ImGui::PopTextWrapPos(); ImGui::EndChild(); return;
    }
    const bool panel = CU.fn >= 0; const float side = panel ? std::min(fs * 30, ImGui::GetContentRegionAvail().x * 0.5f) : 0;
    ImGui::BeginChild("cm", ImVec2(ImGui::GetContentRegionAvail().x - side - (panel ? ImGui::GetStyle().ItemSpacing.x : 0), 0));
    if (CU.cls >= 0) {
        auto& k = m.cls[CU.cls];
        ImGui::BeginDisabled(CU.back.empty()); if (ImGui::ArrowButton("##b", ImGuiDir_Left)) CodeBack(); ImGui::EndDisabled(); Tip("Back");
        ImGui::SameLine(); Heading(ClsShort(CU.cls).c_str());
        auto ch = m.chain(CU.cls);
        ImGui::TextColored(cDim, "%s", k.name.c_str());
        for (size_t i = 1; i < ch.size(); ++i) { const char* sep = i == 1 ? "is a" : "<"; ImGui::SameLine(0, 6); if (ImGui::GetContentRegionAvail().x < ImGui::CalcTextSize(sep).x + 6 + ImGui::CalcTextSize(ClsShort(ch[i]).c_str()).x) ImGui::NewLine(); ImGui::TextColored(cDim, sep); ImGui::SameLine(0, 6); ImGui::PushStyleColor(ImGuiCol_Text, cAccent); ImGui::TextUnformatted(ClsShort(ch[i]).c_str()); ImGui::PopStyleColor(); if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); if (ImGui::IsItemClicked()) OpenClass(ch[i], -1, false); }
        ImGui::TextColored(cDim, "%s", !k.vt ? Fmt("A plain structure without a function table, %d functions work on it", (int)k.fns.size()).c_str() : Fmt("Size %s, %d functions in the table at +0x%X", k.size ? Fmt("0x%X (%d bytes)", k.size, k.size).c_str() : "unknown", (int)k.slots.size(), k.vt).c_str());
        if (!k.derived.empty()) { ImGui::SameLine(); if (ImGui::SmallButton(Fmt("%d classes build on it", (int)k.derived.size()).c_str())) ImGui::OpenPopup("dv"); if (ImGui::BeginPopup("dv")) { ImGui::BeginChild("dvl", ImVec2(fs * 22, std::min(fs * 24, k.derived.size() * ImGui::GetTextLineHeightWithSpacing() + 8))); for (int d : k.derived) if (Link(ClsShort(d), d)) { OpenClass(d, -1, false); ImGui::CloseCurrentPopup(); } ImGui::EndChild(); ImGui::EndPopup(); } }
        ImGui::SameLine(); if (ImGui::GetContentRegionAvail().x < fs * 6) ImGui::NewLine(); if (ImGui::SmallButton("Save as text")) SaveFile(ClsShort(CU.cls) + ".txt", ClassText(CU.cls));
        Tip("Structure and functions of this class as a text file, laid out like a C++ struct.");
        // the object whose values are shown
        auto o = CU.objects.find(CU.cls);
        if (o != CU.objects.end()) {
            if (std::find(o->second.begin(), o->second.end(), CU.object) == o->second.end()) CU.object = std::find(o->second.begin(), o->second.end(), S.selComp) != o->second.end() ? S.selComp : o->second[0];
            ImGui::AlignTextToFramePadding(); ImGui::TextColored(cDim, "Values of"); ImGui::SameLine(); ImGui::SetNextItemWidth(std::min(fs * 18, ImGui::GetContentRegionAvail().x - fs * 5.5f));
            if (ImGui::BeginCombo("##o", CU.objName[CU.object].c_str())) { int i = 0; for (u64 a : o->second) { ImGui::PushID(i++); if (ImGui::Selectable((CU.objName[a] + "  " + HexA(a)).c_str(), a == CU.object)) CU.object = a; ImGui::PopID(); if (i > 500) break; } ImGui::EndCombo(); }
            ImGui::SameLine(); if (ImGui::Button("Memory")) OpenMemory(CU.object);
        } else CU.object = 0;
        const int want = CU.wantTab; CU.wantTab = -1;
        if (ImGui::BeginTabBar("ct")) {
            if (ImGui::BeginTabItem("Structure", nullptr, want == 0 ? ImGuiTabItemFlags_SetSelected : 0)) {
                auto& fl = FieldsOf(CU.cls);
                if (fl.empty()) ImGui::TextWrapped("No function of this class touches its memory directly.");
                else if (ImGui::BeginTable(CU.object ? "st6" : "st5", CU.object ? 6 : 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV)) {
                    ImGui::TableSetupColumn("Offset", ImGuiTableColumnFlags_WidthFixed, fs * 3.6f); ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, fs * 4.2f); ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.3f);
                    if (CU.object) ImGui::TableSetupColumn("Value now", ImGuiTableColumnFlags_WidthStretch, 1.3f);
                    ImGui::TableSetupColumn("Read by", ImGuiTableColumnFlags_WidthStretch, 1.5f); ImGui::TableSetupColumn("Written by", ImGuiTableColumnFlags_WidthStretch, 1.2f);
                    ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
                    std::vector<int> row; int prev = -2; for (int i = 0; i < (int)fl.size(); ++i) { if (fl[i].cls != prev) { prev = fl[i].cls; row.push_back(-1 - prev); } row.push_back(i); }
                    ImGuiListClipper cl; cl.Begin((int)row.size());
                    while (cl.Step()) for (int r = cl.DisplayStart; r < cl.DisplayEnd; ++r) {
                        ImGui::TableNextRow(); ImGui::TableNextColumn();
                        if (row[r] < 0) { ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(ImGuiCol_TableHeaderBg)); ImGui::TableNextColumn(); ImGui::TableNextColumn(); ImGui::TextColored(cAccent, "%s", ClsShort(-1 - row[r]).c_str()); continue; }
                        auto& f = fl[row[r]]; ImGui::PushID(r);
                        if (ImGui::Selectable(Fmt("+%03X", f.off).c_str(), false, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap)) {}
                        if (ImGui::BeginPopupContextItem("fm")) { if (CU.object && ImGui::MenuItem("Show in memory")) OpenMemory(CU.object + (f.off & ~7)); ImGui::Separator(); Rename(m.cls[f.cls].name + Fmt("+%X", f.off), "field"); ImGui::EndPopup(); }
                        int ty = f.type; if (CU.object) { u64 q; if (ty == cm::T_I64 && S.proc->read(CU.object + f.off, &q, 8) && q % 8 == 0 && Proc::isPtr(q) && S.proc->read(q, &q, 8)) ty = cm::T_PTR; if (ty == cm::T_BOOL && S.proc->rd<u8>(CU.object + f.off) > 1) ty = cm::T_I8; }
                        ImGui::TableNextColumn(); ImGui::TextColored(TypeColor(ty), "%s", cm::TypeName(ty));
                        ImGui::TableNextColumn(); std::string n = FieldName(CU.cls, f.off);
                        if (f.obj >= 0) { if (Link(ClsShort(f.obj), 1)) OpenClass(f.obj, -1, false); } else ImGui::TextUnformatted(n.c_str());
                        if (CU.object) { ImGui::TableNextColumn(); if (f.off || f.type != cm::T_PTR) ImGui::TextUnformatted(LiveValue(CU.object + f.off, f).c_str()); }
                        ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%s", UserList(f, cm::A_READ, 3).c_str()); UserMenu(f, "ru");
                        ImGui::TableNextColumn(); ImGui::TextColored(cWarn, "%s", UserList(f, cm::A_WRITE, 3).c_str()); UserMenu(f, "wu");
                        ImGui::PopID();
                    }
                    ImGui::EndTable();
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Functions", nullptr, want == 1 ? ImGuiTabItemFlags_SetSelected : 0)) {
                ImGui::SetNextItemWidth(fs * 13); ImGui::InputTextWithHint("##ff", "Name, text or number", CU.ffilter, sizeof CU.ffilter);
                ImGui::SameLine(); ImGui::Checkbox("Inherited", &CU.inherited); Tip("Also the functions this class takes over unchanged from its base classes.");
                ImGui::SameLine(); ImGui::Checkbox("Trivial", &CU.trivial); Tip("Also functions that only return a fixed value, and the ones that answer \"are you this class?\".");
                struct Row { int fn, slot; }; std::vector<Row> rows;
                for (int s = 0; s < (int)k.slots.size(); ++s) { int f = m.slotFn(CU.cls, s); if (f < 0) continue; if (!CU.inherited && m.fns[f].cls != CU.cls && !(m.fns[f].shared && ch.size() < 2)) continue; rows.push_back({f, s}); }
                for (int f : k.fns) if (m.fns[f].slot < 0) rows.push_back({f, -1});
                if (CU.inherited) for (size_t i = 1; i < ch.size(); ++i) for (int f : m.cls[ch[i]].fns) if (m.fns[f].slot < 0) rows.push_back({f, -1});
                std::map<int, double> rate; if (CU.result) for (auto& x : CU.result->recs) if (x.cls == CU.cls && x.rate > 0) rate[x.slot] += x.rate;
                std::vector<Row> show;
                for (auto& r : rows) { auto& f = m.fns[r.fn]; bool cast = r.slot >= 0 && CU.casts.count({m.slotOrigin(CU.cls, r.slot), r.slot}); if (!CU.trivial && r.fn != CU.fn && (cast || (!f.brief.empty() && f.brief[0] != 's' && f.brief[0] != 'g'))) continue; std::string t = (r.slot >= 0 ? SlotLabel(CU.cls, r.slot) + Fmt(" %d ", r.slot) : FnName(r.fn)) + f.brief; if (CU.ffilter[0]) for (u32 s : f.strings) t += " " + m.str(s, 60); if (Match(t, CU.ffilter)) show.push_back(r); }
                ImGui::SameLine(); ImGui::TextColored(cDim, "%d of %d", (int)show.size(), (int)rows.size());
                ImGui::PushID((CU.result ? 1 : 0) + (panel ? 2 : 0));
                if (ImGui::BeginTable("fnt", (CU.result ? 5 : 4) - (panel ? 2 : 0), ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV)) {
                    ImGui::TableSetupColumn("No.", ImGuiTableColumnFlags_WidthFixed, fs * 2.6f); ImGui::TableSetupColumn("Function", ImGuiTableColumnFlags_WidthStretch, 2.4f); if (CU.result) ImGui::TableSetupColumn("Calls/s", ImGuiTableColumnFlags_WidthFixed, fs * 3.8f); if (!panel) { ImGui::TableSetupColumn("Bytes", ImGuiTableColumnFlags_WidthFixed, fs * 3); ImGui::TableSetupColumn("About", ImGuiTableColumnFlags_WidthStretch, 2.2f); }
                    ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
                    ImGuiListClipper cl; cl.Begin((int)show.size()); if (CU.scroll && CU.fn >= 0) for (int i = 0; i < (int)show.size(); ++i) if (show[i].fn == CU.fn) cl.IncludeItemByIndex(i);
                    while (cl.Step()) for (int i = cl.DisplayStart; i < cl.DisplayEnd; ++i) {
                        auto& r = show[i]; auto& f = m.fns[r.fn]; cm::Fn s = r.slot >= 0 ? m.slotSignature(CU.cls, r.slot, r.fn) : f;
                        ImGui::PushID(i); ImGui::TableNextRow(); ImGui::TableNextColumn();
                        if (ImGui::Selectable(r.slot >= 0 ? Fmt("%d", r.slot).c_str() : "-", CU.fn == r.fn, ImGuiSelectableFlags_SpanAllColumns)) CU.fn = r.fn;
                        if (CU.scroll && CU.fn == r.fn) { ImGui::SetScrollHereY(0.4f); CU.scroll = false; }
                        ImGui::TableNextColumn(); ImGui::TextUnformatted(FnSig(s, r.slot >= 0 ? SlotLabel(CU.cls, r.slot) : FnName(r.fn)).c_str());
                        if (CU.result) { ImGui::TableNextColumn(); auto q = rate.find(r.slot); if (r.slot >= 0 && q != rate.end()) ImGui::TextColored(cGood, "%.0f", q->second); }
                        if (panel) { Tip("%s", FnSig(s, r.slot >= 0 ? SlotLabel(CU.cls, r.slot) : FnName(r.fn)).c_str()); ImGui::PopID(); continue; }
                        ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%u", f.end - f.rva);
                        ImGui::TableNextColumn(); std::string a = f.cls != CU.cls && f.cls >= 0 ? "from " + ClsShort(f.cls) : ""; if (!f.brief.empty()) a += (a.empty() ? "" : ", ") + f.brief; else for (size_t q = 0; q < f.strings.size() && q < 3; ++q) a += (a.empty() ? "" : ", ") + ("\"" + m.str(f.strings[q], 24) + "\"");
                        for (char& c : a) if (c == '\n' || c == '\t') c = ' '; ImGui::TextColored(cDim, "%s", a.c_str());
                        ImGui::PopID();
                    }
                    CU.scroll = false;
                    ImGui::EndTable();
                }
                ImGui::PopID();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    } else ImGui::TextWrapped("This function belongs to no class.");
    ImGui::EndChild();
    if (panel) {
        ImGui::SameLine(); ImGui::BeginChild("cf", ImVec2(0, 0), ImGuiChildFlags_Borders);
        const float x = ImGui::GetWindowWidth() - fs * 1.8f, y = ImGui::GetCursorPosY(); FnPanel(CU.fn);
        ImGui::SetCursorPos(ImVec2(x, y)); if (ImGui::SmallButton("x")) CU.fn = -1;
        ImGui::EndChild();
    }
}

// ---- recording
static std::vector<int> TraceClasses(u64 only = 0) {
    auto& m = *CU.map; std::vector<int> r; Objects();
    if (only) { int c = ClassAt(only); if (c >= 0) r.push_back(c); return r; }
    if (CU.wantRest) { for (int c = 0; c < (int)m.cls.size(); ++c) if (m.cls[c].vt) r.push_back(c); return r; }
    for (auto& o : CU.objects) { if (!m.cls[o.first].vt) continue; auto& n = m.cls[o.first].name; bool b = n.compare(0, 26, "c_scene_vehicle_component_") == 0, e = n.compare(0, 27, "c_microprocessor_component_") == 0; if (b ? CU.wantBlocks : e ? CU.wantParts : CU.wantPorts) r.push_back(o.first); }
    return r;
}
static void StartTrace(u64 only = 0) {
    if (!CU.map || !S.proc) return;
    auto c = TraceClasses(only);
    if (c.empty()) { Toast("Nothing to record. Select a vehicle first."); return; }
    std::string e = Tr.start(*S.proc, *CU.map, c);
    Toast(e.empty() ? Fmt("Recording %d functions of %d classes", (int)Tr.watched(), (int)c.size()) : e);
}
static void TraceTick() { if (auto r = Tr.get()) CU.result = r; if (Tr.on() && (!S.proc || S.proc->pid != CU.pid)) Tr.stop(); }
static std::string ObjectName(u64 a) { auto it = CU.objName.find(a); if (it != CU.objName.end()) return it->second; int c = ClassAt(a); return c >= 0 ? ClsShort(c) + " " + HexA(a) : HexA(a) + " (gone)"; }

static void TabCalls() {
    if (!CodeReady()) return;
    Objects();
    auto& m = *CU.map; const float fs = ImGui::GetFontSize(); const bool on = Tr.on();
    ImGui::PushStyleColor(ImGuiCol_Button, on ? ImVec4(0.55f, 0.18f, 0.18f, 1) : ImVec4(cAccent.x * 0.45f, cAccent.y * 0.45f, cAccent.z * 0.45f, 1));
    if (ImGui::Button(on ? "Stop recording" : "Record calls", ImVec2(fs * 8.5f, 0))) { if (on) Tr.stop(); else StartTrace(); }
    ImGui::PopStyleColor();
    Tip("Counts every call of these functions in the running game, with the object and the place it was called from. While it records, the game's function tables point at a small counter. Stopping puts them back.");
    ImGui::SameLine(); ImGui::BeginDisabled(on);
    ImGui::Checkbox("Blocks", &CU.wantBlocks); ImGui::SameLine(); ImGui::Checkbox("Microcontroller elements", &CU.wantParts); ImGui::SameLine(); ImGui::Checkbox("Ports", &CU.wantPorts); ImGui::SameLine(); ImGui::Checkbox("Whole game", &CU.wantRest); Tip("Every class, also the ones that have nothing to do with vehicles: network, menus, objects, world. Costs some frame rate.");
    ImGui::EndDisabled();
    auto r = CU.result;
    if (!r) { ImGui::Spacing(); ImGui::PushTextWrapPos(std::min(fs * 42, ImGui::GetContentRegionMax().x)); ImGui::TextColored(cDim, "Shows which functions the game runs on each block, how often, with what, and which function called them. Functions without a place in a function table can't be recorded. They still show up as callers, and the Classes page lists where they are called."); ImGui::PopTextWrapPos(); return; }
    ImGui::SameLine(); if (on) ImGui::TextColored(cGood, "%.0f calls/s, %.0f s", r->perSecond, r->seconds); else ImGui::TextColored(cDim, "%llu calls in %.0f s", (unsigned long long)r->total, r->seconds);
    if (r->lost) { ImGui::SameLine(); ImGui::TextColored(cWarn, "%u not listed", r->lost); Tip("Too many different callers and objects at once. Record less to get everything."); }
    ImGui::SetNextItemWidth(fs * 14); ImGui::InputTextWithHint("##cf", "Block, class, function or caller", CU.cfilter, sizeof CU.cfilter);
    ImGui::SameLine(); if (ImGui::RadioButton("By function", !CU.byBlock)) CU.byBlock = false; ImGui::SameLine(); if (ImGui::RadioButton("By object", CU.byBlock)) CU.byBlock = true;
    ImGui::SameLine(); ImGui::Checkbox("Only this vehicle", &CU.onlyMine); ImGui::SameLine(); ImGui::Checkbox("Only running now", &CU.onlyNow); ImGui::SameLine(); ImGui::Checkbox("Type checks", &CU.checks); Tip("Also the as_... functions. The game asks every block which kind it is with them, thousands of times a second.");
    const bool mine = CU.onlyMine;
    struct Group { double rate = 0; u64 count = 0; std::set<u64> objs; std::map<u64, std::pair<double, u64>> from; int cls = 0, slot = 0; u64 self = 0; };
    static std::vector<std::pair<std::string, Group>> rows; static const void* of = nullptr; static std::string key; static double at = 0;
    std::string k = std::string(CU.cfilter) + (CU.byBlock ? "b" : "f") + (mine ? "m" : "a") + (CU.onlyNow ? "n" : "") + (CU.checks ? "c" : "");
    if (of != r.get() || k != key) {
        of = r.get(); key = k; at = ImGui::GetTime(); std::map<std::pair<u64, u64>, Group> g;
        for (auto& x : r->recs) {
            if (mine && !CU.objName.count(x.self)) continue;
            if ((CU.onlyNow && !x.hot) || (!CU.checks && IsCheck(x.cls, x.slot))) continue;
            int f = m.slotFn(x.cls, x.slot);
            auto& q = g[CU.byBlock ? std::pair<u64, u64>{x.self, x.slot} : std::pair<u64, u64>{(u64)f, x.slot}];
            q.rate += x.rate; q.count += x.count; q.objs.insert(x.self); auto& w = q.from[x.from]; w.first += x.rate; w.second += x.count; q.cls = x.cls; q.slot = x.slot; q.self = x.self;
        }
        rows.clear();
        for (auto& x : g) {
            int f = m.slotFn(x.second.cls, x.second.slot); std::string fn = SlotLabel(x.second.cls, x.second.slot), who = CU.byBlock ? ObjectName(x.second.self) : ClsShort(f >= 0 && m.fns[f].cls >= 0 ? m.fns[f].cls : m.slotOrigin(x.second.cls, x.second.slot));
            if (CU.cfilter[0]) { std::string t = who + " " + fn + " " + ClsShort(x.second.cls); for (auto& q : x.second.from) { int c = S.proc ? m.fnOf((u32)(q.first - S.proc->base)) : -1; if (c >= 0) t += " " + FnFull(c); } if (!Match(t, CU.cfilter)) continue; }
            rows.push_back({who, std::move(x.second)});
        }
        if (CU.byBlock) std::stable_sort(rows.begin(), rows.end(), [](auto& a, auto& b) { return a.first != b.first ? a.first < b.first : a.second.self != b.second.self ? a.second.self < b.second.self : a.second.rate > b.second.rate; });
        else std::stable_sort(rows.begin(), rows.end(), [](auto& a, auto& b) { return a.second.rate != b.second.rate ? a.second.rate > b.second.rate : a.second.count > b.second.count; });
    }
    (void)at;
    if (ImGui::BeginTable("calls", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableSetupColumn(CU.byBlock ? "Object" : "Class", ImGuiTableColumnFlags_WidthStretch, 1.6f); ImGui::TableSetupColumn("Function", ImGuiTableColumnFlags_WidthStretch, 1.4f); ImGui::TableSetupColumn("Calls/s", ImGuiTableColumnFlags_WidthFixed, fs * 4.2f); ImGui::TableSetupColumn(CU.byBlock ? "Calls" : "Objects", ImGuiTableColumnFlags_WidthFixed, fs * 4.2f); ImGui::TableSetupColumn("Called from", ImGuiTableColumnFlags_WidthStretch, 2.2f);
        ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
        ImGuiListClipper cl; cl.Begin((int)rows.size());
        while (cl.Step()) for (int i = cl.DisplayStart; i < cl.DisplayEnd; ++i) {
            auto& g = rows[i].second; int f = m.slotFn(g.cls, g.slot);
            ImGui::PushID(i); ImGui::TableNextRow(); ImGui::TableNextColumn();
            if (CU.byBlock) { if (i && rows[i - 1].second.self == g.self && i != cl.DisplayStart) ImGui::TextColored(cDim, "\""); else if (Link(rows[i].first, 0)) { auto c = CU.objComp.find(g.self); if (c != CU.objComp.end() && S.live.veh && c->second < (int)S.live.veh->comps.size()) SelectComp(*S.live.veh, c->second, true); OpenMemory(g.self); } }
            else if (Link(rows[i].first, 0)) OpenClass(f >= 0 && m.fns[f].cls >= 0 ? m.fns[f].cls : m.slotOrigin(g.cls, g.slot));
            ImGui::TableNextColumn(); if (Link(SlotLabel(g.cls, g.slot), 1)) OpenClass(g.cls, f); if (f >= 0) Tip("%s", FnSig(m.slotSignature(g.cls, g.slot, f), SlotLabel(g.cls, g.slot)).c_str());
            ImGui::TableNextColumn(); if (g.rate > 0) ImGui::TextColored(cGood, g.rate < 10 ? "%.1f" : "%.0f", g.rate); else ImGui::TextColored(cDim, "-");
            ImGui::TableNextColumn(); if (CU.byBlock) ImGui::Text("%llu", (unsigned long long)g.count); else ImGui::Text("%d", (int)g.objs.size());
            ImGui::TableNextColumn(); int n = 0;
            for (auto& q : g.from) { if (n == 2) { ImGui::SameLine(); ImGui::TextColored(cDim, "+%d", (int)g.from.size() - 2); if (ImGui::IsItemHovered()) { ImGui::BeginTooltip(); for (auto& z : g.from) { u32 rv = (u32)(z.first - S.proc->base); int c = m.fnOf(rv); ImGui::Text("%s+0x%X   %llu", FnFull(c).c_str(), c >= 0 ? rv - m.fns[c].rva : rv, (unsigned long long)z.second.second); } ImGui::EndTooltip(); } break; }
                if (n++) { ImGui::SameLine(); ImGui::TextColored(cDim, "and"); ImGui::SameLine(); }
                u32 rv = S.proc ? (u32)(q.first - S.proc->base) : 0; int c = m.fnOf(rv); ImGui::PushStyleColor(ImGuiCol_Text, cAccent); ImGui::TextUnformatted(FnFull(c).c_str()); ImGui::PopStyleColor(); if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); Tip("The call returns to %s+0x%X", FnFull(c).c_str(), c >= 0 ? rv - m.fns[c].rva : rv); if (c >= 0 && ImGui::IsItemClicked()) OpenFn(c); }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}

// Which functions ran on one object. For the Memory page and the inspector.
static void CallsOn(u64 a, int most) {
    if (!CU.map) return;
    auto& m = *CU.map; auto r = CU.result; int cls = ClassAt(a);
    if (cls < 0) { ImGui::TextColored(cDim, "This object has no class, so its functions can't be told."); return; }
    if (!m.cls[cls].vt) {  // its functions can't be recorded themselves, but they show up as callers
        std::map<int, std::set<u64>> who; if (r) for (auto& x : r->recs) if (x.hot && S.proc && CU.objName.count(x.self)) { int c = m.fnOf((u32)(x.from - S.proc->base)); if (c >= 0 && m.fns[c].cls == cls) who[c].insert(x.self); }
        if (who.empty()) { if (!Tr.on() && ImGui::SmallButton("Record calls on its blocks")) StartTrace(); else if (Tr.on()) ImGui::TextColored(cDim, "None seen so far"); return; }
        for (auto& w : who) { if (Link(FnName(w.first), w.first)) OpenFn(w.first); ImGui::TextColored(cDim, "   running, calls %d of its blocks", (int)w.second.size()); }
        return;
    }
    std::vector<int> l; if (r) { auto it = r->byObject.find(a); if (it != r->byObject.end()) l = it->second; }
    if (l.empty()) {
        if (Tr.on()) ImGui::TextColored(cDim, r && !std::any_of(r->recs.begin(), r->recs.end(), [&](auto& x) { return x.cls == cls; }) ? "No calls on this class. The recording may not include it." : "No calls so far");
        else if (ImGui::SmallButton("Record its calls")) StartTrace(a);
        if (!Tr.on()) Tip("Records every function the game runs on blocks of this class.");
        return;
    }
    int checks = 0; std::map<int, std::pair<double, std::set<int>>> g; for (int i : l) { auto& x = r->recs[i]; if (IsCheck(x.cls, x.slot)) { ++checks; continue; } auto& q = g[x.slot]; q.first += x.rate; q.second.insert(S.proc ? m.fnOf((u32)(x.from - S.proc->base)) : -1); }
    std::vector<std::pair<int, std::pair<double, std::set<int>>>> v(g.begin(), g.end()); std::stable_sort(v.begin(), v.end(), [](auto& x, auto& y) { return x.second.first > y.second.first; });
    if (ImGui::BeginTable("co", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("f", ImGuiTableColumnFlags_WidthStretch, 1.6f); ImGui::TableSetupColumn("r", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("earlier ").x); ImGui::TableSetupColumn("c", ImGuiTableColumnFlags_WidthStretch, 1.2f);
        int n = 0;
        for (auto& x : v) {
            if (n++ >= most) break;
            ImGui::PushID(x.first); ImGui::TableNextRow(); ImGui::TableNextColumn(); if (Link(SlotLabel(cls, x.first), 0)) OpenClass(cls, m.slotFn(cls, x.first));
            ImGui::TableNextColumn(); if (x.second.first > 0) ImGui::TextColored(cGood, "%.0f/s", x.second.first); else ImGui::TextColored(cDim, "earlier");
            ImGui::TableNextColumn(); std::string s; for (int c : x.second.second) s += (s.empty() ? "" : ", ") + FnFull(c); ImGui::TextColored(cDim, "from %s", s.c_str()); Tip("Called from %s", s.c_str()); if (!x.second.second.empty() && ImGui::IsItemClicked()) OpenFn(*x.second.second.begin());
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if ((int)v.size() > most) ImGui::TextColored(cDim, "and %d more", (int)v.size() - most);
    if (checks) ImGui::TextColored(cDim, "%d type checks not listed", checks);
}

// Next to the Memory page: the object the address belongs to.
static bool MemSide() {
    const int c = ClassAt(S.memLast); if (c < 0 || !CU.map) return false;
    auto& m = *CU.map; Heading(ClsShort(c).c_str());
    auto n = CU.objName.find(S.memLast); if (n != CU.objName.end()) ImGui::TextWrapped("%s", n->second.c_str());
    ImGui::TextColored(cDim, "%s%s", HexA(S.memLast).c_str(), m.cls[c].size ? Fmt(", %d bytes", m.cls[c].size).c_str() : "");
    if (ImGui::SmallButton("Open class")) OpenClass(c);
    auto o = CU.objComp.find(S.memLast); if (o != CU.objComp.end() && S.live.veh && o->second < (int)S.live.veh->comps.size()) { ImGui::SameLine(); if (ImGui::SmallButton("Open block")) { SelectComp(*S.live.veh, o->second, true); S.gotoTab = TAB_COMPS; } }
    ImGui::SeparatorText("Functions running on it"); CallsOn(S.memLast, 60);
    if (CU.result) { ImGui::Spacing(); if (Tr.on()) { if (ImGui::SmallButton("Stop recording")) Tr.stop(); } else if (ImGui::SmallButton("Record again")) StartTrace(S.memLast); }
    return true;
}
