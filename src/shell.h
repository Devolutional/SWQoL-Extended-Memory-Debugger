// The window around the pages: sidebar, header, status bar, settings, quick jump and look. Included by main.cpp.
#pragma once

// ---- settings, kept in settings.txt next to the exe
static struct Prefs { int accent = 0, scale = 100; bool narrow = false, inspector = true, update = false; bool top = true, right = true; int topH = 1500, sideW = 3700, props = 1700; } PF;   // the vehicle editor: which parts are open and their size, in hundredths of the text height
static float gDpi = 1; static bool gRestyle = false;
struct AccentDef { const char* name; float r, g, b; };
static const AccentDef kAccents[] = {{"Blue", 0.43f, 0.69f, 1.0f}, {"Orange", 1.0f, 0.58f, 0.28f}, {"Teal", 0.28f, 0.83f, 0.78f}, {"Violet", 0.70f, 0.58f, 1.0f}, {"Red", 1.0f, 0.45f, 0.45f}, {"Gray", 0.78f, 0.81f, 0.85f}};
static std::wstring PrefsPath() { wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH); std::wstring s(p); return s.substr(0, s.find_last_of(L"\\/")) + L"\\settings.txt"; }
static void LoadPrefs() {
    FILE* f = _wfopen(PrefsPath().c_str(), L"rb"); if (!f) return;
    char k[32]; int v;
    while (fscanf(f, "%31s %d", k, &v) == 2) { std::string s = k; if (s == "accent") PF.accent = std::clamp(v, 0, (int)IM_ARRAYSIZE(kAccents) - 1); if (s == "scale") PF.scale = std::clamp(v, 80, 160); if (s == "narrow") PF.narrow = v; if (s == "overview") PF.top = v; if (s == "panel") PF.right = v; if (s == "overviewsize") PF.topH = std::clamp(v, 600, 5000); if (s == "panelsize") PF.sideW = std::clamp(v, 1600, 9000); if (s == "propertysize") PF.props = std::clamp(v, 800, 6000); if (s == "inspector") PF.inspector = v; if (s == "autoupdate") PF.update = v; if (s == "rate") W.rateHz = std::clamp(v, 1, 60); }
    fclose(f);
}
static void SavePrefs() { if (FILE* f = _wfopen(PrefsPath().c_str(), L"wb")) { fprintf(f, "accent %d\nscale %d\nnarrow %d\ninspector %d\nrate %d\nautoupdate %d\noverview %d\npanel %d\noverviewsize %d\npanelsize %d\npropertysize %d\n", PF.accent, PF.scale, PF.narrow, PF.inspector, W.rateHz.load(), PF.update, PF.top, PF.right, PF.topH, PF.sideW, PF.props); fclose(f); } }

// ---- updates from GitHub, off unless switched on in the settings or in Install.exe
static upd::Updater gUpdate; static bool gRestart = false;
static std::wstring HomeFolder() { const std::wstring p = PrefsPath(); return p.substr(0, p.find_last_of(L'\\')); }
static std::wstring LastUpdatePath() { return HomeFolder() + L"\\last_update.txt"; }
static void UpdateNow() { gUpdate.start(HomeFolder(), ""); }
static void UpdateStart() { upd::Tidy(HomeFolder()); if (PF.update) { std::string last = upd::ReadAll(LastUpdatePath()); while (!last.empty() && isspace((unsigned char)last.back())) last.pop_back(); gUpdate.start(HomeFolder(), last); } }
static void UpdateTick() {   // every frame
    static int was = upd::Updater::IDLE; const int now = gUpdate.state; if (now == was) return; was = now;
    if (now == upd::Updater::INSTALLED) { upd::WriteAll(LastUpdatePath(), gUpdate.tag()); Toast("Version " + gUpdate.tag() + " is installed. Restart to use it."); }
}
static void UpdateRestart() { if (BU.open && BU.f.dirty) { Toast("Save or close the file in the block editor first"); return; } gRestart = true; PostMessageW(gWindow, WM_CLOSE, 0, 0); }
static void UpdateSettings() {
    typedef upd::Updater U; const float fs = ImGui::GetFontSize(); const int st = gUpdate.state; ImGui::Separator(); ImGui::TextColored(cDim, "Version " APP_VERSION);
    if (ImGui::Checkbox("Update by itself from GitHub", &PF.update)) { SavePrefs(); if (PF.update && !gUpdate.busy() && st != U::INSTALLED) UpdateNow(); }
    Tip("Off: it never goes online for this.\nOn: at every start it looks for a newer release on github.com/" APP_REPO ", downloads it, checks it and puts it in place. It is used from the next start on.");
    if (st == U::INSTALLED) { if (ImGui::Button("Restart now", ImVec2(fs * 12, 0))) UpdateRestart(); }
    else if (st == U::FOUND) { if (ImGui::Button(("Update to " + gUpdate.tag()).c_str(), ImVec2(fs * 12, 0))) UpdateNow(); }
    else { ImGui::BeginDisabled(gUpdate.busy()); if (ImGui::Button("Look for an update", ImVec2(fs * 12, 0))) gUpdate.start(HomeFolder(), "", true); ImGui::EndDisabled(); }
    const std::string t = gUpdate.tag(), say = st == U::LOOKING ? "Looking..." : st == U::NEWEST ? "You have the newest version (" + t + " on GitHub)" : st == U::FOUND ? "Version " + t + " is there" : st == U::LOADING ? Fmt("Downloading %s, %d%%", t.c_str(), gUpdate.percent.load()) : st == U::INSTALLED ? "Version " + t + " is installed" : st == U::FAILED ? gUpdate.error() : "";
    if (!say.empty()) { ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + fs * 14); ImGui::TextColored(st == U::FAILED ? cWarn : cDim, "%s", say.c_str()); ImGui::PopTextWrapPos(); }
}

// ---- look
static void Theme(float scale) {
    ImGui::GetStyle() = ImGuiStyle();
    ImGui::StyleColorsDark();
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 0; s.ChildRounding = 6; s.FrameRounding = 5; s.GrabRounding = 5; s.TabRounding = 5; s.PopupRounding = 7; s.ScrollbarRounding = 8;
    s.WindowPadding = ImVec2(12, 10); s.FramePadding = ImVec2(9, 4); s.ItemSpacing = ImVec2(8, 6); s.CellPadding = ImVec2(7, 4); s.ScrollbarSize = 11; s.PopupBorderSize = 1; s.ChildBorderSize = 1; s.TabBarOverlineSize = 0; s.SeparatorTextBorderSize = 1; s.SeparatorTextPadding = ImVec2(0, 5);
    auto& a = kAccents[PF.accent]; cAccent = ImVec4(a.r, a.g, a.b, 1);
    auto C = [&](int i, int r, int g, int b, int al = 255) { s.Colors[i] = ImVec4(r / 255.f, g / 255.f, b / 255.f, al / 255.f); };
    auto A = [&](int i, float k, float mix) { s.Colors[i] = ImVec4(a.r * k + mix, a.g * k + mix, a.b * k + mix, 1); };  // accent, darkened towards the background
    C(ImGuiCol_Text, 228, 231, 235); C(ImGuiCol_TextDisabled, 138, 146, 156); C(ImGuiCol_WindowBg, 15, 17, 20); C(ImGuiCol_ChildBg, 0, 0, 0, 0); C(ImGuiCol_PopupBg, 27, 30, 35); C(ImGuiCol_ModalWindowDimBg, 0, 0, 0, 120); C(ImGuiCol_Border, 41, 46, 53); C(ImGuiCol_Separator, 41, 46, 53);
    C(ImGuiCol_FrameBg, 35, 40, 46); C(ImGuiCol_FrameBgHovered, 43, 49, 57); C(ImGuiCol_FrameBgActive, 50, 57, 66);
    C(ImGuiCol_Button, 36, 41, 47); C(ImGuiCol_ButtonHovered, 47, 53, 61); C(ImGuiCol_ButtonActive, 57, 64, 74);
    A(ImGuiCol_Header, 0.24f, 0.05f); A(ImGuiCol_HeaderHovered, 0.10f, 0.11f); A(ImGuiCol_HeaderActive, 0.32f, 0.05f);
    C(ImGuiCol_Tab, 0, 0, 0, 0); C(ImGuiCol_TabHovered, 38, 43, 50); A(ImGuiCol_TabSelected, 0.24f, 0.05f); C(ImGuiCol_TabDimmed, 0, 0, 0, 0); C(ImGuiCol_TabDimmedSelected, 36, 41, 47);
    C(ImGuiCol_TableHeaderBg, 24, 27, 32); C(ImGuiCol_TableBorderStrong, 36, 41, 47); C(ImGuiCol_TableBorderLight, 30, 34, 39); C(ImGuiCol_TableRowBg, 0, 0, 0, 0); C(ImGuiCol_TableRowBgAlt, 255, 255, 255, 5);
    C(ImGuiCol_ScrollbarBg, 0, 0, 0, 0); C(ImGuiCol_ScrollbarGrab, 52, 58, 67); C(ImGuiCol_ScrollbarGrabHovered, 68, 76, 87); C(ImGuiCol_ScrollbarGrabActive, 84, 93, 106);
    s.Colors[ImGuiCol_CheckMark] = s.Colors[ImGuiCol_SliderGrabActive] = s.Colors[ImGuiCol_PlotLines] = s.Colors[ImGuiCol_TextLink] = s.Colors[ImGuiCol_NavCursor] = cAccent; A(ImGuiCol_SliderGrab, 0.75f, 0); A(ImGuiCol_PlotHistogram, 0.55f, 0.02f);
    s.ScaleAllSizes(scale);
}
static void Fonts(float scale) {
    ImGuiIO& io = ImGui::GetIO(); io.Fonts->Clear();
    char win[MAX_PATH]; GetWindowsDirectoryA(win, MAX_PATH);
    auto add = [&](std::initializer_list<const char*> files, float size, bool grid = false) -> ImFont* { for (auto f : files) { std::string p = std::string(win) + "\\Fonts\\" + f; if (GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES) { ImFontConfig c; c.PixelSnapH = grid; return io.Fonts->AddFontFromFileTTF(p.c_str(), size * scale, &c); } } return nullptr; };
    if (!add({"segoeui.ttf"}, 17)) io.Fonts->AddFontDefault();
    gMono = add({"consola.ttf"}, 15, true);   // every letter as wide as a whole number of pixels, so that columns line up
    gHead = add({"seguisb.ttf", "segoeuib.ttf", "segoeui.ttf"}, 22);
    gSmall = add({"seguisb.ttf", "segoeuib.ttf", "segoeui.ttf"}, 13);
}
static void Restyle() { const float k = gDpi * PF.scale / 100; ImGui_ImplDX11_InvalidateDeviceObjects(); Fonts(k); Theme(k); ImGui::GetIO().Fonts->Build(); }

static void Inspector(const Vehicle& v);
#include "editorui.h"

// ---- pages
struct Page { int id; const char* name; const char* find; int icon; bool vehicle, inspector; };  // vehicle: shows the one chosen in the header
struct PageGroup { const char* name; std::vector<Page> pages; };
enum { IC_HOME, IC_BLOCK, IC_NODES, IC_CHIP, IC_DROP, IC_BOLT, IC_GEAR, IC_MAP, IC_WARN, IC_GLOBE, IC_PERSON, IC_RADIO, IC_TABLE, IC_CLASS, IC_CALL, IC_HEX, IC_PLOT, IC_WEB, IC_YOU, IC_METER, IC_LAYERS, IC_FOLDER, IC_PUZZLE };
static const std::vector<PageGroup>& Pages() {
    static const std::vector<PageGroup> g = {
        {"Vehicle", {{TAB_OVERVIEW, "Vehicle editor", "overview bodies mass 3d view block map pipes flight float radar", IC_BLOCK, true, true}, {TAB_MAKE, "MC creator", "microcontroller mc lua script simulate monitor touch lifeboat logic new", IC_CHIP, false, false}}},
        {"World", {{TAB_WORLD, "World map", "tiles seed players", IC_GLOBE, false, false}, {TAB_PLAYER, "Player", "me health oxygen money inventory teleport", IC_YOU, false, false}, {TAB_NPCS, "NPCs", "ai characters", IC_PERSON, false, false}, {TAB_RADIOS, "Radios", "frequency signal", IC_RADIO, false, false}, {TAB_DATA, "Game data", "physics ballistics constants settings formulas calculator electric use consumption battery rules weather", IC_TABLE, true, false}}},
        {"Code", {{TAB_CLASSES, "Classes", "functions structure offsets types", IC_CLASS, true, false}, {TAB_CALLS, "Calls", "record trace functions", IC_CALL, true, false}, {TAB_MEMORY, "Memory", "hex edit bytes", IC_HEX, true, true}}},
        {"Files", {{TAB_FILES, "Files", "open vehicle microcontroller addon mission script workshop disk load save", IC_FOLDER, false, false}, {TAB_MODS, "Component mods", "workshop mod blocks definition edit lua mesh sama turbo thales jakeisloud", IC_PUZZLE, false, false}}},
        {"Tools", {{TAB_PERF, "Performance", "fps frame time graph f1 debug profiler cpu memory threads", IC_METER, false, false}, {TAB_OVERLAY, "Game overlay", "draw distance sliders radar fov trajectories view trees dll", IC_LAYERS, false, false}, {TAB_WATCH, "Watch", "plot graph", IC_PLOT, true, true}, {TAB_HTTP, "HTTP", "listener requests", IC_WEB, false, false}}}};
    return g;
}
static const Page& PageOf(int id) { for (auto& g : Pages()) for (auto& p : g.pages) if (p.id == id) return p; return Pages()[0].pages[0]; }

static void Icon(ImDrawList* d, int ic, ImVec2 p, float s, ImU32 c) {  // p: top left, s: size
    const float t = std::max(1.f, s / 11), k = s / 16; auto P = [&](float x, float y) { return ImVec2(p.x + x * k, p.y + y * k); };
    auto L = [&](float x, float y, float u, float v) { d->AddLine(P(x, y), P(u, v), c, t); }; auto R = [&](float x, float y, float u, float v, float r = 1.5f) { d->AddRect(P(x, y), P(u, v), c, r * k, 0, t); };
    auto O = [&](float x, float y, float r) { d->AddCircle(P(x, y), r * k, c, 0, t); }; auto D = [&](float x, float y, float r) { d->AddCircleFilled(P(x, y), r * k, c); };
    auto poly = [&](std::initializer_list<ImVec2> q, bool close = false) { std::vector<ImVec2> v; for (auto& a : q) v.push_back(P(a.x, a.y)); d->AddPolyline(v.data(), (int)v.size(), c, close ? ImDrawFlags_Closed : 0, t); };
    switch (ic) {
        case IC_HOME: R(2, 2, 7, 7); R(9, 2, 14, 7); R(2, 9, 7, 14); R(9, 9, 14, 14); break;
        case IC_BLOCK: poly({{8, 1.5f}, {14, 4.8f}, {14, 11.2f}, {8, 14.5f}, {2, 11.2f}, {2, 4.8f}}, true); poly({{2, 4.8f}, {8, 8}, {14, 4.8f}}); L(8, 8, 8, 14.5f); break;
        case IC_NODES: O(3.5f, 4, 2); O(3.5f, 12, 2); O(12.5f, 8, 2); L(5.4f, 4.8f, 10.7f, 7.2f); L(5.4f, 11.2f, 10.7f, 8.8f); break;
        case IC_CHIP: R(4, 4, 12, 12); for (float q : {6.f, 10.f}) { L(q, 1, q, 4); L(q, 12, q, 15); L(1, q, 4, q); L(12, q, 15, q); } break;
        case IC_DROP: poly({{8, 1.5f}, {11.6f, 6.6f}, {12.6f, 9.6f}, {11.4f, 12.6f}, {8, 14.2f}, {4.6f, 12.6f}, {3.4f, 9.6f}, {4.4f, 6.6f}}, true); break;
        case IC_BOLT: poly({{9.5f, 1.5f}, {3.5f, 9}, {8, 9}, {6.5f, 14.5f}, {12.5f, 7}, {8, 7}}, true); break;
        case IC_GEAR: O(8, 8, 4.2f); O(8, 8, 1.5f); for (int i = 0; i < 8; ++i) { float a = i * 0.7854f; L(8 + cosf(a) * 4.6f, 8 + sinf(a) * 4.6f, 8 + cosf(a) * 7, 8 + sinf(a) * 7); } break;
        case IC_MAP: poly({{1.5f, 4}, {6, 2}, {10, 4}, {14.5f, 2}, {14.5f, 12}, {10, 14}, {6, 12}, {1.5f, 14}}, true); L(6, 2, 6, 12); L(10, 4, 10, 14); break;
        case IC_WARN: poly({{8, 2}, {14.5f, 13.5f}, {1.5f, 13.5f}}, true); L(8, 6.5f, 8, 9.8f); D(8, 11.7f, 0.9f); break;
        case IC_GLOBE: O(8, 8, 6.3f); d->AddEllipse(P(8, 8), ImVec2(2.8f * k, 6.3f * k), c, 0, 0, t); L(1.7f, 8, 14.3f, 8); break;
        case IC_PERSON: O(8, 5, 2.8f); d->PathArcTo(P(8, 14.5f), 5.2f * k, 3.1416f, 6.2832f); d->PathStroke(c, 0, t); break;
        case IC_METER: L(2, 14, 14, 14); for (int i = 0; i < 4; ++i) { static const float h[] = {6, 10, 4, 8}; L(3.4f + i * 3.1f, 14, 3.4f + i * 3.1f, 14 - h[i]); } break;
        case IC_FOLDER: poly({{1.5f, 13}, {1.5f, 3}, {6, 3}, {7.5f, 5}, {14.5f, 5}, {14.5f, 13}}, true); L(1.5f, 7, 14.5f, 7); break;
        case IC_PUZZLE: poly({{2, 5}, {6, 5}, {6, 2.5f}, {9, 2.5f}, {9, 5}, {13, 5}, {13, 8}, {15, 8}, {15, 11}, {13, 11}, {13, 14}, {2, 14}}, true); break;
        case IC_LAYERS: poly({{8, 2}, {14.5f, 5.5f}, {8, 9}, {1.5f, 5.5f}}, true); poly({{1.5f, 8.5f}, {8, 12}, {14.5f, 8.5f}}); poly({{1.5f, 11}, {8, 14.5f}, {14.5f, 11}}); break;
        case IC_YOU: O(8, 8, 6.4f); D(8, 6.2f, 2.1f); d->PathArcTo(P(8, 13.2f), 3.9f * k, 3.5f, 5.93f); d->PathStroke(c, 0, t); break;
        case IC_RADIO: D(8, 9, 1.4f); L(8, 9, 8, 15); for (float r : {3.6f, 6.4f}) for (float a : {-0.75f, 2.39f}) { d->PathArcTo(P(8, 9), r * k, a, a + 1.5f); d->PathStroke(c, 0, t); } break;
        case IC_TABLE: R(2, 2.5f, 14, 13.5f); L(2, 6, 14, 6); L(2, 9.8f, 14, 9.8f); L(6.5f, 6, 6.5f, 13.5f); break;
        case IC_CLASS: R(5, 1.5f, 11, 5.5f); R(1.5f, 10.5f, 6.5f, 14.5f); R(9.5f, 10.5f, 14.5f, 14.5f); L(8, 5.5f, 8, 8); poly({{4, 10.5f}, {4, 8}, {12, 8}, {12, 10.5f}}); break;
        case IC_CALL: L(1.5f, 5, 12, 5); poly({{9, 2}, {12, 5}, {9, 8}}); L(14.5f, 11, 4, 11); poly({{7, 8}, {4, 11}, {7, 14}}); break;
        case IC_HEX: for (float y : {3.f, 8.f, 13.f}) for (float x : {2.5f, 6.2f, 9.8f, 13.5f}) D(x, y, ((int)(x + y) & 1) ? 1.5f : 0.8f); break;
        case IC_PLOT: poly({{2, 2}, {2, 14}, {14, 14}}); poly({{4, 11}, {7, 7}, {9.5f, 9.5f}, {13.5f, 3.5f}}); break;
        case IC_WEB: R(1.5f, 2.5f, 14.5f, 13.5f); L(1.5f, 5.8f, 14.5f, 5.8f); D(3.7f, 4.2f, 0.8f); D(6, 4.2f, 0.8f); break;
    }
}

static int gPage = TAB_OVERVIEW; static bool gJump = false;
static void Sidebar(float w, bool narrow) {
    const float fs = ImGui::GetFontSize(), row = fs * 1.62f; auto* dl = ImGui::GetWindowDrawList();
    const ImVec2 o = ImGui::GetWindowPos();
    dl->AddRectFilled(o, ImVec2(o.x + w, o.y + ImGui::GetWindowHeight()), IM_COL32(10, 12, 14, 255));
    dl->AddLine(ImVec2(o.x + w - 1, o.y), ImVec2(o.x + w - 1, o.y + ImGui::GetWindowHeight()), ImGui::GetColorU32(ImGuiCol_Border));
    const float pad = fs * 0.6f;
    // find box
    ImGui::SetCursorPos(ImVec2(pad, pad));
    ImVec2 p = ImGui::GetCursorScreenPos(); ImVec2 sz(w - pad * 2, row);
    if (ImGui::InvisibleButton("find", sz)) gJump = true;
    const bool hov = ImGui::IsItemHovered();
    dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), ImGui::GetColorU32(hov ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg), 5);
    { float c = fs * 0.32f; ImVec2 q(p.x + (narrow ? sz.x / 2 - c * 0.3f : fs * 0.8f), p.y + sz.y / 2 - c * 0.3f); dl->AddCircle(q, c, ImGui::GetColorU32(cDim), 0, 1.5f); dl->AddLine(ImVec2(q.x + c * 0.75f, q.y + c * 0.75f), ImVec2(q.x + c * 1.6f, q.y + c * 1.6f), ImGui::GetColorU32(cDim), 1.8f); }
    if (!narrow) { dl->AddText(ImVec2(p.x + fs * 1.6f, p.y + (sz.y - fs) / 2), ImGui::GetColorU32(cDim), "Go to"); ImVec2 t = ImGui::CalcTextSize("Ctrl K"); dl->AddText(ImVec2(p.x + sz.x - t.x - fs * 0.6f, p.y + (sz.y - fs) / 2), IM_COL32(95, 102, 112, 255), "Ctrl K"); } else Tip("Go to a page, vehicle, block, class or function (Ctrl K)");
    // pages
    const float foot = row * 2 + pad * 1.5f;
    ImGui::SetCursorPos(ImVec2(0, pad * 2 + row));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0)); ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, fs * 0.08f));
    ImGui::BeginChild("nav", ImVec2(w - 1, ImGui::GetWindowHeight() - pad * 2 - row - foot), 0, ImGuiWindowFlags_NoScrollbar);
    auto* nl = ImGui::GetWindowDrawList();
    int bad = 0; if (S.live.veh) for (auto& q : S.problems) bad += q.severity == 2;
    bool firstGroup = true;
    for (auto& g : Pages()) {
        if (narrow) { if (!firstGroup) { ImVec2 q = ImGui::GetCursorScreenPos(); nl->AddLine(ImVec2(q.x + w * 0.28f, q.y + fs * 0.35f), ImVec2(q.x + w * 0.72f, q.y + fs * 0.35f), ImGui::GetColorU32(ImGuiCol_Border)); ImGui::Dummy(ImVec2(1, fs * 0.7f)); } }
        else { ImGui::Dummy(ImVec2(1, firstGroup ? fs * 0.1f : fs * 0.55f)); ImGui::SetCursorPosX(pad + fs * 0.35f); if (gSmall) ImGui::PushFont(gSmall); ImGui::TextColored(ImVec4(0.45f, 0.49f, 0.54f, 1), "%s", g.name); if (gSmall) ImGui::PopFont(); }
        firstGroup = false;
        for (auto& pg : g.pages) {
            ImGui::PushID(pg.id); ImGui::SetCursorPosX(pad);
            ImVec2 q = ImGui::GetCursorScreenPos(), e(q.x + w - pad * 2, q.y + row);
            if (ImGui::InvisibleButton("p", ImVec2(w - pad * 2, row))) S.gotoTab = pg.id;
            const bool on = gPage == pg.id, h = ImGui::IsItemHovered();
            if (on || h) nl->AddRectFilled(q, e, ImGui::GetColorU32(on ? ImGuiCol_Header : ImGuiCol_FrameBg), 5);
            const ImU32 col = ImGui::GetColorU32(on ? ImVec4(1, 1, 1, 1) : h ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : ImVec4(0.72f, 0.75f, 0.79f, 1));
            const float is = fs * 0.95f; Icon(nl, pg.icon, ImVec2(narrow ? (q.x + e.x - is) / 2 : q.x + fs * 0.45f, q.y + (row - is) / 2), is, on ? ImGui::GetColorU32(cAccent) : col);
            if (!narrow) nl->AddText(ImVec2(q.x + fs * 1.95f, q.y + (row - fs) / 2), col, pg.name); if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) Tip("%s%s%s", narrow ? pg.name : "", narrow ? "\n" : "", About(pg.id));
            if (pg.id == TAB_OVERVIEW && bad) { std::string n = Fmt("%d", bad); ImVec2 t = ImGui::CalcTextSize(n.c_str()); if (narrow) nl->AddCircleFilled(ImVec2(e.x - 5, q.y + 7), 3.5f, ImGui::GetColorU32(cBad)); else nl->AddText(ImVec2(e.x - t.x - fs * 0.5f, q.y + (row - fs) / 2), ImGui::GetColorU32(cBad), n.c_str()); }
            if (pg.id == TAB_CALLS && Tr.on()) nl->AddCircleFilled(ImVec2(e.x - fs * 0.7f, q.y + row / 2), fs * 0.24f, ImGui::GetColorU32(cBad));
            ImGui::PopID();
        }
    }
    ImGui::EndChild(); ImGui::PopStyleVar(2);
    // foot: overlay and settings
    auto foot1 = [&](const char* id, const char* label, ImU32 dot, float y) {
        ImGui::SetCursorPos(ImVec2(pad, y)); ImVec2 q = ImGui::GetCursorScreenPos(), e(q.x + w - pad * 2, q.y + row);
        bool r = ImGui::InvisibleButton(id, ImVec2(w - pad * 2, row)); if (ImGui::IsItemHovered()) dl->AddRectFilled(q, e, ImGui::GetColorU32(ImGuiCol_FrameBg), 5);
        const float is = fs * 0.95f, x = narrow ? (q.x + e.x) / 2 : q.x + fs * 0.45f + is / 2;
        if (dot) dl->AddCircleFilled(ImVec2(x, q.y + row / 2), fs * 0.26f, dot); else { for (int i = 0; i < 3; ++i) { float yy = q.y + row / 2 + (i - 1) * fs * 0.3f, kx = x + (i == 1 ? 1 : -1) * fs * 0.15f; dl->AddLine(ImVec2(x - is / 2, yy), ImVec2(x + is / 2, yy), ImGui::GetColorU32(cDim), 1.5f); dl->AddCircleFilled(ImVec2(kx, yy), fs * 0.13f, ImGui::GetColorU32(cDim)); } }
        if (!narrow) dl->AddText(ImVec2(q.x + fs * 1.95f, q.y + (row - fs) / 2), ImGui::GetColorU32(ImVec4(0.72f, 0.75f, 0.79f, 1)), label); else Tip("%s", label);
        return r;
    };
    auto ov = Ov.view(); static int loads = 0, failures = 0;
    const bool old = ov.state == OverlayLoader::OLD, failed = old || ov.state == OverlayLoader::FAILED, running = ov.state == OverlayLoader::RUNNING;
    const float y = ImGui::GetWindowHeight() - foot + pad * 0.5f;
    if (foot1("ov", old ? "Overlay is outdated" : failed ? "Overlay failed" : running ? "Overlay running" : "Overlay off", ImGui::GetColorU32(failed ? cBad : running ? cGood : ImVec4(0.4f, 0.44f, 0.5f, 1)), y)) S.gotoTab = TAB_OVERLAY;
    if (ov.loads != loads) { loads = ov.loads; Toast("Overlay loaded. Press ~ in the game to open its menu."); }
    if (ov.failures != failures) { failures = ov.failures; ImGui::OpenPopup("overlay"); }
    static bool warned = false; if (old && !warned) ImGui::OpenPopup("overlay"); warned = old;  // say why it did not load
    ImGui::SetNextWindowPos(ImVec2(o.x + w + 6, o.y + ImGui::GetWindowHeight() - pad), ImGuiCond_Always, ImVec2(0, 1));
    if (ImGui::BeginPopup("overlay")) { OverlayPopup(ov); ImGui::EndPopup(); }
    if (foot1("set", "Settings", 0, y + row)) ImGui::OpenPopup("settings");
    ImGui::SetNextWindowPos(ImVec2(o.x + w + 6, o.y + ImGui::GetWindowHeight() - pad), ImGuiCond_Always, ImVec2(0, 1));
    if (ImGui::BeginPopup("settings")) {
        ImGui::TextColored(cDim, "Color");
        for (int i = 0; i < IM_ARRAYSIZE(kAccents); ++i) { if (i) ImGui::SameLine(); auto& a = kAccents[i]; ImGui::PushID(i); if (ImGui::ColorButton(a.name, ImVec4(a.r, a.g, a.b, 1), ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoBorder, ImVec2(fs * 1.6f, fs * 1.6f))) { PF.accent = i; gRestyle = true; SavePrefs(); } if (i == PF.accent) ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), IM_COL32_WHITE, 5, 0, 2); Tip("%s", a.name); ImGui::PopID(); }
        ImGui::TextColored(cDim, "Size"); static int size = 0; if (!ImGui::IsAnyItemActive()) size = PF.scale;
        ImGui::SetNextItemWidth(fs * 12); ImGui::SliderInt("##size", &size, 80, 160, "%d %%"); if (ImGui::IsItemDeactivatedAfterEdit()) { PF.scale = std::clamp((size + 2) / 5 * 5, 80, 160); gRestyle = true; SavePrefs(); }
        ImGui::TextColored(cDim, "Values per second"); int hz = W.rateHz; ImGui::SetNextItemWidth(fs * 12); if (ImGui::SliderInt("##hz", &hz, 1, 60, "%d")) W.rateHz = hz; if (ImGui::IsItemDeactivatedAfterEdit()) SavePrefs(); Tip("How often live values are read. The last read took %.1f ms.", S.live.readMs);
        if (!W.direct) { ImGui::TextColored(cDim, "Look for new vehicles"); int as = W.autoScanSec; ImGui::SetNextItemWidth(fs * 12); if (ImGui::BeginCombo("##auto", as == 0 ? "Never" : as == 120 ? "Every 2 minutes" : Fmt("Every %d seconds", as).c_str())) { for (int v : {0, 10, 30, 120}) if (ImGui::Selectable(v == 0 ? "Never" : v == 120 ? "Every 2 minutes" : Fmt("Every %d seconds", v).c_str(), v == as)) W.autoScanSec = v; ImGui::EndCombo(); } }
        if (ImGui::Checkbox("Small sidebar", &PF.narrow)) SavePrefs();
        UpdateSettings();
        ImGui::EndPopup();
    }
}

// The vehicle whose data the pages show.
static void PickVehicle(const Vehicle& v) { W.selVeh = v.bodies[0].addr; W.selMc = -1; S.selMc = -1; S.selComp = 0; S.selElem = 0; S.mapZoom = 0; S.mapBody = 0; S.problemsAt = 0; }
static void VehiclePicker(float width) {
    const float fs = ImGui::GetFontSize(); auto v = S.live.veh; auto* snap = S.snap.get();
    const int n = snap ? (int)snap->vehicles.size() : 0; int at = -1;
    if (v) for (int i = 0; i < n; ++i) if (snap->vehicles[i]->bodies[0].addr == v->bodies[0].addr) at = i;
    std::string label = v ? VehName(*v) : W.attached ? "No vehicle" : "Not connected";
    ImVec2 p = ImGui::GetCursorScreenPos(); ImVec2 sz(width, ImGui::GetFrameHeight() + 4); auto* dl = ImGui::GetWindowDrawList();
    if (ImGui::InvisibleButton("veh", sz)) { S.vehFilter[0] = 0; ImGui::OpenPopup("vehicles"); }
    dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), ImGui::GetColorU32(ImGui::IsItemHovered() ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg), 5);
    const float ty = p.y + (sz.y - fs) / 2;
    std::string info = v ? (v->id >= 0 ? Fmt("ID %d, ", v->id) : "") + Fmt("%d blocks", (int)v->comps.size()) : ""; const float iw = ImGui::CalcTextSize(info.c_str()).x;
    ImGui::PushClipRect(p, ImVec2(p.x + sz.x - iw - fs * 2.6f, p.y + sz.y), true); dl->AddText(ImVec2(p.x + fs * 0.6f, ty), ImGui::GetColorU32(v ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : cDim), label.c_str()); ImGui::PopClipRect();
    dl->AddText(ImVec2(p.x + sz.x - iw - fs * 1.7f, ty), ImGui::GetColorU32(cDim), info.c_str());
    { ImVec2 c(p.x + sz.x - fs * 0.9f, p.y + sz.y / 2); float a = fs * 0.22f; dl->AddLine(ImVec2(c.x - a, c.y - a / 2), ImVec2(c.x, c.y + a / 2), ImGui::GetColorU32(cDim), 1.6f); dl->AddLine(ImVec2(c.x, c.y + a / 2), ImVec2(c.x + a, c.y - a / 2), ImGui::GetColorU32(cDim), 1.6f); }
    ImGui::SetNextWindowPos(ImVec2(p.x, p.y + sz.y + 4)); ImGui::SetNextWindowSize(ImVec2(std::max(width, fs * 24), std::min(ImGui::GetMainViewport()->Size.y * 0.6f, fs * (6.2f + n * 2.9f))));
    if (ImGui::BeginPopup("vehicles")) { if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere(); VehicleList(); ImGui::EndPopup(); }
    if (n > 1) { ImGui::SameLine(0, 4); if (ImGui::ArrowButton("##pv", ImGuiDir_Left) ) PickVehicle(*snap->vehicles[(at + n - 1) % n]); Tip("Previous vehicle"); ImGui::SameLine(0, 4); if (ImGui::ArrowButton("##nv", ImGuiDir_Right)) PickVehicle(*snap->vehicles[(at + 1) % n]); Tip("Next vehicle"); }
}

static void Header(const Page& pg) {
    const float fs = ImGui::GetFontSize(); const float x0 = ImGui::GetCursorPosX(), y0 = ImGui::GetCursorPosY();
    if (gHead) ImGui::PushFont(gHead); const float hh = ImGui::GetFontSize(); ImGui::SetCursorPosY(y0 + (ImGui::GetFrameHeight() + 4 - hh) / 2); ImGui::TextUnformatted(pg.name); if (gHead) ImGui::PopFont();
    const float wide = ImGui::GetItemRectSize().x; { ImGui::SetCursorPos(ImVec2(x0 + wide + fs * .35f, y0 + (ImGui::GetFrameHeight() + 4 - fs) / 2)); const ImVec2 q = ImGui::GetCursorScreenPos(); ImGui::InvisibleButton("about", ImVec2(fs, fs)); const bool h = ImGui::IsItemHovered(); auto* dl = ImGui::GetWindowDrawList(); const ImU32 c = ImGui::GetColorU32(h ? cAccent : cDim); dl->AddCircle(ImVec2(q.x + fs / 2, q.y + fs / 2), fs * .46f, c, 0, 1.2f); const ImVec2 t = ImGui::CalcTextSize("?"); dl->AddText(ImVec2(q.x + (fs - t.x) / 2, q.y + (fs - t.y) / 2), c, "?"); if (h) { ImGui::BeginTooltip(); ImGui::PushTextWrapPos(fs * 28); ImGui::TextUnformatted(About(pg.id)); ImGui::PopTextWrapPos(); ImGui::EndTooltip(); } }
    const float after = wide + x0 + fs * 2.4f; const bool vehicle = pg.vehicle && (pg.id != TAB_DATA || S.dataVehicle);
    if (vehicle && !(pg.id == TAB_OVERVIEW && BU.show && BU.open)) { ImGui::SetCursorPos(ImVec2(after, y0)); VehiclePicker(std::clamp(ImGui::GetWindowWidth() * 0.3f, fs * 15, fs * 28)); }
    const bool file = pg.id == TAB_OVERVIEW && BU.show && BU.open, insp = pg.inspector && !file, exp = vehicle && !file, edit = pg.id == TAB_OVERVIEW && !file; float right = (exp ? fs * 4.6f : 0) + (insp ? fs * 5.8f : 0) + (edit ? fs * 9.6f : 0);
    if (!exp) { ImGui::SetCursorPos(ImVec2(x0, y0 + ImGui::GetFrameHeight() + 4 + fs * 0.6f)); return; }
    ImGui::SetCursorPos(ImVec2(ImGui::GetWindowWidth() - right - ImGui::GetStyle().WindowPadding.x, y0 + 2));
    if (ImGui::Button("Export", ImVec2(fs * 4.6f, 0))) ImGui::OpenPopup("exp");
    if (ImGui::BeginPopup("exp")) {
        auto v = S.live.veh;
        if (v) { SaveMenu(v->id, v->name, true); ImGui::Separator(); }
        ImGui::BeginDisabled(!v || !S.B);
        if (ImGui::MenuItem("Vehicle: everything (JSON)")) SaveFile(Fmt("vehicle-%d-", v->id) + Stamp() + ".json", VehicleJson(*S.B, *v));
        if (ImGui::MenuItem("Vehicle: logic nodes (CSV)")) SaveFile(Fmt("nodes-%d-", v->id) + Stamp() + ".csv", NodesCsv(*v));
        ImGui::EndDisabled();
        ImGui::BeginDisabled(!CU.map);
        if (ImGui::MenuItem("Classes of this vehicle (text)")) { Objects(); std::string o; std::set<int> all; for (auto& c : CU.objects) for (int k : CU.map->chain(c.first)) all.insert(k); for (int c : all) o += ClassText(c); SaveFile("classes-" + Stamp() + ".txt", o); }
        if (ImGui::MenuItem("Every class of the game (text)")) { std::string o; for (int c = 0; c < (int)CU.map->cls.size(); ++c) if (CU.map->cls[c].vt) o += ClassText(c); SaveFile("classes-all-" + Stamp() + ".txt", o); }
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }
    if (edit) for (auto& t : {std::pair<const char*, bool*>{"Overview", &PF.top}, {"Tabs", &PF.right}}) { ImGui::SameLine(); const bool on = *t.second; if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_Header)); if (ImGui::Button(t.first, ImVec2(t.second == &PF.top ? fs * 5 : fs * 3.6f, 0))) { *t.second = !on; ED.big = false; SavePrefs(); } if (on) ImGui::PopStyleColor(); Tip("%s", t.second == &PF.top ? "The strip with all vehicles and what the chosen one is made of." : "The panel on the right: logic nodes, microcontrollers, fluids, electric, torque, problems and blocks."); }
    if (insp) { ImGui::SameLine(); bool on = PF.inspector; if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_Header)); if (ImGui::Button("Properties", ImVec2(fs * 5.4f, 0))) { PF.inspector = !on; SavePrefs(); } if (on) ImGui::PopStyleColor(); Tip("Panel with everything about the selected block. It opens when you select one."); }
    ImGui::SetCursorPos(ImVec2(x0, y0 + ImGui::GetFrameHeight() + 4 + fs * 0.6f));
}

static void StatusBar(float h) {
    const float fs = ImGui::GetFontSize(); auto* dl = ImGui::GetWindowDrawList(); const ImVec2 o = ImGui::GetWindowPos(); const float w = ImGui::GetWindowWidth();
    dl->AddRectFilled(o, ImVec2(o.x + w, o.y + h), IM_COL32(10, 12, 14, 255)); dl->AddLine(o, ImVec2(o.x + w, o.y), ImGui::GetColorU32(ImGuiCol_Border));
    const bool att = W.attached; const ImVec4 c = S.error ? cBad : W.paused ? cWarn : att ? cGood : cWarn;
    dl->AddCircleFilled(ImVec2(o.x + fs * 0.9f, o.y + h / 2), fs * 0.26f, ImGui::GetColorU32(c));
    const float ty = (h - fs) / 2; ImGui::SetCursorPos(ImVec2(fs * 1.6f, ty));
    if (att && S.proc) { ImGui::Text("%s", S.proc->exe.c_str()); ImGui::SameLine(); ImGui::TextColored(cDim, "PID %lu", S.proc->pid); ImGui::SameLine(0, fs); ImGui::TextColored(W.paused ? cWarn : cDim, "%s", W.paused ? "Paused" : S.snap && S.snap->vehicles.empty() ? "No active vehicles" : S.status.c_str()); ServerButton(); }
    else ImGui::TextColored(S.error ? cBad : cDim, "%s", S.status.c_str());
    if (S.proc) {
        bool known = false; for (u32 k : kKnownStamps) known |= k == S.proc->stamp;
        const Layout& l = S.snap ? S.snap->layout : gEmpty.layout; ImGui::SameLine(0, fs);
        if (!S.snap || S.snap->vehicles.empty()) ImGui::TextColored(cDim, "Layout: waiting for a vehicle");
        else if (known && !l.shifted) ImGui::TextColored(cDim, "Layout verified (v1.15.33)");
        else ImGui::TextColored(cWarn, l.shifted ? "Layout adjusted by itself" : "Different game build");
        Tip("Build timestamp %08X. %d of %d sampled block objects are confirmed by the vehicle body that owns them, the rest are leftovers of freed blocks.\n\n%s", S.proc->stamp, l.okBody, l.samples, known ? "The offsets in this tool were checked against this exact build." : "This is not the build the offsets were checked against. Vehicles, blocks and node lists are found again by themselves, but named fields and values may be wrong until the tool is updated. The Classes page reads the new build and stays right.");
    }
    UpdateTick(); if (gUpdate.state == upd::Updater::INSTALLED) { ImGui::SameLine(0, fs); ImGui::TextColored(cAccent, "Version %s is installed: restart", gUpdate.tag().c_str()); if (ImGui::IsItemClicked()) UpdateRestart(); Tip("Closes this window and opens the new version."); }
    if (Tr.on()) { ImGui::SameLine(0, fs); ImGui::TextColored(cBad, "Recording calls"); if (ImGui::IsItemClicked()) S.gotoTab = TAB_CALLS; }
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(fs * 0.5f, 0)); ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::SetCursorPos(ImVec2(w - fs * 15.4f, ty - 1));
    if (W.scanning) ImGui::ProgressBar(W.progress, ImVec2(fs * 7, fs + 2), "Searching");
    else { ImGui::BeginDisabled(!att); if (ImGui::Button("Search memory", ImVec2(fs * 7.6f, 0)) || (att && ImGui::IsKeyPressed(ImGuiKey_F5, false))) { W.fullScan = true; W.wantScan = true; } ImGui::EndDisabled(); }
    Tip(W.direct ? "F5. Vehicles are followed live through the game's own list, so this is normally not needed. It searches all game memory, which also finds vehicles outside the world, such as the one open in the editor." : "F5. Searches all game memory for vehicles. Needed to pick up newly spawned vehicles right away.");
    ImGui::SetCursorPos(ImVec2(w - fs * 7.4f, ty - 1));
    if (ImGui::Button(W.paused ? "Resume (Space)" : "Pause (Space)", ImVec2(fs * 7, 0)) || (ImGui::IsKeyPressed(ImGuiKey_Space, false) && !ImGui::GetIO().WantTextInput)) W.paused = !W.paused;
    Tip("Freezes the values shown here. The game keeps running.");
    ImGui::PopStyleColor(); ImGui::PopStyleVar();
}

// Ctrl K: go to anything by name.
static void QuickJump() {
    static char q[96] = ""; static int sel = 0; static std::string was; struct Hit { std::string name, kind; std::function<void()> go; }; static std::vector<Hit> hits;
    const float fs = ImGui::GetFontSize(); auto& io = ImGui::GetIO();
    if ((io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_K, false)) || gJump) { gJump = false; q[0] = 0; sel = 0; was = "\1"; ImGui::OpenPopup("jump"); }
    auto* vp = ImGui::GetMainViewport(); ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x / 2, vp->Pos.y + vp->Size.y * 0.16f), ImGuiCond_Always, ImVec2(0.5f, 0)); ImGui::SetNextWindowSize(ImVec2(fs * 34, 0));
    if (!ImGui::BeginPopup("jump")) return;
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1); const bool enter = ImGui::InputTextWithHint("##q", "Page, vehicle, block, class or function", q, sizeof q, ImGuiInputTextFlags_EnterReturnsTrue);
    if (was != q) {
        was = q; sel = 0; hits.clear();
        auto add = [&](std::string n, std::string k, std::function<void()> f) { if (hits.size() < 60) hits.push_back({std::move(n), std::move(k), std::move(f)}); };
        for (auto& g : Pages()) for (auto& p : g.pages) if (Match(std::string(p.name) + " " + p.find, q)) { int id = p.id; add(p.name, "Page", [id] { S.gotoTab = id; }); }
        for (auto& t : kEditorTabs) if (Match(std::string(t.name) + " wires signals lua script pipes tanks rooms battery power rps shaft engine errors nan parts components", q)) { int id = t.id; add(t.name, "Vehicle editor", [id] { S.gotoTab = id; }); }
        if (q[0]) {
            if (S.snap) for (auto& v : S.snap->vehicles) if (Match(VehName(*v) + Fmt(" %d", v->id), q)) add(VehName(*v), Fmt("Vehicle, %d blocks", (int)v->comps.size()), [v] { PickVehicle(*v); });
            if (auto v = S.live.veh) { int n = 0; for (int i = 0; i < (int)v->comps.size() && n < 14; ++i) if (Match(v->comps[i].title() + " " + v->comps[i].def->key, q)) { ++n; add(v->comps[i].title(), Fmt("Block at %d, %d, %d", v->comps[i].pos.x, v->comps[i].pos.y, v->comps[i].pos.z), [v, i] { SelectComp(*v, i, true); if (gPage != TAB_OVERVIEW || !PF.inspector) S.gotoTab = TAB_COMPS; }); } }
            if (CU.map) {
                auto& m = *CU.map; int n = 0;
                for (auto& k : CU.known) if (Match(k.second->name, q)) { int f = m.slotFn(k.first.first, k.first.second); add(ClsShort(k.first.first) + "::" + k.second->name, "Function", [f] { OpenFn(f); }); }
                for (int c = 0; c < (int)m.cls.size() && n < 24; ++c) if (m.cls[c].vt && Match(m.cls[c].name, q)) { ++n; add(ClsShort(c), "Class", [c] { OpenClass(c); }); }
            }
        }
    }
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) sel = std::min(sel + 1, (int)hits.size() - 1);
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) sel = std::max(sel - 1, 0);
    int go = enter && sel < (int)hits.size() ? sel : -1;
    ImGui::BeginChild("jl", ImVec2(0, fs * 20));
    for (int i = 0; i < (int)hits.size(); ++i) {
        ImGui::PushID(i); ImVec2 p = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable("##h", i == sel, 0, ImVec2(0, fs * 1.4f))) go = i;
        if (i == sel && (ImGui::IsKeyPressed(ImGuiKey_DownArrow) || ImGui::IsKeyPressed(ImGuiKey_UpArrow))) ImGui::SetScrollHereY();
        auto* dl = ImGui::GetWindowDrawList(); float r = p.x + ImGui::GetContentRegionAvail().x; ImVec2 k = ImGui::CalcTextSize(hits[i].kind.c_str());
        dl->AddText(ImVec2(p.x + 6, p.y + fs * 0.2f), ImGui::GetColorU32(ImGuiCol_Text), hits[i].name.c_str()); dl->AddText(ImVec2(r - k.x - 8, p.y + fs * 0.2f), ImGui::GetColorU32(cDim), hits[i].kind.c_str());
        ImGui::PopID();
    }
    if (hits.empty()) ImGui::TextColored(cDim, "Nothing found");
    ImGui::EndChild();
    if (go >= 0) { auto f = hits[go].go; ImGui::CloseCurrentPopup(); f(); }
    ImGui::EndPopup();
}
