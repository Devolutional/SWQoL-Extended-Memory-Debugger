// Colors a Lua script the way Stormworks runs it: Lua 5.3 plus the game's own functions. Included by mcui.h.
#pragma once
enum LuaKind : u8 { LK_TEXT, LK_KEYWORD, LK_VALUE, LK_NUMBER, LK_STRING, LK_COMMENT, LK_API, LK_CALL, LK_EVENT, LK_SIGN, LK_COUNT };
static const ImU32 kLuaColor[LK_COUNT] = {
    IM_COL32(214, 219, 226, 255), IM_COL32(199, 146, 234, 255), IM_COL32(255, 156, 107, 255), IM_COL32(247, 184, 108, 255), IM_COL32(160, 206, 122, 255),
    IM_COL32(110, 122, 136, 255), IM_COL32(86, 201, 212, 255), IM_COL32(122, 172, 255, 255), IM_COL32(255, 203, 107, 255), IM_COL32(150, 161, 175, 255)};

struct LuaPart { u32 a, b; LuaKind kind; };
struct LuaLine { u32 a = 0, b = 0; std::vector<LuaPart> parts; };

static std::vector<LuaLine> LuaColor(const std::string& s) {
    static const std::set<std::string> keyword = {"and", "break", "do", "else", "elseif", "end", "for", "function", "goto", "if", "in", "local", "not", "or", "repeat", "return", "then", "until", "while"};
    static const std::set<std::string> value = {"true", "false", "nil", "self", "_G", "_ENV"};
    static const std::set<std::string> table = {"input", "output", "property", "screen", "map", "async", "math", "string", "table", "utf8", "debug"};
    static const std::set<std::string> global = {"pairs", "ipairs", "next", "tostring", "tonumber", "type", "select", "unpack", "print", "pcall", "error", "assert", "setmetatable", "getmetatable", "rawget", "rawset", "rawequal", "rawlen"};
    static const std::set<std::string> event = {"onTick", "onDraw", "httpReply", "onRemoveFromSimulation", "onAddToSimulation"};
    std::vector<LuaPart> t; const u32 n = (u32)s.size();
    auto word = [](char c) { return isalnum((u8)c) || c == '_'; };
    auto longEnd = [&](u32 i) -> u32 {  // at a '[': the end of [[...]] or [==[...]==], or 0
        u32 k = i + 1, eq = 0; while (k < n && s[k] == '=') ++k, ++eq;
        if (k >= n || s[k] != '[') return 0;
        std::string close = "]" + std::string(eq, '=') + "]"; size_t e = s.find(close, k + 1);
        return e == std::string::npos ? n : (u32)(e + close.size());
    };
    std::string before, owner;   // the last word, and the table left of a dot
    for (u32 i = 0; i < n;) {
        u32 a = i; char c = s[i]; LuaKind k = LK_TEXT;
        if (isspace((u8)c)) { ++i; continue; }
        if (c == '-' && i + 1 < n && s[i + 1] == '-') { u32 e = i + 2 < n && s[i + 2] == '[' ? longEnd(i + 2) : 0; if (e) i = e; else while (i < n && s[i] != '\n') ++i; k = LK_COMMENT; }
        else if (c == '"' || c == '\'') { for (++i; i < n && s[i] != c && s[i] != '\n'; ++i) if (s[i] == '\\' && i + 1 < n) ++i; if (i < n && s[i] == c) ++i; k = LK_STRING; }
        else if (c == '[' && longEnd(i)) { i = longEnd(i); k = LK_STRING; }
        else if (isdigit((u8)c) || (c == '.' && i + 1 < n && isdigit((u8)s[i + 1]))) {
            bool hex = c == '0' && i + 1 < n && (s[i + 1] | 32) == 'x'; if (hex) i += 2;
            for (; i < n; ++i) { char q = s[i], l = q | 32; if (isalnum((u8)q)) { if ((hex ? l == 'p' : l == 'e') && i + 1 < n && (s[i + 1] == '+' || s[i + 1] == '-')) ++i; } else if (q != '.' || (i + 1 < n && s[i + 1] == '.')) break; }
            k = LK_NUMBER;
        } else if (word(c)) {
            while (i < n && word(s[i])) ++i;
            std::string w = s.substr(a, i - a);
            u32 q = i; while (q < n && (s[q] == ' ' || s[q] == '\t')) ++q;
            bool member = a > 0 && (s[a - 1] == '.' || s[a - 1] == ':') && !(a > 1 && s[a - 2] == '.');
            bool call = q < n && (s[q] == '(' || s[q] == '{' || s[q] == '"' || s[q] == '\'');
            if (member) k = table.count(before) ? LK_API : call ? LK_CALL : LK_TEXT;
            else if (keyword.count(w)) k = LK_KEYWORD;
            else if (value.count(w)) k = LK_VALUE;
            else if (event.count(w)) k = LK_EVENT;
            else if (table.count(w) && q < n && (s[q] == '.' || s[q] == '[')) k = LK_API;
            else if (global.count(w)) k = LK_API;
            else if (call) k = LK_CALL;
            before = member && !table.count(before) ? "" : w;
        } else { ++i; k = LK_SIGN; }
        if (!t.empty() && t.back().kind == k && k == LK_SIGN && t.back().b == a) t.back().b = i; else t.push_back({a, i, k});
    }
    // cut into lines
    std::vector<LuaLine> out; size_t p = 0;
    for (u32 a = 0;;) {
        size_t e = s.find('\n', a); u32 b = e == std::string::npos ? n : (u32)e;
        LuaLine l; l.a = a; l.b = b > a && s[b - 1] == '\r' ? b - 1 : b;
        while (p < t.size() && t[p].b <= a) ++p;
        for (size_t q = p; q < t.size() && t[q].a < l.b; ++q) l.parts.push_back({std::max(t[q].a, a), std::min(t[q].b, l.b), t[q].kind});
        out.push_back(std::move(l));
        if (e == std::string::npos) break;
        a = b + 1;
    }
    return out;
}

static void LuaView(const std::string& s) {
    static std::string of; static std::vector<LuaLine> lines; static size_t longest = 0;
    if (of != s || lines.empty()) { of = s; lines = LuaColor(of); longest = 0; for (auto& l : lines) longest = std::max<size_t>(longest, l.b - l.a); ImGui::SetScrollX(0); ImGui::SetScrollY(0); }
    if (gMono) ImGui::PushFont(gMono);
    const float cw = ImGui::CalcTextSize("0").x, lh = ImGui::GetTextLineHeight() + 3; const int digits = (int)std::to_string(lines.size()).size(); const float left = cw * (digits + 2);
    ImGuiListClipper cl; cl.Begin((int)lines.size(), lh);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    auto* dl = ImGui::GetWindowDrawList();
    while (cl.Step()) for (int i = cl.DisplayStart; i < cl.DisplayEnd; ++i) {
        ImVec2 p = ImGui::GetCursorScreenPos(); auto& l = lines[i];
        ImGui::Dummy(ImVec2(left + cw * longest, lh));
        std::string no = std::to_string(i + 1);
        dl->AddText(ImVec2(p.x + cw * (digits - (int)no.size()), p.y), IM_COL32(84, 94, 107, 255), no.c_str());
        // Every character has the same width in this font, except tabs, which are shown as two spaces.
        float x = p.x + left; u32 at = l.a;
        auto skip = [&](u32 to) { for (; at < to; ++at) x += s[at] == '\t' ? cw * 2 : cw; };
        for (auto& q : l.parts) {
            skip(q.a);
            u32 from = q.a; for (u32 k = q.a; k <= q.b; ++k) if (k == q.b || s[k] == '\t') { if (k > from) { dl->AddText(ImVec2(x, p.y), kLuaColor[q.kind], s.c_str() + from, s.c_str() + k); x += ImGui::CalcTextSize(s.c_str() + from, s.c_str() + k).x; } if (k < q.b) x += cw * 2; from = k + 1; }
            at = q.b;
        }
    }
    ImGui::PopStyleVar();
    if (gMono) ImGui::PopFont();
}
