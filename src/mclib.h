// Lua libraries in microcontroller scripts: require("Folder.File") pulls a file from the "libraries" folder into the script, because the
// game knows no require. Parts between ---@section NAME and ---@endsection that nothing uses are left out, the way LifeBoatAPI is made for.
#pragma once
#include <algorithm>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace mc {
typedef std::function<bool(const std::string& name, std::string& text)> Finder;   // name: "LifeBoatAPI.Maths.LBVec"
struct Src { std::string file; int line; };
struct Built { std::string text, error; int files = 0, cut = 0; std::vector<Src> from; };   // from: where each line of the text came from, for BuildRun

// Without comments and needless space. lines: line breaks stay, so that the numbers in error messages do too.
inline std::string Shorten(const std::string& s, bool lines) {
    std::string o; size_t i = 0; const size_t n = s.size(); bool gap = false; auto word = [](char c) { return isalnum((unsigned char)c) || c == '_'; };
    auto longEnd = [&](size_t a) -> size_t { size_t k = a + 1, eq = 0; while (k < n && s[k] == '=') ++k, ++eq; if (k >= n || s[k] != '[') return 0; const std::string c = "]" + std::string(eq, '=') + "]"; const size_t e = s.find(c, k + 1); return e == std::string::npos ? n : e + c.size(); };
    auto put = [&](const std::string& t) { if (gap && !o.empty() && o.back() != '\n') { const char a = o.back(), b = t[0]; if ((word(a) && word(b)) || (a == '-' && b == '-') || (a == '[' && b == '[') || (isdigit((unsigned char)a) && b == '.') || (a == '.' && (b == '.' || isdigit((unsigned char)b)))) o += ' '; } gap = false; o += t; };
    while (i < n) {
        const char c = s[i]; if (c == '\n') { if (lines) { o += '\n'; gap = false; } else gap = true; ++i; continue; } if (isspace((unsigned char)c)) { gap = true; ++i; continue; }
        if (c == '-' && i + 1 < n && s[i + 1] == '-') { size_t e = i + 2 < n && s[i + 2] == '[' ? longEnd(i + 2) : 0; if (e) { if (lines) for (size_t k = i; k < e; ++k) if (s[k] == '\n') o += '\n'; i = e; } else while (i < n && s[i] != '\n') ++i; gap = true; continue; }
        size_t e = i; if (c == '"' || c == '\'') { for (++e; e < n && s[e] != c; ++e) if (s[e] == '\\') ++e; e = std::min(n, e + 1); } else if (c == '[' && longEnd(i)) e = longEnd(i); else if (word(c)) { while (e < n && (word(s[e]) || (isdigit((unsigned char)c) && s[e] == '.' && !(e + 1 < n && s[e + 1] == '.')))) ++e; } else ++e;
        put(s.substr(i, e - i)); i = e;
    }
    while (!o.empty() && o.back() == '\n') o.pop_back(); return o;
}
// "FCS/Vehicle.lua", "FCS\\Vehicle" and "FCS.Vehicle" are the same file.
inline std::string ModuleName(std::string n) {
    if (n.size() > 4 && (n.compare(n.size() - 4, 4, ".lua") == 0 || n.compare(n.size() - 4, 4, ".LUA") == 0)) n.resize(n.size() - 4);
    for (char& c : n) if (c == '/' || c == '\\') c = '.';
    for (size_t i = 0; (i = n.find("..")) != std::string::npos;) n.erase(i, 1);
    while (!n.empty() && n[0] == '.') n.erase(0, 1);
    if (n.compare(0, 4, "src.") == 0) n.erase(0, 4);
    if (n.size() > 5 && n.compare(n.size() - 5, 5, ".init") == 0) n.resize(n.size() - 5);
    return n;
}
// A line that loads a file: require("name"), local V = require("name") or V.x = require "name". into: what stands left of the =, with "local".
struct Load { bool on = false; std::string name, into, rest; };
inline Load ReadLoad(const std::string& line) {
    Load l; const size_t n = line.size(); auto word = [](char c) { return isalnum((unsigned char)c) || c == '_'; }; auto skip = [&](size_t i) { while (i < n && isspace((unsigned char)line[i])) ++i; return i; };
    size_t i = skip(0); const size_t from = i; if (line.compare(i, 7, "require") != 0 || (i + 7 < n && word(line[i + 7]))) {
        size_t k = i; if (line.compare(k, 5, "local") == 0 && k + 5 < n && isspace((unsigned char)line[k + 5])) k = skip(k + 5);
        const size_t name = k; while (k < n && (word(line[k]) || line[k] == '.')) ++k; if (k == name || isdigit((unsigned char)line[name])) return l; const size_t e = k; k = skip(k); if (k < n && line[k] == '<') { while (k < n && line[k] != '>') ++k; k = skip(k + 1); }
        if (k >= n || line[k] != '=' || (k + 1 < n && line[k + 1] == '=')) return l; k = skip(k + 1); if (line.compare(k, 7, "require") != 0 || (k + 7 < n && word(line[k + 7]))) return l; l.into = line.substr(from, e - from); i = k;
    }
    size_t q = skip(i + 7); const bool bracket = q < n && line[q] == '('; if (bracket) q = skip(q + 1); if (q >= n || (line[q] != '"' && line[q] != '\'')) { l.into.clear(); return l; } const size_t z = line.find(line[q], q + 1); if (z == std::string::npos) { l.into.clear(); return l; }
    size_t r = skip(z + 1); if (bracket) { if (r >= n || line[r] != ')') { l.into.clear(); return l; } r = skip(r + 1); } if (r < n && (line[r] == '.' || line[r] == '(' || line[r] == ':' || line[r] == '[')) { l.into.clear(); return l; }   // require("x").y: not one of these lines
    if (r < n && line[r] == ';') r = skip(r + 1); l.on = true; l.name = ModuleName(line.substr(q + 1, z - q - 1)); l.rest = r < n && line.compare(r, 2, "--") ? line.substr(r) : ""; return l;
}
// A file that ends with "return something" at the start of a line gives that to V in V = require("file").
inline bool GivesBack(const std::string& s) { for (size_t a = 0; a < s.size();) { if (s.compare(a, 6, "return") == 0 && (a + 6 >= s.size() || !(isalnum((unsigned char)s[a + 6]) || s[a + 6] == '_'))) return true; a = s.find('\n', a); if (a == std::string::npos) break; ++a; } return false; }
inline bool Requires(const std::string& s) { return s.find("require") != std::string::npos; }
inline bool Needs(const std::string& s) { return Requires(s) || s.find("---@section") != std::string::npos; }   // has parts that Build puts in or leaves out
// Leaves out the parts between ---@section and ---@endsection that nothing uses, the way LifeBoatAPI does. One at a time, because every part that goes can make another one useless.
// gone: called with the first and last place of each part before it goes. Marks of Build stay.
inline int CutSections(std::string& t, const std::function<void(size_t, size_t)>& gone) {
    int cut = 0; const char open = '\x01', shut = '\x02';
    auto uses = [](const std::string& s, const std::string& id) { int n = 0; auto word = [](char c) { return isalnum((unsigned char)c) || c == '_'; }; for (size_t i = s.find(id); i != std::string::npos; i = s.find(id, i + 1)) if ((!i || !word(s[i - 1])) && (i + id.size() >= s.size() || !word(s[i + id.size()]))) ++n; return n; };
    for (bool again = true; again;) {
        again = false; for (size_t i = t.find("---@section"); i != std::string::npos; i = t.find("---@section", i + 1)) {
            const size_t e = t.find('\n', i); if (e == std::string::npos) break; std::vector<std::string> w(1); for (size_t k = i + 11; k < e; ++k) if (isspace((unsigned char)t[k])) { if (!w.back().empty()) w.emplace_back(); } else w.back() += t[k]; if (w.back().empty()) w.pop_back(); if (w.empty() || w[0] == "PATTERN") continue; if (w[0] == "EXACT") w.erase(w.begin()); if (w.empty()) continue;
            size_t at = 1; int need = 1; if (at < w.size() && isdigit((unsigned char)w[at][0])) need = atoi(w[at++].c_str()); const std::string name = at < w.size() ? w[at] : "";
            size_t z = std::string::npos; for (size_t k = t.find("---@endsection", e); k != std::string::npos; k = t.find("---@endsection", k + 1)) { size_t f = t.find('\n', k); if (f == std::string::npos) f = t.size(); std::string rest = t.substr(k + 14, f - k - 14); while (!rest.empty() && isspace((unsigned char)rest.back())) rest.pop_back(); size_t g = 0; while (g < rest.size() && isspace((unsigned char)rest[g])) ++g; if (rest.substr(g) == name) { z = std::min(t.size(), f + 1); break; } } if (z == std::string::npos) continue;
            const std::string out = t.substr(0, i) + t.substr(z); if (uses(out, w[0]) >= need) continue; if (gone) gone(i, z); std::string keep; for (size_t k = i; k < z; ++k) if (t[k] == open || t[k] == shut) keep += t[k]; t = t.substr(0, i) + keep + t.substr(z); ++cut; again = true; break;
        }
    }
    return cut;
}
// shorten: the whole script without comments, for the file. Otherwise the libraries take the one line their require stood in.
inline Built Build(const std::string& script, const Finder& find, bool shorten) {
    Built b; std::map<std::string, int> had; int made = 0; const char open = '\x01', shut = '\x02';
    std::function<std::string(const std::string&, int)> expand = [&](const std::string& s, int deep) {
        std::string o; size_t a = 0; while (a <= s.size()) {
            size_t e = s.find('\n', a); if (e == std::string::npos) e = s.size(); std::string line = s.substr(a, e - a); while (!line.empty() && line.back() == '\r') line.pop_back(); const Load l = ReadLoad(line);
            bool took = false; if (l.on) {
                took = true; std::string text; auto wrap = [&](const std::string& t) { o += deep ? t + "\n" : std::string(1, open) + "\n" + t + "\n" + shut; };
                if (deep > 30) b.error = "files that need each other without end"; else if (!had.count(l.name)) {
                    had[l.name] = 0; if (find(l.name, text)) { ++b.files; std::string t; for (char c : text) if (c != '\r' && c != open && c != shut) t += c; const bool gives = GivesBack(t); if (gives) had[l.name] = ++made; const std::string inner = expand(t, deep + 1); wrap(gives ? "M_" + std::to_string(had[l.name]) + "=(function()\n" + inner + "\nend)()" : inner); }
                    else if (b.error.empty()) b.error = "file \"" + l.name + "\" was not found"; }
                if (!l.into.empty()) o += l.into + "=" + (had[l.name] ? "M_" + std::to_string(had[l.name]) : std::string("true")) + " ";
                o += l.rest;
            }
            if (!took) o += line; if (e == s.size()) break; o += '\n'; a = e + 1;
        }
        return o;
    };
    std::string t = expand(script, 0);
    b.cut = CutSections(t, nullptr);
    // ---- libraries on one line, then the marks go
    std::string o; for (size_t i = 0; i < t.size();) { if (t[i] != open) { o += t[i++]; continue; } int d = 1; size_t e = i + 1; for (; e < t.size() && d; ++e) d += t[e] == open ? 1 : t[e] == shut ? -1 : 0; std::string in; for (size_t k = i + 1; k + 1 < e; ++k) if (t[k] != open && t[k] != shut) in += t[k]; o += Shorten(in, false) + " "; i = e; }
    b.text = shorten ? Shorten(o, true) : o; if (shorten) { std::string q; bool nl = true; for (char c : b.text) { if (c == '\n') { if (!nl) q += c; nl = true; } else { q += c; nl = false; } } b.text = q; } return b;
}
// The same script for running it here: every line stays a line, and from says which file it is out of.
inline Built BuildRun(const std::string& script, const std::string& name, const Finder& find) {
    Built b; std::map<std::string, int> had; int made = 0; std::string t; std::function<void(const std::string&, const std::string&, int)> expand = [&](const std::string& s, const std::string& file, int deep) {
        int no = 0; for (size_t a = 0; a <= s.size();) {
            size_t e = s.find('\n', a); if (e == std::string::npos) e = s.size(); std::string line = s.substr(a, e - a); while (!line.empty() && line.back() == '\r') line.pop_back(); ++no;
            const Load l = ReadLoad(line); if (l.on) {
                std::string x; line.clear(); if (deep > 30) b.error = "files that need each other without end"; else if (!had.count(l.name)) {
                    had[l.name] = 0; if (find(l.name, x)) { ++b.files; const bool gives = GivesBack(x); if (gives) { had[l.name] = ++made; t += "M_" + std::to_string(made) + "=(function()\n"; b.from.push_back({file, no}); } expand(x, l.name, deep + 1); if (gives) line = "end)() "; }
                    else if (b.error.empty()) b.error = file + ", line " + std::to_string(no) + ": there is no file for require(\"" + l.name + "\")"; }
                if (!l.into.empty()) line += l.into + "=" + (had[l.name] ? "M_" + std::to_string(had[l.name]) : std::string("true")) + " "; line += l.rest;
            }
            t += line; t += '\n'; b.from.push_back({file, no}); if (e == s.size()) break; a = e + 1;
        }
    };
    expand(script, name, 0); b.cut = CutSections(t, [&](size_t i, size_t z) { const auto l = std::count(t.begin(), t.begin() + i, '\n'), n = std::count(t.begin() + i, t.begin() + z, '\n'); b.from.erase(b.from.begin() + l, b.from.begin() + l + n); });
    b.text = t; return b;
}
}  // namespace mc
