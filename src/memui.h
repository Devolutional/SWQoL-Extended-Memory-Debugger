// The Memory tab: view of the game's memory, and editing it. Included by main.cpp.
#pragma once
#include "hand.h"
#include "npc.h"
#include "post.h"
#include "rights.h"
// A number box that only counts once you are done typing: Enter, Tab or clicking elsewhere.
// A box for any number. Takes decimals, also with a comma. True once typing is finished.
static bool TypeNumber(const char* id, const std::string& now, double& out) {
    static std::string hold; static ImGuiID of = 0; const ImGuiID me = ImGui::GetID(id); char b[64]; snprintf(b, sizeof b, "%s", of == me ? hold.c_str() : now.c_str());
    ImGui::InputText(id, b, sizeof b, ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_CharsScientific); if (ImGui::IsItemActive()) { of = me; hold = b; }
    const bool done = ImGui::IsItemDeactivatedAfterEdit(); if (!ImGui::IsItemActive() && of == me) of = 0;
    if (!done) return false; for (char& c : b) if (c == ',') c = '.';
    char* e; const double v = strtod(b, &e); if (e == b || !std::isfinite(v)) return false; out = v; return true;
}
// A number whose type the code does not tell: decimals have bit patterns that would be absurd as whole numbers.
static bool LooksDecimal(u32 raw) { float f; memcpy(&f, &raw, 4); const int i = (int)raw; return raw && (i > 2000000 || i < -2000000) && std::isfinite(f) && fabsf(f) > 1e-7f && fabsf(f) < 1e9f; }
static bool TypeInt(const char* id, int& v) { static int typed; int x = v; if (ImGui::InputInt(id, &x, 0, 0)) typed = x; if (!ImGui::IsItemDeactivatedAfterEdit()) return false; v = typed; return true; }
static bool TypeFloat(const char* id, float& v) { static float typed; float x = v; if (ImGui::InputFloat(id, &x, 0, 0, "%.4g")) typed = x; if (!ImGui::IsItemDeactivatedAfterEdit()) return false; v = typed; return true; }
static Hand gHand;          // values held inside the game, and calls to its own functions
static NpcTools gNpcTools;
enum MemType { MT_HEX8, MT_I32, MT_F32, MT_U32, MT_U8, MT_I16, MT_I64, MT_F64, MT_BYTES, MT_TEXT };
static const char* const kMemType[] = {"8 bytes, hex", "Int32", "Float", "UInt32", "Byte", "Int16", "Int64", "Double", "Bytes, hex", "Text"};
static int MemSize(int t) { static const int n[] = {8, 4, 4, 4, 1, 2, 8, 8, 0, 0}; return n[t]; }

static std::string MemText(int t, const u8* b, size_t n) {
    auto get = [&](auto v) { memcpy(&v, b, sizeof v); return v; };
    switch (t) {
        case MT_HEX8: return Fmt("%016llX", (unsigned long long)get(u64()));
        case MT_I32: return Fmt("%d", get(int())); case MT_U32: return Fmt("%u", get(u32()));
        case MT_F32: return Fmt("%.9g", get(float())); case MT_F64: return Fmt("%.17g", get(double()));
        case MT_U8: return Fmt("%d", b[0]); case MT_I16: return Fmt("%d", get(int16_t())); case MT_I64: return Fmt("%lld", get((long long)0));
        case MT_TEXT: { std::string s; for (size_t i = 0; i < n && b[i] >= 32 && b[i] < 127; ++i) s += (char)b[i]; return s; }
    }
    std::string s; for (size_t i = 0; i < n; ++i) s += Fmt(i ? " %02X" : "%02X", b[i]); return s;
}
// Turns what was typed into bytes. Returns the reason when it can't.
static std::string MemParse(int t, std::string s, std::vector<u8>& out) {
    out.clear();
    if (t == MT_TEXT) { out.assign(s.begin(), s.end()); return s.empty() ? "Type some text" : ""; }
    while (!s.empty() && isspace((u8)s.back())) s.pop_back();
    size_t i = 0; while (i < s.size() && isspace((u8)s[i])) ++i; s = s.substr(i);
    if (s.empty()) return "Type a value";
    if (t == MT_BYTES || t == MT_HEX8) {
        if (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s = s.substr(2);
        std::string h; for (char c : s) { if (isspace((u8)c)) continue; if (!isxdigit((u8)c)) return "Only the digits 0-9 and A-F"; h += c; }
        if (t == MT_HEX8) { if (h.size() > 16) return "At most 16 digits"; u64 v = strtoull(h.c_str(), nullptr, 16); out.resize(8); memcpy(&out[0], &v, 8); return ""; }
        if (h.size() % 2) return "Two digits per byte";
        for (size_t k = 0; k < h.size(); k += 2) out.push_back((u8)strtoul(h.substr(k, 2).c_str(), nullptr, 16));
        return "";
    }
    char* e = nullptr; errno = 0;
    out.resize(MemSize(t));
    if (t == MT_F32 || t == MT_F64) {
        for (char& c : s) if (c == ',') c = '.';
        double d = strtod(s.c_str(), &e); float f = (float)d;
        if (*e) return "Not a number";
        if (t == MT_F32) memcpy(&out[0], &f, 4); else memcpy(&out[0], &d, 8);
        return "";
    }
    bool hex = s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
    long long v = hex ? (long long)strtoull(s.c_str(), &e, 16) : strtoll(s.c_str(), &e, 10);
    if (*e || errno) return "Not a whole number";
    int bits = MemSize(t) * 8;
    if (bits < 64) {
        long long hi = (1ll << bits) - 1, lo = t == MT_U8 || t == MT_U32 ? 0 : -(1ll << (bits - 1));
        if (!hex && t != MT_U8 && t != MT_U32) hi = (1ll << (bits - 1)) - 1;
        if (v < lo || v > hi) return Fmt("From %lld to %lld", lo, hi);
    }
    memcpy(&out[0], &v, out.size());
    return "";
}

// What a page changes, which decides who may change it on somebody else's server.
//   ED_SHARED: things the game passes on to the server, or that could be. Needs admin rights there.
//   ED_MENU:   time, weather and settings. Like the game: admins, or everybody if the server leaves its settings menu open.
//   ED_COPY:   vehicles. The server has the real ones, so this only changes the copy on this PC.
enum { ED_SHARED, ED_MENU, ED_COPY };
static int gEdit = ED_SHARED;
struct EditScope { int was; explicit EditScope(int e) : was(gEdit) { gEdit = e; } ~EditScope() { gEdit = was; } EditScope(const EditScope&) = delete; };
static Post gPost;         // requests to the server, as a guest

static void MemPost(u64 a, u64 obj);
struct MemEdit { int scope = gEdit; u64 addr; std::vector<u8> was, now; int type; std::string what; bool hold = false; u64 owner = 0, vt = 0, veh = 0; u64 idAt = 0; u32 id = 0; };  // idAt: objects without a function table are known by their ID
static struct {
    bool on = false; HANDLE h = nullptr; DWORD pid = 0;
    std::vector<MemEdit> done;       // newest last
    u64 cell = 0; int type = 0; char text[512] = ""; bool focus = false;   // the value being typed in the table
    u64 popAddr = 0; int popOff = 0, popType = MT_F32; char popText[512] = ""; bool popHold = false, popOpen = false, popFill = false; std::string popErr;
} ME;

static bool gEditWant = false;   // the switch in the bottom bar. It stays on when the game restarts
static void MemClose() { gEditWant = false; gPost.clear(); gHand.close(S.proc.get()); if (ME.h) CloseHandle(ME.h); ME.h = nullptr; ME.on = false; W.guard = false; ME.cell = 0; for (auto& e : ME.done) e.hold = false; }
static std::string MemOpen() {
    if (!S.proc) return "The game is not running";
    ME.h = OpenProcess(PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION | PROCESS_QUERY_INFORMATION, FALSE, S.proc->pid);
    if (!ME.h) return GetLastError() == ERROR_ACCESS_DENIED ? "Access denied. Run this tool as administrator" : Fmt("Could not open the game for writing, error %lu", GetLastError());
    ME.pid = S.proc->pid; ME.on = gEditWant = true; W.guest = -1; W.guard = true;
    return "";
}
// Why nothing can be written right now, or empty.
static std::string MemBlocked() {
    if (!ME.on || !ME.h) return "Editing is off";
    if (W.guest < 0) return "Waiting for a running world";
    if (W.guest == 1 && gEdit != ED_COPY && !(gEdit == ED_MENU && W.menuOpen)) return "The host has to tick \"Guests may edit\" on the Player page, or type ?add_admin " + (W.myPeer >= 0 ? std::to_string(W.myPeer) : "and your number");
    return "";
}
// The game's own tables of guns and shells are in read-only memory. Pages that edit them name the range here.
static std::vector<std::pair<u64, u64>> gMemTables;
static std::string MemPut(u64 a, const std::vector<u8>& b) {
    std::string why = MemBlocked(); if (!why.empty()) return why;
    for (auto& t : gMemTables) if (a >= t.first && a + b.size() <= t.first + t.second) {
        DWORD was = 0; SIZE_T n = 0;
        MEMORY_BASIC_INFORMATION m{}; if (!VirtualQueryEx(ME.h, (LPCVOID)a, &m, sizeof m) || m.State != MEM_COMMIT || (m.Protect & 0xF0)) return "This is not a table";   // never code
        if (!VirtualProtectEx(ME.h, (LPVOID)a, b.size(), PAGE_READWRITE, &was)) return Fmt("Writing failed, error %lu", GetLastError());
        BOOL ok = WriteProcessMemory(ME.h, (LPVOID)a, b.data(), b.size(), &n);
        DWORD x; VirtualProtectEx(ME.h, (LPVOID)a, b.size(), was, &x);
        return ok && n == b.size() ? "" : "Writing failed";
    }
    for (u64 p = a; p < a + b.size();) {  // data only: never the game's code or its constants
        MEMORY_BASIC_INFORMATION m{};
        if (!VirtualQueryEx(ME.h, (LPCVOID)p, &m, sizeof m) || m.State != MEM_COMMIT) return "This address is not in use";
        if (!(m.Protect & (PAGE_READWRITE | PAGE_WRITECOPY)) || (m.Protect & PAGE_GUARD)) return "This is read-only memory";
        p = (u64)m.BaseAddress + m.RegionSize;
    }
    SIZE_T n = 0;
    if (!WriteProcessMemory(ME.h, (LPVOID)a, b.data(), b.size(), &n) || n != b.size()) return Fmt("Writing failed, error %lu", GetLastError());
    return "";
}
static bool MemWrite(u64 a, int type, const std::string& text, bool hold, std::string& err) {
    std::vector<u8> b;
    err = MemParse(type, text, b); if (!err.empty()) return false;
    MemEdit e; e.addr = a; e.type = type; e.now = b; e.was.resize(b.size()); e.hold = hold;
    if (!S.proc || !S.proc->read(a, e.was.data(), b.size())) { err = "This address is not readable"; return false; }
    // To notice later that this memory belongs to something else: the object on display, and the vehicle it was opened from.
    u64 base = S.memLast; if (S.proc->classOf(S.proc->ptr(base))) { e.owner = base; e.vt = S.proc->ptr(base); }
    if (S.live.veh) e.veh = S.live.veh->bodies[0].addr;
    if (hold && !e.owner && !e.veh) { err = "Can't be held: nothing here tells when the game frees this memory"; return false; }
    err = MemPut(a, b); if (!err.empty()) return false;
    std::string o = Describe(base); if (auto* c = S.proc->classOf(S.proc->ptr(base))) o = c->cls;
    e.what = a >= base && a < base + S.memSize ? Fmt("+%llX", (unsigned long long)(a - base)) + (e.owner ? " " + o : "") : "";
    for (auto& k : ME.done) if (k.hold && k.addr < a + b.size() && a < k.addr + k.now.size()) k.hold = false;
    ME.done.push_back(e); MemPost(a, 0);
    if (ME.done.size() > 200) ME.done.erase(ME.done.begin());
    return true;
}
// One value of a known object, from a page that shows it. owner: something with a function table. idAt: where the ID of an object in the world is.
static bool MemSet(u64 a, int type, const void* v, size_t n, const std::string& what, u64 owner, u64 idAt = 0, bool hold = false, u64 veh = 0) {
    MemEdit e; e.veh = veh; e.addr = a; e.type = type; e.now.assign((const u8*)v, (const u8*)v + n); e.was.resize(n); e.what = what; e.hold = hold; e.owner = owner; e.idAt = idAt;
    if (!S.proc || !S.proc->read(a, e.was.data(), n)) { Toast("This is gone"); return false; }
    if (owner) e.vt = S.proc->ptr(owner);
    if (idAt) e.id = S.proc->rd<u32>(idAt);
    std::string err = MemPut(a, e.now); if (!err.empty()) { Toast(err); return false; }
    MemPost(a, idAt ? idAt - WL::O_ID : 0);
    for (auto& k : ME.done) if (k.addr < a + n && a < k.addr + k.now.size()) {
        if (&k == &ME.done.back() && k.addr == a && k.now.size() == n && k.what == what) { k.now = e.now; k.hold = hold; return true; }  // still the same change, such as a dragged number
        k.hold = false;
    }
    ME.done.push_back(e);
    if (ME.done.size() > 200) ME.done.erase(ME.done.begin());
    return true;
}
// A change the game makes itself, so Undo knows what was there.
static void MemNote(u64 a, int type, const void* v, size_t n, const std::string& what, u64 idAt) {
    MemEdit e; e.addr = a; e.type = type; e.now.assign((const u8*)v, (const u8*)v + n); e.was.resize(n); e.what = what; e.idAt = idAt;
    if (!S.proc || !S.proc->read(a, e.was.data(), n) || e.was == e.now) return;
    e.id = S.proc->rd<u32>(idAt); ME.done.push_back(e);
}
template <class T> static bool MemSetT(u64 a, int type, T v, const std::string& what, u64 owner, u64 idAt = 0, bool hold = false, u64 veh = 0) { return MemSet(a, type, &v, sizeof v, what, owner, idAt, hold, veh); }
static MemEdit* MemHeld(u64 a) { for (auto& e : ME.done) if (e.hold && e.addr == a) return &e; return nullptr; }
// "Keep" checkbox for one value: writes it every frame from then on.
static void MemKeep(u64 a, int type, size_t n, const std::string& what, u64 owner, u64 idAt = 0, u64 veh = 0) {
    MemEdit* h = MemHeld(a); bool on = h != nullptr;
    if (ImGui::Checkbox("##keep", &on)) { if (h) h->hold = false; else { std::vector<u8> b(n); if (S.proc && S.proc->read(a, b.data(), n)) MemSet(a, type, b.data(), n, what, owner, idAt, true, veh); } }
    Tip("Keeps writing this value, against the game and addons changing it.");
}
// Whether the object that was edited is still there.
static bool MemStillThere(const MemEdit& e) {
    if (!S.proc || S.proc->pid != ME.pid) return false;
    if (e.idAt && S.proc->rd<u32>(e.idAt) != e.id) return false;
    if (e.owner && S.proc->ptr(e.owner) != e.vt && S.proc->classOf(S.proc->ptr(e.owner)) != S.proc->classOf(e.vt)) return false;   // a held port has a table of its own
    if (!e.veh) return true;
    if (S.snap) for (auto& v : S.snap->vehicles) if (v->bodies[0].addr == e.veh) return true;
    return false;
}
static std::string SpawnTick(); static std::string PostTick(); static std::string OpenTick();
// Once per frame, on every tab.
static void MemHold() {
    if (!ME.on) { if (gEditWant && S.proc) { const std::string e = MemOpen(); if (!e.empty()) { gEditWant = false; Toast(e); } } return; }
    if (!S.proc || S.proc->pid != ME.pid) { MemClose(); ME.done.clear(); gEditWant = true; return; }
    { EditScope copy(ED_COPY); if (!MemBlocked().empty()) return; }
    { static double at = 0; if (ImGui::GetTime() - at > 0.5) { at = ImGui::GetTime(); if (int n = gHand.tidy(*S.proc)) Toast(Fmt("Let go of %d input%s: the vehicle is gone", n, n == 1 ? "" : "s")); } }
    { std::string r = gHand.poll(*S.proc); if (!r.empty()) Toast(r); }
    { std::string r = SpawnTick(); if (r.empty()) r = PostTick(); if (r.empty()) r = OpenTick(); if (!r.empty()) Toast(r); }
    for (auto& e : ME.done) if (e.hold) { EditScope s(e.scope); if (MemStillThere(e) && MemPut(e.addr, e.now).empty()) continue; e.hold = false; Toast("Stopped holding " + e.what + ": the object is gone"); }
}
static void MemUndo(size_t i) {
    auto e = ME.done[i];
    if (!MemStillThere(e)) { Toast("Not undone: the object is gone"); ME.done.erase(ME.done.begin() + i); return; }
    ME.done[i].hold = false; EditScope s(e.scope);
    std::string err = MemPut(e.addr, e.was);
    if (!err.empty()) { Toast(err); return; }
    MemPost(e.addr, e.idAt ? e.idAt - WL::O_ID : 0);
    ME.done.erase(ME.done.begin() + i);
}

static void ServerButton(); static void LetGoButton();
// What a page says about editing here: nothing, unless it works differently than expected. The switch itself is in the bottom bar.
static void EditNote() {
    const bool line = ImGui::GetCurrentWindow()->DC.IsSameLine; const std::string why = ME.on ? MemBlocked() : "";
    if (!ME.on || (why.empty() && W.guest <= 0)) { if (line) ImGui::NewLine(); return; }
    if (!why.empty()) { ImGui::TextColored(W.guest == 1 ? cBad : cWarn, "%s", why.c_str()); return; }
    ImGui::TextColored(cWarn, "%s", gEdit == ED_COPY ? "Only on your PC" : W.own.pid ? "Your server" : "Guest"); Tip(gEdit == ED_COPY ? "The server has the real vehicles. What you change here changes the copy on this PC: what you see and hear, and what your screens and microcontrollers show. The server's next update of a value puts it back." : "What the game can pass on goes to the server: time, weather, settings, health, items and your position. The rest changes on your PC only."); if (W.own.pid) ServerButton();
}
static void EditSwitch() { if (gEditWant) { MemClose(); return; } gEditWant = true; if (!S.proc) return; const std::string e = MemOpen(); if (!e.empty()) { gEditWant = false; Toast(e); } }
// The switch for the whole window, in the bottom bar. Returns its width when only asked for that.
static float EditBar(bool measure = false) {
    const float fs = ImGui::GetFontSize(), gap = fs * .3f; int held = 0; for (auto& e : ME.done) held += e.hold;
    const std::string chg = Fmt("Changes (%d)%s", (int)ME.done.size(), held ? Fmt(", %d held", held).c_str() : ""); const float wChg = ME.done.empty() ? 0 : ImGui::CalcTextSize(chg.c_str()).x + fs, wGo = gHand.pins.empty() ? 0 : ImGui::CalcTextSize(Fmt("Let go of all (%d)", (int)gHand.pins.size()).c_str()).x + fs, wSw = fs * 7.6f;
    const float all = wSw + (wChg ? wChg + fs * 3 + gap * 2 : 0) + (wGo ? wGo + gap : 0); if (measure) return all;
    if (wGo) { LetGoButton(); ImGui::SameLine(0, gap); }
    if (wChg) {
        if (ImGui::Button("Undo", ImVec2(fs * 3, 0))) MemUndo(ME.done.size() - 1); Tip("Puts the previous value back."); ImGui::SameLine(0, gap);
        if (ImGui::Button((chg + "###chg").c_str(), ImVec2(wChg, 0))) ImGui::OpenPopup("changes"); ImGui::SetNextWindowPos(ImVec2(ImGui::GetItemRectMax().x, ImGui::GetItemRectMin().y - fs * .5f), ImGuiCond_Always, ImVec2(1, 1));
    }
    ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(ImGui::GetFontSize() * 52, ImGui::GetFontSize() * 26));
    if (ImGui::BeginPopup("changes")) {
        int undo = -1;
        if (ImGui::BeginTable("ct", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableSetupColumn("Address"); ImGui::TableSetupColumn("Where"); ImGui::TableSetupColumn("Before"); ImGui::TableSetupColumn("Written"); ImGui::TableSetupColumn("Hold"); ImGui::TableSetupColumn("");
            ImGui::TableHeadersRow();
            for (int i = (int)ME.done.size() - 1; i >= 0; --i) {
                auto& e = ME.done[i];
                ImGui::PushID(i); ImGui::TableNextRow();
                ImGui::TableNextColumn(); if (Link(HexA(e.addr), 0)) OpenMemory(e.addr);
                ImGui::TableNextColumn(); ImGui::TextUnformatted(e.what.c_str());
                ImGui::TableNextColumn(); ImGui::TextUnformatted(MemText(e.type, e.was.data(), e.was.size()).substr(0, 40).c_str());
                ImGui::TableNextColumn(); ImGui::TextUnformatted(MemText(e.type, e.now.data(), e.now.size()).substr(0, 40).c_str());
                ImGui::TableNextColumn(); ImGui::Checkbox("##h", &e.hold); Tip("Keeps writing this value, for values that the game sets again every tick.");
                ImGui::TableNextColumn(); if (ImGui::SmallButton("Undo")) undo = i;
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        if (undo >= 0) MemUndo(undo);
        if (ME.done.empty()) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (wChg) ImGui::SameLine(0, gap);
    const bool on = gEditWant, waits = on && !MemBlocked().empty(); const ImVec4 c = waits ? cWarn : cGood;
    ImGui::PushStyleColor(ImGuiCol_Button, on ? ImVec4(c.x, c.y, c.z, .22f) : ImGui::GetStyleColorVec4(ImGuiCol_FrameBg)); ImGui::PushStyleColor(ImGuiCol_Text, on ? c : ImGui::GetStyleColorVec4(ImGuiCol_Text));
    if (ImGui::Button(on ? "Editing is on###edit" : "Enable editing###edit", ImVec2(wSw, 0)) || ImGui::IsKeyPressed(ImGuiKey_F2, false)) EditSwitch();
    ImGui::PopStyleColor(2);
    Tip("F2. Lets every page change the running game. Switching it off lets go of everything that is held.%s%s\n\nA wrong value can crash the game or break the vehicle, so save first. On somebody else's server vehicles change only on your PC, everything else needs admin rights there.", waits ? "\n\nNot yet: " : "", waits ? S.proc ? MemBlocked().c_str() : "the game is not running" : "");
    return all;
}
// One value in the table. Double-click to type over it.
static void MemCell(u64 a, int type, const u8* b, const std::string& shown, bool dim, float width) {
    if (width < 0) width = ImGui::GetContentRegionAvail().x;
    if (ME.on && ME.cell == a && ME.type == type) {
        ImGui::SetNextItemWidth(width);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2, 0));
        bool first = ME.focus; if (first) ImGui::SetKeyboardFocusHere();
        bool enter = ImGui::InputText("##ed", ME.text, sizeof ME.text, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        ImGui::PopStyleVar(); ME.focus = false;
        if (enter) { std::string err; if (MemWrite(a, type, ME.text, false, err)) ME.cell = 0; else { Toast(err); ME.focus = true; } }
        else if (!first && ImGui::IsItemDeactivated()) ME.cell = 0;  // Escape, or a click elsewhere
        return;
    }
    ImGui::PushStyleColor(ImGuiCol_Text, dim ? cDim : ImGui::GetStyleColorVec4(ImGuiCol_Text));
    if (!ME.on) ImGui::TextUnformatted(shown.c_str());
    else {
        ImGui::PushID((int)(type * 16 + (a & 15)));
        if (ImGui::Selectable(shown.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(width, 0)) && ImGui::IsMouseDoubleClicked(0)) {
            ME.cell = a; ME.type = type; ME.focus = true; snprintf(ME.text, sizeof ME.text, "%s", MemText(type, b, MemSize(type)).c_str());
        }
        ImGui::PopID();
    }
    ImGui::PopStyleColor();
}
static void MemPopup() {
    if (ME.popOpen) { ME.popOpen = false; ImGui::OpenPopup("memrow"); }
    if (!ImGui::BeginPopup("memrow")) return;
    u64 a = ME.popAddr + ME.popOff;
    if (ImGui::MenuItem("Copy address")) ImGui::SetClipboardText(HexA(ME.popAddr).c_str());
    if (!ME.on) { ImGui::TextDisabled("Enable editing at the bottom of the window to change it"); ImGui::EndPopup(); return; }
    ImGui::Separator();
    const float fs = ImGui::GetFontSize();
    ImGui::SetNextItemWidth(fs * 11);
    if (ImGui::BeginCombo("Type", kMemType[ME.popType])) { for (int t = 0; t < 10; ++t) if (ImGui::Selectable(kMemType[t], t == ME.popType)) { ME.popType = t; ME.popFill = true; } ImGui::EndCombo(); }
    ImGui::SetNextItemWidth(fs * 11);
    if (ImGui::BeginCombo("Start", Fmt("%s", HexA(a).c_str()).c_str())) { for (int o = 0; o < 8; ++o) if (ImGui::Selectable(HexA(ME.popAddr + o).c_str(), o == ME.popOff)) { ME.popOff = o; ME.popFill = true; } ImGui::EndCombo(); }
    if (ME.popFill) {
        a = ME.popAddr + ME.popOff; ME.popFill = false; ME.popErr.clear();
        u8 b[64] = {}; int n = MemSize(ME.popType) ? MemSize(ME.popType) : ME.popType == MT_TEXT ? 63 : 8;
        S.proc->readLoose(a, b, n);
        snprintf(ME.popText, sizeof ME.popText, "%s", MemText(ME.popType, b, n).c_str());
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(fs * 16);
    bool go = ImGui::InputText("Value", ME.popText, sizeof ME.popText, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    if (ME.popType == MT_TEXT) ImGui::TextColored(cDim, "Writes exactly these letters. Longer text runs into what follows.");
    ImGui::Checkbox("Hold it", &ME.popHold); Tip("Keeps writing this value, for values that the game sets again every tick. Stops when the object is gone.");
    ImGui::SameLine(); go |= ImGui::Button("Write");
    if (go && MemWrite(a, ME.popType, ME.popText, ME.popHold, ME.popErr)) ImGui::CloseCurrentPopup();
    if (!ME.popErr.empty()) ImGui::TextColored(cBad, "%s", ME.popErr.c_str());
    ImGui::EndPopup();
}

