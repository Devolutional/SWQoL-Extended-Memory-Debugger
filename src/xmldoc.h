// A small XML tree that writes back what it read: order, unknown elements and escapes stay as they were.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

struct XNode;
typedef std::shared_ptr<XNode> XPtr;
struct XNode {
    std::string tag;                                            // empty: text or comment, kept in `text` as it was
    std::vector<std::pair<std::string, std::string>> attr;      // values as in the file, still escaped
    std::vector<XPtr> kids;
    std::string text;

    const std::string* raw(const char* k) const { for (auto& a : attr) if (a.first == k) return &a.second; return nullptr; }
    std::string get(const char* k, const char* def = "") const { auto* v = raw(k); return v ? unescape(*v) : def; }
    float num(const char* k, float def = 0) const { auto* v = raw(k); return v && !v->empty() ? (float)atof(v->c_str()) : def; }
    int integer(const char* k, int def = 0) const { auto* v = raw(k); return v && !v->empty() ? atoi(v->c_str()) : def; }
    void set(const std::string& k, const std::string& value) { const std::string e = escape(value); for (auto& a : attr) if (a.first == k) { a.second = e; return; } attr.push_back({k, e}); }
    void erase(const std::string& k) { for (size_t i = 0; i < attr.size(); ++i) if (attr[i].first == k) { attr.erase(attr.begin() + i); return; } }
    XNode* child(const char* t) const { for (auto& k : kids) if (k->tag == t) return k.get(); return nullptr; }
    XNode* need(const char* t) { if (auto* c = child(t)) return c; kids.push_back(std::make_shared<XNode>()); kids.back()->tag = t; return kids.back().get(); }
    void drop(const XNode* c) { for (size_t i = 0; i < kids.size(); ++i) if (kids[i].get() == c) { kids.erase(kids.begin() + i); return; } }
    XPtr copy() const { auto n = std::make_shared<XNode>(); n->tag = tag; n->attr = attr; n->text = text; n->kids.reserve(kids.size()); for (auto& k : kids) n->kids.push_back(k->copy()); return n; }

    // The way the game does it: line breaks stay, and a value with " in it stands in single quotes.
    static std::string escape(const std::string& s) {
        const bool single = s.find('"') != std::string::npos;
        std::string o; o.reserve(s.size());
        for (char c : s) switch (c) { case '&': o += "&amp;"; break; case '<': o += "&lt;"; break; case '>': o += "&gt;"; break; case '\r': break; case '\'': if (single) o += "&apos;"; else o += c; break; default: o += c; }
        return o;
    }
    static std::string unescape(const std::string& s) {
        if (s.find('&') == std::string::npos) return s;
        std::string o; o.reserve(s.size());
        for (size_t i = 0; i < s.size(); ++i) {
            size_t e;
            if (s[i] != '&' || (e = s.find(';', i)) == std::string::npos || e - i > 10) { o += s[i]; continue; }
            const std::string n = s.substr(i + 1, e - i - 1);
            if (n == "amp") o += '&'; else if (n == "lt") o += '<'; else if (n == "gt") o += '>'; else if (n == "quot") o += '"'; else if (n == "apos") o += '\'';
            else if (n[0] == '#') {
                const uint32_t c = n[1] == 'x' ? strtoul(n.c_str() + 2, nullptr, 16) : strtoul(n.c_str() + 1, nullptr, 10);
                if (c < 0x80) o += (char)c; else if (c < 0x800) { o += (char)(0xC0 | c >> 6); o += (char)(0x80 | (c & 63)); } else { o += (char)(0xE0 | c >> 12); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
            } else { o += s[i]; continue; }
            i = e;
        }
        return o;
    }
    // tabs < 0: all on one line, the way the game saves vehicles.
    void write(std::string& o, int tabs = -1) const {
        if (tag.empty()) { o += text; return; }
        if (tabs > 0) o.append(tabs, '\t');
        o += '<'; o += tag;
        for (auto& a : attr) { o += ' '; o += a.first; const char q = a.second.find('"') == std::string::npos ? '"' : '\''; o += '='; o += q; o += a.second; o += q; }
        if (kids.empty()) { o += "/>"; if (tabs >= 0) o += '\n'; return; }
        o += '>'; const bool lines = tabs >= 0 && !(kids.size() == 1 && kids[0]->tag.empty());
        if (lines) o += '\n';
        for (auto& k : kids) k->write(o, lines ? tabs + 1 : -1);
        if (lines && tabs > 0) o.append(tabs, '\t');
        o += "</"; o += tag; o += '>'; if (tabs >= 0) o += '\n';
    }
    std::string str(int tabs = -1) const { std::string o; write(o, tabs); return o; }
};

// Reads one document. `head` gets the <?xml ...?> line. Returns null and an error with its line on broken files.
struct XParser {
    const std::string& s; size_t i = 0; std::string error;
    explicit XParser(const std::string& t) : s(t) {}
    static XPtr parse(const std::string& t, std::string* error = nullptr, std::string* head = nullptr) {
        XParser p(t);
        if (t.compare(0, 3, "\xEF\xBB\xBF") == 0) p.i = 3;
        XPtr r;
        while (!r && p.error.empty()) {
            p.space(); if (p.i >= t.size()) { p.fail("nothing in it"); break; }
            if (t.compare(p.i, 2, "<?") == 0) { size_t e = t.find("?>", p.i); if (e == std::string::npos) { p.fail("the first line does not end"); break; } if (head) *head = t.substr(p.i, e + 2 - p.i); p.i = e + 2; }
            else if (t.compare(p.i, 4, "<!--") == 0) { size_t e = t.find("-->", p.i); if (e == std::string::npos) { p.fail("a comment does not end"); break; } p.i = e + 3; }
            else r = p.element(0);
        }
        if (r && p.error.empty()) { p.space(); if (p.i < t.size() && t.compare(p.i, 4, "<!--") && t[p.i]) p.fail("there is more after the end"); }
        if (error) *error = p.error;
        return p.error.empty() ? r : nullptr;
    }
private:
    void space() { while (i < s.size() && isspace((unsigned char)s[i])) ++i; }
    void fail(const std::string& e) { if (!error.empty()) return; int line = 1; for (size_t k = 0; k < i && k < s.size(); ++k) line += s[k] == '\n'; error = "line " + std::to_string(line) + ": " + e; }
    static bool nameChar(char c) { return isalnum((unsigned char)c) || c == '_' || c == '-' || c == '.' || c == ':' || (unsigned char)c >= 0x80; }
    std::string name() { size_t a = i; while (i < s.size() && nameChar(s[i])) ++i; return s.substr(a, i - a); }
    XPtr element(int depth) {
        if (depth > 60) { fail("too many levels"); return nullptr; }
        if (i >= s.size() || s[i] != '<') { fail("expected <"); return nullptr; }
        ++i; auto n = std::make_shared<XNode>(); n->tag = name(); if (n->tag.empty()) { fail("an element without a name"); return nullptr; }
        for (;;) {
            space(); if (i >= s.size()) { fail("<" + n->tag + "> does not end"); return nullptr; }
            if (s[i] == '/') { if (++i < s.size() && s[i] == '>') { ++i; return n; } fail("a stray /"); return nullptr; }
            if (s[i] == '>') { ++i; break; }
            std::string k = name(); space();
            if (k.empty() || i >= s.size() || s[i] != '=') { fail("a broken attribute in <" + n->tag + ">"); return nullptr; }
            ++i; space(); const char q = i < s.size() ? s[i] : 0; if (q != '"' && q != '\'') { fail("the value of " + k + " has no quotes"); return nullptr; }
            size_t e = s.find(q, ++i); if (e == std::string::npos) { fail("the value of " + k + " does not end"); return nullptr; }
            std::string v = s.substr(i, e - i); if (q == '\'' && v.find('"') == std::string::npos && v.find('\'') != std::string::npos) v = XNode::escape(XNode::unescape(v));
            n->attr.push_back({k, v}); i = e + 1;
        }
        for (;;) {
            size_t a = i, e = s.find('<', i); if (e == std::string::npos) { fail("<" + n->tag + "> is never closed"); return nullptr; }
            bool ink = false; for (size_t k = a; k < e && !ink; ++k) ink = !isspace((unsigned char)s[k]);
            if (ink) { auto t = std::make_shared<XNode>(); t->text = s.substr(a, e - a); n->kids.push_back(t); }
            i = e;
            if (s.compare(i, 4, "<!--") == 0) { e = s.find("-->", i); if (e == std::string::npos) { fail("a comment does not end"); return nullptr; } auto t = std::make_shared<XNode>(); t->text = s.substr(i, e + 3 - i); n->kids.push_back(t); i = e + 3; continue; }
            if (s.compare(i, 2, "</") == 0) {
                i += 2; std::string c = name(); space();
                if (c != n->tag) { fail("</" + c + "> closes <" + n->tag + ">"); return nullptr; }
                if (i >= s.size() || s[i] != '>') { fail("</" + c + " does not end"); return nullptr; }
                ++i; return n;
            }
            auto c = element(depth + 1); if (!c) return nullptr;
            n->kids.push_back(c);
        }
    }
};
