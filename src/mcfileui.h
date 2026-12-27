// A microcontroller from a file or from a block of an opened vehicle: its elements as a picture, their settings, and Lua
// scripts to edit. Included by main.cpp.
#pragma once

static struct McFileUi {
    XPtr root; std::string path, head, name; bool dirty = false, inBlock = false; u64 block = 0;   // block: of the vehicle on the Block map it belongs to
    std::vector<XPtr> undo, redo; int sel = -1; bool selBridge = false; ImVec2 pan{0, 0}; float zoom = 0; std::string find; bool plain = true;
} MF;

static void McSetRoot(XPtr r, const std::string& name) { MF.root = r; MF.name = name; MF.dirty = false; MF.undo.clear(); MF.redo.clear(); MF.sel = -1; MF.zoom = 0; }
static void McOpenFile(const std::string& path) {
    std::string s, e, h; if (!ReadAll(path, s)) { Toast("The file can't be read"); return; }
    XPtr r = XParser::parse(s, &e, &h); if (!r) { Toast(FileName(path) + ": " + e); return; } if (r->tag != "microprocessor") { Toast(FileName(path) + " is not a microcontroller"); return; }
    McSetRoot(r, r->get("name", BareName(path).c_str())); MF.path = path; MF.head = h; MF.inBlock = false; MF.block = 0; S.gotoTab = TAB_FILES;
}
void McOpenFromBlock(u64 a) {
    int b, i; if (!BU.f.find(a, b, i)) return; XNode* o = VFile::o(BU.f.now.bodies[b][i]); XNode* m = o ? o->child("microprocessor_definition") : nullptr; if (!m) return;
    McSetRoot(m->copy(), m->get("name")); MF.path.clear(); MF.inBlock = true; MF.block = a; S.gotoTab = TAB_FILES;
}
static void McKeep() { MF.undo.push_back(MF.root->copy()); if (MF.undo.size() > 60) MF.undo.erase(MF.undo.begin()); MF.redo.clear(); MF.dirty = true; }
static bool McSave(bool as) {
    if (MF.inBlock && !as) {   // back into the vehicle
        int b, i; if (!BU.f.find(MF.block, b, i)) { Toast("The block it came from is gone. Use Save as."); return false; }
        BU.f.keep("microcontroller"); XPtr c = BU.f.now.bodies[b][i]->copy(); XNode* o = VFile::o(c); for (auto& k : o->kids) if (k->tag == "microprocessor_definition") { k = MF.root->copy(); break; } BuPut(b, i, c, MF.block); MF.block = (u64)c.get(); MF.dirty = false; Toast("Put into " + BU.f.name + ". Save the vehicle to keep it."); return true;
    }
    std::string p = MF.path; if (as || p.empty()) p = AskFile(true, L"Stormworks microcontroller\0*.xml\0", gPlaces.data + "\\microprocessors", SafeName(MF.name) + ".xml", L"xml"); if (p.empty()) return false;
    XPtr r = MF.root; if (r->tag != "microprocessor") { r = r->copy(); r->tag = "microprocessor"; }
    const std::string copy = BackUp(p), e = WriteAll(p, (MF.head.empty() ? "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n" : MF.head + "\n") + r->str(0)); if (!e.empty()) { Toast(e); return false; }
    if (!MF.inBlock) { MF.path = p; MF.dirty = false; } Toast("Saved " + FileName(p) + (copy.empty() ? "" : ". The old one is " + copy)); return true;
}
static int BridgeKind(int t) { static const int k[] = {K_BOOL, K_NUMBER, K_COMPOSITE, K_VIDEO, K_AUDIO}; return t >= 0 && t < 10 ? k[t / 2] : K_UNKNOWN; }
static int OutKind(const McFile::Elem& e, int node) { if (e.bridge) return BridgeKind(e.type); if (e.type < 0 || e.type >= 60) return K_UNKNOWN; if (e.type == 56 && node == 1) return K_VIDEO; if (e.type == 9 && node == 1) return K_BOOL; return kMcKinds[e.type].out; }
static std::string McBrief(const McFile::Elem& e) {
    if (e.bridge) return e.label; const XNode* o = e.object; for (const char* k : {"n", "name", "e", "f"}) if (auto* v = o->raw(k)) if (!v->empty()) return XNode::unescape(*v);
    if (o->raw("script")) return Fmt("%d characters", (int)o->get("script").size()); if (auto* v = o->child("n")) return v->get("text"); if (auto* v = o->child("v")) return v->get("text"); if (o->raw("i")) return "channel " + std::to_string(o->integer("i") + 1); return "";
}

static void McFilePanel(std::vector<McFile::Elem>& l, McFile::Elem& e) {
    const float fs = ImGui::GetFontSize(); static std::string hold, holdKey; const std::string me = Fmt("%d%d", e.id, e.bridge);
    ImGui::PushFont(gHead); ImGui::TextWrapped("%s", McFile::kind(e).c_str()); ImGui::PopFont(); ImGui::TextColored(cDim, "#%d%s%s", e.id, e.label.empty() ? "" : ", ", e.label.c_str());
    auto edit = [&](const std::string& id, const std::string& now, float width) { const bool mine = holdKey == me + id; std::string shown = mine ? hold : now; ImGui::SetNextItemWidth(width); const bool enter = InputStr(("##" + id).c_str(), shown, ImGuiInputTextFlags_EnterReturnsTrue); if (ImGui::IsItemActive()) { holdKey = me + id; hold = shown; } const bool done = enter || ImGui::IsItemDeactivatedAfterEdit(); if (done) hold = shown; if (done || (mine && !ImGui::IsItemActive())) holdKey.clear(); return done && shown != now; };
    static const std::map<std::string, const char*> names = {{"n", "Label"}, {"name", "Name"}, {"on", "Text when on"}, {"off", "Text when off"}, {"v", "Value"}, {"i", "Channel (from 0)"}, {"count", "Channels"}, {"offset", "First channel (from 0)"}, {"e", "Formula"}, {"min", "Lowest"}, {"max", "Highest"}, {"int", "Step"}, {"kp", "P"}, {"ki", "I"}, {"kd", "D"}, {"r", "Reset value"}, {"m", "Mode"}, {"u", "Unit"}};
    auto title = [&](const std::string& k) { auto i = names.find(k); return i == names.end() ? k : std::string(i->second); };
    const float left = fs * 8;
    if (e.bridge) { ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Label"); ImGui::SameLine(left); if (edit("label", e.label, -1)) { const std::string t = hold; const int id = e.id; McKeep(); if (auto* n = MF.root->child("nodes")) for (auto& k : n->kids) if (k->integer("component_id") == id) if (auto* q = k->child("node")) q->set("label", t); return; } }
    for (auto& a : e.object->attr) {
        const std::string k = a.first; if (k == "id" || k == "script") continue; ImGui::PushID(k.c_str()); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(title(k).c_str()); Tip("%s", k.c_str()); ImGui::SameLine(left); const std::string now = XNode::unescape(a.second);
        if (now == "true" || now == "false") { bool on = now == "true"; if (ImGui::Checkbox("##b", &on)) { ImGui::PopID(); McKeep(); McFile::set(e, k, on ? "true" : "false"); return; } } else if (edit(k, now, -1)) { ImGui::PopID(); McKeep(); McFile::set(e, k, hold); return; } ImGui::PopID();
    }
    for (auto& c : e.object->kids) if (c->raw("text")) {
        const std::string k = c->tag; ImGui::PushID(k.c_str()); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(title(k).c_str()); Tip("%s", k.c_str()); ImGui::SameLine(left); const bool done = edit("t" + k, c->get("text"), -1); ImGui::PopID();
        if (done) { const std::string t = hold; char* z; const float f = strtof(t.c_str(), &z); McKeep(); for (XNode* o : {e.object, e.twin}) if (o) { XNode* q = o->need(k.c_str()); q->set("text", t); if (z != t.c_str() && f != 0) q->set("value", Fmt("%.6g", f)); else q->erase("value"); } return; }
    }
    auto named = [&](int id) { for (auto& q : l) if (q.id == id) return McFile::kind(q) + (McBrief(q).empty() ? "" : " \"" + McBrief(q).substr(0, 24) + "\""); return std::string("nothing"); };
    if (!e.from.empty()) { ImGui::Spacing(); ImGui::TextColored(cDim, "Wired from"); int n = 0; for (auto& f : e.from) { ImGui::PushID(n++); if (Link(Fmt("#%d ", f.first) + named(f.first), 0)) for (auto& q : l) if (q.id == f.first) { MF.sel = q.id; MF.selBridge = q.bridge; } ImGui::PopID(); } }
    int to = 0; for (auto& q : l) for (auto& f : q.from) if (f.first == e.id) { if (!to++) { ImGui::Spacing(); ImGui::TextColored(cDim, "Goes to"); } ImGui::PushID(1000 + to); if (Link(Fmt("#%d ", q.id) + named(q.id), 0)) { MF.sel = q.id; MF.selBridge = q.bridge; } ImGui::PopID(); }
    if (e.object->raw("script") || (!e.bridge && e.type == 56)) {
        static std::string code; static std::string of; static std::string saved; const std::string now = e.object->get("script"); if (of != me + MF.path || saved != now) { of = me + MF.path; saved = now; code = now; }
        ImGui::SeparatorText("Lua"); const int n = (int)code.size(); ImGui::TextColored(n > 8192 ? cBad : n > 7800 ? cWarn : cDim, "%d / 8192 characters", n); ImGui::SameLine(); ImGui::Checkbox("Edit", &MF.plain); ImGui::SameLine(); if (ImGui::Button("Copy")) ImGui::SetClipboardText(code.c_str());
        ImGui::SameLine(); ImGui::BeginDisabled(code == now || n > 8192); const bool put = ImGui::Button("Use it"); ImGui::EndDisabled(); Tip("Puts the changed script into the microcontroller.");
        if (gMono) ImGui::PushFont(gMono); if (MF.plain) InputBox("##lua", code, ImVec2(-1, std::max(fs * 14, ImGui::GetContentRegionAvail().y))); else { ImGui::BeginChild("lv", ImVec2(0, std::max(fs * 14, ImGui::GetContentRegionAvail().y)), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar); LuaView(code); ImGui::EndChild(); } if (gMono) ImGui::PopFont();
        if (put) { McKeep(); McFile::set(e, "script", code); }
    }
}
static void McFileView() {
    const float fs = ImGui::GetFontSize(); auto l = McFile::elements(MF.root.get()); auto& io = ImGui::GetIO();
    ImGui::AlignTextToFramePadding(); ImGui::TextColored(cAccent, "%s%s", MF.name.c_str(), MF.dirty ? " *" : ""); Tip("%s", MF.inBlock ? "in a vehicle" : MF.path.c_str()); ImGui::SameLine(0, fs);
    ImGui::BeginDisabled(!MF.dirty); if (ImGui::Button(MF.inBlock ? "Put into the vehicle" : "Save")) McSave(false); ImGui::EndDisabled(); ImGui::SameLine(); if (ImGui::Button("Save as...")) McSave(true);
    ImGui::SameLine(0, fs); auto step = [&](std::vector<XPtr>& a, std::vector<XPtr>& b) { b.push_back(MF.root); MF.root = a.back(); a.pop_back(); MF.dirty = true; };
    ImGui::BeginDisabled(MF.undo.empty()); if (ImGui::Button("Undo")) { step(MF.undo, MF.redo); ImGui::EndDisabled(); return; } ImGui::EndDisabled(); ImGui::SameLine(); ImGui::BeginDisabled(MF.redo.empty()); if (ImGui::Button("Redo")) { step(MF.redo, MF.undo); ImGui::EndDisabled(); return; } ImGui::EndDisabled();
    ImGui::SameLine(0, fs); ImGui::SetNextItemWidth(fs * 12); InputStr("##mf", MF.find, 0, "Find an element"); ImGui::SameLine(); if (ImGui::Button("Close##mc")) { MF.root.reset(); return; }
    ImGui::SameLine(0, fs); ImGui::TextColored(cDim, "%dx%d, %d elements", MF.root->integer("width", 1), MF.root->integer("length", 1), (int)l.size()); if (int bad = McFile::problemsOf(l)) { ImGui::SameLine(); ImGui::TextColored(cWarn, "%d wires from nowhere", bad); }
    const float right = fs * 26; const ImVec2 p0 = ImGui::GetCursorScreenPos(), room = ImGui::GetContentRegionAvail(), sz(std::max(fs * 10, room.x - right - 8), room.y);
    ImGui::InvisibleButton("mcv", sz, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle); const bool hov = ImGui::IsItemHovered();
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; for (auto& e : l) { x0 = std::min(x0, e.x); x1 = std::max(x1, e.x); y0 = std::min(y0, e.y); y1 = std::max(y1, e.y); }
    if (MF.zoom <= 0 && !l.empty()) { MF.zoom = std::min({sz.x / (x1 - x0 + 3), sz.y / (y1 - y0 + 3), fs * 7}); MF.pan = ImVec2((x0 + x1) / 2, (y0 + y1) / 2); }
    if (hov && io.MouseWheel) MF.zoom = std::max(4.f, std::min(fs * 16, MF.zoom * powf(1.15f, io.MouseWheel)));
    if (ImGui::IsItemActive() && (ImGui::IsMouseDragging(ImGuiMouseButton_Left, 4) || ImGui::IsMouseDragging(ImGuiMouseButton_Right, 0) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0))) { MF.pan.x -= io.MouseDelta.x / MF.zoom; MF.pan.y += io.MouseDelta.y / MF.zoom; }
    auto* dl = ImGui::GetWindowDrawList(); const ImVec2 p1(p0.x + sz.x, p0.y + sz.y); dl->AddRectFilled(p0, p1, IM_COL32(14, 17, 22, 255), 5); dl->PushClipRect(p0, p1, true);
    auto at = [&](float x, float y) { return ImVec2(p0.x + sz.x / 2 + (x - MF.pan.x) * MF.zoom, p0.y + sz.y / 2 - (y - MF.pan.y) * MF.zoom); };
    std::map<int, McFile::Elem*> by; for (auto& e : l) by[e.id] = &e; const float w = MF.zoom * .42f; auto high = [&](const McFile::Elem& e) { return MF.zoom * std::max(.2f, .11f * std::max<int>(2, (int)e.from.size())); };
    for (auto& e : l) for (size_t k = 0; k < e.from.size(); ++k) { auto f = by.find(e.from[k].first); if (f == by.end()) continue; const ImVec2 a0 = at(f->second->x, f->second->y), b0 = at(e.x, e.y), a(a0.x + w, a0.y + e.from[k].second * MF.zoom * .1f), b(b0.x - w, b0.y - high(e) + (k + .5f) * 2 * high(e) / e.from.size()); const bool hot = MF.sel == e.id || MF.sel == f->second->id; ImVec4 c = KindColor(OutKind(*f->second, e.from[k].second)); c.w = hot ? 1 : MF.sel >= 0 ? .3f : .75f; const float r = std::max(20.f, fabsf(b.x - a.x) * .45f); dl->AddBezierCubic(a, ImVec2(a.x + r, a.y), ImVec2(b.x - r, b.y), b, ImGui::ColorConvertFloat4ToU32(c), hot ? 2.4f : 1.4f); }
    McFile::Elem* over = nullptr;
    for (auto& e : l) {
        const ImVec2 c = at(e.x, e.y); const float h = high(e); const ImVec2 a(c.x - w, c.y - h), b(c.x + w, c.y + h); if (b.x < p0.x || a.x > p1.x || b.y < p0.y || a.y > p1.y) continue;
        const bool sel = e.id == MF.sel, found = MF.find.empty() || Match(McFile::kind(e) + " " + McBrief(e) + Fmt(" #%d", e.id), MF.find.c_str()); if (hov && io.MousePos.x >= a.x && io.MousePos.x <= b.x && io.MousePos.y >= a.y && io.MousePos.y <= b.y) over = &e;
        ImVec4 k = KindColor(OutKind(e, 0)); const float dim = found ? 1.f : .25f; dl->AddRectFilled(a, b, e.bridge ? ImGui::ColorConvertFloat4ToU32(ImVec4(k.x * .35f, k.y * .35f, k.z * .35f, dim)) : IM_COL32(36, 41, 49, (int)(255 * dim)), 4); dl->AddRect(a, b, sel ? IM_COL32(255, 205, 70, 255) : ImGui::ColorConvertFloat4ToU32(ImVec4(k.x, k.y, k.z, .8f * dim)), 4, 0, sel ? 2.5f : 1);
        if (MF.zoom > fs * 2.2f) { const float ts = std::min(fs, MF.zoom * .16f); dl->PushClipRect(a, b, true); dl->AddText(ImGui::GetFont(), ts, ImVec2(a.x + 4, a.y + 2), ImGui::GetColorU32(ImVec4(.9f, .92f, .94f, dim)), McFile::kind(e).c_str()); const std::string t = McBrief(e); if (!t.empty()) dl->AddText(ImGui::GetFont(), ts, ImVec2(a.x + 4, a.y + 3 + ts), ImGui::GetColorU32(ImVec4(.6f, .65f, .7f, dim)), t.c_str()); dl->PopClipRect(); }
    }
    if (over) ImGui::SetTooltip("#%d %s\n%s", over->id, McFile::kind(*over).c_str(), McBrief(*over).c_str());
    if (hov && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && io.MouseDragMaxDistanceSqr[0] < 20) MF.sel = over ? over->id : -1;
    dl->PopClipRect(); ImGui::SameLine(0, 8); ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.075f, 0.084f, 0.098f, 1)); ImGui::BeginChild("mcp", ImVec2(0, room.y), ImGuiChildFlags_Borders); ImGui::PopStyleColor();
    McFile::Elem* sel = nullptr; for (auto& e : l) if (e.id == MF.sel) sel = &e;
    if (sel) McFilePanel(l, *sel);
    else {
        static std::string hold, key; auto field = [&](const char* k, const char* title) { ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(title); ImGui::SameLine(fs * 6); std::string now = MF.root->get(k), t = key == k ? hold : now; ImGui::SetNextItemWidth(-1); ImGui::PushID(k); InputStr("##f", t); if (ImGui::IsItemActive()) { key = k; hold = t; } if (ImGui::IsItemDeactivatedAfterEdit() && t != now) { McKeep(); MF.root->set(k, t); if (!strcmp(k, "name")) MF.name = t; } if (!ImGui::IsItemActive() && key == k) key.clear(); ImGui::PopID(); };
        field("name", "Name"); field("description", "Description"); ImGui::Spacing(); ImGui::TextColored(cDim, "Click an element to change it."); ImGui::Spacing(); int k = 0;
        for (auto& e : l) if (e.object->raw("script")) { ImGui::PushID(k++); if (Link(Fmt("Lua script #%d, %d characters", e.id, (int)e.object->get("script").size()), 0)) MF.sel = e.id; ImGui::PopID(); }
    }
    ImGui::EndChild();
}
