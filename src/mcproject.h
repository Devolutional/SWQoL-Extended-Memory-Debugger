// Microcontroller projects: a folder with the board (board.xml), its scripts as files in src, and project.txt that says which file belongs to which
// Lua element. require("FCS.Vehicle") in a script is src\FCS\Vehicle.lua. Included by mcmakeui.h. The panel with the files is in mccodeui.h.
#pragma once

struct PjFile { std::string text, saved; u64 time = 0; bool cr = false, told = false; bool dirty() const { return text != saved; } };
static struct McProject {
    std::string dir, name; std::map<std::string, PjFile> files; std::map<int, std::string> script; std::set<std::string> folders; double looked = -99; bool fresh = false; u64 stamp = 1;   // files: "FCS/Vehicle.lua". script: Lua element -> its file
    bool on() const { return !dir.empty(); }
    bool dirty() const { for (auto& f : files) if (f.second.dirty()) return true; return false; }
} PJ;
static XNode* MmObject(int id, bool* bridge, int* type);

static std::string PjHome() { wchar_t p[MAX_PATH]; return SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, 0, p)) ? Narrow(p) + "\\Stormworks Microcontrollers" : Narrow(HomeFolder().c_str()) + "\\projects"; }
static bool PjGood(const std::string& n, bool lua = true) {   // a name inside src and nowhere else
    if (n.empty() || n.size() > 160 || (lua && !EndsWith(n, ".lua"))) return false; size_t a = 0; while (a <= n.size()) { size_t e = n.find('/', a); if (e == std::string::npos) e = n.size(); const std::string p = n.substr(a, e - a); if (p.empty() || p[0] == '.' || SafeName(p) != p) return false; a = e + 1; } return true;
}
static std::string PjModule(const std::string& n) { std::string m = EndsWith(n, ".lua") ? n.substr(0, n.size() - 4) : n; if (m.size() > 5 && m.compare(m.size() - 5, 5, "/init") == 0) m.resize(m.size() - 5); for (char& c : m) if (c == '/') c = '.'; return m; }
static std::string PjFull(const std::string& n) { std::string p = PJ.dir + "\\src\\" + n; for (char& c : p) if (c == '/') c = '\\'; return p; }
static std::string PjOf(const std::string& name) {   // FCS.Vehicle, FCS/Vehicle.lua ... Capital letters only decide between two files
    const std::string module = mc::ModuleName(name), low = Lower(module); std::string near_; for (auto& f : PJ.files) { const std::string m = PjModule(f.first); if (m == module) return f.first; if (near_.empty() && Lower(m) == low) near_ = f.first; } return near_;
}
static bool PjFind(const std::string& module, std::string& text) { if (!PJ.on()) return false; const std::string n = PjOf(module); if (n.empty()) return false; text = PJ.files[n].text; return true; }
static bool PjIsScript(const std::string& n) { for (auto& s : PJ.script) if (s.second == n && MF.root && MmObject(s.first, nullptr, nullptr)) return true; return false; }
static bool PjRead(const std::string& n, PjFile& f, u64 time) { std::string t; if (!ReadAll(PjFull(n), t, 0, 4u << 20)) return false; f.cr = t.find("\r\n") != std::string::npos; std::string s; s.reserve(t.size()); for (char c : t) if (c != '\r') s += c; if (s.compare(0, 3, "\xEF\xBB\xBF") == 0) s.erase(0, 3); f.text = f.saved = s; f.time = time; f.told = false; return true; }
static void PjWalk(const std::string& sub, int deep, std::map<std::string, u64>& out, std::set<std::string>& dirs) {
    if (deep > 12 || out.size() > 2000) return; for (auto& e : ListFolder(PjFull(sub))) { const std::string n = sub.empty() ? e.name : sub + "/" + e.name; if (e.name[0] == '.') continue; if (e.folder) { dirs.insert(n); PjWalk(n, deep + 1, out, dirs); } else if (EndsWith(n, ".lua") && e.size < (4u << 20)) out[n] = e.time; }
}
// Files that another editor changed come in by themselves. What you changed here as well stays yours.
static void PjLook(bool now) {
    if (!PJ.on() || (!now && ImGui::GetTime() - PJ.looked < 1)) return; PJ.looked = ImGui::GetTime(); std::map<std::string, u64> at; std::set<std::string> dirs; if (!IsFolder(PJ.dir)) return; PjWalk("", 0, at, dirs); PJ.folders = dirs; bool any = false;
    for (auto& f : at) { auto k = PJ.files.find(f.first); if (k == PJ.files.end()) { PjFile n; if (PjRead(f.first, n, f.second)) { PJ.files[f.first] = n; any = true; } } else if (k->second.time != f.second) { PjFile n; if (!PjRead(f.first, n, f.second)) continue; if (!k->second.dirty() || n.text == k->second.text) { any |= n.text != k->second.text; k->second = n; } else if (n.text == k->second.saved) k->second.time = f.second; else if (!k->second.told) { k->second.told = true; Toast(f.first + " was changed by another program too. Yours stays here, and Save keeps a copy of the other one."); } } }
    for (auto k = PJ.files.begin(); k != PJ.files.end();) if (!at.count(k->first) && k->second.time) { if (k->second.dirty() || PjIsScript(k->first)) { k->second.time = 0; k->second.saved = "\x01"; ++k; } else { k = PJ.files.erase(k); any = true; } } else ++k;
    if (any) ++PJ.stamp;
}
static std::string PjFree(std::string n) { if (!PJ.files.count(n) && !IsFile(PjFull(n))) return n; n = n.substr(0, n.size() - 4); for (int i = 2;; ++i) { const std::string t = n + std::to_string(i) + ".lua"; if (!PJ.files.count(t) && !IsFile(PjFull(t))) return t; } }
// Every Lua element has a file, and holds what is in it. True if a script on the board changed.
static bool PjSync() {
    if (!PJ.on() || !MF.root) return false; bool any = false; XNode* g = MF.root->child("group"); XNode* l = g ? g->child("components") : nullptr; if (!l) return false;
    for (auto& c : l->kids) if (c->integer("type") == 56) if (auto* o = c->child("object")) { const int id = o->integer("id"); auto s = PJ.script.find(id); if (s == PJ.script.end() || !PJ.files.count(s->second)) { std::string n; if (s != PJ.script.end()) n = s->second; else n = PjFree(PJ.script.empty() ? "Main.lua" : "Script" + std::to_string(id) + ".lua"); PjFile f; f.text = o->get("script"); f.saved = "\x01"; PJ.files[n] = f; PJ.script[id] = n; ++PJ.stamp; continue; } const std::string& t = PJ.files[s->second].text; if (o->get("script") != t) { o->set("script", t); any = true; } }
    return any;
}
// Gives a Lua element another file of the project. The file it had stays, and two elements may share one.
static void PjUse(int element, const std::string& file) {
    XNode* o = MmObject(element, nullptr, nullptr); if (!PJ.on() || !o || !PJ.files.count(file) || PJ.script[element] == file) return; const std::string was = PJ.script[element]; PJ.script[element] = file; o->set("script", PJ.files[file].text);
    bool other = false; for (auto& s : PJ.script) other |= s.second == was; auto k = PJ.files.find(was); if (!other && k != PJ.files.end() && !k->second.time && k->second.text.find_first_not_of(" \t\n") == std::string::npos) PJ.files.erase(k);   // an empty one that was never saved is of no use
    ++PJ.stamp; MF.dirty = true;
}
static std::string PjWrite(const std::string& n, PjFile& f) {
    const std::string p = PjFull(n); upd::MakeFolders(Wide(FolderOf(p))); if (f.told) BackUp(p); std::string t; if (f.cr) { for (char c : f.text) { if (c == '\n') t += '\r'; t += c; } } else t = f.text; const std::string e = WriteAll(p, t); if (!e.empty()) return e; f.saved = f.text; f.told = false; for (auto& q : ListFolder(FolderOf(p))) if (q.name == FileName(p)) f.time = q.time; return "";
}
static XPtr McForGame(XPtr r, std::string& why, bool plain = false);   // mcmakeui.h
static bool PjSave() {
    if (!PJ.on() || !MF.root) return false; PjLook(true); PjSync(); std::string e; for (auto& f : PJ.files) if (f.second.dirty() && e.empty()) e = PjWrite(f.first, f.second);
    std::string t = "name " + PJ.name + "\n"; for (auto& s : PJ.script) if (MmObject(s.first, nullptr, nullptr)) t += Fmt("script %d = ", s.first) + s.second + "\n"; if (e.empty()) e = WriteAll(PJ.dir + "\\project.txt", t);
    std::string why; XPtr out = McForGame(MF.root, why, true); if (e.empty() && out) e = WriteAll(PJ.dir + "\\board.xml", (MF.head.empty() ? "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n" : MF.head + "\n") + out->str(0)); if (!e.empty()) { Toast(e); return false; } MF.dirty = false; return true;
}
static void PjClose() { PJ.dir.clear(); PJ.name.clear(); PJ.files.clear(); PJ.script.clear(); PJ.folders.clear(); ++PJ.stamp; }
static bool PjOpen(const std::string& dir) {
    std::string t, x, e, h; if (!ReadAll(dir + "\\project.txt", t)) { Toast("There is no project.txt in " + dir); return false; } if (!ReadAll(dir + "\\board.xml", x)) { Toast("There is no board.xml in " + dir); return false; } XPtr r = XParser::parse(x, &e, &h); if (!r || r->tag != "microprocessor") { Toast("board.xml: " + (e.empty() ? std::string("not a microcontroller") : e)); return false; }
    PjClose(); PJ.dir = dir; PJ.name = FileName(dir); size_t a = 0; while (a < t.size()) { size_t z = t.find('\n', a); if (z == std::string::npos) z = t.size(); std::string l = t.substr(a, z - a); a = z + 1; while (!l.empty() && isspace((u8)l.back())) l.pop_back(); if (l.compare(0, 5, "name ") == 0) PJ.name = l.substr(5); const size_t q = l.find(" = "); if (l.compare(0, 7, "script ") == 0 && q != std::string::npos && PjGood(l.substr(q + 3))) PJ.script[atoi(l.c_str() + 7)] = l.substr(q + 3); }
    McSetRoot(r, r->get("name", PJ.name.c_str())); MF.path = dir + "\\board.xml"; MF.head = h; MF.inBlock = false; MF.block = 0; PjLook(true); PjSync(); MF.dirty = false; S.gotoTab = TAB_MAKE; PJ.fresh = true; return true;
}
// Turns the board that is open into a project: its scripts become files.
static bool PjNew(const std::string& dir, const std::string& name) {
    if (IsFile(dir + "\\project.txt")) { Toast("There is already a project in " + dir); return false; } if (IsFolder(dir) && !ListFolder(dir).empty()) { Toast(dir + " is not empty"); return false; }
    upd::MakeFolders(Wide(dir + "\\src")); if (!IsFolder(dir + "\\src")) { Toast("Could not make " + dir); return false; } PjClose(); PJ.dir = dir; PJ.name = name; MF.path = dir + "\\board.xml"; MF.inBlock = false; MF.block = 0; PjSync(); return true;
}
static bool PjBin(const std::string& path) { std::wstring w = Wide(path); w.push_back(0); SHFILEOPSTRUCTW o{}; o.wFunc = FO_DELETE; o.pFrom = w.c_str(); o.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI; return SHFileOperationW(&o) == 0 && !o.fAnyOperationsAborted; }
// Another name for a file, also in every require that asks for it. Those files are written too, because the file has moved on the disk already.
static bool PjRename(const std::string& a, const std::string& b) {
    if (a == b || !PJ.files.count(a)) return false; if (!PjGood(b)) { Toast("That name does not work: letters, numbers and _, folders with /, .lua at the end"); return false; } if (PJ.files.count(b) || (IsFile(PjFull(b)) && Lower(a) != Lower(b))) { Toast(b + " exists already"); return false; }
    PjFile f = PJ.files[a]; if (f.time) { upd::MakeFolders(Wide(FolderOf(PjFull(b)))); if (!MoveFileExW(Wide(PjFull(a)).c_str(), Wide(PjFull(b)).c_str(), 0)) { Toast(Fmt("Could not rename it (error %lu)", GetLastError())); return false; } if (a.find('/') != std::string::npos) RemoveDirectoryW(Wide(FolderOf(PjFull(a))).c_str()); } PJ.files.erase(a); PJ.files[b] = f; for (auto& s : PJ.script) if (s.second == a) s.second = b;
    int n = 0; const std::string ma = PjModule(a), mb = PjModule(b); for (auto& k : PJ.files) { const bool was = k.second.dirty(); for (const char* q : {"\"", "'"}) { const std::string x = q + ma + q; std::string& t = k.second.text; for (size_t i = t.find(x); i != std::string::npos; i = t.find(x, i + 1)) { size_t p = i; while (p && (t[p - 1] == '(' || t[p - 1] == ' ')) --p; if (p >= 7 && t.compare(p - 7, 7, "require") == 0) { t.replace(i + 1, ma.size(), mb); ++n; } } } if (!was && k.second.dirty()) PjWrite(k.first, k.second); } if (n) Toast(n == 1 ? "Renamed, and changed the require line" : Fmt("Renamed, and changed %d require lines", n)); ++PJ.stamp; MF.dirty = true; return true;
}
