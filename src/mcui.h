// The Microcontrollers page: elements of a board with their values, changing them, and the Lua viewer. Included by main.cpp.
#pragma once
#include "lua.h"

static std::string ElemName(const McElem& e) { return e.io.empty() ? e.cls + Fmt(" #%d", e.id) : e.io + Fmt(" (%s #%d)", e.cls.c_str(), e.id); }

// ---- holding values. A place is a channel of an input: 0 for a number or on/off, else composite: 0 = the on/off channels, 1-32 = the numbers.
static u32 Bits(float f) { u32 u; memcpy(&u, &f, 4); return u; }
static float Float(u32 u) { float f; memcpy(&f, &u, 4); return f; }
// Something that can be held: an input of a microcontroller element, or an input or output of a block.
struct Port { u64 addr; Kind kind; Hand::How how; };
typedef std::vector<Port> Ports;
static Port ElemPort(const McPin& p) { return {p.addr, p.kind, Hand::ELEMENT}; }
static Ports BlockPort(const Slot& s) { return {{s.addr, s.kind, s.output ? Hand::BLOCK_OUT : Hand::BLOCK_IN}}; }
// The inputs a port stands for: itself, or for an output everything that reads it.
static std::vector<int> PortInputs(const Mc& m, int p) {
    std::vector<int> r; auto& q = m.pins[p];
    if (!q.output) { r.push_back(p); return r; }
    auto& e = m.elems[q.elem];
    if (Has(e.cls, "bridge_") && Has(e.cls, "_output")) { if (!e.ins.empty()) r.push_back(e.ins[0]); return r; }  // passes its input on to the vehicle
    for (int i = 0; i < (int)m.pins.size(); ++i) if (m.pins[i].srcPin == p) r.push_back(i);
    return r;
}
static Ports ElemPorts(const Mc& m, const std::vector<int>& in) { Ports r; for (int i : in) r.push_back(ElemPort(m.pins[i])); return r; }
static bool PortHeld(const Ports& in, int word, u32 mask, u32* val = nullptr) {
    if (in.empty()) return false;
    for (auto& q : in) { auto it = gHand.pins.find(q.addr); if (it == gHand.pins.end() || (it->second.mask[word] & mask) != mask) return false; if (val) *val = it->second.val[word]; }
    return true;
}
static void PortSet(const Ports& in, int word, u32 mask, u32 val) {  // mask 0 of the given bits lets go: see PortFree
    std::string why = MemBlocked(); if (!why.empty()) { Toast(why); return; }
    for (auto& q : in) {
        Hand::Pin p; auto it = gHand.pins.find(q.addr); if (it != gHand.pins.end()) p = it->second;
        p.mask[word] |= mask; p.val[word] = (p.val[word] & ~mask) | (val & mask);
        std::string e = gHand.hold(*S.proc, q.addr, q.kind == K_COMPOSITE ? 33 : 1, p.mask, p.val, q.how, q.kind == K_BOOL); if (!e.empty()) { Toast(e); return; }
    }
}
static void PortFree(const Ports& in, int word = -1, u32 mask = ~0u) {
    if (!S.proc) return;
    for (auto& q : in) {
        auto it = gHand.pins.find(q.addr); if (it == gHand.pins.end()) continue;
        Hand::Pin p = it->second;
        for (int w = 0; w < 33; ++w) if (word < 0 || w == word) { p.mask[w] &= ~mask; p.val[w] &= p.mask[w]; }
        gHand.hold(*S.proc, q.addr, p.count, p.mask, p.val, q.how, q.kind == K_BOOL);
    }
}
static bool PinHeld(const McPin& p) { return gHand.pins.count(p.addr) > 0; }

static const char* kHeldTip = "Held here. The game no longer changes it.";
// One number or on/off, editable. Changing it holds it.
static void NumberEdit(const Ports& in, int word, float now) {
    u32 v = 0; const bool held = PortHeld(in, word, ~0u, &v); float f = held ? Float(v) : now;
    if (held) ImGui::PushStyleColor(ImGuiCol_Text, cWarn);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
    float step = std::max(0.001f, std::min(1000.f, fabsf(f) * 0.005f));
    if (ImGui::DragFloat("##n", &f, step, 0, 0, "%.6g", ImGuiSliderFlags_NoRoundToFormat)) PortSet(in, word, ~0u, Bits(f));
    if (held) ImGui::PopStyleColor();
    if (!ImGui::IsItemActive()) Tip("Drag, or double-click to type. %s", held ? kHeldTip : "It stays at what you set until you let go of it.");
    if (held) { ImGui::SameLine(); if (ImGui::SmallButton("Let go")) PortFree(in, word); }
}
static void SwitchEdit(const Ports& in, u32 bit, bool now, bool composite) {
    const u32 mask = composite ? bit : 0xFF; u32 v = 0; const bool held = PortHeld(in, 0, mask, &v); const bool on = held ? (v & mask) != 0 : now;
    if (on) { ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.38f, 0.22f, 1)); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.46f, 0.27f, 1)); }
    if (held) ImGui::PushStyleColor(ImGuiCol_Text, cWarn);
    if (ImGui::Button(on ? "ON" : "off", ImVec2(ImGui::GetFontSize() * 3, 0))) PortSet(in, 0, mask, on ? 0 : bit);
    if (held) ImGui::PopStyleColor();
    if (on) ImGui::PopStyleColor(2);
    Tip("Click to switch. %s", held ? kHeldTip : "It stays that way until you let go of it.");
    if (held) { ImGui::SameLine(); if (ImGui::SmallButton("Let go")) PortFree(in, 0, mask); }
}
static void CompositeEdit(const Ports& in, const Val& now) {
    int held = 0; for (auto& q : in) { auto it = gHand.pins.find(q.addr); if (it == gHand.pins.end()) continue; int k = 0; for (int w = 1; w < 33; ++w) k += it->second.mask[w] != 0; for (u32 b = it->second.mask[0]; b; b &= b - 1) ++k; held = std::max(held, k); }
    if (held) ImGui::PushStyleColor(ImGuiCol_Text, cWarn);
    if (ImGui::Button(held ? Fmt("Channels (%d held)###ch", held).c_str() : "Channels###ch")) ImGui::OpenPopup("cc");
    if (held) { ImGui::PopStyleColor(); ImGui::SameLine(); if (ImGui::SmallButton("Let go")) PortFree(in); }
    const float fs = ImGui::GetFontSize();
    ImGui::SetNextWindowSizeConstraints(ImVec2(fs * 31, 0), ImVec2(fs * 31, fs * 34));
    if (!ImGui::BeginPopup("cc")) return;
    ImGui::TextColored(cDim, "Channels you set stay at that value. The others go on as usual.");
    if (ImGui::BeginTable("ct", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(0, fs * 29))) {
        ImGui::TableSetupColumn("Channel", ImGuiTableColumnFlags_WidthFixed, fs * 4); ImGui::TableSetupColumn("Number", ImGuiTableColumnFlags_WidthStretch, 1.4f); ImGui::TableSetupColumn("On/Off", ImGuiTableColumnFlags_WidthStretch, 1); ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
        for (int c = 0; c < 32; ++c) {
            ImGui::PushID(c); ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::Text("%d", c + 1);
            ImGui::TableNextColumn(); ImGui::PushID("n"); NumberEdit(in, c + 1, now.ch[c]); ImGui::PopID();
            ImGui::TableNextColumn(); ImGui::PushID("b"); SwitchEdit(in, 1u << c, now.mask >> c & 1, true); ImGui::PopID();
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::EndPopup();
}

// The change controls for a block's input or output. Nothing for kinds that can't be held.
static void SlotEdit(const Slot& s, const Val& now) {
    if (s.kind > K_COMPOSITE) { ImGui::TextColored(cDim, "-"); return; }
    if (s.output && s.targets.empty()) { ImGui::TextColored(cDim, "not wired"); Tip("Nothing reads this output, so there is nothing to change."); return; }
    ImGui::BeginDisabled(!MemBlocked().empty());
    auto p = BlockPort(s);
    if (s.kind == K_NUMBER) NumberEdit(p, 0, now.num); else if (s.kind == K_BOOL) SwitchEdit(p, 1, now.num != 0, false); else CompositeEdit(p, now);
    ImGui::EndDisabled();
}
static bool EditOn() { return ME.on; }
static bool AnyHeld() { return !gHand.pins.empty(); }
static void LetGoButton() {
    if (gHand.pins.empty()) return;
    ImGui::PushStyleColor(ImGuiCol_Text, cWarn); if (ImGui::Button(Fmt("Let go of all (%d)###all", (int)gHand.pins.size()).c_str()) && S.proc) gHand.dropAll(*S.proc); ImGui::PopStyleColor();
    Tip("Values held on microcontrollers, blocks and radios.");
}
static void ElemPanel(const Mc& m, const McElem& e, const std::function<Val(int)>& val) {
    const std::string why = MemBlocked(); const float fs = ImGui::GetFontSize();
    if (!why.empty()) ImGui::TextColored(cDim, ME.on ? "%s" : "Tick Allow editing to change these.", why.c_str());
    if (!ImGui::BeginTable("ports", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY)) return;
    ImGui::TableSetupColumn("Port", ImGuiTableColumnFlags_WidthStretch, 1); ImGui::TableSetupColumn("Wire", ImGuiTableColumnFlags_WidthStretch, 1.8f); ImGui::TableSetupColumn("Value now", ImGuiTableColumnFlags_WidthStretch, 1.4f); ImGui::TableSetupColumn("Change", ImGuiTableColumnFlags_WidthFixed, fs * 14.5f);
    ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
    auto elemLink = [&](int pin, int id) { auto& o = m.elems[m.pins[pin].elem]; if (Link(ElemName(o), id)) S.selElem = o.addr; };
    for (int side = 0; side < 2; ++side) for (int p : side ? e.outs : e.ins) {
        auto& q = m.pins[p]; Val v = val(p); auto in = PortInputs(m, p); const bool bridgeOut = side && Has(e.cls, "bridge_") && Has(e.cls, "_output");
        ImGui::PushID(p); ImGui::TableNextRow();
        ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextColored(KindColor(q.kind), "%s %d", side ? "Output" : "Input", q.index + 1); Tip("%s", KindName(q.kind));
        ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding();
        if (!side) { if (q.srcPin >= 0) { ImGui::TextColored(cDim, "from"); ImGui::SameLine(0, 6); elemLink(q.srcPin, 1); } else ImGui::TextColored(cDim, Has(e.cls, "bridge_") ? "from the vehicle" : "no wire"); }
        else if (bridgeOut) ImGui::TextColored(cDim, "to the vehicle");
        else if (in.empty()) ImGui::TextColored(cDim, "nothing reads it");
        else { ImGui::TextColored(cDim, "to"); ImGui::SameLine(0, 6); elemLink(in[0], 1); if (in.size() > 1) { ImGui::SameLine(0, 6); ImGui::TextColored(cDim, "+%d", (int)in.size() - 1); std::string s; for (int i : in) s += ElemName(m.elems[m.pins[i].elem]) + "\n"; Tip("%s", s.c_str()); } }
        ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ValueCell(v, q.kind);
        ImGui::TableNextColumn();
        ImGui::BeginDisabled(!why.empty());
        if (q.kind > K_COMPOSITE) ImGui::TextColored(cDim, "%s can't be changed", KindName(q.kind));
        else if (in.empty()) ImGui::TextColored(cDim, "-");
        else if (q.kind == K_NUMBER) NumberEdit(ElemPorts(m, in), 0, v.num);
        else if (q.kind == K_BOOL) SwitchEdit(ElemPorts(m, in), 1, v.num != 0, false);
        else CompositeEdit(ElemPorts(m, in), v);
        ImGui::EndDisabled();
        if (side && !bridgeOut && !in.empty() && PinHeld(m.pins[in[0]])) { ImGui::SameLine(); ImGui::TextColored(cDim, "(?)"); Tip("The element goes on working out its own output, shown under Value now. Everything wired to it gets your value instead."); }
        ImGui::PopID();
    }
    for (auto& f : e.fields) {
        ImGui::PushID((int)(f.addr & 0x7FFFFFFF)); ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(f.name.c_str());
        ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextColored(cDim, "setting");
        const std::string what = m.name + " / " + ElemName(e) + " " + f.name;
        ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding();
        if (f.type == FT_STR) { ImGui::TextUnformatted(S.B ? S.B->text(f.addr, 200).c_str() : ""); ImGui::TableNextColumn(); ImGui::TextColored(cDim, "text can't be changed"); ImGui::PopID(); continue; }
        if (!S.proc) { ImGui::PopID(); continue; }
        ImGui::BeginDisabled(!why.empty());
        if (f.type == FT_BOOL) { bool b = S.proc->rd<u8>(f.addr) != 0; ValueCell([&] { Val v; v.ok = true; v.num = b; return v; }(), K_BOOL); ImGui::TableNextColumn(); if (ImGui::Checkbox("##b", &b)) MemSetT<u8>(f.addr, MT_U8, b, what, e.addr); }
        else if (f.type == FT_I32) { int i = S.proc->rd<int>(f.addr); ImGui::Text("%d", i); ImGui::TableNextColumn(); ImGui::SetNextItemWidth(fs * 7); if (TypeInt("##i", i)) MemSetT(f.addr, MT_I32, i, what, e.addr); Tip("Type a number and press Enter."); }
        else { float x = S.proc->rd<float>(f.addr); ImGui::Text("%.6g", x); ImGui::TableNextColumn(); ImGui::SetNextItemWidth(fs * 7); if (ImGui::DragFloat("##f", &x, std::max(0.001f, std::min(1000.f, fabsf(x) * 0.005f)), 0, 0, "%.6g", ImGuiSliderFlags_NoRoundToFormat)) MemSetT(f.addr, MT_F32, x, what, e.addr); if (!ImGui::IsItemActive()) Tip("Drag, or double-click to type. Lasts until the vehicle is spawned again."); }
        ImGui::EndDisabled(); ImGui::PopID();
    }
    ImGui::EndTable();
}

static void TabMc(const Vehicle& v) {
    if (v.mcs.empty()) { ImGui::TextColored(cDim, "This vehicle has no microcontrollers."); return; }
    if (S.selMc < 0 || S.selMc >= (int)v.mcs.size()) S.selMc = 0;
    const float fs = ImGui::GetFontSize();
    const bool slim = ImGui::GetContentRegionAvail().x < fs * 50;   // next to the 3D view there is no room for a list
    if (slim) { ImGui::SetNextItemWidth(-1); auto name = [&](int i) { auto& m = v.mcs[i]; return Fmt("%s (%dx%d)##%d", m.name.empty() ? "(unnamed)" : m.name.c_str(), m.w, m.l, i); }; if (ImGui::BeginCombo("##mcs", name(S.selMc).c_str())) { for (int i = 0; i < (int)v.mcs.size(); ++i) if (ImGui::Selectable(name(i).c_str(), i == S.selMc)) { S.selMc = i; S.selElem = 0; S.selComp = v.comps[v.mcs[i].comp].addr; } ImGui::EndCombo(); } Tip("The microcontrollers of this vehicle."); }
    else { ImGui::BeginChild("mcl", ImVec2(fs * 15, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
    for (int i = 0; i < (int)v.mcs.size(); ++i) {
        auto& m = v.mcs[i];
        ImGui::PushID(i);
        if (ImGui::Selectable(m.name.empty() ? "(unnamed)" : m.name.c_str(), i == S.selMc)) { S.selMc = i; S.selElem = 0; S.selComp = v.comps[m.comp].addr; }
        Tip("%dx%d, %d elements\n%s", m.w, m.l, (int)m.elems.size(), m.desc.c_str());
        ImGui::PopID();
    }
    ImGui::EndChild(); ImGui::SameLine(); }
    ImGui::BeginChild("mcr");
    const Mc& m = v.mcs[S.selMc];
    static const std::vector<Val> none;
    auto& pv = S.selMc < (int)S.live.pins.size() ? S.live.pins[S.selMc] : none;
    auto val = [&](int p) -> Val { return p >= 0 && p < (int)pv.size() ? pv[p] : Val(); };
    ImGui::SetNextItemWidth(fs * 15);
    ImGui::InputTextWithHint("##ef", "Search element, property or node", S.elemFilter, sizeof S.elemFilter);
    ImGui::SameLine(); MemBar(false);
    if (!gHand.pins.empty()) {
        if (ImGui::GetItemRectMax().x + fs * 9 < ImGui::GetWindowPos().x + ImGui::GetWindowWidth()) ImGui::SameLine();
        LetGoButton();
    }
    const McElem* sel = nullptr;
    for (auto& e : m.elems) if (e.addr == S.selElem) sel = &e;
    const float avail = ImGui::GetContentRegionAvail().y; static float share = 0.5f;
    if (ImGui::BeginTable("elems", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY, ImVec2(0, sel ? avail * share : avail))) {
        ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthFixed, fs * 1.8f);
        ImGui::TableSetupColumn("Element", ImGuiTableColumnFlags_WidthStretch, 2.2f);
        ImGui::TableSetupColumn("Settings", ImGuiTableColumnFlags_WidthStretch, 2);
        ImGui::TableSetupColumn("Inputs", ImGuiTableColumnFlags_WidthStretch, 2.1f);
        ImGui::TableSetupColumn("Outputs", ImGuiTableColumnFlags_WidthStretch, 1.6f);
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        for (int ei = 0; ei < (int)m.elems.size(); ++ei) {
            auto& e = m.elems[ei];
            if (*S.elemFilter && !Match(ElemName(e) + " " + e.info, S.elemFilter)) continue;
            ImGui::PushID(ei);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (ImGui::Selectable(Fmt("%d", e.id).c_str(), e.addr == S.selElem, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap)) S.selElem = e.addr;
            if (ImGui::BeginPopupContextItem("em")) {
                for (int p : e.outs) if (ImGui::BeginMenu(Fmt("Output %d", m.pins[p].index + 1).c_str())) { WatchMenu(m.name + " / " + ElemName(e), nullptr, &m.pins[p]); ImGui::EndMenu(); }
                if (ImGui::MenuItem("Show in memory")) OpenMemory(e.addr);
                ImGui::EndPopup();
            }
            ImGui::TableNextColumn();
            if (!e.io.empty()) { ImGui::TextColored(cAccent, "%s", e.io.c_str()); ImGui::SameLine(); ImGui::TextColored(cDim, "%s", e.cls.c_str() + (Has(e.cls, "bridge_") ? 7 : 0)); }
            else ImGui::TextUnformatted(e.cls.c_str());
            ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%s", e.script.empty() ? e.info.c_str() : Fmt("%d characters, click to view", (int)e.script.size()).c_str());
            ImGui::TableNextColumn();
            int shown = 0, unconn = 0;
            for (int p : e.ins) {
                int sp = m.pins[p].srcPin; const bool held = PinHeld(m.pins[p]);
                if (sp < 0 && !held) { unconn++; continue; }
                if (shown++ >= 8 && !held) continue;
                ImGui::TextColored(KindColor(m.pins[p].kind), "%d", m.pins[p].index + 1); ImGui::SameLine(0, 6);
                if (sp >= 0) { ImGui::TextColored(cDim, "#%d", m.elems[m.pins[sp].elem].id); Tip("from %s", ElemName(m.elems[m.pins[sp].elem]).c_str()); ImGui::SameLine(0, 6); }
                ValueCell(val(p), m.pins[p].kind);
                if (held) { ImGui::SameLine(0, 6); ImGui::TextColored(cWarn, "held"); }
            }
            if (shown > 8) ImGui::TextColored(cDim, "+%d more", shown - 8);
            if (!shown && unconn) ImGui::TextColored(cDim, Has(e.cls, "bridge_") ? "from the vehicle" : "not connected");
            ImGui::TableNextColumn();
            for (int p : e.outs) { ImGui::TextColored(KindColor(m.pins[p].kind), "%s", KindName(m.pins[p].kind)); ImGui::SameLine(0, 6); ValueCell(val(p), m.pins[p].kind); }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (sel) {
        // a bar to drag, to give one half more room
        ImGui::InvisibleButton("split", ImVec2(-1, fs * 0.4f)); if (ImGui::IsItemHovered() || ImGui::IsItemActive()) { ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS); auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(); ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x, (a.y + b.y) / 2), ImVec2(b.x, (a.y + b.y) / 2), ImGui::GetColorU32(cAccent), 2); }
        if (ImGui::IsItemActive() && avail > 0) share = std::max(0.15f, std::min(0.85f, share + ImGui::GetIO().MouseDelta.y / avail));
        ImGui::BeginChild("ep");
        static u64 shownFor = 0; const bool fresh = shownFor != sel->addr; shownFor = sel->addr;
        ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(ElemName(*sel).c_str()); ImGui::SameLine(0, fs);
        if (ImGui::BeginTabBar("et")) {
            if (ImGui::BeginTabItem("Inputs and outputs")) { ElemPanel(m, *sel, val); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem("Internal state")) { StateTable(sel->addr, m.name + " / " + ElemName(*sel), ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing() * (ME.on ? 1 : 2)); ImGui::EndTabItem(); }
            if (!sel->script.empty() && ImGui::BeginTabItem("Lua script", nullptr, fresh ? ImGuiTabItemFlags_SetSelected : 0)) {
                if (ImGui::Button("Copy")) { ImGui::SetClipboardText(sel->script.c_str()); Toast("Script copied"); }
                ImGui::SameLine(); if (ImGui::Button("Save .lua")) SaveFile(Fmt("script-%d-%d-", v.id, sel->id) + Stamp() + ".lua", sel->script);
                ImGui::SameLine(); ImGui::TextColored(sel->script.size() > 8000 ? cWarn : cDim, "%d / 8192 characters, as loaded in the game", (int)sel->script.size());
                ImGui::BeginChild("lua", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
                LuaView(sel->script);
                ImGui::EndChild(); ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::EndChild();
    }
    ImGui::EndChild();
}
