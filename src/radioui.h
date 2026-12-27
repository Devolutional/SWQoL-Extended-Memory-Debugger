// The Radios tab. Included by main.cpp.
#pragma once
static struct { char find[64] = ""; bool on = true, mine = false; int state = 0; u64 sel = 0; int view = 0; std::unordered_map<u64, std::pair<const Vehicle*, int>> comp; const Snapshot* of = nullptr; } RU;

enum { RS_OFF, RS_SEND, RS_BOTH, RS_HEAR, RS_WAIT };
static int RadioState(const WRadio& r) { return !r.on() ? RS_OFF : r.sends() && r.listens() ? RS_BOTH : r.sends() ? RS_SEND : r.signal > 0 ? RS_HEAR : RS_WAIT; }
static const char* RadioStateName(int s) { static const char* n[] = {"No power", "Transmitting", "Sends + receives", "Receiving", "No signal"}; return n[s]; }
static ImVec4 RadioStateColor(int s) { return s == RS_OFF ? cDim : s == RS_SEND || s == RS_BOTH ? cWarn : s == RS_HEAR ? cGood : ImGui::GetStyleColorVec4(ImGuiCol_Text); }
static std::string RadioCarries(const WRadio& r) { return r.oldType() ? "nothing (old radio type)" : r.flags & WRadio::VIDEO ? r.flags & WRadio::DATA ? "data, audio, video" : "video" : "data, audio"; }
static std::string RadioOwner(const World& w, const WRadio& r) {
    if (r.comp) { auto* v = w.veh(r.vehId); return v ? v->title() : "unlisted vehicle"; }
    if (auto* o = r.objId ? w.obj(r.objId) : nullptr) return o->title();
    if (auto* p = r.peer >= 0 ? w.player(r.peer) : nullptr) return p->name;
    return "a character";
}
static bool RadioMine(const WRadio& r, const Ref& y) { return r.comp ? r.vehId >= 0 && y.owns(r.vehId) : r.peer >= 0 && r.peer == y.peer; }
// The block of this radio in the block lists, if its vehicle is loaded there.
static const Comp* RadioBlock(const WRadio& r, const Vehicle** veh, int* index = nullptr) {
    if (RU.of != S.snap.get()) { RU.of = S.snap.get(); RU.comp.clear(); if (S.snap) for (auto& v : S.snap->vehicles) for (int i = 0; i < (int)v->comps.size(); ++i) if (v->comps[i].cls == "rx") RU.comp[v->comps[i].addr] = {v.get(), i}; }
    auto it = r.comp ? RU.comp.find(r.comp) : RU.comp.end();
    if (it == RU.comp.end()) return nullptr;
    *veh = it->second.first; if (index) *index = it->second.second;
    return &it->second.first->comps[it->second.second];
}
// Why two radios on one frequency do or do not reach each other: the listener's view.
static std::string WhyLink(const WRadio& ear, const WRadio& q, bool heard, RadioLink* out = nullptr) {
    RadioLink l = LinkOf(ear, q);
    if (out) *out = l;
    if (!ear.on()) return "this radio has no power";
    if (!q.on()) return "the other one has no power";
    if (!q.sends()) return "the other one is not transmitting";
    if (!ear.listens()) return "both are transmitting";
    if (!SameKind(ear, q)) return "one carries video, the other data";
    if (l.aimA <= 0 || l.aimB <= 0) return l.aimA <= 0 ? "this dish does not point at it" : "its dish does not point here";
    if (l.signal <= 0) return Fmt("out of range: %s apart, reach %s", Metres(l.dist).c_str(), Metres(l.reach).c_str());
    if (heard) return "linked";
    return ear.from >= 0 ? "a stronger sender is heard instead" : "in range, but the game reports no signal";
}
static std::string RadioData(const WRadio& r) {
    if (r.oldType()) return "not passed on (old radio type)";
    if (!(r.flags & WRadio::DATA)) return "video";
    int s = RadioState(r);
    return s == RS_OFF || s == RS_WAIT ? "-" : ValText(s == RS_HEAR ? r.got : r.sent, K_COMPOSITE);
}
static std::string RadiosCsv(const World& w) {
    std::string o = "owner,vehicle_id,radio,frequency,state,signal,heard_from,carries,range_m,power,x,y,z";
    for (const char* k : {"sent", "received"}) { for (int i = 1; i <= 32; ++i) o += Fmt(",%s_n%d", k, i); for (int i = 1; i <= 32; ++i) o += Fmt(",%s_b%d", k, i); }
    o += "\r\n";
    for (auto& r : w.radios) {
        o += Csv(RadioOwner(w, r)) + Fmt(",%d,", r.vehId) + Csv(r.name) + Fmt(",%d,", r.freq) + RadioStateName(RadioState(r)) + Fmt(",%.4f,", r.signal) + Csv(r.from >= 0 ? RadioOwner(w, w.radios[r.from]) : "") + "," + Csv(RadioCarries(r)) + Fmt(",%.0f,%.3f,%.2f,%.2f,%.2f", r.range, r.power, r.pos.x, r.pos.y, r.pos.z);
        for (auto* v : {&r.sent, &r.got}) { for (float f : v->ch) o += Fmt(",%.7g", f); for (int i = 0; i < 32; ++i) o += v->mask >> i & 1 ? ",1" : ",0"; }
        o += "\r\n";
    }
    return o;
}
static void RadioFeed(const Vehicle& v, const Comp& c, bool output) {
    for (int i = c.slot0; i < c.slot0 + c.slotN; ++i) {
        auto& s = v.slots[i];
        if (!s.exists || s.output != output || s.kind == K_ELECTRIC) continue;
        bool twice = false;  // the block keeps two frequency inputs, newer radios show one
        if (s.source < 0 && s.targets.empty()) for (int k = c.slot0; k < c.slot0 + c.slotN; ++k) twice |= k != i && v.slots[k].exists && v.slots[k].output == output && v.slots[k].label == s.label && (v.slots[k].source >= 0 || k < i);
        if (twice) continue;
        std::string t = s.source >= 0 ? SlotName(v, s.source) : "";
        for (int k : s.targets) t += (t.empty() ? "" : "\n") + SlotName(v, k);
        KV(s.label.c_str(), t.empty() ? "not connected" : t, output ? "What this output goes to." : "What drives this input.", t.empty() ? cDim : ImVec4(0, 0, 0, 0));
    }
}
static void RadioDetails(const World& w, const WRadio& r, const Ref& y) {
    const int st = RadioState(r);
    ImGui::TextWrapped("%s", r.name.c_str());
    ImGui::TextColored(cDim, "on %s", RadioOwner(w, r).c_str());
    const Vehicle* v = nullptr; int ci = 0;
    const Comp* c = RadioBlock(r, &v, &ci);
    ImGui::BeginDisabled(!c);
    if (ImGui::SmallButton("Open block") && c) { W.selVeh = v->bodies[0].addr; W.selMc = -1; S.selMc = -1; SelectComp(*v, ci, true); S.gotoTab = TAB_COMPS; }
    ImGui::EndDisabled();
    ImGui::SameLine();
    auto* wv = r.comp ? w.veh(r.vehId) : nullptr;
    ImGui::BeginDisabled(!wv && !r.objId);
    if (ImGui::SmallButton("Show on map")) { if (wv) ShowOnMap(SEL_VEH, wv->addr, r.pos); else if (auto* o = w.obj(r.objId)) ShowOnMap(SEL_OBJ, o->addr, r.pos); }
    ImGui::EndDisabled();
    ImGui::SameLine(); if (ImGui::SmallButton("Memory")) OpenMemory(r.comp ? r.comp : r.rec);
    if (KVBegin("rd")) {
        KV("State", RadioStateName(st), nullptr, RadioStateColor(st));
        KV("Frequency", std::to_string(r.freq), "The game rounds the frequency input to a whole number.");
        if (r.freqRecv != r.freqSend) KV("Inputs", Fmt("send %d, receive %d", r.freqSend, r.freqRecv), "This old radio type has two frequency inputs. The game only uses one of them.");
        KV("Carries", RadioCarries(r), r.oldType() ? "This block links up and shows a signal, but the game only passes data between the newer radios, the ones with a Transmit Mode input. Replace it with the new version of the same size." : nullptr, r.oldType() ? cBad : ImVec4(0, 0, 0, 0));
        KV("Signal", r.signal > 0 ? Fmt("%.1f%%", r.signal * 100) : "none", "Same value as the Signal Strength output. Audio and picture quality start to drop below 50%.");
        if (r.from >= 0) { auto& q = w.radios[r.from]; KV("Hears", RadioOwner(w, q) + ", " + q.name + Fmt(", %s away", Metres(Dist(r.pos, q.pos)).c_str())); }
        KV("Range", Metres(r.range), "Two radios add their ranges together: a 1 km and a 20 km antenna reach 21 km. Low power and water shorten it, great height extends it.");
        KV("Power", r.on() ? Fmt("%.0f%%", r.power * 100) : "none", "Battery charge the radio sees. The range shrinks with it.", r.on() ? r.power < .5f ? cWarn : ImVec4(0, 0, 0, 0) : cBad);
        KV("Position", Fmt("%.1f, %.1f, %.1f", r.pos.x, r.pos.y, r.pos.z));
        if (y.ok) KV("From you", Metres(Dist(y.pos, r.pos)));
        if (c) { RadioFeed(*v, *c, false); RadioFeed(*v, *c, true); }
        ImGui::EndTable();
    }
    if (ME.on && S.proc) {
        EditScope scope(r.comp ? ED_COPY : ED_SHARED); ImGui::SeparatorText("Change"); ImGui::BeginDisabled(!MemBlocked().empty()); const float fs = ImGui::GetFontSize();
        if (ImGui::BeginTable("rc", 2, ImGuiTableFlags_SizingFixedFit)) {
            auto row = [&](const char* n, const char* tip = nullptr) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextColored(cDim, "%s", n); if (tip) Tip("%s", tip); ImGui::TableNextColumn(); };
            if (c) for (int side = 0; side < 2; ++side) for (int i = c->slot0; i < c->slot0 + c->slotN; ++i) { auto& q = v->slots[i]; if (!q.exists || q.output != (side == 1) || q.kind > K_COMPOSITE) continue; ImGui::PushID(i); row(q.label.c_str(), side ? "An output of this radio. What you set goes to everything wired to it, no matter what is received." : "An input of this radio. What you set replaces what is wired to it."); SlotEdit(q, S.B ? S.B->slotValue(q) : Val()); ImGui::PopID(); }
            const u64 a = r.rec + WL::R_RANGE; const std::string what = r.name + " range"; const u64 own = r.comp; const u64 idAt = r.comp || !r.objId || !w.obj(r.objId) ? 0 : w.obj(r.objId)->addr + WL::O_ID;
            row("Range", "In metres. Two radios add theirs together."); { float x = S.proc->rd<float>(a); ImGui::SetNextItemWidth(fs * 7); if (ImGui::DragFloat("##g", &x, 50, 0, 1e7f, "%.0f m", ImGuiSliderFlags_AlwaysClamp)) MemSetT(a, MT_F32, x, what, own, idAt, MemHeld(a) != nullptr); ImGui::SameLine(); MemKeep(a, MT_F32, 4, what, own, idAt); }
            ImGui::EndTable();
        }
        if (!c && r.comp) ImGui::TextColored(cDim, "Its vehicle is not loaded in the block lists."); if (!r.comp) ImGui::TextColored(cDim, "The channel of a hand radio is the number of the item, on the Player or NPCs page.");
        ImGui::EndDisabled();
    }
    if (r.flags & WRadio::DATA) {
        ImGui::Spacing();
        static u64 was = 0; static int wasState = -1;
        int want = -1;
        if (was != r.rec || wasState != st) { was = r.rec; wasState = st; want = r.sends() ? 0 : 1; }
        if (ImGui::BeginTabBar("dir")) {
            for (int k = 0; k < 2; ++k)
                if (ImGui::BeginTabItem(k ? "Received data" : r.sends() ? "Sent data" : "Data input (not sent)", nullptr, want == k ? ImGuiTabItemFlags_SetSelected : 0)) {
                    CompositeTable(k ? r.got : r.sent);
                    if (ImGui::BeginPopupContextItem("cw", ImGuiPopupFlags_MouseButtonRight)) { WatchMenu(r.name + (k ? " received" : " sent"), k ? &r.out : &r.in, nullptr); ImGui::EndPopup(); }
                    Tip("Right-click to plot a channel on the Watch page.");
                    ImGui::EndTabItem();
                }
            ImGui::EndTabBar();
        }
    }
    ImGui::Spacing(); ImGui::TextColored(cDim, "Others on frequency %d", r.freq);
    int n = 0;
    for (size_t i = 0; i < w.radios.size(); ++i) {
        auto& q = w.radios[i];
        if (&q == &r || q.freq != r.freq) continue;
        ++n;
        // tell it from the side that listens
        const bool flip = !r.listens() && q.listens();
        const WRadio &ear = flip ? q : r, &mouth = flip ? r : q;
        const bool linked = ear.from >= 0 && &w.radios[ear.from] == &mouth;
        RadioLink l;
        std::string why = WhyLink(ear, mouth, linked, &l);
        if (Link(RadioOwner(w, q) + ", " + q.name, (int)i)) RU.sel = q.rec;
        ImGui::PushTextWrapPos(0); ImGui::Indent();
        if (linked) ImGui::TextColored(cGood, "%s, %.1f%% signal", flip ? "Hears this radio" : "Heard by this radio", ear.signal * 100);
        else ImGui::TextColored(cDim, "No link: %s", flip && why == "this radio has no power" ? "it has no power" : flip && why == "the other one has no power" ? "this radio has no power" : why.c_str());
        ImGui::Unindent(); ImGui::PopTextWrapPos();
    }
    if (!n) ImGui::TextColored(cDim, "none");
}
static void TabRadios() {
    if (!NeedWorld()) return;
    const World& w = *gWorld;
    const float fs = ImGui::GetFontSize();
    Ref y = You(w);
    int cnt[5] = {}; for (auto& r : w.radios) cnt[RadioState(r)]++;
    ImGui::SetNextItemWidth(fs * 13); ImGui::InputTextWithHint("##f", "Vehicle, radio or frequency", RU.find, sizeof RU.find);
    ImGui::SameLine(); ImGui::SetNextItemWidth(fs * 11);
    static const char* st[] = {"Send and receive", "Transmitting", "Receiving side"};
    if (ImGui::BeginCombo("##s", st[RU.state])) { for (int i = 0; i < 3; ++i) if (ImGui::Selectable(st[i], RU.state == i)) RU.state = i; ImGui::EndCombo(); }
    ImGui::SameLine(); ImGui::Checkbox("Active only", &RU.on); Tip("Hides radios without power.");
    ImGui::SameLine(); ImGui::Checkbox("Mine only", &RU.mine); Tip("Your vehicles, and the radio in your hands.");
    ImGui::SameLine(); if (ImGui::Button("Save CSV")) SaveFile("radios-" + Stamp() + ".csv", RadiosCsv(w));
    Tip("Every radio with all 32 numbers and 32 on/off channels it sends and receives.");
    ImGui::SameLine(); YouPicker(w, y);
    { EditScope copy(ED_COPY); MemBar(false); } if (AnyHeld()) { ImGui::SameLine(); LetGoButton(); }
    ImGui::TextColored(cDim, "%d radios: %d transmitting, %d receiving, %d listening without a signal, %d without power%s", (int)w.radios.size(), cnt[RS_SEND] + cnt[RS_BOTH], cnt[RS_HEAR], cnt[RS_WAIT], cnt[RS_OFF], w.joined ? ". On somebody else's server only your own radios are listed" : "");

    std::vector<const WRadio*> list;
    for (auto& r : w.radios) {
        if (RU.on && !r.on()) continue;
        if (RU.mine && !RadioMine(r, y)) continue;
        if ((RU.state == 1 && !r.sends()) || (RU.state == 2 && !r.listens())) continue;
        if (!Match(RadioOwner(w, r) + " " + r.name + " " + std::to_string(r.freq), RU.find)) continue;
        list.push_back(&r);
    }
    std::stable_sort(list.begin(), list.end(), [](const WRadio* a, const WRadio* b) { return a->freq != b->freq ? a->freq < b->freq : a->sends() != b->sends() ? a->sends() : a->vehId < b->vehId; });
    const WRadio* sel = nullptr;
    for (auto& r : w.radios) if (r.rec == RU.sel) sel = &r;
    if (!sel && !list.empty()) { sel = list[0]; RU.sel = sel->rec; }

    ImGui::BeginChild("rl", ImVec2(-fs * 25 - ImGui::GetStyle().ItemSpacing.x, 0));
    if (list.empty()) ImGui::TextColored(cDim, "%s", w.radios.empty() ? "No radios on loaded vehicles." : "Nothing matches the filter.");
    else if (ImGui::BeginTable("rt", 7, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp)) {
        const auto W_ = ImGuiTableColumnFlags_WidthStretch;
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("On", W_, 2.1f); ImGui::TableSetupColumn("Radio", W_, 1.9f); ImGui::TableSetupColumn("Frequency", W_, .95f); ImGui::TableSetupColumn("State", W_, 1.8f); ImGui::TableSetupColumn("Signal", W_, .8f); ImGui::TableSetupColumn("Hears", W_, 2.f); ImGui::TableSetupColumn("Data", W_, 3.f);
        ImGui::TableHeadersRow();
        int freq = 0; bool any = false;
        for (auto* p : list) {
            const WRadio& r = *p;
            if (!any || freq != r.freq) {
                any = true; freq = r.freq;
                int send = 0, hear = 0, all = 0;
                for (auto& q : w.radios) if (q.freq == freq) { ++all; send += q.sends(); hear += q.listens(); }
                ImGui::TableNextRow(); ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(ImGuiCol_Header, 0.75f)); ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, 0);
                ImGui::TableNextColumn(); ImGui::TextColored(cAccent, "Frequency %d", freq);
                ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%d radio%s", all, all == 1 ? "" : "s");
                ImGui::TableSetColumnIndex(3); ImGui::TextColored(cDim, "%d send, %d listen", send, hear);
                if (send > 1) { ImGui::TableSetColumnIndex(6); ImGui::TextColored(cWarn, "%d senders", send); Tip("More than one radio transmits on this frequency. Each listener only gets the strongest one, not a mix."); }
            }
            ImGui::PushID((void*)(intptr_t)r.rec);
            ImGui::TableNextRow(); ImGui::TableNextColumn();
            if (ImGui::Selectable(RadioOwner(w, r).c_str(), sel == p, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap)) { RU.sel = r.rec; sel = p; }
            ImGui::TableNextColumn(); ImGui::TextUnformatted(r.name.c_str()); 
            ImGui::TableNextColumn(); ImGui::Text("%d", r.freq);
            int s = RadioState(r);
            ImGui::TableNextColumn(); ImGui::TextColored(RadioStateColor(s), "%s", RadioStateName(s));
            ImGui::TableNextColumn(); if (r.signal > 0) ImGui::TextColored(r.signal < .25f ? cWarn : cGood, "%.0f%%", r.signal * 100); else ImGui::TextColored(cDim, "-");
            ImGui::TableNextColumn(); if (r.from >= 0) ImGui::TextUnformatted(RadioOwner(w, w.radios[r.from]).c_str()); else ImGui::TextColored(cDim, "-");
            ImGui::TableNextColumn(); std::string d = RadioData(r); const Val& val = s == RS_HEAR ? r.got : r.sent;
            ImGui::TextColored(r.oldType() ? cBad : d == "-" || d == "all zero" ? cDim : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%s", d.c_str());
            if (r.flags & WRadio::DATA && d != "-" && ImGui::IsItemHovered()) { ImGui::BeginTooltip(); ImGui::TextColored(cDim, "%s", s == RS_HEAR ? "Received" : "Sent"); CompositeTable(val); ImGui::EndTooltip(); }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("rd", ImVec2(0, 0), ImGuiChildFlags_Borders);
    if (sel) RadioDetails(w, *sel, y); else ImGui::TextColored(cDim, "Pick a radio to see its data.");
    ImGui::EndChild();
}
