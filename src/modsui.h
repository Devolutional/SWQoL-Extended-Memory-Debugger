// The Component mods page: every block of the game and of the mods, its definition, scripts, models and sounds, and saving
// a changed one as a mod of your own. Included by main.cpp.
#pragma once

static struct ModUi {
    int mod = -2; std::string find, findBlock, findAttr; bool all = false;               // mod: -1 the game's own blocks
    bool open = false, dirty = false, isBin = false; std::string path, key, newKey, from; int fromMod = -1; Pack pack; XPtr xml; std::string head, text, textError; bool textFresh = false;
    std::string script; int scriptFile = -1; int tab = -1; std::string name = "My blocks", author; std::map<std::string, std::string> usual; std::shared_ptr<const BlockIndex> usualOf;
    std::shared_ptr<Vehicle> pic; Map3D view; BlockArt art; Orbit cam; int picVersion = 0, picShown = -1; std::string picError;
} MO;

static void ModChanged() { MO.dirty = true; MO.pack.xml = (MO.head.empty() ? "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n" : MO.head + "\n") + MO.xml->str(0); MO.textFresh = false; ++MO.picVersion; }
static bool ModLoad(const std::string& path, const std::string& key, bool bin, int mod, const std::string& from) {
    std::string s, e; if (!ReadAll(path, s)) { Toast("The file can't be read"); return false; }
    Pack p; if (bin) { e = Pack::read(s, BareName(path), p); if (!e.empty()) { Toast(FileName(path) + ": " + e); return false; } } else { p.xml = s; p.key = key; }
    std::string h; XPtr x = XParser::parse(p.xml, &e, &h); if (!x) { Toast(FileName(path) + ": " + e); return false; } if (x->tag != "definition") { Toast(FileName(path) + " is not a block definition"); return false; }
    MO.open = true; MO.dirty = false; MO.isBin = bin; MO.path = path; MO.key = MO.newKey = bin ? p.key : key; if (bin && p.old) MO.newKey = p.key; MO.pack = std::move(p); MO.xml = x; MO.head = h; MO.textFresh = false; MO.scriptFile = -1; MO.fromMod = mod; MO.from = from; ++MO.picVersion; MO.cam = Orbit(); return true;
}
void ModOpenPath(const std::string& p) {
    S.gotoTab = TAB_MODS; auto ix = gLib.index(); std::string f = IsFolder(p) ? p : FolderOf(p); const std::string low = Lower(p);
    if (ix) { for (auto& d : ix->defs) if (Lower(d.path) == low) { MO.mod = d.mod; ModLoad(d.path, d.key, d.bin, d.mod, ix->from(d)); return; } if (IsFolder(p) || EndsWith(p, "mod.xml")) for (int m = 0; m < (int)ix->mods.size(); ++m) if (Lower(ix->mods[m].folder) == Lower(f)) { MO.mod = m; MO.open = false; return; } }
    if (EndsWith(p, ".bin") || EndsWith(p, ".xml")) { if (!EndsWith(p, "mod.xml")) ModLoad(p, BareName(p), EndsWith(p, ".bin"), -1, "a file"); else Toast("Only mods in your workshop and data\\mods folders are listed. Open one of its .bin files instead."); }
}
// Writes the block. own: into a mod of your own, else over the file it came from.
static void ModSave(bool own) {
    auto ix = gLib.index(); Pack p = MO.pack; std::string to = MO.path, key; if (MO.newKey == MO.key) key = MO.key; else for (char c : MO.newKey) if (isalnum((u8)c) || c == '_' || c == '-') key += c; if (key.empty()) { Toast("The block needs a key"); return; }
    if (own) {
        const std::string dir = gPlaces.data + "\\mods\\" + SafeName(MO.name); for (const std::string& d : {gPlaces.data + "\\mods", dir, dir + "\\data", dir + "\\data\\components"}) CreateDirectoryW(Wide(d).c_str(), nullptr);
        if (!IsFile(dir + "\\mod.xml")) { XNode m; m.tag = "mod"; m.set("name", MO.name); m.set("author", MO.author); m.set("desc", "Made with SWQoL + Memory Live Editor"); const std::string e = WriteAll(dir + "\\mod.xml", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n" + m.str(0)); if (!e.empty()) { Toast(e); return; } }
        if (!MO.isBin) {   // a definition with loose files becomes one .bin
            p.files.clear(); std::set<std::string> have; for (auto& a : MO.xml->attr) { const std::string v = XNode::unescape(a.second); if (!(EndsWith(v, ".mesh") || EndsWith(v, ".lua") || EndsWith(v, ".ogg")) || !have.insert(v).second) continue; if (MO.fromMod >= 0 && ix && MO.fromMod < (int)ix->spots.size() && ix->spots[MO.fromMod].count(Lower(v))) p.files.push_back({v, gLib.bytes(MO.key, v)}); }
        }
        p.old = false; p.tail.clear(); p.key = key; to = dir + "\\data\\components\\" + key + ".bin";
    } else if (MO.isBin) { if (p.old) { p.old = false; p.tail.clear(); } p.key = key; }   // the key of an old file is a checksum of it, so a changed one has to carry its key
    const std::string data = own || MO.isBin ? p.write() : p.xml; const std::string copy = BackUp(to), e = WriteAll(to, data); if (!e.empty()) { Toast(e); return; }
    MO.dirty = false; Toast("Saved " + to + (copy.empty() ? "" : ". The old one is " + copy)); if (own) { MO.path = to; MO.isBin = true; MO.pack = p; MO.key = key; } gLib.open(gPlaces, true);
}
static void ModPicture() {
    const float fs = ImGui::GetFontSize(); const ImVec2 p0 = ImGui::GetCursorScreenPos(), sz = ImGui::GetContentRegionAvail(); if (sz.x < 60 || sz.y < 60) return; static Proc none; auto& io = ImGui::GetIO();
    if (MO.picShown != MO.picVersion) {
        MO.picShown = MO.picVersion; MO.art.lib = &gLib; MO.art.clear(); auto sh = Library::parse(MO.pack.xml, MO.key); if (!sh) return; auto d = std::make_shared<Def>(); d->addr = (u64)d.get(); d->key = MO.key; d->name = sh->name; d->type = sh->type; d->shape = sh; for (auto& c : sh->cells) d->voxels.push_back(c.at); if (d->voxels.empty()) d->voxels.push_back({0, 0, 0});
        auto v = std::make_shared<Vehicle>(); v->addr = 1 + MO.picVersion; Body b; b.comps = 1; v->bodies.push_back(b); Comp c; c.addr = 0x100; c.def = d; auto fp = std::make_shared<FilePaint>(); fp->color[0] = fp->color[1] = fp->color[2] = c.color = IM_COL32(205, 212, 220, 255); fp->faces.assign(sh->sides.size(), c.color); c.paint = fp; v->comps.push_back(c); MO.pic = v;
        auto col = [](const Comp& c) { return c.color; }; MO.view.forget(); MO.view.update(gDev, *v, -1, -1, 0, 1, false, [](const Comp& c) { return c.def->voxels; }, col); auto built = MO.art.build(none, *v, -1, -1, 0, true, [](const Comp& c) { return c.color; }, nullptr); if (!built.vb.empty()) MO.view.shapes(gDev, *v, built.vb, built.ib, built.glass, col);
        const V3 dd{float(MO.view.hi.x - MO.view.lo.x + 1), float(MO.view.hi.y - MO.view.lo.y + 1), float(MO.view.hi.z - MO.view.lo.z + 1)}; MO.cam.target = {(MO.view.lo.x + MO.view.hi.x) / 2.f, (MO.view.lo.y + MO.view.hi.y) / 2.f, (MO.view.lo.z + MO.view.hi.z) / 2.f}; MO.cam.dist = std::max(4.f, sqrtf(Dot(dd, dd)) * 1.5f);
        MO.picError = MO.art.missing ? Fmt("%d model%s not found", MO.art.missing, MO.art.missing == 1 ? "" : "s") : "";
    }
    ImGui::InvisibleButton("mpic", sz, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight); if (ImGui::IsItemHovered() && io.MouseWheel) MO.cam.dist = std::max(1.5f, MO.cam.dist * powf(.85f, io.MouseWheel)); if (ImGui::IsItemActive()) { MO.cam.yaw += io.MouseDelta.x * .008f; MO.cam.pitch = std::max(-1.55f, std::min(1.55f, MO.cam.pitch + io.MouseDelta.y * .008f)); }
    auto* dl = ImGui::GetWindowDrawList(); if (auto* t = MO.view.draw(gDev, gCtx, (int)sz.x, (int)sz.y, MO.cam, -1)) dl->AddImage((ImTextureID)(intptr_t)t, p0, ImVec2(p0.x + (int)sz.x, p0.y + (int)sz.y)); if (!MO.picError.empty()) dl->AddText(ImVec2(p0.x + 8, p0.y + 6), ImGui::GetColorU32(cWarn), MO.picError.c_str()); dl->AddText(ImVec2(p0.x + 8, p0.y + sz.y - fs - 6), ImGui::GetColorU32(cDim), "Drag to turn, wheel to zoom. Files you replaced show after saving.");
}
static void ModBlock() {
    const float fs = ImGui::GetFontSize(); auto ix = gLib.index(); if (!MO.open) { ImGui::TextColored(cDim, "Click a block to see and change it."); return; }
    ImGui::PushFont(gHead); ImGui::TextUnformatted((MO.xml->get("name") + (MO.dirty ? " *" : "")).c_str()); ImGui::PopFont(); ImGui::TextColored(cDim, "%s, from %s", MO.key.c_str(), MO.from.c_str()); Tip("%s", MO.path.c_str());
    if (ImGui::Button("Save as my own mod...")) ImGui::OpenPopup("own"); ImGui::SameLine(); const bool game = Lower(MO.path).find("\\rom\\data\\") != std::string::npos;
    ImGui::BeginDisabled(!MO.dirty || game); if (ImGui::Button("Save over the original")) ImGui::OpenPopup("over"); ImGui::EndDisabled(); Tip(game ? "The game's own files stay as they are. Save a changed block as a mod instead." : "Keeps the file as it was, ending in .bak. Steam puts the original back when the mod gets an update.");
    if (ImGui::BeginPopup("over")) { ImGui::TextUnformatted("Everyone who plays with you needs the same file.\nWith different ones, the game refuses to join or falls out of step."); if (ImGui::Button("Save over it")) { ModSave(false); ImGui::CloseCurrentPopup(); } ImGui::EndPopup(); }
    ImGui::SetNextWindowSize(ImVec2(fs * 30, 0)); if (ImGui::BeginPopup("own")) {
        ImGui::SetNextItemWidth(fs * 16); InputStr("Name of the mod", MO.name); ImGui::SetNextItemWidth(fs * 16); InputStr("Author", MO.author); ImGui::SetNextItemWidth(fs * 16); InputStr("Key of the block", MO.newKey); ImGui::PushTextWrapPos(0); ImGui::TextColored(cDim, "It goes to %s\\mods. Turn the mod on when you start a world, under Mods.", gPlaces.data.c_str());
        if (ix && ix->find(MO.newKey)) ImGui::TextColored(cWarn, "A block with this key exists already. With the same key, yours stands in for it, so don't turn on both mods. Give it another key to have it as a block of its own."); if (MO.pack.write().size() > (2u << 20)) ImGui::TextColored(cWarn, "It is larger than 2 MB. The game's own compiler refuses that."); ImGui::PopTextWrapPos(); if (ImGui::Button("Save")) { ModSave(true); ImGui::CloseCurrentPopup(); } ImGui::EndPopup();
    }
    ImGui::SameLine(); if (ImGui::Button("Show file")) ShowInFolder(MO.path); if (!MO.dirty && BU.open && ix && ix->find(MO.key)) { ImGui::SameLine(); if (ImGui::Button("Place it")) { BU.place = MO.key; BU.tool = BT_PLACE; BU.show = true; S.gotoTab = TAB_MAP; } }
    if (!ImGui::BeginTabBar("mt")) return;
    if (ImGui::BeginTabItem("Settings")) {
        if (ix != MO.usualOf) { MO.usualOf = ix; MO.usual.clear(); std::map<std::string, std::map<std::string, int>> n; int k = 0; if (ix) for (auto& d : ix->defs) if (d.mod < 0 && k++ % 6 == 0) if (auto s = gLib.shape(d.key)) for (auto& a : s->attr) if (a.first.find("constraint_pos") && a.first != "force_dir" && a.first != "name" && a.first != "category" && a.first != "type" && a.first != "value" && a.first != "mass") n[a.first][a.second]++; for (auto& a : n) { auto b = std::max_element(a.second.begin(), a.second.end(), [](auto& x, auto& y) { return x.second < y.second; }); MO.usual[a.first] = b->first; } }
        ImGui::SetNextItemWidth(fs * 12); InputStr("##fa", MO.findAttr, 0, "Search settings"); ImGui::SameLine(); ImGui::Checkbox("Also those at their usual value", &MO.all); static std::string hold, holdKey;
        if (ImGui::BeginTable("at", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable)) {
            ImGui::TableSetupColumn("Setting", ImGuiTableColumnFlags_WidthStretch, 1.3f); ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 1.6f); ImGui::TableSetupColumn("Usual", ImGuiTableColumnFlags_WidthStretch, .9f); ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow(); if (ImGui::TableGetHoveredColumn() == 2 && ImGui::GetMousePos().y < ImGui::GetCursorScreenPos().y) ImGui::SetTooltip("What most of the game's own blocks have here."); std::vector<std::pair<XNode*, size_t>> rows; for (size_t i = 0; i < MO.xml->attr.size(); ++i) rows.push_back({MO.xml.get(), i}); if (auto* t = MO.xml->child("tooltip_properties")) for (size_t i = 0; i < t->attr.size(); ++i) rows.push_back({t, i}); for (auto& c : MO.xml->kids) if (!c->tag.empty() && c->tag != "tooltip_properties" && c->kids.empty() && (MO.all || !MO.findAttr.empty())) for (size_t i = 0; i < c->attr.size(); ++i) rows.push_back({c.get(), i});
            for (auto& r : rows) {
                auto& a = r.first->attr[r.second]; const std::string name = r.first == MO.xml.get() ? a.first : r.first->tag == "tooltip_properties" ? a.first : r.first->tag + "." + a.first; auto u = r.first == MO.xml.get() ? MO.usual.find(a.first) : MO.usual.end(); const std::string now = XNode::unescape(a.second); const bool same = u != MO.usual.end() && u->second == now, key = a.first == "name" || a.first == "category" || a.first == "type" || a.first == "mass" || a.first == "value";
                if (!Match(name, MO.findAttr.c_str()) || (MO.findAttr.empty() && !MO.all && same && !key)) continue; ImGui::PushID(name.c_str()); ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(name.c_str()); ImGui::TableNextColumn(); bool done = false; std::string value;
                if (r.first == MO.xml.get() && a.first == "category") { int c = atoi(now.c_str()); ImGui::SetNextItemWidth(-1); if (ImGui::BeginCombo("##c", Category(c))) { for (int k = 0; k < 16; ++k) if (ImGui::Selectable(Category(k), k == c)) { done = true; value = std::to_string(k); } ImGui::EndCombo(); } }
                else if (now == "true" || now == "false") { bool on = now == "true"; if (ImGui::Checkbox("##b", &on)) { done = true; value = on ? "true" : "false"; } }
                else { const bool mine = holdKey == name; std::string t = mine ? hold : now; ImGui::SetNextItemWidth(-1); const bool enter = InputStr("##v", t, ImGuiInputTextFlags_EnterReturnsTrue); if (ImGui::IsItemActive()) { holdKey = name; hold = t; } done = (enter || ImGui::IsItemDeactivatedAfterEdit()) && t != now; value = t; if (mine && !ImGui::IsItemActive()) holdKey.clear(); }
                ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); if (u != MO.usual.end()) ImGui::TextColored(same ? cDim : cWarn, "%s", u->second.c_str()); ImGui::PopID(); if (done) { a.second = XNode::escape(value); ModChanged(); break; }
            }
            ImGui::EndTable();
        }
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Model")) { ModPicture(); ImGui::EndTabItem(); }
    if (ImGui::BeginTabItem("XML")) {
        if (!MO.textFresh) { MO.text = MO.pack.xml; std::string t; for (char c : MO.text) if (c != '\r') t += c; MO.text = t; MO.textFresh = true; MO.textError.clear(); } ImGui::BeginDisabled(!MO.textError.empty() || MO.text == MO.pack.xml); const bool put = ImGui::Button("Use this XML"); ImGui::EndDisabled(); ImGui::SameLine(); if (MO.textError.empty()) ImGui::TextColored(cDim, "Voxels, surfaces, logic nodes and everything else of the block."); else ImGui::TextColored(cBad, "%s", MO.textError.c_str());
        if (gMono) ImGui::PushFont(gMono); if (InputBox("##mx", MO.text, ImGui::GetContentRegionAvail())) { XPtr x = XParser::parse(MO.text, &MO.textError); if (x && x->tag != "definition") MO.textError = "it has to be a <definition>"; } if (gMono) ImGui::PopFont(); if (put) if (XPtr x = XParser::parse(MO.text, nullptr, &MO.head)) { MO.xml = x; ModChanged(); MO.pack.xml = MO.text; MO.textFresh = true; } ImGui::EndTabItem();
    }
    int lua = -1; const std::string want = Lower(MO.xml->get("lua_filename")); for (int i = 0; i < (int)MO.pack.files.size(); ++i) if (EndsWith(MO.pack.files[i].name, ".lua") && (lua < 0 || Lower(MO.pack.files[i].name) == want)) lua = i;
    if (lua >= 0 && ImGui::BeginTabItem("Lua script")) {
        if (MO.scriptFile != lua) { MO.scriptFile = lua; MO.script.clear(); for (char c : MO.pack.files[lua].bytes) if (c != '\r') MO.script += c; } std::string now; for (char c : MO.pack.files[lua].bytes) if (c != '\r') now += c; static bool edit = false; ImGui::Checkbox("Edit", &edit); ImGui::SameLine(); ImGui::BeginDisabled(now == MO.script); if (ImGui::Button("Use it")) { MO.pack.files[lua].bytes = MO.script; MO.dirty = true; } ImGui::EndDisabled(); ImGui::SameLine(); if (ImGui::Button("Copy")) ImGui::SetClipboardText(MO.script.c_str()); ImGui::SameLine(); ImGui::TextColored(cDim, "%s", MO.pack.files[lua].name.c_str());
        if (gMono) ImGui::PushFont(gMono); if (edit) InputBox("##ml", MO.script, ImGui::GetContentRegionAvail()); else { ImGui::BeginChild("mlv", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar); LuaView(MO.script); ImGui::EndChild(); } if (gMono) ImGui::PopFont(); ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Files")) {
        if (!MO.isBin) ImGui::TextColored(cDim, "This block has its models and sounds as separate files in the mod's folder."); else {
            if (ImGui::Button("Add a file...")) { const std::string p = AskFile(false, L"Model, sound, script\0*.mesh;*.ogg;*.lua\0All files\0*.*\0", "", "", nullptr); std::string b; if (!p.empty() && ReadAll(p, b)) { const std::string n = EndsWith(p, ".mesh") ? "meshes/" : EndsWith(p, ".ogg") ? "audio/" : ""; MO.pack.files.push_back({n + FileName(p), b}); MO.dirty = true; } } Tip("Then put its name into a setting such as mesh_data_name or lua_filename.");
            if (ImGui::BeginTable("fl", 3, ImGuiTableFlags_RowBg)) { ImGui::TableSetupColumn("Name"); ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed, fs * 5); ImGui::TableSetupColumn("##x", ImGuiTableColumnFlags_WidthFixed, fs * 15); int drop = -1;
                for (int i = 0; i < (int)MO.pack.files.size(); ++i) { auto& f = MO.pack.files[i]; ImGui::PushID(i); ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(f.name.c_str()); ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%s", SizeText(f.bytes.size()).c_str()); ImGui::TableNextColumn(); if (ImGui::SmallButton("Export...")) { const std::string p = AskFile(true, L"All files\0*.*\0", "", FileName(f.name), nullptr); if (!p.empty()) { const std::string e = WriteAll(p, f.bytes); Toast(e.empty() ? "Saved " + p : e); } } ImGui::SameLine(); if (ImGui::SmallButton("Replace...")) { const std::string p = AskFile(false, L"All files\0*.*\0", "", "", nullptr); std::string b; if (!p.empty() && ReadAll(p, b)) { f.bytes = b; MO.dirty = true; MO.scriptFile = -1; } } ImGui::SameLine(); if (ImGui::SmallButton("Remove")) drop = i; ImGui::PopID(); }
                ImGui::EndTable(); if (drop >= 0) { MO.pack.files.erase(MO.pack.files.begin() + drop); MO.dirty = true; MO.scriptFile = -1; } }
        }
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}
static void TabMods() {
    const float fs = ImGui::GetFontSize(); if (!LibraryLine()) return; auto ix = gLib.index();
    ImGui::BeginChild("ml", ImVec2(fs * 15, 0)); ImGui::SetNextItemWidth(-fs * 5); InputStr("##mf", MO.find, 0, "Search mods"); ImGui::SameLine(); if (ImGui::Button("Reload")) gLib.open(gPlaces, true); Tip("Reads the workshop folder and data\\mods again."); ImGui::BeginChild("mll", ImVec2(0, 0), ImGuiChildFlags_Borders);
    int own = 0; for (auto& d : ix->defs) own += d.mod < 0; auto row = [&](int m, const std::string& name, const std::string& sub) { if (!Match(name, MO.find.c_str())) return; ImGui::PushID(m); const ImVec2 p = ImGui::GetCursorScreenPos(); if (ImGui::Selectable("##m", MO.mod == m, 0, ImVec2(0, fs * 2.5f))) { MO.mod = m; } auto* dl = ImGui::GetWindowDrawList(); dl->AddText(ImVec2(p.x + 4, p.y + 2), ImGui::GetColorU32(ImGuiCol_Text), name.c_str()); dl->AddText(ImVec2(p.x + 4, p.y + 4 + fs), ImGui::GetColorU32(cDim), sub.c_str()); ImGui::PopID(); };
    if (MO.mod == -2) MO.mod = -1; row(-1, "Stormworks", Fmt("%d blocks of the game", own)); for (int pass = 0; pass < 2; ++pass) for (int m = 0; m < (int)ix->mods.size(); ++m) { auto& i = ix->mods[m]; if ((i.blocks > 0) != (pass == 0)) continue; row(m, i.name, (i.local ? "yours, " : "") + (i.blocks ? Fmt("%d block%s%s", i.blocks, i.blocks == 1 ? "" : "s", i.scripts ? Fmt(", %d script%s", i.scripts, i.scripts == 1 ? "" : "s").c_str() : "") : std::string("no blocks"))); if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort) && !i.desc.empty()) { ImGui::BeginTooltip(); ImGui::PushTextWrapPos(fs * 28); ImGui::TextUnformatted((i.author + "\n" + i.desc.substr(0, 900)).c_str()); ImGui::PopTextWrapPos(); ImGui::EndTooltip(); } }
    if (!ix->troubles.empty()) { ImGui::TextColored(cWarn, "%d files can't be read", (int)ix->troubles.size()); if (ImGui::IsItemHovered()) { std::string s; for (size_t i = 0; i < ix->troubles.size() && i < 25; ++i) s += ix->troubles[i] + "\n"; ImGui::SetTooltip("%s", s.c_str()); } }
    ImGui::EndChild(); ImGui::EndChild(); ImGui::SameLine();
    ImGui::BeginChild("mb", ImVec2(fs * 14, 0)); ImGui::SetNextItemWidth(-1); InputStr("##mbf", MO.findBlock, 0, "Search its blocks"); ImGui::BeginChild("mbl", ImVec2(0, 0), ImGuiChildFlags_Borders); static std::vector<int> l; l.clear(); for (int i = 0; i < (int)ix->defs.size(); ++i) if (ix->defs[i].mod == MO.mod && Match(ix->defs[i].name + " " + ix->defs[i].key, MO.findBlock.c_str())) l.push_back(i); if (MO.mod >= 0 && MO.mod < (int)ix->mods.size() && !ix->mods[MO.mod].blocks) ImGui::TextWrapped("This mod changes models, sounds or maps and has no blocks. Its files are in its folder.");
    if (MO.mod >= 0 && MO.mod < (int)ix->mods.size() && ImGui::SmallButton("Show folder")) ShowInFolder(ix->mods[MO.mod].folder + "\\mod.xml");
    static int ask = -1; ImGuiListClipper cl; cl.Begin((int)l.size()); while (cl.Step()) for (int q = cl.DisplayStart; q < cl.DisplayEnd; ++q) { auto& d = ix->defs[l[q]]; ImGui::PushID(l[q]); if (ImGui::Selectable(d.name.c_str(), MO.open && d.path == MO.path)) { if (MO.open && MO.dirty) ask = l[q]; else ModLoad(d.path, d.key, d.bin, d.mod, ix->from(d)); } if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s\n%s, class %s%s", d.key.c_str(), Category(d.category), TypeClass(d.type), d.script.empty() ? "" : ("\nscript " + d.script).c_str()); ImGui::PopID(); }
    ImGui::EndChild(); ImGui::EndChild(); ImGui::SameLine(); if (ask >= 0) ImGui::OpenPopup("Not saved##m"); if (ImGui::BeginPopupModal("Not saved##m", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) { ImGui::Text("%s has changes that are not saved.", MO.xml->get("name").c_str()); if (ImGui::Button("Throw them away")) { if (ask < (int)ix->defs.size()) { auto& d = ix->defs[ask]; ModLoad(d.path, d.key, d.bin, d.mod, ix->from(d)); } ask = -1; ImGui::CloseCurrentPopup(); } ImGui::SameLine(); if (ImGui::Button("Stay")) { ask = -1; ImGui::CloseCurrentPopup(); } ImGui::EndPopup(); }
    ImGui::BeginChild("me"); ModBlock(); ImGui::EndChild();
}
