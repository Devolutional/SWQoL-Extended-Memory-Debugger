// The microcontroller that is open, from a file or from a block of an opened vehicle: reading, saving, undo. The page is in mcmakeui.h.
// Included by main.cpp.
#pragma once

static struct McFileUi {
    XPtr root; std::string path, head, name; bool dirty = false, inBlock = false; u64 block = 0;   // block: of the vehicle on the Block map it belongs to
    std::vector<XPtr> undo, redo;
} MF;

static void PjClose(); static bool PjOpen(const std::string& dir);   // mcproject.h
static void McSetRoot(XPtr r, const std::string& name) { MF.root = r; MF.name = name; MF.dirty = false; MF.undo.clear(); MF.redo.clear(); }
static void McOpenFile(const std::string& path) {
    if (IsFile(FolderOf(path) + "\\project.txt") && (Lower(FileName(path)) == "board.xml" || Lower(FileName(path)) == "project.txt")) { PjOpen(FolderOf(path)); return; }
    std::string s, e, h; if (!ReadAll(path, s)) { Toast("The file can't be read"); return; }
    XPtr r = XParser::parse(s, &e, &h); if (!r) { Toast(FileName(path) + ": " + e); return; } if (r->tag != "microprocessor") { Toast(FileName(path) + " is not a microcontroller"); return; }
    PjClose(); McSetRoot(r, r->get("name", BareName(path).c_str())); MF.path = path; MF.head = h; MF.inBlock = false; MF.block = 0; S.gotoTab = TAB_MAKE;
}
void McOpenFromBlock(u64 a) {
    int b, i; if (!BU.f.find(a, b, i)) return; XNode* o = VFile::o(BU.f.now.bodies[b][i]); XNode* m = o ? o->child("microprocessor_definition") : nullptr; if (!m) return;
    PjClose(); McSetRoot(m->copy(), m->get("name")); MF.path.clear(); MF.inBlock = true; MF.block = a; S.gotoTab = TAB_MAKE;
}
static void McKeep() { MF.undo.push_back(MF.root->copy()); if (MF.undo.size() > 60) MF.undo.erase(MF.undo.begin()); MF.redo.clear(); MF.dirty = true; }
static XPtr McForGame(XPtr r, std::string& why, bool plain);   // mcmakeui.h
static bool McSave(bool as) {
    std::string why; XPtr out = McForGame(MF.root, why, false); if (!out) { Toast(why); return false; }
    if (MF.inBlock && !as) {   // back into the vehicle
        int b, i; if (!BU.f.find(MF.block, b, i)) { Toast("The block it came from is gone. Use Save as."); return false; }
        BU.f.keep("microcontroller"); XPtr c = BU.f.now.bodies[b][i]->copy(); XNode* o = VFile::o(c); for (auto& k : o->kids) if (k->tag == "microprocessor_definition") { k = out; if (auto* g = k->child("group")) for (const char* q : {"component_states", "component_bridge_states", "group_states"}) if (auto* c = g->child(q)) g->drop(c); break; } BuPut(b, i, c, MF.block); MF.block = (u64)c.get(); MF.dirty = false; Toast("Put into " + BU.f.name + ". Save the vehicle to keep it."); return true;
    }
    std::string p = MF.path; if (as || p.empty()) p = AskFile(true, L"Stormworks microcontroller\0*.xml\0", gPlaces.data + "\\microprocessors", SafeName(MF.name) + ".xml", L"xml"); if (p.empty()) return false;
    XPtr r = out; if (r->tag != "microprocessor") { r = r->copy(); r->tag = "microprocessor"; }
    const std::string copy = BackUp(p), e = WriteAll(p, (MF.head.empty() ? "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n" : MF.head + "\n") + r->str(0)); if (!e.empty()) { Toast(e); return false; }
    if (!MF.inBlock) { MF.path = p; MF.dirty = false; } Toast("Saved " + FileName(p) + (copy.empty() ? "" : ". The old one is " + copy) + (why.empty() ? "" : "\n" + why)); return true;
}
