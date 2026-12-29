// The look: every color of the window, its shapes and its fonts. Themes are small text files, "key value" on each line.
// Included by main.cpp before anything that draws; the page that edits them is themeui.h.
#pragma once
enum Col { TC_ACCENT, TC_TEXT, TC_DIM, TC_BACK, TC_BARS, TC_PANEL, TC_POPUP, TC_LINE, TC_FIELD, TC_BUTTON, TC_SELECT, TC_HEAD, TC_GOOD, TC_WARN, TC_BAD,
    TC_CODE, TC_NUMBERS, TC_LK, TC_VIEW = TC_LK + 10, TC_ELEMENT, TC_LUAEL, TC_SKY, TC_KIND, TC_COUNT = TC_KIND + 9 };
struct ColDef { const char *key, *group, *name, *tip; u32 rgb; int on; };   // on: what it is read on, for the contrast check. -1: it isn't text
static const ColDef kCols[TC_COUNT] = {
    {"accent", "Window", "Accent", "Links, ticks, icons of the open page.", 0x6EB0FF, TC_BACK}, {"text", "Window", "Text", "Everything you read.", 0xE4E7EB, TC_BACK}, {"dim", "Window", "Quiet text", "Labels, notes and hints.", 0x8F99A6, TC_BACK},
    {"back", "Window", "Background", "Behind the pages.", 0x0F1114, -1}, {"bars", "Window", "Bars", "The left bar and the bottom row.", 0x0A0C0E, -1}, {"panel", "Window", "Panels", "The boxes for the selected block.", 0x131519, -1}, {"popup", "Window", "Menus and tips", "Menus, lists and explanations.", 0x1B1E23, -1}, {"line", "Window", "Lines", "Borders and separators.", 0x292E35, -1},
    {"field", "Controls", "Fields", "Where you type or pick, and ticks.", 0x23282E, -1}, {"button", "Controls", "Buttons", "", 0x24292F, -1}, {"select", "Controls", "Selected", "The open page, tab, and chosen rows.", 0x273748, -1}, {"head", "Controls", "Table heads", "", 0x181B20, -1},
    {"good", "Messages", "Good", "On, running, fine.", 0x73D98C, TC_BACK}, {"warn", "Messages", "Warning", "", 0xFABF4D, TC_BACK}, {"bad", "Messages", "Bad", "Errors, and off.", 0xFA6B6B, TC_BACK},
    {"code", "Code", "Background", "Behind the code.", 0x23282E, -1}, {"numbers", "Code", "Line numbers", "", 0x545E6B, -1},
    {"plain", "Code", "Names", "Your variables.", 0xD6DBE2, TC_CODE}, {"keyword", "Code", "Keywords", "if, for, function, end", 0xC792EA, TC_CODE}, {"value", "Code", "true, false, nil", "", 0xFF9C6B, TC_CODE}, {"number", "Code", "Numbers", "", 0xF7B86C, TC_CODE}, {"string", "Code", "Text in quotes", "", 0xA0CE7A, TC_CODE}, {"comment", "Code", "Comments", "", 0x6E7A88, TC_CODE},
    {"api", "Code", "Game functions", "input, screen, math", 0x56C9D4, TC_CODE}, {"call", "Code", "Function calls", "", 0x7AACFF, TC_CODE}, {"event", "Code", "onTick, onDraw", "", 0xFFCB6B, TC_CODE}, {"sign", "Code", "Signs", "= + ( ) ,", 0x96A1AF, TC_CODE},
    {"view", "Pictures", "3D view and boards", "Behind the vehicle and the microcontroller board.", 0x0E1116, -1}, {"element", "Pictures", "Elements", "A part on the microcontroller board.", 0x22272F, -1}, {"luaelement", "Pictures", "Lua elements", "", 0x26283E, -1}, {"sky", "Pictures", "Sky and fog", "The 3D world map.", 0x263240, -1},
    {"onoff", "Signals", "On/Off", "", 0xF25454, TC_BACK}, {"num", "Signals", "Number", "", 0x73D966, TC_BACK}, {"composite", "Signals", "Composite", "", 0xCC80F2, TC_BACK}, {"video", "Signals", "Video", "", 0xF2A6D9, TC_BACK}, {"audio", "Signals", "Audio", "", 0x59D9CC, TC_BACK}, {"electric", "Signals", "Electric", "", 0xFAD94D, TC_BACK}, {"fluid", "Signals", "Fluid", "", 0x59A6FF, TC_BACK}, {"torque", "Signals", "Torque", "", 0xFA9940, TC_BACK}, {"rope", "Signals", "Rope", "", 0xBFB399, TC_BACK}};
struct ThemeDef {
    std::string name = "Dark", font = "Segoe UI", code = "Consolas"; u32 c[TC_COUNT]; int round = 5, space = 100, size = 17, codeSize = 15; bool frames = false;
    ThemeDef() { for (int i = 0; i < TC_COUNT; ++i) c[i] = kCols[i].rgb; }
    bool same(const ThemeDef& o) const { return !memcmp(c, o.c, sizeof c) && round == o.round && space == o.space && size == o.size && codeSize == o.codeSize && frames == o.frames && font == o.font && code == o.code; }
    std::string text() const { std::string s = "name " + name + "\n"; for (int i = 0; i < TC_COUNT; ++i) s += Fmt("%s %06X\n", kCols[i].key, c[i]); return s + Fmt("round %d\nspace %d\nframes %d\nsize %d\ncodesize %d\n", round, space, frames, size, codeSize) + "font " + font + "\ncode_font " + code + "\n"; }
    bool read(const std::string& s) {   // unknown lines are skipped, missing ones keep what is there. false: nothing in it is a theme
        int n = 0; for (size_t i = 0; i < s.size();) { size_t e = s.find('\n', i); if (e == std::string::npos) e = s.size(); std::string l = s.substr(i, e - i); i = e + 1; while (!l.empty() && (u8)l.back() <= ' ') l.pop_back(); size_t a = 0; while (a < l.size() && (u8)l[a] <= ' ') ++a; l.erase(0, a); const size_t g = l.find(' '); if (g == std::string::npos) continue;
            const std::string k = l.substr(0, g), v = l.substr(l.find_first_not_of(' ', g)); const int d = atoi(v.c_str());
            if (k == "name") name = v.substr(0, 60); else if (k == "font") font = v.substr(0, 60); else if (k == "code_font") code = v.substr(0, 60); else if (k == "round") round = std::max(0, std::min(12, d)); else if (k == "space") space = std::max(60, std::min(150, d)); else if (k == "frames") frames = d != 0; else if (k == "size") size = std::max(12, std::min(24, d)); else if (k == "codesize") codeSize = std::max(10, std::min(24, d));
            else for (int q = 0; q < TC_COUNT; ++q) if (k == kCols[q].key) { const char* p = v.c_str() + (v[0] == '#'); char* end; const u32 x = strtoul(p, &end, 16); if (end - p == 6) c[q] = x, ++n; break; } }
        return n > 0;
    }
};
static ThemeDef gTheme;
// ---- colors
static ImVec4 Rgb(u32 c, float a = 1) { return ImVec4((c >> 16 & 255) / 255.f, (c >> 8 & 255) / 255.f, (c & 255) / 255.f, a); }
static u32 ToRgb(const float* v) { auto q = [](float x) { return (u32)std::max(0.f, std::min(255.f, x * 255 + .5f)); }; return q(v[0]) << 16 | q(v[1]) << 8 | q(v[2]); }
static u32 MixRgb(u32 a, u32 b, float t) { u32 r = 0; for (int s = 0; s < 24; s += 8) r |= (u32)((a >> s & 255) * (1 - t) + (b >> s & 255) * t + .5f) << s; return r; }
static ImU32 Th(int slot, int alpha = 255) { const u32 c = gTheme.c[slot]; return IM_COL32(c >> 16 & 255, c >> 8 & 255, c & 255, alpha); }
static ImVec4 ThV(int slot, float alpha = 1) { return Rgb(gTheme.c[slot], alpha); }
static ImVec4 ThMix(int a, int b, float t) { return Rgb(MixRgb(gTheme.c[a], gTheme.c[b], t)); }
static ImU32 ThMixU(int a, int b, float t, int alpha = 255) { const u32 c = MixRgb(gTheme.c[a], gTheme.c[b], t); return IM_COL32(c >> 16 & 255, c >> 8 & 255, c & 255, alpha); }
static float Light(u32 c) { float l = 0; static const float w[3] = {.0722f, .7152f, .2126f}; for (int i = 0; i < 3; ++i) { const float v = (c >> (i * 8) & 255) / 255.f; l += w[i] * (v <= .03928f ? v / 12.92f : powf((v + .055f) / 1.055f, 2.4f)); } return l; }
static float Contrast(u32 a, u32 b) { float x = Light(a), y = Light(b); if (x < y) std::swap(x, y); return (x + .05f) / (y + .05f); }   // 1: the same, 21: black on white
// The same color, lighter or darker, until it can be read on "on".
static u32 Readable(u32 c, u32 on, float need) { const u32 to = Light(on) < .18f ? 0xFFFFFF : 0; for (float t = 0; t < 1; t += .04f) { const u32 q = MixRgb(c, to, t); if (Contrast(q, on) >= need) return q; } return to; }
static ImVec4 cAccent(0.43f, 0.69f, 1.0f, 1), cDim(0.56f, 0.60f, 0.65f, 1), cGood(0.45f, 0.85f, 0.55f, 1), cWarn(0.98f, 0.75f, 0.30f, 1), cBad(0.98f, 0.42f, 0.42f, 1);   // follow the theme
static ImVec4 KindColor(int k) { return k >= 0 && k < 9 ? ThV(TC_KIND + k) : ImVec4(.6f, .6f, .6f, 1); }   // starts with the colors the game uses for its node types

static void Theme(float scale) {
    ImGui::GetStyle() = ImGuiStyle(); ImGuiStyle& s = ImGui::GetStyle(); const auto& t = gTheme; const bool dark = Light(t.c[TC_BACK]) < .18f; if (dark) ImGui::StyleColorsDark(); else ImGui::StyleColorsLight();
    const float r = (float)t.round, k = t.space / 100.f;
    s.WindowRounding = 0; s.ChildRounding = r ? r + 1 : 0; s.FrameRounding = s.GrabRounding = s.TabRounding = r; s.PopupRounding = r ? r + 2 : 0; s.ScrollbarRounding = r ? r + 3 : 0;
    s.WindowPadding = ImVec2(12 * k, 10 * k); s.FramePadding = ImVec2(9 * k, 4 * k); s.ItemSpacing = ImVec2(8 * k, 6 * k); s.CellPadding = ImVec2(7 * k, 4 * k); s.ScrollbarSize = 11; s.PopupBorderSize = 1; s.ChildBorderSize = 1; s.FrameBorderSize = t.frames ? 1.f : 0.f; s.TabBarOverlineSize = 0; s.SeparatorTextBorderSize = 1; s.SeparatorTextPadding = ImVec2(0, 5 * k);
    cAccent = ThV(TC_ACCENT); cDim = ThV(TC_DIM); cGood = ThV(TC_GOOD); cWarn = ThV(TC_WARN); cBad = ThV(TC_BAD); { const ImVec4 q = ThV(TC_VIEW); memcpy(gViewBack, &q, 16); }
    auto* c = s.Colors; const ImVec4 none(0, 0, 0, 0); auto set = [&](std::initializer_list<int> to, ImVec4 v) { for (int i : to) c[i] = v; };
    set({ImGuiCol_Text}, ThV(TC_TEXT)); set({ImGuiCol_TextDisabled}, cDim); set({ImGuiCol_WindowBg}, ThV(TC_BACK)); set({ImGuiCol_PopupBg}, ThV(TC_POPUP)); set({ImGuiCol_TitleBg, ImGuiCol_TitleBgActive, ImGuiCol_TitleBgCollapsed}, ThMix(TC_POPUP, TC_TEXT, .04f)); set({ImGuiCol_ModalWindowDimBg}, ImVec4(0, 0, 0, .47f)); set({ImGuiCol_Border, ImGuiCol_Separator}, ThV(TC_LINE));
    set({ImGuiCol_ChildBg, ImGuiCol_Tab, ImGuiCol_TabDimmed, ImGuiCol_TableRowBg, ImGuiCol_ScrollbarBg}, none);
    set({ImGuiCol_FrameBg}, ThV(TC_FIELD)); set({ImGuiCol_FrameBgHovered}, ThMix(TC_FIELD, TC_TEXT, .045f)); set({ImGuiCol_FrameBgActive}, ThMix(TC_FIELD, TC_TEXT, .085f));
    set({ImGuiCol_Button, ImGuiCol_TabDimmedSelected}, ThV(TC_BUTTON)); set({ImGuiCol_ButtonHovered}, ThMix(TC_BUTTON, TC_TEXT, .065f)); set({ImGuiCol_ButtonActive}, ThMix(TC_BUTTON, TC_TEXT, .125f)); set({ImGuiCol_TabHovered}, ThMix(TC_BACK, TC_TEXT, .125f));
    set({ImGuiCol_Header, ImGuiCol_TabSelected}, ThV(TC_SELECT)); set({ImGuiCol_HeaderHovered}, ThMix(TC_SELECT, TC_BUTTON, .45f)); set({ImGuiCol_HeaderActive}, ThMix(TC_SELECT, TC_ACCENT, .14f));
    set({ImGuiCol_TableHeaderBg}, ThV(TC_HEAD)); set({ImGuiCol_TableBorderStrong}, ThMix(TC_LINE, TC_BACK, .15f)); set({ImGuiCol_TableBorderLight}, ThMix(TC_LINE, TC_BACK, .4f)); set({ImGuiCol_TableRowBgAlt}, ThV(TC_TEXT, .022f));
    set({ImGuiCol_ScrollbarGrab}, ThMix(TC_BACK, TC_TEXT, .19f)); set({ImGuiCol_ScrollbarGrabHovered}, ThMix(TC_BACK, TC_TEXT, .27f)); set({ImGuiCol_ScrollbarGrabActive}, ThMix(TC_BACK, TC_TEXT, .35f));
    set({ImGuiCol_CheckMark, ImGuiCol_SliderGrabActive, ImGuiCol_PlotLines, ImGuiCol_TextLink, ImGuiCol_NavCursor}, cAccent); set({ImGuiCol_SliderGrab}, ThMix(TC_ACCENT, TC_BACK, .25f)); set({ImGuiCol_PlotHistogram}, ThMix(TC_ACCENT, TC_BACK, .42f)); set({ImGuiCol_TextSelectedBg}, ThV(TC_ACCENT, .3f));
    s.ScaleAllSizes(scale);
}
