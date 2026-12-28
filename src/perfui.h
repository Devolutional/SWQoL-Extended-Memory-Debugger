// The Overlay page (settings of the in-game overlay) and the Performance page (the F1 graph, live).
static OverlayLink OL;
static FrameWatch FW;
static struct { ProcessLoad load; bool frozen = false; FrameWatch::View v; int scale = 0; std::map<std::string, std::set<std::string>> off; } PV;

// Every frame, whatever page is open: keeps the link up and tells the overlay the wind.
static void OverlayTick() {
    const DWORD game = Ov.view().pid; OL.update(game ? game : S.proc ? S.proc->pid : 0);  // the game, also while a dedicated server is attached
    if (!OL.on() || !OL.has(OverlayLink::TRAJECTORIES) || OL.value(OverlayLink::TRAJECTORIES) < .5f) return;
    W.wantWorld = true;
    static double at = 0; const double now = ImGui::GetTime();
    if (gWorld && gWorld->sky && gWorld->sky->ok() && now - at > 1) { at = now; Ref y = You(*gWorld); const Weather k = gWorld->sky->at(y.ok ? y.pos : P3{}); OL.wind(k.vx, k.vz); }
}

static void TabOverlay() {
    const float fs = ImGui::GetFontSize(); auto v = Ov.view();
    if (!ImGui::BeginChild("ov", ImVec2(0, 0))) { ImGui::EndChild(); return; }
    OverlayPopup(v);
    if (v.state == OverlayLoader::OLD) { ImGui::EndChild(); return; }
    ImGui::Dummy(ImVec2(0, fs * .4f));
    if (!OL.on()) { ImGui::PushTextWrapPos(fs * 46); ImGui::TextColored(cDim, "%s", v.state == OverlayLoader::RUNNING ? "The overlay runs, but it is not answering yet. Its settings show up here once the game draws its next frame." : "Draw distances and the world overlay can be changed here once the overlay runs in the game."); ImGui::PopTextWrapPos(); ImGui::EndChild(); return; }
    ImGui::PushFont(gHead); ImGui::TextUnformatted("Draw distance"); ImGui::PopFont();
    auto slide = [&](const char* label, int on, int metres, float lo, float hi, const char* tip) {
        const bool have = OL.has(metres) && (on < 0 || OL.has(on)), used = on < 0 || OL.value(on) > .5f;
        ImGui::PushID(label); ImGui::BeginDisabled(!have);
        ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(label); Tip("%s", tip); ImGui::SameLine(fs * 13);
        float m = OL.value(metres); ImGui::SetNextItemWidth(fs * 20);
        if (ImGui::SliderFloat("##m", &m, lo, hi, used ? "%.0f m" : "game's own (slider at %.0f m)", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp)) { OL.request(metres, m); if (on >= 0) OL.request(on, 1); }
        if (on >= 0) { ImGui::SameLine(); ImGui::BeginDisabled(!used); if (ImGui::Button("Game's own")) OL.request(on, 0); ImGui::EndDisabled(); }
        ImGui::EndDisabled(); if (!have) { ImGui::SameLine(); ImGui::TextColored(cWarn, "not available, see below"); }
        ImGui::PopID();
    };
    typedef OverlayLink O;
    slide("Your view", O::VIEW_ON, O::VIEW_M, 1000, 60000, "How far the camera draws terrain, sea and vehicles.");
    slide("Vehicles stay loaded", O::LOADED_ON, O::LOADED_M, 1900, 20000, "How far from a player vehicles, people and objects keep existing and running.\nThe game's own: loaded within 1900 m, unloaded beyond 2100 m. Radars, lines and logic of your vehicle stop there.\nWorks where the world is yours: single player, or hosting. Everything within the distance costs processor time.");
    slide("Small parts of vehicles", O::PARTS_ON, O::PARTS_M, 100, 10000, "Up to where vehicles are drawn with all their blocks and not simplified.");
    slide("Trees and plants", O::TREES_ON, O::TREES_M, 100, 6000, "How far away trees and plants are drawn.");
    slide("Radars, targets, trajectories", -1, O::WORLD_M, 100, 20000, "Up to which distance from the camera the overlay draws in the world.");
    ImGui::Dummy(ImVec2(0, fs * .4f)); ImGui::PushFont(gHead); ImGui::TextUnformatted("Drawn in the world"); ImGui::PopFont();
    auto box = [&](const char* label, int i, const char* tip) { bool b = OL.value(i) > .5f; ImGui::BeginDisabled(!OL.has(i)); if (ImGui::Checkbox(label, &b)) OL.request(i, b); ImGui::EndDisabled(); Tip("%s", tip); };
    box("Radar field of view", O::RADAR_FOV, "Four lines and the outline at the end of the effective range.");
    box("Only radars that are on", O::RADAR_ACTIVE, "Leaves out the field of view, direction and targets of radars that are switched off or have no power.");
    box("Where the radar looks right now", O::RADAR_SWEEP, "One line in the current direction, and the limits of the sweep.");
    box("Boxes around targets the radars should spot", O::RADAR_TARGETS, "Green: in the beam. Yellow: within the sweep, the beam gets there.");
    box("Weapon trajectories", O::TRAJECTORIES, "Path of every weapon for its direction, ammo and speed.");
    ImGui::Dummy(ImVec2(0, fs * .4f)); ImGui::PushFont(gHead); ImGui::TextUnformatted("Text around the vehicles"); ImGui::PopFont();
    box("Any text", O::TEXT, "Off: only lines and boxes, in the world and in the editor.");
    ImGui::BeginDisabled(OL.value(O::TEXT) < .5f); ImGui::Indent(fs);
    box("Radar numbers", O::TEXT_RADAR, "Field of view, pitch and range."); box("Sweep numbers", O::TEXT_SWEEP, "Direction, turning speed, scan interval."); box("Target name and distance", O::TEXT_NAME, "At each box.");
    box("Target strength and state", O::TEXT_STATE, "How strong the echo is, and whether the last scan found it."); box("Radar ID and data of the target", O::TEXT_DATA, "The slot of the radar's composite the target is on, with distance, azimuth, elevation and age.");
    box("Weapon names", O::TEXT_WEAPON, "At the muzzle."); box("Impact numbers", O::TEXT_IMPACT, "Distance, flight time, speed, spread.");
    ImGui::Unindent(fs); ImGui::EndDisabled();
    ImGui::Dummy(ImVec2(0, fs * .4f)); ImGui::PushFont(gHead); ImGui::TextUnformatted("Drawn in the vehicle editor"); ImGui::PopFont();
    box("Radar field of view##e", O::EDITOR_FOV, "With the ocean line for reference."); box("Turning planes of pivots and hinges", O::JOINTS, "As long as the part they turn."); box("Weight and centers of each sub-body", O::BODIES, "Center of mass and lift, dry and wet weight of every sub-body on its own.");
    ImGui::Dummy(ImVec2(0, fs * .4f));
    if (ImGui::Button("Keep these settings", ImVec2(fs * 11, 0))) { OL.request(OverlayLink::SAVE, 1); Toast("Saved for the next start"); } Tip("Writes them to the overlay's settings file, so they are back after a restart.");
    const std::string n = OL.note(); if (!n.empty()) { ImGui::Dummy(ImVec2(0, fs * .4f)); ImGui::TextColored(cDim, "What the overlay says"); ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(n.c_str()); ImGui::PopTextWrapPos(); }
    ImGui::EndChild();
}

static ImU32 PartColor(int i) { static const ImU32 c[] = {IM_COL32(86, 156, 255, 255), IM_COL32(255, 170, 70, 255), IM_COL32(90, 210, 140, 255), IM_COL32(240, 110, 120, 255), IM_COL32(180, 140, 250, 255), IM_COL32(80, 205, 215, 255), IM_COL32(240, 215, 90, 255), IM_COL32(245, 140, 205, 255), IM_COL32(160, 190, 100, 255), IM_COL32(190, 150, 120, 255)}; return c[i % 10]; }

// One graph like those of F1: a stack of parts for every frame, and what they are beside it.
static int PerfGraph(const FrameWatch::View& v, const std::vector<FrameWatch::Frame>& fr, size_t track, float height, float top, int from, float bw, int hot) {
    const float fs = ImGui::GetFontSize(); const bool main = track == 0, known = track < v.tracks.size(); const int n = (int)fr.size();
    static const FrameWatch::Track none; const FrameWatch::Track& t = known ? v.tracks[track] : none; auto& off = PV.off[t.name];
    struct Row { std::string name; ImU32 col; int part; float now = 0, avg = 0, most = 0; };   // part -1: PRE FRAME, -2: HARDWARE, -3: the rest
    std::vector<Row> rows; const bool detail = main && known;
    if (detail) rows.push_back({"PRE FRAME", IM_COL32(150, 160, 175, 255), -1});
    for (int k = 0; k < (int)t.names.size(); ++k) rows.push_back({t.names[k], PartColor(k), k});
    if (detail) { rows.push_back({"everything else", IM_COL32(95, 102, 114, 255), -3}); rows.push_back({"HARDWARE", IM_COL32(60, 68, 80, 255), -2}); }
    auto value = [&](const FrameWatch::Frame& f, int part) -> float {
        if (part == -1) return f.before;
        if (part == -2) return f.present;
        if (part == -3) { float s = f.total - f.before - f.present; if (!f.parts.empty()) for (float p : f.parts[0]) s -= p; return std::max(0.f, s); }
        return track < f.parts.size() && part < (int)f.parts[track].size() ? f.parts[track][part] : 0;
    };
    const int back = std::max(0, n - 300);
    for (auto& r : rows) { double s = 0; for (int i = back; i < n; ++i) { const float x = value(fr[i], r.part); s += x; r.most = std::max(r.most, x); } r.avg = n > back ? float(s / (n - back)) : 0; r.now = n ? value(fr[n - 1], r.part) : 0; }
    ImGui::PushID((int)track);
    const float legend = rows.empty() ? 0 : std::max(fs * 23, ImGui::GetContentRegionAvail().x * .36f);
    const ImVec2 p0 = ImGui::GetCursorScreenPos(), sz(ImGui::GetContentRegionAvail().x - legend, height); ImGui::InvisibleButton("g", sz); const bool over = ImGui::IsItemHovered();
    auto* dl = ImGui::GetWindowDrawList(); const ImVec2 p1(p0.x + sz.x, p0.y + sz.y);
    dl->AddRectFilled(p0, p1, ImGui::GetColorU32(ImGuiCol_FrameBg), 4); dl->PushClipRect(p0, p1, true);
    int mine = -1; if (over) { mine = n - 1 - (int)((p1.x - ImGui::GetIO().MousePos.x) / bw); if (mine < from || mine >= n) mine = -1; }
    for (int i = from; i < n; ++i) {
        const float x = p1.x - (n - i) * bw; float y = p1.y; if (x + bw < p0.x) continue;
        auto bar = [&](float ms, ImU32 c) { const float h = ms / top * sz.y; if (h > 0) dl->AddRectFilled(ImVec2(x, y - h), ImVec2(x + bw - 1, y), c); y -= h; };
        if (rows.empty()) { const float ms = fr[i].total; bar(ms, ms > 33.4f ? IM_COL32(240, 110, 120, 255) : ms > 17.5f ? IM_COL32(255, 170, 70, 255) : IM_COL32(86, 156, 255, 255)); }
        for (auto& r : rows) if (!off.count(r.name)) bar(value(fr[i], r.part), r.col);
        if (i == (mine >= 0 ? mine : hot)) dl->AddRectFilled(ImVec2(x, p0.y), ImVec2(x + bw, p1.y), IM_COL32(255, 255, 255, 60));
    }
    for (float ms : {1000 / 60.f, 1000 / 30.f}) if (ms < top) { const float y = p1.y - ms / top * sz.y; dl->AddLine(ImVec2(p0.x, y), ImVec2(p1.x, y), IM_COL32(255, 255, 255, 60)); dl->AddText(ImVec2(p0.x + 6, y - fs - 1), IM_COL32(255, 255, 255, 130), ms < 20 ? "16.7 ms" : "33.3 ms"); }
    if (top <= 1000 / 60.f) dl->AddText(ImVec2(p0.x + 6, p0.y + 2), IM_COL32(255, 255, 255, 130), Fmt("%.1f ms", top).c_str());
    dl->PopClipRect();
    if (mine >= 0) {
        ImGui::BeginTooltip(); std::vector<std::pair<float, const Row*>> o; float sum = 0; for (auto& r : rows) { const float x = value(fr[mine], r.part); o.push_back({x, &r}); sum += x; }
        const float whole = main ? fr[mine].total : sum; if (main) ImGui::Text("%.2f ms (%.0f FPS)", whole, whole > 0 ? 1000 / whole : 0); else ImGui::Text("%.2f ms", whole);
        std::sort(o.begin(), o.end(), [](auto& a, auto& b) { return a.first > b.first; }); int shown = 0;
        for (auto& q : o) if (q.first >= .005f && ++shown <= 24) { ImGui::PushStyleColor(ImGuiCol_Text, q.second->part == -2 || q.second->part == -3 ? ImGui::GetColorU32(cDim) : q.second->col); ImGui::Text("%6.2f ms  %s", q.first, q.second->name.c_str()); ImGui::PopStyleColor(); }
        ImGui::EndTooltip();
    }
    if (!rows.empty()) {
        ImGui::SameLine(0, fs * .6f);
        if (ImGui::BeginTable("t", 4, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_Sortable | ImGuiTableFlags_SortTristate, ImVec2(0, height))) {
            for (auto& c : {std::pair<const char*, float>{"Part", 2.8f}, {"Now", 1}, {"Avg", 1}, {"Max", 1}}) ImGui::TableSetupColumn(c.first, ImGuiTableColumnFlags_WidthStretch | (c.first[0] == 'P' ? 0 : ImGuiTableColumnFlags_PreferSortDescending), c.second);
            ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
            if (auto* ss = ImGui::TableGetSortSpecs()) if (ss->SpecsCount) { const int c = ss->Specs[0].ColumnIndex; const bool up = ss->Specs[0].SortDirection == ImGuiSortDirection_Ascending; std::stable_sort(rows.begin(), rows.end(), [&](const Row& a, const Row& b) { const Row &x = up ? a : b, &y = up ? b : a; return c == 0 ? x.name < y.name : c == 1 ? x.now < y.now : c == 2 ? x.avg < y.avg : x.most < y.most; }); }
            for (auto& r : rows) {
                ImGui::TableNextRow(); ImGui::TableNextColumn(); const ImVec2 q = ImGui::GetCursorScreenPos(); const bool hid = off.count(r.name) != 0;
                if (ImGui::Selectable(("     " + r.name).c_str(), false, ImGuiSelectableFlags_SpanAllColumns)) { if (hid) off.erase(r.name); else off.insert(r.name); }
                Tip("%s\n%sClick to %s it in the graph.", r.name.c_str(), r.part == -1 ? "Work before the listed parts begin.\n" : r.part == -2 ? "Handing the picture over and waiting for the graphics card and the screen.\n" : r.part == -3 ? "Time in the frame that the game does not name.\n" : "", hid ? "show" : "hide");
                ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(q.x + 2, q.y + 2), ImVec2(q.x + fs * .85f, q.y + fs - 1), hid ? IM_COL32(45, 49, 55, 255) : r.col, 3);
                for (float x : {r.now, r.avg, r.most}) { ImGui::TableNextColumn(); ImGui::Text("%.2f", x); }
            }
            ImGui::EndTable();
        }
    }
    ImGui::PopID();
    return mine;
}

static void TabPerf() {
    if (!S.proc) { ImGui::TextColored(cDim, "%s", S.status.c_str()); return; }
    const float fs = ImGui::GetFontSize(); static const Proc* asked = nullptr; static u64 kernel = 0; static int hot = -1;
    if (asked != S.proc.get()) { asked = S.proc.get(); kernel = FrameWatch::find(*S.proc); FW.start(S.proc, kernel, S.proc->base + FrameWatch::GRAPHICS_RVA, S.proc->base + FrameWatch::NETWORK_RVA); PV.v = {}; PV.frozen = false; }
    PV.load.update(*S.proc);
    if (!ImGui::BeginChild("perf", ImVec2(0, 0))) { ImGui::EndChild(); return; }
    if (!PV.frozen) PV.v = FW.view();
    std::vector<FrameWatch::Frame> own; const std::vector<FrameWatch::Frame>* fp = &PV.v.frames; const bool detail = !fp->empty();
    if (!detail && OL.on()) { const u32 n = OL.frames(), c = std::min<u32>(n, 1200); for (u32 i = n - c; i != n; ++i) { FrameWatch::Frame f; f.total = OL.frame(i); own.push_back(f); } fp = &own; }
    const std::vector<FrameWatch::Frame>& fr = *fp;

    if (!fr.empty()) {
        std::vector<float> last; double sum = 0; for (size_t i = fr.size() > 300 ? fr.size() - 300 : 0; i < fr.size(); ++i) { last.push_back(fr[i].total); sum += last.back(); }
        std::sort(last.begin(), last.end()); const float avg = float(sum / last.size()), bad = last[std::min(last.size() - 1, last.size() * 99 / 100)];
        const float w = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 4) / 5;
        Stat("FPS", Fmt("%.0f", avg > 0 ? 1000 / avg : 0), w); ImGui::SameLine(); Stat("Frame, average", Fmt("%.1f ms", avg), w); ImGui::SameLine(); Stat("Slowest 1%", Fmt("%.1f ms", bad), w); ImGui::SameLine(); Stat("Slowest", Fmt("%.1f ms", last.back()), w); ImGui::SameLine(); Stat("Memory", Fmt("%.0f MB", PV.load.workMB), w);
        ImGui::Dummy(ImVec2(0, 4));
        if (ImGui::Button(PV.frozen ? "Continue" : "Freeze", ImVec2(fs * 6, 0))) PV.frozen = !PV.frozen; Tip("Holds the graphs still, to look at a slow frame.");
        ImGui::SameLine(); ImGui::SetNextItemWidth(fs * 11); ImGui::Combo("##sc", &PV.scale, "Automatic height\0" "20 ms\0" "40 ms\0" "100 ms\0");
        if (!detail) { ImGui::SameLine(); ImGui::TextColored(cDim, "Only the length of each frame is known here"); }
        const float bw = 3; const int n = (int)fr.size(), from = std::max(0, n - (int)(ImGui::GetContentRegionAvail().x / bw));
        const float fixed = PV.scale == 1 ? 20.f : PV.scale == 2 ? 40.f : PV.scale == 3 ? 100.f : 0;
        float top = fixed; if (!top) { top = 20; for (int i = from; i < n; ++i) top = std::max(top, fr[i].total); top = std::min(top * 1.08f, std::max(20.f, bad * 2.5f)); }
        int next = -1;
        if (detail) { ImGui::PushFont(gHead); ImGui::TextUnformatted("Main thread"); ImGui::PopFont(); ImGui::SameLine(); ImGui::TextColored(cDim, "%d FPS", PV.v.fps); }
        next = std::max(next, PerfGraph(PV.v, fr, 0, fs * 13, top, from, bw, hot));
        for (size_t t = 1; detail && t < PV.v.tracks.size(); ++t) {
            auto& tr = PV.v.tracks[t]; ImGui::Dummy(ImVec2(0, 2)); ImGui::PushFont(gHead); ImGui::TextUnformatted(tr.name.c_str()); ImGui::PopFont(); ImGui::SameLine(); ImGui::TextColored(cDim, "%d FPS", tr.fps);
            if (tr.names.empty()) { ImGui::TextColored(cDim, "Nothing measured"); continue; }
            float own = fixed; if (!own) { std::vector<float> s; for (int i = from; i < n; ++i) { float x = 0; if (t < fr[i].parts.size()) for (float p : fr[i].parts[t]) x += p; s.push_back(x); } std::sort(s.begin(), s.end()); own = std::max(1.f, std::min(s.back() * 1.1f, s[s.size() * 98 / 100] * 1.8f)); }
            next = std::max(next, PerfGraph(PV.v, fr, t, fs * (tr.names.size() > 6 ? 11 : 8), own, from, bw, hot));
        }
        hot = next;
        auto& u = PV.v.numbers; auto mb = [](u32 b) { return Fmt("%.0f MB", b / 1048576.0); };
        if (detail && (u.graphics || u.network) && (ImGui::Dummy(ImVec2(0, 4)), ImGui::SeparatorText("The other numbers of F1"), ImGui::BeginTable("nums", 6, ImGuiTableFlags_BordersInnerV))) {
            auto cell = [&](const char* k, const std::string& x) { ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%s", k); ImGui::TextUnformatted(x.c_str()); };
            if (u.graphics) { cell("Buffers", Fmt("%u (", u.buffers) + mb(u.bufferBytes) + ")"); cell("Textures", Fmt("%u (", u.textures) + mb(u.textureBytes) + ")"); cell("Targets", Fmt("%u (", u.targets) + mb(u.targetBytes) + ")"); cell("Programs", Fmt("%u", u.programs)); cell("Composites", Fmt("%u", u.composites)); cell("Memory, highest", Fmt("%.0f MB", PV.load.peakMB)); }
            if (u.network) { cell("Clients", Fmt("%u", u.clients)); cell("Servers", Fmt("%u", u.servers)); cell("Peers", Fmt("%u", u.peers)); cell("Send", Fmt("%.1f KB/s", u.sent / 1024.)); cell("Receive", Fmt("%.1f KB/s", u.received / 1024.)); cell("Loss", Fmt("%.1f KB/s", u.lost / 1024.)); }
            ImGui::EndTable();
        }
    } else {
        ImGui::PushTextWrapPos(fs * 46); ImGui::TextColored(cDim, "%s", !kernel ? S.proc->stamp == L::KERNEL_STAMP ? "Waiting for the game to finish starting." : "This is not the game version the frame graph was made for, or a dedicated server, which has no frames. Load the in-game overlay to get at least the length of every frame." : "Waiting for the first frames..."); ImGui::PopTextWrapPos();
        if (!kernel && S.proc->stamp == L::KERNEL_STAMP) { static double t = 0; if (ImGui::GetTime() - t > 2) { t = ImGui::GetTime(); asked = nullptr; } }
    }
    if (gClock.tps.size() > 2) { ImGui::SeparatorText("Game ticks per second, last two minutes"); W.wantWorld = true; ImGui::PlotLines("##tps", gClock.tps.data(), (int)gClock.tps.size(), 0, Fmt("%.1f", gClock.tps.back()).c_str(), 0, 70, ImVec2(-1, fs * 5)); } else W.wantWorld = true;
    ImGui::SeparatorText("Processor and memory"); auto& l = PV.load;
    ImGui::Text("%.0f%% of one core, %.1f%% of all %d", l.cpu, l.cpu / l.cores, l.cores); ImGui::SameLine(0, fs * 2); ImGui::TextColored(cDim, "Memory %.0f MB, highest %.0f MB, reserved %.0f MB", l.workMB, l.peakMB, l.commitMB);
    if (l.history.size() > 1) ImGui::PlotLines("##cpu", l.history.data(), (int)l.history.size(), 0, "Processor, last three minutes", 0, FLT_MAX, ImVec2(-1, fs * 5));
    if (!l.top.empty() && ImGui::BeginTable("thr", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableSetupColumn("Busiest threads", ImGuiTableColumnFlags_WidthStretch, 2); ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthStretch, .8f); ImGui::TableSetupColumn("Of one core", ImGuiTableColumnFlags_WidthStretch, 2); ImGui::TableHeadersRow();
        for (auto& t : l.top) { ImGui::TableNextRow(); ImGui::TableNextColumn(); if (t.name.empty()) ImGui::TextColored(cDim, "no name"); else ImGui::TextUnformatted(t.name.c_str()); ImGui::TableNextColumn(); ImGui::Text("%lu", t.id); ImGui::TableNextColumn(); ImGui::ProgressBar(std::min(1.f, t.cpu / 100), ImVec2(-1, fs), Fmt("%.0f%%", t.cpu).c_str()); }
        ImGui::EndTable();
    }
    ImGui::EndChild();
}
