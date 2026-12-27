// What the pages about files share: the library of all blocks, dialogs, text boxes, and putting files into the game. Included by main.cpp.
#pragma once
#include <commdlg.h>
#include "vfile.h"
#include "spawn.h"

static Library gLib; static Places gPlaces; static std::string gGameKnown; static HWND gWindow; static SpawnTool gSpawn;
static std::vector<std::string> gDropped;   // files dragged onto the window

static int GrowText(ImGuiInputTextCallbackData* d) { if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) { auto* s = (std::string*)d->UserData; s->resize(d->BufTextLen); d->Buf = &(*s)[0]; } return 0; }
static bool InputStr(const char* id, std::string& s, ImGuiInputTextFlags f = 0, const char* hint = "") { return ImGui::InputTextWithHint(id, hint, &s[0], s.capacity() + 1, f | ImGuiInputTextFlags_CallbackResize, GrowText, &s); }
static bool InputBox(const char* id, std::string& s, ImVec2 size, ImGuiInputTextFlags f = ImGuiInputTextFlags_AllowTabInput) { return ImGui::InputTextMultiline(id, &s[0], s.capacity() + 1, size, f | ImGuiInputTextFlags_CallbackResize, GrowText, &s); }

static std::string AskFile(bool save, const wchar_t* filter, const std::string& folder, const std::string& name, const wchar_t* ext) {
    wchar_t b[4096] = L""; wcsncpy(b, Wide(name).c_str(), 1000); const std::wstring dir = Wide(folder);
    OPENFILENAMEW o{}; o.lStructSize = sizeof o; o.hwndOwner = gWindow; o.lpstrFilter = filter; o.lpstrFile = b; o.nMaxFile = 4096; o.lpstrInitialDir = dir.empty() ? nullptr : dir.c_str(); o.lpstrDefExt = ext;
    o.Flags = OFN_NOCHANGEDIR | OFN_EXPLORER | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    return (save ? GetSaveFileNameW(&o) : GetOpenFileNameW(&o)) ? Narrow(b) : "";
}
static void ShowInFolder(const std::string& path) { ShellExecuteW(nullptr, L"open", L"explorer.exe", (L"/select,\"" + Wide(path) + L"\"").c_str(), nullptr, SW_SHOWNORMAL); }
static std::string SafeName(std::string s) { for (char& c : s) if (strchr("<>:\"/\\|?*", c) || (u8)c < 32) c = '_'; while (!s.empty() && (s.back() == ' ' || s.back() == '.')) s.pop_back(); return s.empty() ? "unnamed" : s; }

// Follows the running game; without one it asks Steam where the game is.
static void PlacesTick() {
    static std::shared_ptr<Proc> of; static bool first = true;
    if (!first && of == S.proc) return;
    static const std::string kept = [] { wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH); return FolderOf(Narrow(p)) + "\\game_folder.txt"; }(); static std::string wrote;
    if (first) { if (gGameKnown.empty()) { ReadAll(kept, gGameKnown); wrote = gGameKnown; } gPlaces.find(gGameKnown); first = false; }
    of = S.proc;
    if (S.proc) { const std::string g = GameFolder(S.proc); if (IsFolder(g + "\\rom\\data\\definitions")) gPlaces.gameAt(g); }
    if (!gPlaces.game.empty()) { gGameKnown = gPlaces.game; if (wrote != gGameKnown) WriteAll(kept, wrote = gGameKnown); gLib.open(gPlaces); }
}
static bool LibraryLine() {   // false while there is nothing to show
    if (gLib.busy) { ImGui::TextColored(cDim, "Reading all blocks and mods..."); ImGui::SameLine(); ImGui::ProgressBar(gLib.total ? (float)gLib.done / gLib.total : 0, ImVec2(ImGui::GetFontSize() * 10, ImGui::GetTextLineHeight())); }
    if (gLib.index()) return true;
    if (!gLib.busy) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 40); ImGui::TextColored(cWarn, "Stormworks was not found. Start the game once, or show me its stormworks64.exe."); ImGui::PopTextWrapPos();
        if (ImGui::Button("Find stormworks64.exe...")) { const std::string p = AskFile(false, L"Stormworks\0stormworks64.exe\0", "", "", L"exe"); if (!p.empty()) { gPlaces.gameAt(FolderOf(p)); gGameKnown = gPlaces.game; gLib.open(gPlaces); } }
    }
    return false;
}
static u64 AnyCharacter() {   // yours if there is one: the game runs a call right after it moved this character
    if (!S.proc || !gWorld) return 0;
    if (auto* p = gWorld->player(gWorld->mePeer)) if (auto* o = gWorld->obj(p->objId)) if (u64 c = NpcTools::character(*S.proc, *o)) return c;
    for (auto& o : gWorld->objs) if (o.person() && o.active) if (u64 c = NpcTools::character(*S.proc, o)) return c;
    return 0;
}

// Puts a file into the world. At `at` when given, else in front of you.
static std::string SpawnFile(const std::string& text, const std::string& name, const double* at, double up) {
    W.wantWorld = true; if (!S.proc || !gWorld) return "The game is not running, or no world is loaded.";
    if (const std::string why = MemBlocked(); !why.empty()) return why + (ME.on ? "." : ". Turn editing on first (Allow editing).");
    if (W.guest > 0) return "Only the host can put vehicles into the world this way. Save it, and spawn it at a workbench.";
    gNpcTools.find(*S.proc); if (!gNpcTools.ops) return "This version of the game is not known, so this can't be done.";
    const std::string file = "LiveEditor " + SafeName(name), dir = gPlaces.data + "\\vehicles"; const std::string e = WriteAll(dir + "\\" + file + ".xml", text); if (!e.empty()) return e;
    double m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    if (at) { memcpy(m, at, sizeof m); m[13] += up; }
    else { const Ref y = You(*gWorld); if (!y.ok) return "Your position is not known yet."; m[12] = y.pos.x + 12; m[13] = y.pos.y + up; m[14] = y.pos.z; }
    return gSpawn.spawn(gHand, *S.proc, *gWorld, gNpcTools.ops, AnyCharacter(), file, m, "Spawned " + name);
}
static std::string SpawnTick() { return gSpawn.leaving < 0 || !S.proc ? std::string() : gSpawn.tick(gHand, *S.proc, AnyCharacter()); }
