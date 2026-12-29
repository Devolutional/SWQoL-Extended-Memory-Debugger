// The microcontroller creator: place and wire elements, write Lua, and run it all with inputs you set and a monitor you can touch.
// Included by main.cpp after mcfileui.h, whose MF holds the board that is open.
#pragma once
#include "mcscreen.h"
#include "mclib.h"

struct McShown { ID3D11Texture2D* tex = nullptr; ID3D11ShaderResourceView* view = nullptr; int w = 0, h = 0; };   // the monitor's picture on the graphics card
static struct {
    mc::Sim sim; mc::Screen screen; McShown shown; std::string error; u64 seen = 0; bool run = true, fresh = false; float speed = 1; double left = 0; long drawnAt = -1;
    std::map<int, mc::Sig> input; std::map<int, bool> pulse; int touchTo = -2, size = 3, custom[2] = {96, 64}; bool touch[2] = {}; int tx[2] = {}, ty[2] = {}; int video = 0; bool power = true;   // touchTo: element, -2 by itself, -1 nowhere
    std::set<int> sel; ImVec2 pan{0, 0}; float zoom = 0; int drag = 0; ImVec2 from, grab; int wireEl = -1, wireOut = 0; bool moved = false; std::string find, menuFind; ImVec2 menuAt; std::vector<XPtr> clip; std::vector<XPtr> clipNodes;
    int tab = 0, wantTab = -1; bool code = true; int codeOf = 0; std::string text; bool dirtyText = false; int split = 1500, side = 2400; bool shorten = false; int logSeen = 0; std::thread fetch; std::atomic<int> fetchState{0}; std::string fetchText; std::vector<std::string> libs; double libsAt = -99; XPtr last; std::map<int, std::vector<mc::Src>> lines;   // lines: file and line of each line that runs
} MM;
static const int kScreens[][2] = {{32, 32}, {64, 32}, {64, 64}, {96, 64}, {96, 96}, {160, 96}, {288, 160}, {0, 0}};
static const char* const kScreenNames[] = {"1x1 (32 x 32)", "2x1 (64 x 32)", "2x2 (64 x 64)", "3x2 (96 x 64)", "3x3 (96 x 96)", "5x3 (160 x 96)", "9x5 (288 x 160)", "Own size"};

#include "mcproject.h"
// ---- libraries for require
static std::string LibFolder() { return Narrow(HomeFolder().c_str()) + "\\libraries"; }
static std::string SourceFile(const std::string& built) { return Narrow(HomeFolder().c_str()) + "\\sources\\" + Md5(built.data(), built.size()) + ".lua"; }
static bool LibFind(const std::string& name, std::string& text) {   // a project's own files first
    if (PjFind(name, text)) return true;
    if (name.empty() || name.find("..") != std::string::npos || name.find_first_of(":/\\*?\"<>|") != std::string::npos) return false; std::string p = name; for (char& c : p) if (c == '.') c = '\\';
    for (const std::string& q : {LibFolder() + "\\" + p + ".lua", LibFolder() + "\\" + p + "\\init.lua"}) if (IsFile(q) && ReadAll(q, text)) return true; return false;
}
static void LibList() {
    if (ImGui::GetTime() - MM.libsAt < 3) return; MM.libsAt = ImGui::GetTime(); MM.libs.clear(); WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW(Wide(LibFolder() + "\\*").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return;
    do { std::string n = Narrow(d.cFileName); if (n == "." || n == "..") continue; if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (IsFile(LibFolder() + "\\" + n + "\\init.lua")) MM.libs.push_back(n); } else if (EndsWith(n, ".lua")) MM.libs.push_back(BareName(n)); } while (FindNextFileW(h, &d)); FindClose(h);
}
// LifeBoatAPI comes from its author's own page on GitHub, only when asked for. It is not part of this program.
static void LibFetch() {
    if (MM.fetchState == 1) return; if (MM.fetch.joinable()) MM.fetch.join(); MM.fetchState = 1;
    MM.fetch = std::thread([] {
        const std::string web = "https://raw.githubusercontent.com/nameouschangey/Stormworks_LifeBoatAPI_MC/main/"; std::string init, e; static std::atomic<bool> stop{false}; int n = 0; const std::string to = LibFolder() + "\\LifeBoatAPI";
        if (upd::Get(web + "init.lua", init, e, 1 << 20, stop)) {
            upd::MakeFolders(Wide(to)); size_t i = 0; while (e.empty() && (i = init.find("require(\"LifeBoatAPI.", i)) != std::string::npos) { const size_t a = i + 21, z = init.find('"', a); if (z == std::string::npos) break; std::string name = init.substr(a, z - a), text; i = z; if (name.find_first_of(":/\\ ") != std::string::npos || name.find("..") != std::string::npos) continue; for (char& c : name) if (c == '.') c = '/';
                if (!upd::Get(web + name + ".lua", text, e, 1 << 20, stop)) break; for (char& c : name) if (c == '/') c = '\\'; const std::string p = to + "\\" + name + ".lua"; upd::MakeFolders(Wide(FolderOf(p))); if (!upd::WriteAll(Wide(p), text)) e = "can't write to the libraries folder"; else ++n; }
            if (e.empty() && n && !upd::WriteAll(Wide(to + "\\init.lua"), init)) e = "can't write to the libraries folder";
        }
        MM.fetchText = !e.empty() ? "LifeBoatAPI: " + e : n ? Fmt("LifeBoatAPI is here: %d files", n) : "LifeBoatAPI: nothing found there"; MM.fetchState = 2;
    });
}

// ---- the board that is open
static XNode* MgList(const char* n) { XNode* g = MF.root ? MF.root->need("group") : nullptr; return g ? g->need(n) : nullptr; }
static XNode* MmNode(int id) { if (auto* n = MF.root->child("nodes")) for (auto& k : n->kids) if (k->tag == "n" && k->integer("component_id") == id) return k->child("node"); return nullptr; }
static XNode* MmObject(int id, bool* bridge = nullptr, int* type = nullptr) { for (const char* l : {"components_bridge", "components"}) if (auto* g = MF.root->child("group")) if (auto* n = g->child(l)) for (auto& c : n->kids) if (auto* o = c->child("object")) if (o->integer("id") == id) { if (bridge) *bridge = l[10] == '_'; if (type) *type = c->integer("type"); return o; } return nullptr; }
static void MmChanged(bool restart = true) { MF.dirty = true; if (restart) MM.fresh = false; }
static XPtr MmMake(const char* tag, std::initializer_list<std::pair<const char*, std::string>> a) { auto n = std::make_shared<XNode>(); n->tag = tag; for (auto& q : a) n->set(q.first, q.second); return n; }
static std::string Num(float v) { std::string s = Fmt("%.6g", v); return s == "-0" ? "0" : s; }
static void MmPlace(XNode* o, float x, float y) { XNode* p = o->need("pos"); p->attr.clear(); if (x) p->set("x", Num(x)); if (y) p->set("y", Num(y)); }
static void MmNew() {
    XPtr r = MmMake("microprocessor", {{"name", "New microcontroller"}, {"description", ""}, {"width", "2"}, {"length", "2"}, {"id_counter", "0"}, {"id_counter_node", "0"}}); r->need("nodes"); XNode* g = r->need("group"); XNode* d = g->need("data"); d->need("inputs"); d->need("outputs"); g->need("components"); g->need("components_bridge"); g->need("groups");
    McSetRoot(r, "New microcontroller"); MF.path.clear(); MF.inBlock = false; MF.block = 0; MF.head = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"; MM.sel.clear(); MM.fresh = false; MM.zoom = 0; MM.input.clear();
}
// The game writes every element twice. Here it is one, McSave puts the copies back. Scripts get their source back if they were put together here.
static void MmTidy() {
    XNode* g = MF.root->child("group"); if (!g) return; for (const char* k : {"component_states", "component_bridge_states", "group_states"}) if (auto* c = g->child(k)) g->drop(c);
    if (auto* l = g->child("components")) for (auto& c : l->kids) if (auto* o = c->child("object")) if (o->raw("script")) { const std::string s = o->get("script"); std::string t; if (!s.empty() && IsFile(SourceFile(s)) && ReadAll(SourceFile(s), t)) o->set("script", t); }
}
// The board as the game wants it: libraries inside the scripts, and every element a second time.
static XPtr McForGame(XPtr r, std::string& why, bool plain) {   // plain: scripts stay as they are, for the board of a project
    r = r->copy(); XNode* g = r->child("group"); if (!g) return r; for (const char* k : {"component_states", "component_bridge_states", "group_states"}) if (auto* c = g->child(k)) g->drop(c);
    if (auto* l = g->child("components")) for (auto& c : l->kids) if (auto* o = c->child("object")) if (o->raw("script") && !plain) {
        const std::string s = o->get("script"); if (!mc::Needs(s) && !MM.shorten) { if (s.size() > 8192) why = Fmt("Script #%d has %d characters, the game takes 8192. Tick Shorten above the script.", o->integer("id"), (int)s.size()); continue; } auto b = mc::Build(s, LibFind, MM.shorten); if (!b.error.empty()) { why = Fmt("Script #%d: ", o->integer("id")) + b.error; return nullptr; } if (b.text.size() > 8192 && !MM.shorten) b = mc::Build(s, LibFind, true); if (b.text.size() > 8192) why = Fmt("Script #%d has %d characters with its libraries, the game takes 8192.", o->integer("id"), (int)b.text.size());
        if (b.text != s) { if (!PJ.on()) { upd::MakeFolders(Wide(FolderOf(SourceFile(b.text)))); upd::WriteAll(Wide(SourceFile(b.text)), s); } o->set("script", b.text); }
    }
    for (auto& p : {std::pair<const char*, const char*>{"components", "component_states"}, {"components_bridge", "component_bridge_states"}}) { XNode* to = g->need(p.second); to = g->child(p.second); int i = 0; if (auto* l = g->child(p.first)) for (auto& c : l->kids) if (auto* o = c->child("object")) { XPtr k = o->copy(); k->tag = Fmt("c%d", i++); to->kids.push_back(k); } } g->need("group_states"); return r;
}
static int MmNextId() { const int n = MF.root->integer("id_counter") + 1; MF.root->set("id_counter", std::to_string(n)); return n; }
static void MmSnap(float& x, float& y) { x = roundf(x * 4) / 4; y = roundf(y * 4) / 4; }
static int MmAdd(int type, float x, float y) {
    MmSnap(x, y); const int id = MmNextId(); XPtr c = MmMake("c", {}); if (type) c->set("type", std::to_string(type)); XNode* o = c->need("object"); o->set("id", std::to_string(id)); const auto& T = mc::Types()[type]; MmPlace(o, x, y);
    for (auto& s : T.sets) if (s.how == mc::NUM) { XNode* k = o->need(s.key); k->set("text", s.def); k->set("value", s.def); } else if (s.how == mc::COUNT) { const int n = atoi(s.def); if (!strcmp(s.key, "count")) { if (type == 40 || type == 41) o->set(s.key, "4"); else o->set(s.key, s.def); } else if (n != 1) o->set(s.key, std::to_string(n - 1)); } else if (s.how != mc::CODE) o->set(s.key, s.def);
    if (type == 20) { o->set("name", "value"); XNode* l = o->need("items"); for (int i = 0; i < 2; ++i) { XPtr k = MmMake("i", {{"l", i ? "two" : "one"}}); XNode* v = k->need("v"); v->set("text", i ? "2" : "1"); v->set("value", i ? "2" : "1"); l->kids.push_back(k); } }
    if (type == 56) o->set("script", "-- Runs 60 times a second\nfunction onTick()\n\tvalue = input.getNumber(1)\n\toutput.setNumber(1, value * 2)\nend\n\n-- Draws on the monitor\nfunction onDraw()\n\tw = screen.getWidth()\n\th = screen.getHeight()\n\tscreen.setColor(255, 255, 255)\n\tscreen.drawTextBox(0, 0, w, h, string.format(\"%.1f\", value or 0), 0, 0)\nend\n");
    MgList("components")->kids.push_back(c); return id;
}
static bool MmFree(int x, int z, int but) { if (auto* n = MF.root->child("nodes")) for (auto& k : n->kids) if (auto* q = k->child("node")) { auto* p = q->child("position"); if (k->integer("component_id") != but && (p ? p->integer("x") : 0) == x && (p ? p->integer("z") : 0) == z) return false; } return true; }
static int MmAddNode(mc::Kind kind, bool out, float x, float y) {
    int w = MF.root->integer("width", 1), l = MF.root->integer("length", 1), nx = -1, nz = 0; for (int z = 0; z < l && nx < 0; ++z) for (int i = 0; i < w && nx < 0; ++i) if (MmFree(i, z, -1)) { nx = i; nz = z; }
    if (nx < 0) { if (w >= 6 && l >= 6) Toast("The board is full. The new node lies on another one: move it, or make the board larger."); else { if (l <= w && l < 6) { nz = l; nx = 0; MF.root->set("length", std::to_string(++l)); } else { nx = w; nz = 0; MF.root->set("width", std::to_string(++w)); } Toast(Fmt("The board grew to %d x %d to make room.", w, l)); } nx = std::max(0, nx); }
    MmSnap(x, y); const int id = MmNextId(), nid = MF.root->integer("id_counter_node") + 1; MF.root->set("id_counter_node", std::to_string(nid)); static const int types[] = {0, 1, 5, 6, 7}; static const char* const names[] = {"On/Off", "Number", "Composite", "Video", "Audio"};
    XPtr n = MmMake("n", {{"id", std::to_string(nid)}, {"component_id", std::to_string(id)}}); XNode* q = n->need("node"); q->set("label", Fmt("%s %s", names[kind], out ? "out" : "in")); if (!out) q->set("mode", "1"); if (types[kind]) q->set("type", std::to_string(types[kind])); q->set("description", ""); XNode* p = q->need("position"); if (nx) p->set("x", std::to_string(nx)); if (nz) p->set("z", std::to_string(nz)); MF.root->need("nodes")->kids.push_back(n);
    XPtr c = MmMake("c", {}); const int type = kind * 2 + out; if (type) c->set("type", std::to_string(type)); XNode* o = c->need("object"); o->set("id", std::to_string(id)); MmPlace(o, x, y); MgList("components_bridge")->kids.push_back(c); return id;
}
static void MmCut(int target, const std::string& tag) { if (auto* o = MmObject(target)) if (auto* w = o->child(tag.c_str())) o->drop(w); }
static void MmWire(int target, const std::string& tag, int from, int out) { XNode* o = MmObject(target); if (!o) return; XNode* w = o->need(tag.c_str()); w->attr.clear(); w->set("component_id", std::to_string(from)); if (out) w->set("node_index", std::to_string(out)); }
static void MmDelete(const std::set<int>& ids) {
    XNode* g = MF.root->child("group"); if (!g || ids.empty()) return;
    for (const char* n : {"components", "components_bridge"}) if (auto* l = g->child(n)) { l->kids.erase(std::remove_if(l->kids.begin(), l->kids.end(), [&](const XPtr& c) { auto* o = c->child("object"); return o && ids.count(o->integer("id")); }), l->kids.end()); for (auto& c : l->kids) if (auto* o = c->child("object")) o->kids.erase(std::remove_if(o->kids.begin(), o->kids.end(), [&](const XPtr& k) { return k->tag.compare(0, 2, "in") == 0 && k->raw("component_id") && ids.count(k->integer("component_id")); }), o->kids.end()); }
    if (auto* l = MF.root->child("nodes")) l->kids.erase(std::remove_if(l->kids.begin(), l->kids.end(), [&](const XPtr& c) { return ids.count(c->integer("component_id")); }), l->kids.end());
}
static void MmCopy() { MM.clip.clear(); for (auto* l : {MgList("components")}) for (auto& c : l->kids) if (auto* o = c->child("object")) if (MM.sel.count(o->integer("id"))) MM.clip.push_back(c->copy()); if (MM.clip.empty()) Toast("Select elements first. Nodes of the board are not copied."); }
static void MmPaste(float dx, float dy) {
    if (MM.clip.empty()) return; McKeep(); std::map<int, int> id; for (auto& c : MM.clip) id[c->child("object")->integer("id")] = MmNextId(); MM.sel.clear();
    for (auto& c : MM.clip) { XPtr k = c->copy(); XNode* o = k->child("object"); o->set("id", std::to_string(id[o->integer("id")])); float x = 0, y = 0; if (auto* p = o->child("pos")) { x = p->num("x"); y = p->num("y"); } MmPlace(o, x + dx, y + dy); for (auto& w : o->kids) if (w->raw("component_id")) { auto f = id.find(w->integer("component_id")); if (f != id.end()) w->set("component_id", std::to_string(f->second)); else if (!MmObject(w->integer("component_id"))) w->erase("component_id"); } MgList("components")->kids.push_back(k); MM.sel.insert(o->integer("id")); }
    MmChanged();
}

// ---- running it
static void MmFeed(double seconds);
static void MmStart() {
    PjSync(); MM.error.clear(); MM.lines.clear(); XPtr r = MF.root->copy(); if (auto* g = r->child("group")) if (auto* l = g->child("components")) for (auto& c : l->kids) if (auto* o = c->child("object")) if (o->raw("script")) {
        const std::string s = o->get("script"); if (!mc::Needs(s)) continue; const int id = o->integer("id"); auto k = PJ.script.find(id); auto b = mc::BuildRun(s, PJ.on() && k != PJ.script.end() ? PjModule(k->second) : Fmt("Script #%d", id), LibFind); if (!b.error.empty()) MM.error = b.error; auto z = mc::Build(s, LibFind, MM.shorten); if (z.text.size() > 8192 && !MM.shorten) z = mc::Build(s, LibFind, true);
        o->set("built", std::to_string(z.text.size())); o->set("script", b.text); MM.lines[id] = b.from; }
    MM.sim.where = [](int id, int line) { auto f = MM.lines.find(id); if (f == MM.lines.end() || line < 1 || f->second.empty()) return Fmt("line %d", line); const auto& s = f->second[std::min(line, (int)f->second.size()) - 1]; return s.file.compare(0, 8, "Script #") == 0 ? Fmt("line %d", s.line) : s.file + Fmt(", line %d", s.line); };
    static struct Out : mc::Net { HttpAsker a; void send(int port, const std::string& url) override { a.send(port, url); } bool done(std::string& r) override { return a.done(r); } } out;   // to this PC only: the HTTP listeners here, or any other program
    static XPtr held; held = r; MM.sim.net = &out; const std::string e = MM.sim.load(r); if (!e.empty()) MM.error = e; MM.fresh = true; MM.drawnAt = -1; MM.left = 0; MM.logSeen = 0;
}
static int MmTouchEl() { if (MM.touchTo != -2) return MM.touchTo; for (auto& e : MM.sim.el) if (e.bridge && e.type == 4) return e.id; return -1; }
static void MmFeed(double seconds) {
    if (!MF.root) return; if (!MM.fresh) MmStart(); mc::Sim& s = MM.sim; const int touch = MmTouchEl(); const auto& q = kScreens[MM.size]; const int w = q[0] ? q[0] : MM.custom[0], h = q[0] ? q[1] : MM.custom[1]; if (MM.screen.w != w || MM.screen.h != h || MM.screen.px.empty()) { MM.screen.size(w, h); MM.drawnAt = -1; } s.canvas = &MM.screen;
    auto feed = [&] { for (int i = 0; i < (int)s.el.size(); ++i) { auto& e = s.el[i]; if (!e.bridge || e.type & 1) continue; mc::Sig v = MM.input[e.id]; if (e.id == touch) { v.ch[0] = (float)w; v.ch[1] = (float)h; for (int k = 0; k < 2; ++k) { v.set(k, MM.touch[k]); if (MM.touch[k]) { v.ch[2 + k * 2] = (float)MM.tx[k]; v.ch[3 + k * 2] = (float)MM.ty[k]; } } } s.now[i][0] = v; } };
    int n = 0; if (seconds < 0) n = 1; else if (MM.run) { MM.left += seconds * 60 * MM.speed; n = (int)MM.left; MM.left -= n; } n = std::min(n, 2000); LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
    for (int i = 0; i < n; ++i) { feed(); s.step(); QueryPerformanceCounter(&b); if (double(b.QuadPart - a.QuadPart) / f.QuadPart > .012) { MM.left = 0; break; } } if (!n) feed();
}
// A board that sends requests goes on while the HTTP page, or another one, is open.
static void MmBehind() { if (gPage != TAB_MAKE && MF.root && MM.fresh && MM.run && !MM.sim.ports.empty()) MmFeed(ImGui::GetIO().DeltaTime); }
static void MmPorts(std::vector<HttpPort>& out) { if (MF.root) for (auto& e : MM.sim.el) if (!e.bridge && e.type == 56) PortsIn(e.x->get("script"), HTTP_CLIENT, MF.name, out); }
static void MmShow(int k) {   // draws the picture and hands it to the graphics card, enlarged so that the pixels stay sharp
    if (MM.drawnAt != MM.sim.tick) { MM.screen.start(); MM.sim.draw(k, 0); MM.drawnAt = MM.sim.tick; } auto& t = MM.shown; const int w = MM.screen.w, h = MM.screen.h, by = w > 200 ? 3 : w > 100 ? 5 : 8;
    if (t.w != w * by || t.h != h * by) { if (t.view) t.view->Release(); if (t.tex) t.tex->Release(); t = {}; D3D11_TEXTURE2D_DESC d{}; d.Width = w * by; d.Height = h * by; d.MipLevels = d.ArraySize = 1; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DYNAMIC; d.BindFlags = D3D11_BIND_SHADER_RESOURCE; d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE; if (FAILED(gDev->CreateTexture2D(&d, nullptr, &t.tex)) || FAILED(gDev->CreateShaderResourceView(t.tex, nullptr, &t.view))) return; t.w = w * by; t.h = h * by; }
    D3D11_MAPPED_SUBRESOURCE m; if (FAILED(gCtx->Map(t.tex, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return; for (int y = 0; y < t.h; ++y) { uint32_t* o = (uint32_t*)((u8*)m.pData + (size_t)y * m.RowPitch); const uint32_t* s = &MM.screen.px[(size_t)(y / by) * w]; for (int x = 0; x < w; ++x) for (int q = 0; q < by; ++q) *o++ = s[x]; } gCtx->Unmap(t.tex, 0);
}
static int MmGround(double x, double z) { if (!gWorld || !gWorld->tiles) return 0; const WTile* t = TileAt(*gWorld, x, z); return !t || t->name.compare(0, 6, "seabed") == 0 ? 0 : t->name.find("arctic") != std::string::npos ? 5 : 2; }
static ImVec4 MmColor(mc::Kind k) { static const int q[] = {K_BOOL, K_NUMBER, K_COMPOSITE, K_VIDEO, K_AUDIO, K_UNKNOWN}; return KindColor(q[k]); }

// ---- values
static void MmValue(const mc::Sig& s, mc::Kind k) { if (k == mc::BOOL) ImGui::TextColored(s.on ? cGood : cDim, "%s", s.on ? "ON" : "off"); else if (k == mc::NUMBER) ImGui::TextColored(BadF(s.num) ? cBad : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%.6g", s.num); else if (k == mc::COMPOSITE) { int n = 0, b = 0; for (float f : s.ch) n += f != 0; for (int i = 0; i < 32; ++i) b += s.bit(i); ImGui::TextColored(cDim, "%d numbers, %d on", n, b); } else ImGui::TextColored(cDim, k == mc::VIDEO ? "picture" : k == mc::AUDIO ? "sound" : ""); }
static void MmChannels(const mc::Sig& s, bool all) { const float fs = ImGui::GetFontSize(); if (!ImGui::BeginTable("ch", 4, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingFixedFit)) return; ImGui::TableSetupColumn("a", 0, fs * 1.6f); ImGui::TableSetupColumn("b", ImGuiTableColumnFlags_WidthStretch); ImGui::TableSetupColumn("c", 0, fs * 1.6f); ImGui::TableSetupColumn("d", ImGuiTableColumnFlags_WidthStretch); for (int i = 0; i < 32; ++i) { if (!all && s.ch[i] == 0 && !s.bit(i)) continue; ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%d", i + 1); ImGui::TableNextColumn(); ImGui::Text("%.6g", s.ch[i]); ImGui::SameLine(); ImGui::TextColored(s.bit(i) ? cGood : cDim, s.bit(i) ? "ON" : "off"); } ImGui::EndTable(); }
static void MmInputs() {
    const float fs = ImGui::GetFontSize(); int n = 0; ImGui::SeparatorText("Inputs"); Tip("What the board gets from the vehicle. Set it here.");
    for (int i = 0; i < (int)MM.sim.el.size(); ++i) { auto& e = MM.sim.el[i]; if (!e.bridge || e.type & 1) continue; ++n; ImGui::PushID(e.id); mc::Sig& v = MM.input[e.id]; const mc::Kind k = mc::BridgeKind(e.type); ImGui::AlignTextToFramePadding(); ImGui::TextColored(MmColor(k), "%s", e.label.empty() ? "(no label)" : e.label.c_str()); ImGui::SameLine(fs * 8);
        if (k == mc::BOOL) { ImGui::Checkbox("##b", &v.on); Tip("On or off."); ImGui::SameLine(); static int held = 0; ImGui::Button("Hold"); Tip("On for as long as you press."); if (ImGui::IsItemActive()) { v.on = true; held = e.id; } else if (held == e.id) { held = 0; v.on = false; } }
        else if (k == mc::NUMBER) { ImGui::SetNextItemWidth(-1); ImGui::DragFloat("##n", &v.num, std::max(.01f, fabsf(v.num) * .01f), 0, 0, "%.6g"); Tip("Drag, or double-click to type."); }
        else if (k == mc::COMPOSITE) { const bool t = MmTouchEl() == e.id; if (ImGui::TreeNodeEx("c", ImGuiTreeNodeFlags_SpanAvailWidth, "%s", t ? "touch of the monitor, and:" : "channels")) { for (int c = 0; c < 32; ++c) { ImGui::PushID(c); bool on = v.bit(c); if (ImGui::Checkbox("##b", &on)) v.set(c, on); ImGui::SameLine(); ImGui::SetNextItemWidth(fs * 7); ImGui::DragFloat("##n", &v.ch[c], std::max(.01f, fabsf(v.ch[c]) * .01f), 0, 0, "%.6g"); ImGui::SameLine(); ImGui::TextColored(cDim, "%d", c + 1); ImGui::PopID(); } ImGui::TreePop(); } }
        else ImGui::TextColored(cDim, "not simulated"); ImGui::PopID(); }
    if (!n) ImGui::TextColored(cDim, "None. Add one under Board nodes on the left."); n = 0; ImGui::SeparatorText("Outputs"); Tip("What the board gives to the vehicle.");
    for (int i = 0; i < (int)MM.sim.el.size(); ++i) { auto& e = MM.sim.el[i]; if (!e.bridge || !(e.type & 1)) continue; ++n; ImGui::PushID(e.id); const mc::Kind k = mc::BridgeKind(e.type); ImGui::TextColored(MmColor(k), "%s", e.label.empty() ? "(no label)" : e.label.c_str()); ImGui::SameLine(fs * 8); if (k == mc::COMPOSITE) { if (ImGui::TreeNodeEx("c", ImGuiTreeNodeFlags_SpanAvailWidth, "channels")) { MmChannels(MM.sim.now[i][0], false); ImGui::TreePop(); } } else MmValue(MM.sim.now[i][0], k); ImGui::PopID(); }
    if (!n) ImGui::TextColored(cDim, "None.");
}
static void MmScreen() {
    const float fs = ImGui::GetFontSize(); std::vector<int> v; for (int i = 0; i < (int)MM.sim.el.size(); ++i) if (MM.sim.el[i].bridge && MM.sim.el[i].type == 7) v.push_back(i);
    ImGui::SetNextItemWidth(fs * 8); ImGui::Combo("##size", &MM.size, kScreenNames, 8); Tip("The monitor on the video output: blocks and pixels."); if (MM.size == 7) { ImGui::SameLine(); ImGui::SetNextItemWidth(fs * 6); if (ImGui::InputInt2("##own", MM.custom)) for (int& q : MM.custom) q = std::max(8, std::min(512, q)); }
    if (v.size() > 1) { ImGui::SameLine(); ImGui::SetNextItemWidth(fs * 7); MM.video = std::min(MM.video, (int)v.size() - 1); if (ImGui::BeginCombo("##vid", MM.sim.el[v[MM.video]].label.c_str())) { for (int i = 0; i < (int)v.size(); ++i) if (ImGui::Selectable(Fmt("%s##%d", MM.sim.el[v[i]].label.c_str(), i).c_str(), i == MM.video)) { MM.video = i; MM.drawnAt = -1; } ImGui::EndCombo(); } } else MM.video = 0;
    ImGui::SameLine(); ImGui::SetNextItemWidth(-1); { std::string now = "Touch: "; for (auto& e : MM.sim.el) if (e.bridge && e.id == MmTouchEl()) now += e.label; if (MmTouchEl() < 0) now += "nowhere"; if (ImGui::BeginCombo("##t", now.c_str())) { if (ImGui::Selectable("First composite input", MM.touchTo == -2)) MM.touchTo = -2; for (auto& e : MM.sim.el) if (e.bridge && e.type == 4 && ImGui::Selectable(Fmt("%s##%d", e.label.c_str(), e.id).c_str(), MM.touchTo == e.id)) MM.touchTo = e.id; if (ImGui::Selectable("Nowhere", MM.touchTo == -1)) MM.touchTo = -1; ImGui::EndCombo(); } Tip("The input the monitor's composite is wired to: size on numbers 1 and 2, first touch on 3 and 4 and on/off 1, second touch on 5 and 6 and on/off 2."); }
    const ImVec2 room = ImGui::GetContentRegionAvail(); const float k = std::max(.5f, std::min(room.x / MM.screen.w, (room.y - 4) / MM.screen.h)); const ImVec2 sz(MM.screen.w * k, MM.screen.h * k), p0 = ImGui::GetCursorScreenPos(), p(p0.x + (room.x - sz.x) / 2, p0.y); ImGui::SetCursorScreenPos(p); ImGui::InvisibleButton("mon", ImVec2(std::max(1.f, sz.x), std::max(1.f, sz.y)), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight); const bool hov = ImGui::IsItemHovered(); auto* dl = ImGui::GetWindowDrawList(); const ImVec2 q(p.x + sz.x, p.y + sz.y);
    dl->AddRectFilled(p, q, IM_COL32(0, 0, 0, 255)); if (v.empty()) { const char* t = "No video output on this board"; const ImVec2 z = ImGui::CalcTextSize(t); dl->AddText(ImVec2((p.x + q.x - z.x) / 2, (p.y + q.y - z.y) / 2), ImGui::GetColorU32(cDim), t); } else { MmShow(v[MM.video]); if (MM.shown.view) dl->AddImage((ImTextureID)(intptr_t)MM.shown.view, p, q); } dl->AddRect(ImVec2(p.x - 1, p.y - 1), ImVec2(q.x + 1, q.y + 1), IM_COL32(90, 98, 110, 255));
    const ImVec2 m = ImGui::GetIO().MousePos; const int x = std::max(0, std::min(MM.screen.w - 1, int((m.x - p.x) / k))), y = std::max(0, std::min(MM.screen.h - 1, int((m.y - p.y) / k))); for (int b = 0; b < 2; ++b) { if (hov && ImGui::IsMouseClicked(b)) MM.touch[b] = true; if (!ImGui::IsMouseDown(b)) MM.touch[b] = false; if (MM.touch[b]) { MM.tx[b] = x; MM.ty[b] = y; } }
    if (hov) dl->AddText(ImVec2(p.x + 4, q.y - fs - 3), IM_COL32(255, 255, 255, 170), Fmt("%d, %d%s%s", x, y, MM.touch[0] ? "  touch 1" : "", MM.touch[1] ? "  touch 2" : "").c_str());
}
#include "mccodeui.h"
#include "mccanvas.h"
