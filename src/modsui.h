// Component mods: opening the blocks of the game and of mods, and saving a changed one into a mod of your own. The page is studio.h.
// Included by main.cpp.
#pragma once

static struct ModUi {
    int mod = -2; std::string find, findBlock, findAttr; bool all = false;               // mod: -1 the game's own blocks
    bool open = false, dirty = false, isBin = false; std::string path, key, newKey, from; int fromMod = -1; Pack pack; XPtr xml; std::string head, text, textError; bool textFresh = false;
    std::string script; int scriptFile = -1; int tab = -1; std::string name = "My blocks", author; std::map<std::string, std::string> usual; std::shared_ptr<const BlockIndex> usualOf;
    struct Step { std::string xml; std::vector<Pack::File> files; }; std::vector<Step> undo, redo; Step was; int edit = 0, marked = -1;   // edit: grows with every change
    std::shared_ptr<Vehicle> pic; Map3D view; BlockArt art; Orbit cam; int picVersion = 0, picShown = -1; std::string picError;
} MO;

static void ModChanged() { MO.dirty = true; ++MO.edit; MO.pack.xml = (MO.head.empty() ? "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n" : MO.head + "\n") + MO.xml->str(0); MO.textFresh = false; ++MO.picVersion; }
static bool ModLoad(const std::string& path, const std::string& key, bool bin, int mod, const std::string& from) {
    std::string s, e; if (!ReadAll(path, s)) { Toast("The file can't be read"); return false; }
    Pack p; if (bin) { e = Pack::read(s, BareName(path), p); if (!e.empty()) { Toast(FileName(path) + ": " + e); return false; } } else { p.xml = s; p.key = key; }
    std::string h; XPtr x = XParser::parse(p.xml, &e, &h); if (!x) { Toast(FileName(path) + ": " + e); return false; } if (x->tag != "definition") { Toast(FileName(path) + " is not a block definition"); return false; }
    MO.open = true; MO.dirty = false; MO.isBin = bin; MO.path = path; MO.key = MO.newKey = bin ? p.key : key; if (bin && p.old) MO.newKey = p.key; MO.pack = std::move(p); MO.xml = x; MO.undo.clear(); MO.redo.clear(); MO.marked = -1; MO.head = h; MO.textFresh = false; MO.scriptFile = -1; MO.fromMod = mod; MO.from = from; ++MO.picVersion; MO.cam = Orbit(); return true;
}
void ModOpenPath(const std::string& p) {
    S.gotoTab = TAB_MODS; auto ix = gLib.index(); std::string f = IsFolder(p) ? p : FolderOf(p); const std::string low = Lower(p);
    if (ix) { for (auto& d : ix->defs) if (Lower(d.path) == low) { MO.mod = d.mod; ModLoad(d.path, d.key, d.bin, d.mod, ix->from(d)); return; } if (IsFolder(p) || EndsWith(p, "mod.xml")) for (int m = 0; m < (int)ix->mods.size(); ++m) if (Lower(ix->mods[m].folder) == Lower(f)) { MO.mod = m; MO.open = false; return; } }
    if (EndsWith(p, ".bin") || EndsWith(p, ".xml")) { if (!EndsWith(p, "mod.xml")) ModLoad(p, BareName(p), EndsWith(p, ".bin"), -1, "a file"); else Toast("Only mods in your workshop and data\\mods folders are listed. Open one of its .bin files instead."); }
}
static void ModBounds();   // studio.h
// Writes the block. own: into a mod of your own, else over the file it came from.
static void ModSave(bool own) {
    auto ix = gLib.index(); Pack p = MO.pack; std::string to = MO.path, key; if (MO.newKey == MO.key) key = MO.key; else for (char c : MO.newKey) if (isalnum((u8)c) || c == '_' || c == '-') key += c; if (key.empty()) { Toast("The block needs a key"); return; }
    if (own) {
        std::string dir = gPlaces.data + "\\mods\\" + SafeName(MO.name); if (ix) for (auto& m : ix->mods) if (m.local && m.name == MO.name) dir = m.folder;   // a folder need not be called like its mod
        for (const std::string& d : {gPlaces.data + "\\mods", dir, dir + "\\data", dir + "\\data\\components"}) CreateDirectoryW(Wide(d).c_str(), nullptr);
        if (!IsFile(dir + "\\mod.xml")) { XNode m; m.tag = "mod"; m.set("name", MO.name); m.set("author", MO.author); m.set("desc", "Made with SWQoL + Memory Live Editor"); const std::string e = WriteAll(dir + "\\mod.xml", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n" + m.str(0)); if (!e.empty()) { Toast(e); return; } }
        if (!MO.isBin) {   // a definition with loose files becomes one .bin
            p.files.clear(); std::set<std::string> have; for (auto& a : MO.xml->attr) { const std::string v = XNode::unescape(a.second); if (!(EndsWith(v, ".mesh") || EndsWith(v, ".lua") || EndsWith(v, ".ogg")) || !have.insert(v).second) continue; if (MO.fromMod >= 0 && ix && MO.fromMod < (int)ix->spots.size() && ix->spots[MO.fromMod].count(Lower(v))) p.files.push_back({v, gLib.bytes(MO.key, v)}); }
        }
        p.old = false; p.tail.clear(); p.key = key; to = dir + "\\data\\components\\" + key + ".bin";
    } else if (MO.isBin) { if (p.old) { p.old = false; p.tail.clear(); } p.key = key; }   // the key of an old file is a checksum of it, so a changed one has to carry its key
    ModBounds(); p.xml = MO.pack.xml; const std::string data = own || MO.isBin ? p.write() : p.xml; const std::string copy = BackUp(to), e = WriteAll(to, data); if (!e.empty()) { Toast(e); return; }
    if (!own && MO.isBin) MO.pack = p, MO.key = key; MO.dirty = false; Toast("Saved " + to + (copy.empty() ? "" : ". The old one is " + copy)); if (own) { MO.path = to; MO.isBin = true; MO.pack = p; MO.key = key; } gLib.open(gPlaces, true);
}
