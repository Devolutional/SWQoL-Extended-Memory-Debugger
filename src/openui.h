// The Files page: saved and subscribed vehicles, microcontrollers and addons, and opening any file from disk. Included by main.cpp.
#pragma once
#include <winhttp.h>

enum FileKindId { FK_VEHICLE, FK_MC, FK_ADDON, FK_COUNT };
struct Found { FileKindId kind; std::string name, path, from, id; u64 size, time; };
static struct FilesUi {
    std::vector<Found> list; bool read = false; std::string find; int kind = 0, from = 0, sel = -1; std::map<std::string, std::string> title; std::thread net; std::atomic<int> netState{0}; std::mutex mu; std::string netText;
    std::string infoOf, infoError; VFile info; std::shared_ptr<const Vehicle> infoV; std::shared_ptr<const BlockIndex> infoLib;
    // addon
    std::string addon, script, scriptSaved; XPtr playlist; std::string addonHead; bool edit = false; int loc = -1; std::string comp;
} FU;

static std::string NamesFile() { wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH); return FolderOf(Narrow(p)) + "\\workshop_names.txt"; }
static void FindFiles() {
    FU.list.clear(); FU.read = true; FU.sel = -1;
    if (FU.title.empty()) { std::string s; if (ReadAll(NamesFile(), s)) for (size_t i = 0; i < s.size();) { size_t e = s.find('\n', i); if (e == std::string::npos) e = s.size(); const std::string l = s.substr(i, e - i); size_t t = l.find('\t'); if (t != std::string::npos) FU.title[l.substr(0, t)] = l.substr(t + 1); i = e + 1; } }
    auto xmls = [&](const std::string& dir, FileKindId k, const char* from) { for (auto& e : ListFolder(dir)) if (!e.folder && EndsWith(e.name, ".xml")) FU.list.push_back({k, BareName(e.name), dir + "\\" + e.name, from, "", e.size, e.time}); };
    auto addons = [&](const std::string& dir, const char* from) { for (auto& e : ListFolder(dir)) if (e.folder && IsFile(dir + "\\" + e.name + "\\playlist.xml")) FU.list.push_back({FK_ADDON, e.name, dir + "\\" + e.name, from, "", 0, e.time}); };
    if (!gPlaces.data.empty()) { xmls(gPlaces.data + "\\vehicles", FK_VEHICLE, "Mine"); xmls(gPlaces.data + "\\microprocessors", FK_MC, "Mine"); addons(gPlaces.data + "\\missions", "Mine"); }
    if (!gPlaces.game.empty()) { xmls(gPlaces.game + "\\rom\\data\\vehicles", FK_VEHICLE, "Stormworks"); addons(gPlaces.game + "\\rom\\data\\missions", "Stormworks"); }
    if (!gPlaces.workshop.empty()) for (auto& e : ListFolder(gPlaces.workshop)) {
        if (!e.folder) continue; const std::string d = gPlaces.workshop + "\\" + e.name; auto known = FU.title.find(e.name); std::string name = known == FU.title.end() ? "" : known->second;
        for (auto& f : ListFolder(d)) {
            if (!f.folder && !_stricmp(f.name.c_str(), "vehicle.xml")) FU.list.push_back({FK_VEHICLE, name.empty() ? "Workshop " + e.name : name, d + "\\" + f.name, "Workshop", e.name, f.size, f.time});
            if (!f.folder && !_stricmp(f.name.c_str(), "microcontroller.xml")) { std::string s, n = name; if (n.empty() && ReadAll(d + "\\" + f.name, s, 0, 4096)) { size_t i = s.find("name=\""); if (i != std::string::npos) { size_t z = s.find('"', i + 6); if (z != std::string::npos) n = XNode::unescape(s.substr(i + 6, z - i - 6)); } } FU.list.push_back({FK_MC, n.empty() ? "Workshop " + e.name : n, d + "\\" + f.name, "Workshop", e.name, f.size, f.time}); }
            if (f.folder && IsFile(d + "\\" + f.name + "\\playlist.xml")) { std::string s, n = name; if (n.empty() && ReadAll(d + "\\" + f.name + "\\playlist.xml", s, 0, 4096)) { size_t p = s.find("<playlist"), i = s.find(" name=\"", p == std::string::npos ? 0 : p); if (i != std::string::npos) { size_t z = s.find('"', i + 7); if (z != std::string::npos) n = XNode::unescape(s.substr(i + 7, z - i - 7)); } } FU.list.push_back({FK_ADDON, n.empty() ? "Workshop " + e.name : n, d + "\\" + f.name, "Workshop", e.name, 0, f.time}); }
        }
    }
    std::sort(FU.list.begin(), FU.list.end(), [](const Found& a, const Found& b) { return a.time > b.time; });
}
// Titles in Steam's answer: ... "publishedfileid":"123" ... "title":"Name" ...
static std::map<std::string, std::string> TitlesIn(const std::string& s) {
    std::map<std::string, std::string> r;
    auto text = [&](size_t i) { std::string o; for (; i < s.size() && s[i] != '"'; ++i) { if (s[i] != '\\' || i + 1 >= s.size()) { o += s[i]; continue; } const char c = s[++i]; if (c == 'u' && i + 4 < s.size()) { const u32 u = strtoul(s.substr(i + 1, 4).c_str(), nullptr, 16); i += 4; if (u >= 0xD800 && u < 0xE000) { o += '?'; continue; } o += XNode::unescape("&#" + std::to_string(u) + ";"); } else o += c == 'n' || c == 't' || c == 'r' ? ' ' : c; } return o; };
    for (size_t i = 0; (i = s.find("\"publishedfileid\":\"", i)) != std::string::npos;) { i += 19; const std::string id = text(i); size_t n = s.find("\"publishedfileid\":\"", i), t = s.find("\"title\":\"", i); if (t != std::string::npos && (n == std::string::npos || t < n)) r[id] = text(t + 9); }
    return r;
}
static void AskSteam() {   // only the numbers of the subscribed items go out
    if (FU.netState == 1) return; if (FU.net.joinable()) FU.net.join(); std::vector<std::string> ids; for (auto& f : FU.list) if (!f.id.empty() && !FU.title.count(f.id)) ids.push_back(f.id); if (ids.empty()) { Toast("All names are known"); return; }
    FU.netState = 1; FU.net = std::thread([ids] {
        std::string all; bool ok = true; HINTERNET s = WinHttpOpen(L"SWQoL Memory Live Editor", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0), c = s ? WinHttpConnect(s, L"api.steampowered.com", INTERNET_DEFAULT_HTTPS_PORT, 0) : nullptr;
        for (size_t at = 0; ok && c && at < ids.size(); at += 100) {
            const size_t n = std::min<size_t>(100, ids.size() - at); std::string b = "itemcount=" + std::to_string(n); for (size_t i = 0; i < n; ++i) b += "&publishedfileids[" + std::to_string(i) + "]=" + ids[at + i];
            HINTERNET r = WinHttpOpenRequest(c, L"POST", L"/ISteamRemoteStorage/GetPublishedFileDetails/v1/", nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE);
            ok = r && WinHttpSendRequest(r, L"Content-Type: application/x-www-form-urlencoded", (DWORD)-1, (void*)b.data(), (DWORD)b.size(), (DWORD)b.size(), 0) && WinHttpReceiveResponse(r, nullptr);
            for (DWORD k; ok && WinHttpQueryDataAvailable(r, &k) && k && all.size() < (32u << 20);) { std::string t(k, 0); DWORD got = 0; if (!WinHttpReadData(r, &t[0], k, &got) || !got) break; all.append(t, 0, got); } if (r) WinHttpCloseHandle(r);
        }
        if (c) WinHttpCloseHandle(c); if (s) WinHttpCloseHandle(s); { std::lock_guard<std::mutex> g(FU.mu); FU.netText = all; } FU.netState = ok && !all.empty() ? 2 : 3;
    });
}
static void AddonOpen(const std::string& dir) {
    std::string s, e; FU.addon = dir; FU.script.clear(); FU.scriptSaved.clear(); FU.playlist.reset(); FU.loc = -1; FU.edit = false; ReadAll(dir + "\\script.lua", FU.script); std::string t; for (char c : FU.script) if (c != '\r') t += c; FU.script = FU.scriptSaved = t;
    if (ReadAll(dir + "\\playlist.xml", s)) FU.playlist = XParser::parse(s, &e, &FU.addonHead); if (!FU.playlist) Toast("playlist.xml: " + (e.empty() ? "can't be read" : e));
}
// Any file, by what is in it.
static void OpenAny(const std::string& p) {
    if (IsFolder(p)) { if (IsFile(p + "\\playlist.xml")) { AddonOpen(p); S.gotoTab = TAB_FILES; } else if (IsFile(p + "\\mod.xml")) { extern void ModOpenPath(const std::string&); ModOpenPath(p); } else Toast("This folder holds no addon and no mod"); return; }
    if (EndsWith(p, ".bin")) { extern void ModOpenPath(const std::string&); ModOpenPath(p); return; }
    if (EndsWith(p, ".lua")) { if (!_stricmp(FileName(p).c_str(), "script.lua")) { AddonOpen(FolderOf(p)); S.gotoTab = TAB_FILES; } else Toast("Only an addon's script.lua can be opened"); return; }
    std::string s; if (!ReadAll(p, s, 0, 4096)) { Toast("The file can't be read"); return; } size_t i = 0; std::string tag; while ((i = s.find('<', i)) != std::string::npos) { ++i; if (s[i] == '?' || s[i] == '!') continue; size_t e = i; while (e < s.size() && (isalnum((u8)s[e]) || s[e] == '_')) ++e; tag = s.substr(i, e - i); break; }
    if (tag == "vehicle") BuOpen(p); else if (tag == "microprocessor") McOpenFile(p); else if (tag == "playlist") { AddonOpen(FolderOf(p)); S.gotoTab = TAB_FILES; } else if (tag == "mod" || tag == "definition") { extern void ModOpenPath(const std::string&); ModOpenPath(p); } else Toast(FileName(p) + " is no vehicle, microcontroller, addon or mod");
}

static void AddonView() {
    const float fs = ImGui::GetFontSize(); ImGui::AlignTextToFramePadding(); ImGui::TextColored(cAccent, "%s", FU.playlist ? FU.playlist->get("name", FileName(FU.addon).c_str()).c_str() : FileName(FU.addon).c_str()); Tip("%s", FU.addon.c_str());
    ImGui::SameLine(0, fs); const bool mine = Lower(FU.addon).compare(0, gPlaces.data.size(), Lower(gPlaces.data)) == 0, dirty = FU.script != FU.scriptSaved;
    ImGui::BeginDisabled(!dirty || !mine); if (ImGui::Button("Save script")) { const std::string copy = BackUp(FU.addon + "\\script.lua"), e = WriteAll(FU.addon + "\\script.lua", FU.script); if (e.empty()) { FU.scriptSaved = FU.script; Toast("Saved script.lua" + (copy.empty() ? "" : ". The old one is " + copy)); } else Toast(e); } ImGui::EndDisabled();
    if (!mine) { ImGui::SameLine(); if (ImGui::Button("Copy to my addons")) { const std::string to = gPlaces.data + "\\missions\\" + SafeName(FU.playlist ? FU.playlist->get("name", "addon") : "addon"); if (IsFolder(to)) Toast("There is already an addon called " + FileName(to)); else { CreateDirectoryW(Wide(gPlaces.data + "\\missions").c_str(), nullptr); CreateDirectoryW(Wide(to).c_str(), nullptr); int n = 0; for (auto& f : ListFolder(FU.addon)) if (!f.folder) n += CopyFileW(Wide(FU.addon + "\\" + f.name).c_str(), Wide(to + "\\" + f.name).c_str(), TRUE) != 0; if (dirty) WriteAll(to + "\\script.lua", FU.script); AddonOpen(to); FU.read = false; Toast(Fmt("Copied %d files", n)); } } Tip("Steam replaces changed workshop files, so changes go into a copy of your own."); }
    ImGui::SameLine(); if (ImGui::Button("Show folder")) ShowInFolder(FU.addon + "\\playlist.xml"); ImGui::SameLine(); if (ImGui::Button("Close##ad")) { FU.addon.clear(); return; }
    if (!ImGui::BeginTabBar("adt")) return;
    if (ImGui::BeginTabItem("Script")) {
        ImGui::Checkbox("Edit", &FU.edit); ImGui::SameLine(); int lines = 1; for (char c : FU.script) lines += c == '\n'; ImGui::TextColored(cDim, "%d lines, %s%s", lines, SizeText(FU.script.size()).c_str(), dirty ? ", changed" : "");
        ImGui::SameLine(0, fs); static std::string find; static int hit = -1; ImGui::SetNextItemWidth(fs * 12); if (InputStr("##sf", find, ImGuiInputTextFlags_EnterReturnsTrue, "Find in the script")) { size_t from = 0; if (hit >= 0) for (int k = 0; k <= hit && from != std::string::npos; ++k) { from = FU.script.find('\n', from); if (from != std::string::npos) ++from; } auto look = [&](size_t a) { auto i = std::search(FU.script.begin() + std::min(a, FU.script.size()), FU.script.end(), find.begin(), find.end(), [](char x, char y) { return tolower((u8)x) == tolower((u8)y); }); return i == FU.script.end() ? std::string::npos : (size_t)(i - FU.script.begin()); }; size_t p = find.empty() ? std::string::npos : look(from == std::string::npos ? 0 : from); if (p == std::string::npos && !find.empty()) p = look(0); hit = p == std::string::npos ? -1 : (int)std::count(FU.script.begin(), FU.script.begin() + p, '\n'); if (p == std::string::npos) Toast("Not found"); ImGui::SetKeyboardFocusHere(-1); }
        if (hit >= 0) { ImGui::SameLine(); ImGui::TextColored(cDim, "line %d", hit + 1); }
        if (gMono) ImGui::PushFont(gMono); if (FU.edit) InputBox("##as", FU.script, ImGui::GetContentRegionAvail()); else { ImGui::BeginChild("av", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar); static int went = -1; if (hit >= 0 && hit != went) { ImGui::SetScrollY(std::max(0.f, hit * ImGui::GetTextLineHeightWithSpacing() - ImGui::GetWindowHeight() / 3)); went = hit; } LuaView(FU.script); ImGui::EndChild(); } if (gMono) ImGui::PopFont(); ImGui::EndTabItem();
    }
    if (FU.playlist && ImGui::BeginTabItem("Locations")) {
        const XNode* a = FU.playlist->child("locations"); if (a && a->child("locations")) a = a->child("locations"); ImGui::BeginChild("ll", ImVec2(fs * 20, 0), ImGuiChildFlags_Borders); int k = 0; const XNode* sel = nullptr;
        if (a) for (auto& l : a->kids) if (l->tag == "l") { ImGui::PushID(k); if (ImGui::Selectable(l->get("name", "unnamed").c_str(), FU.loc == k)) FU.loc = k; Tip("%s%s", l->get("tile", "no tile").c_str(), l->get("is_env_mod") == "true" ? "\nalways there" : ""); if (FU.loc == k) sel = l.get(); ++k; ImGui::PopID(); } if (!k) ImGui::TextColored(cDim, "No locations"); ImGui::EndChild(); ImGui::SameLine(); ImGui::BeginChild("lc");
        if (sel) if (const XNode* c = sel->child("components")) if (ImGui::BeginTable("ct", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY)) {
            for (const char* n : {"Name", "Kind", "Tags or name in the script", "Place", "File"}) ImGui::TableSetupColumn(n); ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow(); int q = 0; static const char* kinds[] = {"zone", "object", "character", "vehicle", "flare", "fire", "loot", "button", "animal", "ice", "cargo zone"};
            for (auto& x : c->kids) if (x->tag == "c") { ImGui::TableNextRow(); ImGui::PushID(q++); const int t = x->integer("component_type"); ImGui::TableNextColumn(); ImGui::TextUnformatted(x->get("display_name", "-").c_str()); ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%s", t >= 0 && t < 11 ? kinds[t] : std::to_string(t).c_str()); ImGui::TableNextColumn(); ImGui::TextWrapped("%s", x->get("name").c_str()); ImGui::TableNextColumn(); if (auto* m = x->child("spawn_transform")) ImGui::Text("%.1f, %.1f, %.1f", m->num("30"), m->num("31"), m->num("32"));
                ImGui::TableNextColumn(); const std::string f = FU.addon + "\\vehicle_" + x->get("id") + ".xml"; if (t == 3 && IsFile(f)) { if (Link(FileName(f), 0)) BuOpen(f); } ImGui::PopID(); } ImGui::EndTable(); } ImGui::EndChild(); ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}
static void VehicleSummary(const Found& f) {
    const float fs = ImGui::GetFontSize();
    if (FU.infoOf != f.path || FU.infoLib != gLib.index()) { FU.infoOf = f.path; FU.infoLib = gLib.index(); FU.infoError = VFile::load(f.path, FU.info); FU.infoV = FU.infoError.empty() ? FU.info.vehicle(gLib) : nullptr; }
    ImGui::PushFont(gHead); ImGui::TextWrapped("%s", f.name.c_str()); ImGui::PopFont(); ImGui::TextColored(cDim, "%s, %s, %s", f.from.c_str(), SizeText(f.size).c_str(), TimeText(f.time).c_str());
    if (ImGui::Button("Open in Block map")) BuOpen(f.path); ImGui::SameLine(); if (ImGui::Button("Show file")) ShowInFolder(f.path);
    if (!FU.infoV) { ImGui::TextColored(cBad, "%s", FU.infoError.c_str()); return; } auto& v = *FU.infoV;
    ImGui::Text("%d blocks, %d bodies, %d wires, mass %.1f", (int)v.comps.size(), (int)v.bodies.size(), v.links, v.mass); std::map<std::string, std::pair<int, float>> n; std::map<std::string, int> mods; int miss = 0; float cost = 0; std::set<std::string> missing;
    for (auto& c : v.comps) { auto* d = FU.infoLib ? FU.infoLib->find(c.def->key) : nullptr; auto& q = n[c.def->name]; q.first++; q.second += c.def->mass; if (d) { cost += d->value; if (d->mod >= 0) mods[FU.infoLib->from(*d)]++; } else { ++miss; missing.insert(c.def->key); } }
    if (cost > 0) ImGui::Text("Costs $%.0f", cost); if (miss && FU.infoLib) { std::string s; for (auto& m : missing) s += (s.empty() ? "" : ", ") + m; ImGui::PushTextWrapPos(0); ImGui::TextColored(cWarn, "%d blocks are from mods you don't have: %s", miss, s.substr(0, 400).c_str()); ImGui::PopTextWrapPos(); }
    if (!mods.empty()) { ImGui::SeparatorText("Mods it needs"); for (auto& m : mods) ImGui::Text("%s: %d blocks", m.first.c_str(), m.second); }
    if (!v.mcs.empty()) { ImGui::SeparatorText("Microcontrollers"); for (auto& m : v.mcs) ImGui::Text("%s (%dx%d)", m.name.c_str(), m.w, m.l); }
    ImGui::SeparatorText("Blocks"); std::vector<std::pair<std::string, std::pair<int, float>>> l(n.begin(), n.end()); std::sort(l.begin(), l.end(), [](auto& a, auto& b) { return a.second.first > b.second.first; });
    if (ImGui::BeginTable("vb", 3, ImGuiTableFlags_RowBg)) { ImGui::TableSetupColumn("Block"); ImGui::TableSetupColumn("Count", ImGuiTableColumnFlags_WidthFixed, fs * 4); ImGui::TableSetupColumn("Mass", ImGuiTableColumnFlags_WidthFixed, fs * 5); for (auto& x : l) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextUnformatted(x.first.c_str()); ImGui::TableNextColumn(); ImGui::Text("%d", x.second.first); ImGui::TableNextColumn(); ImGui::Text("%.1f", x.second.second); } ImGui::EndTable(); }
}
static void TabFiles() {
    const float fs = ImGui::GetFontSize(); if (MF.root) { McFileView(); return; } if (!FU.addon.empty()) { AddonView(); return; }
    LibraryLine(); if (!FU.read) FindFiles();
    if (FU.netState >= 2) { std::map<std::string, std::string> t; { std::lock_guard<std::mutex> g(FU.mu); t = TitlesIn(FU.netText); FU.netText.clear(); } FU.netState = 0; if (t.empty()) Toast("Steam did not answer"); else { for (auto& k : t) { std::string v = k.second; for (char& c : v) if (c == '\n' || c == '\t') c = ' '; FU.title[k.first] = v; } std::string o; for (auto& k : FU.title) o += k.first + "\t" + k.second + "\n"; WriteAll(NamesFile(), o); Toast(Fmt("%d names from Steam", (int)t.size())); FindFiles(); } }
    if (ImGui::Button("Open a file...")) { const std::string p = AskFile(false, L"Everything this opens\0*.xml;*.lua;*.bin\0All files\0*.*\0", gPlaces.data + "\\vehicles", "", nullptr); if (!p.empty()) OpenAny(p); } Tip("A vehicle, a microcontroller, an addon's playlist.xml or script.lua, or a component mod. You can also drop files and folders on this window.");
    if (BU.open) { ImGui::SameLine(); if (ImGui::Button(("Back to " + BU.f.name).c_str())) { BU.show = true; S.gotoTab = TAB_MAP; } }
    ImGui::SameLine(0, fs); static const char* kinds[] = {"Vehicles", "Microcontrollers", "Addons"}; for (int k = 0; k < FK_COUNT; ++k) { if (ImGui::RadioButton(kinds[k], FU.kind == k)) { FU.kind = k; FU.sel = -1; } ImGui::SameLine(); }
    ImGui::SetNextItemWidth(fs * 8); static const char* from[] = {"Everywhere", "Mine", "Workshop", "Stormworks"}; ImGui::Combo("##from", &FU.from, from, 4); ImGui::SameLine(); ImGui::SetNextItemWidth(fs * 9); InputStr("##ff", FU.find, 0, "Search"); ImGui::SameLine(); if (ImGui::Button("Refresh")) FindFiles();
    if (!gPlaces.workshop.empty()) { ImGui::SameLine(); ImGui::BeginDisabled(FU.netState == 1); if (ImGui::Button(FU.netState == 1 ? "Asking..." : "Steam names")) AskSteam(); ImGui::EndDisabled(); Tip("Workshop vehicles have no name in their file. This asks Steam's public server for the titles of your subscribed items and keeps them. Only the item numbers are sent."); }
    const float right = fs * 24; if (ImGui::BeginTable("ft", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable, ImVec2(ImGui::GetContentRegionAvail().x - right - 8, 0))) {
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 3); ImGui::TableSetupColumn("From", ImGuiTableColumnFlags_WidthStretch, 1); ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthStretch, .8f); ImGui::TableSetupColumn("Changed", ImGuiTableColumnFlags_WidthStretch, 1.4f); ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
        static std::vector<int> l; l.clear(); for (int i = 0; i < (int)FU.list.size(); ++i) { auto& f = FU.list[i]; if (f.kind == FU.kind && (!FU.from || f.from == from[FU.from]) && Match(f.name + " " + f.id, FU.find.c_str())) l.push_back(i); }
        ImGuiListClipper cl; cl.Begin((int)l.size()); while (cl.Step()) for (int q = cl.DisplayStart; q < cl.DisplayEnd; ++q) { auto& f = FU.list[l[q]]; ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::PushID(l[q]); if (ImGui::Selectable(f.name.c_str(), FU.sel == l[q], ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) { FU.sel = l[q]; if (ImGui::IsMouseDoubleClicked(0)) OpenAny(f.path); } ImGui::PopID(); ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%s", f.from.c_str()); ImGui::TableNextColumn(); if (f.size) ImGui::TextColored(cDim, "%s", SizeText(f.size).c_str()); ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%s", TimeText(f.time).c_str()); }
        if (l.empty()) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextColored(cDim, "Nothing here"); } ImGui::EndTable();
    }
    ImGui::SameLine(0, 8); ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.075f, 0.084f, 0.098f, 1)); ImGui::BeginChild("fi", ImVec2(0, 0), ImGuiChildFlags_Borders); ImGui::PopStyleColor();
    if (FU.sel < 0 || FU.sel >= (int)FU.list.size()) ImGui::TextColored(cDim, "Click a file to see what is in it, double-click to open it."); else { const Found f = FU.list[FU.sel]; if (f.kind == FK_VEHICLE) VehicleSummary(f); else { ImGui::PushFont(gHead); ImGui::TextWrapped("%s", f.name.c_str()); ImGui::PopFont(); ImGui::TextColored(cDim, "%s, %s", f.from.c_str(), TimeText(f.time).c_str()); if (ImGui::Button("Open")) OpenAny(f.path); ImGui::SameLine(); if (ImGui::Button("Show file")) ShowInFolder(f.path); } }
    ImGui::EndChild();
}
