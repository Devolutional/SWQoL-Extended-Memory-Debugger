// What the Lua editor knows about a script: names, types, texts and mistakes. Reads the notes that LifeBoatAPI and VS Code use
// (---@class, ---@field, ---@param, ---@return, ---@type, ---@generic, ---@alias) and works out the rest from the code.
// Everything is read anew after each change; the game's functions, LifeBoatAPI and a project of some thousand lines take a few milliseconds.
#pragma once
#include "mclib.h"
#include <algorithm>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include "luadefs.h"

namespace ls {
enum Tk : char { T_NAME, T_KEY, T_NUM, T_STR, T_OP, T_EOF };
struct Token { Tk t; int a, b, line, doc; };
struct Param { std::string name, type, text; };
struct Node; struct Func; struct Scope;
struct Doc { std::string text, cls, type, alias; std::vector<Param> params, rets, fields; std::vector<std::string> bases, generics; std::vector<std::pair<std::string, std::string>> values; bool event = false; int end = 0, pos = 0; };
struct Expr { int file, tok, nth; Scope* scope; };
enum Kind : char { K_VAR, K_FUNC, K_FIELD, K_CLASS, K_PARAM, K_KEY, K_SNIP, K_EVENT, K_FILE, K_WORD };
struct Node {
    std::string name, type, text, cls; std::map<std::string, Node*> kids; std::vector<Expr> exprs; Func* fn = nullptr; Node* self = nullptr; Node* up = nullptr;
    int file = -1, pos = -1, line = 0, from = 0; bool local = false, table = false, event = false, param = false; Expr loop{-1, 0, 0, nullptr}; bool busy = false; std::vector<std::pair<int, int>> made;   // made: file and line of every function with this name
};
struct Func { std::vector<Param> params, rets; std::vector<std::string> generics; std::vector<Expr> returns; bool colon = false, dots = false; int end = 0; Node* node = nullptr; Scope* scope = nullptr; };
struct Scope { Scope* up = nullptr; int a = 0, b = 0; std::vector<Node*> names; std::string in; bool fn = false; };   // in: the global function this code is part of
enum TyK : char { Y_NONE, Y_NIL, Y_NUM, Y_STR, Y_BOOL, Y_FN, Y_TAB, Y_CLS, Y_LIST, Y_MAP, Y_ANY };
struct Ty { TyK k = Y_NONE; std::string name; Node* node = nullptr; Node* more = nullptr; Func* fn = nullptr; std::shared_ptr<Ty> key, item; };
struct Use { std::string name; int pos, file; Scope* scope; std::vector<std::pair<std::string, int>> path; bool call; };
struct Alias { std::string text; std::vector<std::pair<std::string, std::string>> values; };
struct Cls { std::vector<std::string> bases; Node* fields = nullptr; std::vector<Node*> tables; std::string text; int file = -1, pos = -1, line = 0; };
struct File { std::string name, text; bool fixed = false, seen = true; std::vector<Token> tok; std::vector<Doc> docs; std::vector<int> pair; Scope* top = nullptr; std::map<int, Func*> funcs; std::map<int, Node*> tables; std::vector<std::pair<std::string, int>> requires_; std::vector<Expr> gives; std::vector<Scope*> scopes; };
struct Item { std::string label, insert, detail, text, need; Kind kind = K_VAR; int score = 0; };
struct Note { int file, pos, end, line, level; std::string text, fix, with; int fixA = 0, fixB = 0; };   // level: 2 stops the script, 1 most likely wrong, 0 a hint. fix: words for the button

inline std::string Close(const std::string& w, const std::map<std::string, Node*>& in) {   // the name somebody most likely meant
    if (w.size() < 3) return "";
    std::string best; int low = 4; auto lower = [](std::string s) { for (char& c : s) c = (char)tolower((unsigned char)c); return s; }; const std::string a = lower(w); for (auto& k : in) { const std::string b = lower(k.first); const int n = (int)a.size(), m = (int)b.size(); if (abs(n - m) > 3 || k.first == w) continue; std::vector<int> p(m + 1), q(m + 1), pp(m + 1); for (int j = 0; j <= m; ++j) p[j] = j; for (int i = 1; i <= n; ++i) { q[0] = i; for (int j = 1; j <= m; ++j) { q[j] = std::min({p[j] + 1, q[j - 1] + 1, p[j - 1] + (a[i - 1] != b[j - 1])}); if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) q[j] = std::min(q[j], pp[j - 2] + 1); } pp = p; std::swap(p, q); } if (p[m] < low && p[m] * 3 <= std::max(3, n)) { low = p[m]; best = k.first; } } return best;
}

struct World {
    std::deque<Node> nodes; std::deque<Func> funcs; std::deque<Scope> scopes; std::deque<File> files; Node* G = nullptr; std::map<std::string, Cls> classes; std::map<std::string, Alias> aliases; std::vector<Use> uses; std::vector<Note> notes; bool addon = false;
    Node* mk(const std::string& n) { nodes.emplace_back(); nodes.back().name = n; return &nodes.back(); }
    Node* kid(Node* p, const std::string& n) { auto& k = p->kids[n]; if (!k) { k = mk(n); k->up = p; } return k; }

    // ---- words
    static bool word(char c) { return isalnum((unsigned char)c) || c == '_' || (unsigned char)c >= 0x80; }
    static bool keyword(const std::string& s) { static const std::set<std::string> k = {"and", "break", "do", "else", "elseif", "end", "false", "for", "function", "goto", "if", "in", "local", "nil", "not", "or", "repeat", "return", "then", "true", "until", "while"}; return k.count(s) != 0; }
    static size_t longEnd(const std::string& s, size_t i) { size_t k = i + 1, eq = 0; const size_t n = s.size(); while (k < n && s[k] == '=') ++k, ++eq; if (k >= n || s[k] != '[') return 0; const std::string c = "]" + std::string(eq, '=') + "]"; const size_t e = s.find(c, k + 1); return e == std::string::npos ? n : e + c.size(); }
    static std::string trim(const std::string& s) { size_t a = 0, b = s.size(); while (a < b && isspace((unsigned char)s[a])) ++a; while (b > a && isspace((unsigned char)s[b - 1])) --b; return s.substr(a, b - a); }
    static std::string take(const std::string& s, size_t& i) {   // one type: "table<string, number>", "fun(a:number):string", "string|nil"
        while (i < s.size() && s[i] == ' ') ++i; const size_t a = i; int d = 0; while (i < s.size()) { const char c = s[i]; if (c == '<' || c == '(' || c == '{' || c == '[') ++d; else if (c == '>' || c == ')' || c == '}' || c == ']') --d; else if ((c == ' ' || c == '#') && d <= 0) { size_t q = i; while (q < s.size() && s[q] == ' ') ++q; if (q < s.size() && s[q] == '|') { i = q + 1; while (i < s.size() && s[i] == ' ') ++i; continue; } if (i > a && (s[i - 1] == ':' || s[i - 1] == '|')) { i = q; continue; } break; } ++i; } return s.substr(a, i - a);
    }
    void note(Doc& d, const std::string& l) {   // one line behind ---
        size_t i = 0; while (i < l.size() && l[i] == ' ') ++i; if (i < l.size() && l[i] == '|') { std::string v = trim(l.substr(i + 1)), w; const size_t h = v.find('#'); if (h != std::string::npos) { w = trim(v.substr(h + 1)); v = trim(v.substr(0, h)); } d.values.push_back({v, w}); return; }
        if (i >= l.size() || l[i] != '@') { if (!d.text.empty()) d.text += "\n"; d.text += trim(l); return; }
        size_t e = i + 1; while (e < l.size() && isalpha((unsigned char)l[e])) ++e; const std::string t = l.substr(i + 1, e - i - 1); size_t p = e; auto next = [&] { while (p < l.size() && l[p] == ' ') ++p; const size_t a = p; while (p < l.size() && l[p] != ' ' && l[p] != ':' && l[p] != ',') ++p; return l.substr(a, p - a); };
        auto rest = [&] { std::string r = trim(l.substr(std::min(p, l.size()))); if (!r.empty() && r[0] == '#') r = trim(r.substr(1)); return r; };
        if (t == "class") { d.cls = next(); while (p < l.size() && (l[p] == ' ' || l[p] == ':' || l[p] == ',')) { ++p; const std::string b = next(); if (!b.empty()) d.bases.push_back(b); } }
        else if (t == "field") { std::string n = next(); if (n == "public" || n == "private" || n == "protected") n = next(); const std::string y = take(l, p); d.fields.push_back({n, y, rest()}); if (!n.empty() && n.back() == '?') { d.fields.back().name.pop_back(); d.fields.back().type += "?"; } }
        else if (t == "param") { std::string n = next(); const std::string y = take(l, p); d.params.push_back({n, y, rest()}); if (!n.empty() && n.back() == '?') { d.params.back().name.pop_back(); d.params.back().type += "?"; } }
        else if (t == "return") { for (;;) { std::string y = take(l, p); bool more = !y.empty() && y.back() == ','; if (more) y.pop_back(); if (y.empty()) break; std::string r = more ? "" : rest(); const size_t c = r.find(','); const std::string n = c != std::string::npos && r.find(' ') > c ? r.substr(0, c) : r; d.rets.push_back({n, y, ""}); if (!more) break; } }
        else if (t == "type") d.type = take(l, p); else if (t == "alias") { d.alias = next(); d.type = take(l, p); } else if (t == "generic") { std::string n; do { n = next(); if (!n.empty()) d.generics.push_back(n); if (p < l.size() && l[p] == ':') { ++p; take(l, p); } if (p < l.size() && l[p] == ',') ++p; else break; } while (!n.empty()); }
        else if (t == "event") d.event = true;
    }
    void split(File& f) {
        const std::string& s = f.text; const size_t n = s.size(); int line = 1; size_t i = 0; Doc doc; int docLine = -9; bool open = false; auto flush = [&] { if (open) { doc.end = docLine; f.docs.push_back(doc); doc = {}; open = false; } };
        while (i < n) {
            const char c = s[i]; if (c == '\n') { ++line; ++i; continue; } if (isspace((unsigned char)c)) { ++i; continue; } const int at = line; size_t e = i;
            if (c == '-' && i + 1 < n && s[i + 1] == '-') {
                size_t z = i + 2 < n && s[i + 2] == '[' ? longEnd(s, i + 2) : 0; if (z) { for (size_t k = i; k < z; ++k) line += s[k] == '\n'; i = z; continue; } z = s.find('\n', i); if (z == std::string::npos) z = n;
                bool alone = true; for (size_t k = i; k-- > 0 && s[k] != '\n';) if (!isspace((unsigned char)s[k])) { alone = false; break; }
                std::string l = s.substr(i + 2, z - i - 2); if (!l.empty() && l.back() == '\r') l.pop_back(); i = z; if (!alone) continue; const bool three = !l.empty() && l[0] == '-'; if (three) l = l.substr(1); const std::string q = trim(l); if (q.compare(0, 8, "@section") == 0 || q.compare(0, 11, "@endsection") == 0) { if (open && docLine == at - 1) docLine = at; continue; }
                if (open && docLine != at - 1) flush(); if (!open) { open = true; doc.pos = (int)(i > z ? i : z); doc.pos = (int)(z - (z - i)); }
                if (three && q.compare(0, 6, "@class") == 0 && !doc.cls.empty()) { flush(); open = true; } if (three && q.compare(0, 6, "@alias") == 0 && !doc.alias.empty()) { flush(); open = true; } note(doc, l); docLine = at; doc.pos = (int)z; continue;
            }
            Tk t = T_OP; if (c == '"' || c == '\'') { t = T_STR; for (++e; e < n && s[e] != c && s[e] != '\n'; ++e) if (s[e] == '\\' && e + 1 < n) { if (s[e + 1] == '\n') ++line; ++e; } if (e < n && s[e] == c) ++e; }
            else if (c == '[' && longEnd(s, i)) { t = T_STR; e = longEnd(s, i); for (size_t k = i; k < e; ++k) line += s[k] == '\n'; }
            else if (isdigit((unsigned char)c) || (c == '.' && i + 1 < n && isdigit((unsigned char)s[i + 1]))) { t = T_NUM; while (e < n && (word(s[e]) || (s[e] == '.' && !(e + 1 < n && s[e + 1] == '.')) || ((s[e] == '-' || s[e] == '+') && e > i && (s[e - 1] | 32) == 'e' && !(i + 1 < n && (s[i + 1] | 32) == 'x')))) ++e; }
            else if (word(c)) { while (e < n && word(s[e])) ++e; t = keyword(s.substr(i, e - i)) ? T_KEY : T_NAME; }
            else { static const char* const two[] = {"...", "..", "==", "~=", "<=", ">=", "//", "::", "<<", ">>"}; e = i + 1; for (auto* o : two) if (s.compare(i, strlen(o), o) == 0) { e = i + strlen(o); break; } }
            int d = -1; if (open) { if (docLine >= at - 1) { doc.end = docLine; f.docs.push_back(doc); d = (int)f.docs.size() - 1; doc = {}; open = false; } else flush(); }
            f.tok.push_back({t, (int)i, (int)e, at, d}); i = e;
        }
        flush(); f.tok.push_back({T_EOF, (int)n, (int)n, line, -1}); f.pair.assign(f.tok.size(), -1); std::vector<int> st; for (int k = 0; k < (int)f.tok.size(); ++k) if (f.tok[k].t == T_OP && f.tok[k].b - f.tok[k].a == 1) { const char c = s[f.tok[k].a]; if (c == '(' || c == '[' || c == '{') st.push_back(k); else if ((c == ')' || c == ']' || c == '}') && !st.empty()) { const char o = s[f.tok[st.back()].a]; if ((o == '(' && c == ')') || (o == '[' && c == ']') || (o == '{' && c == '}')) { f.pair[st.back()] = k; f.pair[k] = st.back(); st.pop_back(); } } }
    }

    // ---- reading the code: who is defined where
    File* F = nullptr; int fi = 0, P = 0; Scope* C = nullptr; int depth = 0;
    std::string str(const File& f, int k) const { return f.text.substr(f.tok[k].a, f.tok[k].b - f.tok[k].a); } std::string cur() const { return str(*F, P); }
    bool is(const char* s) const { const Token& t = F->tok[P]; const size_t n = strlen(s); return t.t != T_STR && t.t != T_EOF && (size_t)(t.b - t.a) == n && F->text.compare(t.a, n, s) == 0; }
    bool eof() const { return F->tok[P].t == T_EOF; } bool eat(const char* s) { if (is(s)) { ++P; return true; } return false; }
    const Doc* doc(int k) const { return F->tok[k].doc >= 0 ? &F->docs[F->tok[k].doc] : nullptr; }
    Scope* push(Scope* up, const std::string& in = "") { scopes.emplace_back(); Scope* s = &scopes.back(); s->up = up; s->a = F->tok[P].a; s->in = in.empty() && up ? up->in : in; F->scopes.push_back(s); return s; }
    void pop(Scope* old) { C->b = F->tok[P].a; if (eof()) C->b = (int)F->text.size() + 1; C = old; }
    void place(Node* n, int k) { if (n->pos < 0) { n->file = fi; n->pos = F->tok[k].a; n->line = F->tok[k].line; } }
    Node* local(int k) { Node* n = mk(str(*F, k)); n->local = true; place(n, k); n->from = F->tok[k].b; C->names.push_back(n); return n; }
    Node* find(Scope* s, int pos, const std::string& name) const { for (; s; s = s->up) for (size_t i = s->names.size(); i--;) if (s->names[i]->name == name && s->names[i]->from <= pos) return s->names[i]; return nullptr; }
    void dress(Node* n, const Doc* d) {   // puts a note on what it stands above
        if (!d) return; if (n->text.empty()) n->text = d->text; if (!d->type.empty() && d->alias.empty()) n->type = d->type; if (d->event) n->event = true; if (!d->cls.empty()) { n->cls = d->cls; n->table = true; auto& c = classes[d->cls]; if (std::find(c.tables.begin(), c.tables.end(), n) == c.tables.end()) c.tables.push_back(n); }
    }
    Node* tableOf(Node* n) { if (n->self) return n->self; if (!n->type.empty()) { auto c = classes.find(n->type); if (c != classes.end()) return c->second.tables.empty() ? c->second.fields : c->second.tables[0]; } return n; }
    // a, a.b, a.b:c on the left side of an assignment or behind "function". Gives the place it names
    Node* target(int from, int to, const Doc* d, bool make) {   // tokens [from, to)
        const std::string n = str(*F, from); Node* q = find(C, F->tok[from].a, n); if (!q) { q = kid(G, n); if (from + 1 == to || make) place(q, from); } else q->table |= from + 1 < to;
        for (int k = from + 1; k + 1 < to + 1 && k < to;) { if (F->text[F->tok[k].a] == '.' || F->text[F->tok[k].a] == ':') { if (k + 1 >= to || F->tok[k + 1].t != T_NAME) return nullptr; Node* o = tableOf(q); if (!o) return nullptr; o->table = true; q = kid(o, str(*F, k + 1)); place(q, k + 1); k += 2; } else return nullptr; }
        (void)d; return q;
    }
    Func* body(Node* owner, const Doc* d, bool colon, Node* self) {   // at the bracket behind function
        funcs.emplace_back(); Func* f = &funcs.back(); f->node = owner; f->colon = colon; if (d) { f->rets = d->rets; f->generics = d->generics; } Scope* old = C; const bool outer = !old || !old->up; C = push(C, outer && owner && !owner->local ? owner->name : ""); f->scope = C; C->fn = true; if (owner && !F->fixed) owner->made.push_back({fi, F->tok[P].line}); if (colon) { Node* n = mk("self"); n->local = n->param = true; n->self = self; n->from = F->tok[P].a; n->file = fi; n->pos = F->tok[P].a; C->names.push_back(n); if (d) for (auto& p : d->params) if (p.name == "self") n->type = p.type; }
        if (eat("(")) while (!eof() && !is(")")) { if (F->tok[P].t == T_NAME || is("...")) { Param p; p.name = cur(); if (d) for (auto& q : d->params) if (q.name == p.name) p = q; if (p.name == "...") f->dots = true; else { Node* n = local(P); n->param = true; n->type = p.type; n->text = p.text; if (f->params.empty() && self && !colon && p.type.empty() && (p.name == "self" || p.name == "cls" || p.name == "this")) n->self = self; } f->params.push_back(p); } else if (!is(",")) break; ++P; } eat(")");
        fstack.push_back(f); block(); fstack.pop_back(); f->end = P; const bool shut = is("end"); if (shut) ++P; C->b = F->tok[shut ? P - 1 : P].a; if (eof() && !shut) C->b = (int)F->text.size() + 1; C = old; return f;
    }
    std::vector<Func*> fstack;
    void fields(Node* n) {   // at {
        n->table = true; F->tables[P] = n; ++P; int nr = 0; while (!eof() && !is("}")) {
            const int k = P; if (F->tok[P].t == T_NAME && P + 1 < (int)F->tok.size() && F->text[F->tok[P + 1].a] == '=' && F->tok[P + 1].b - F->tok[P + 1].a == 1) { Node* q = kid(n, cur()); place(q, P); const Doc* d = doc(P); dress(q, d); P += 2; value(q, d, n); }
            else if (is("[")) { ++P; if (F->tok[P].t == T_STR && F->tok[P].b - F->tok[P].a > 2) { const std::string s = cur(); Node* q = kid(n, s.substr(1, s.size() - 2)); place(q, P); ++P; eat("]"); if (eat("=")) value(q, nullptr, n); } else { expr(); eat("]"); if (eat("=")) { n->exprs.push_back({-2 - fi, P, 0, C}); expr(); } } }
            else { if (!nr++) n->exprs.push_back({-2 - fi, P, 0, C}); expr(); } if (!eat(",") && !eat(";") && !is("}") && P == k) ++P; } eat("}");
    }
    // the value something gets: a function and a table become part of the name, everything else is worked out when somebody asks
    void value(Node* n, const Doc* d, Node* owner) {
        if (is("function")) { const int k = P++; Func* f = body(n, d, false, owner); F->funcs[k] = f; if (!n->fn) n->fn = f; suffix(); return; }
        n->exprs.push_back({fi, P, 0, C}); if (is("{")) { fields(n); suffix(); tail(); return; } const int a = P; expr(); for (int k = a; k + 1 < P; ++k) if (F->tok[k].t == T_KEY && str(*F, k) == "or" && F->text[F->tok[k + 1].a] == '{') n->table = true;
    }
    void args() { ++P; while (!eof() && !is(")")) { const int k = P; expr(); if (!eat(",") && P == k) ++P; if (is("end") || is("then") || is("local")) break; } eat(")"); }
    void suffix(Use* u = nullptr) {
        for (;;) {
            if (is(".") || is(":")) { ++P; if (F->tok[P].t == T_NAME && F->tok[P].line == F->tok[P - 1].line) { if (u) u->path.push_back({cur(), F->tok[P].a}); ++P; } else { if (u) u = nullptr; return; } } else if (is("[")) { u = nullptr; ++P; expr(); eat("]"); } else if (is("(")) { if (u) u->call = true; u = nullptr; args(); } else if (is("{")) { if (u) u->call = true; u = nullptr; Node* n = mk(""); fields(n); } else if (F->tok[P].t == T_STR) { if (u) u->call = true; u = nullptr; ++P; } else return;
            if (depth > 200) return;
        }
    }
    void primary() {
        if (is("function")) { const int k = P++; Func* f = body(nullptr, nullptr, false, nullptr); F->funcs[k] = f; return; } if (is("{")) { fields(mk("")); suffix(); return; } if (is("(")) { ++P; expr(); eat(")"); suffix(); return; }
        if (F->tok[P].t == T_NAME) { const std::string n = cur(); if (!find(C, F->tok[P].a, n)) { Use u; u.name = n; u.pos = F->tok[P].a; u.file = fi; u.scope = C; u.call = false; const int at = P++; suffix(&u); uses.push_back(u); (void)at; } else { ++P; suffix(); } return; }
        if (F->tok[P].t == T_STR) { ++P; suffix(); return; } if (F->tok[P].t == T_NUM || is("nil") || is("true") || is("false") || is("...")) { ++P; return; }
    }
    static bool binary(const std::string& s) { static const std::set<std::string> b = {"+", "-", "*", "/", "//", "%", "^", "..", "==", "~=", "<", ">", "<=", ">=", "and", "or", "&", "|", "~", "<<", ">>"}; return b.count(s) != 0; }
    void unary() { while (is("-") || is("not") || is("#") || is("~")) ++P; primary(); }
    void tail() { while (!eof() && F->tok[P].t != T_STR && binary(cur())) { ++P; unary(); } }
    void expr() { if (++depth < 200) { unary(); tail(); } --depth; }
    void exprs(std::vector<int>* at = nullptr) { do { if (at) at->push_back(P); expr(); } while (eat(",")); }
    void block() { while (!eof() && !is("end") && !is("else") && !is("elseif") && !is("until")) { const int k = P; statement(); if (P == k) ++P; } }
    void inner(const char* end) { Scope* old = C; C = push(C); block(); if (end) eat(end); pop(old); }
    void assign(const std::vector<Node*>& n, const std::vector<Node*>& own, const Doc* d) {   // at the first value
        for (size_t i = 0;; ++i) { const int k = P; if (i < n.size() && n[i]) { value(n[i], i ? nullptr : d, own[i]); if (P == k) break; } else expr(); if (!is(",")) { for (size_t q = i + 1; q < n.size(); ++q) if (n[q]) n[q]->exprs.push_back({fi, k, (int)(q - i), C}); break; } ++P; }
    }
    void loads(int k) { if (str(*F, k) != "require") return; ++k; if (F->text[F->tok[k].a] == '(') ++k; if (F->tok[k].t == T_STR && C == F->top) { const std::string q = str(*F, k); if (q.size() > 2) F->requires_.push_back({q.substr(1, q.size() - 2), F->tok[k].a}); } }   // local V = require("file")
    void statement() {
        const int s = P; const Doc* d = doc(P); if (eat(";")) return; if (is("::")) { ++P; if (F->tok[P].t == T_NAME) ++P; eat("::"); return; } if (eat("break")) return; if (eat("goto")) { if (F->tok[P].t == T_NAME) ++P; return; }
        if (eat("do")) { inner("end"); return; } if (eat("while")) { expr(); eat("do"); inner("end"); return; } if (eat("repeat")) { Scope* old = C; C = push(C); block(); if (eat("until")) expr(); pop(old); return; }
        if (eat("if")) { expr(); eat("then"); inner(nullptr); while (is("elseif") || is("else")) { if (eat("elseif")) { expr(); eat("then"); } else ++P; inner(nullptr); } eat("end"); return; }
        if (eat("return")) { std::vector<int> at; if (!eof() && !is("end") && !is(";") && !is("else") && !is("elseif") && !is("until")) exprs(&at); eat(";"); if (!fstack.empty()) for (size_t i = 0; i < at.size(); ++i) fstack.back()->returns.push_back({fi, at[i], (int)i, C}); else if (!at.empty() && F->gives.empty()) F->gives.push_back({fi, at[0], 0, C}); return; }
        if (eat("for")) {
            std::vector<int> v; while (F->tok[P].t == T_NAME) { v.push_back(P++); if (!eat(",")) break; } Scope* old = C; if (eat("=")) { exprs(); eat("do"); C = push(C); for (int k : v) { Node* n = local(k); n->type = "number"; } } else { eat("in"); const int at = P; exprs(); eat("do"); C = push(C); int i = 0; for (int k : v) { Node* n = local(k); n->loop = {fi, at, i++, old}; } } for (auto* n : C->names) n->from = C->a; block(); eat("end"); pop(old); return;
        }
        if (is("function")) {
            ++P; const int a = P; if (F->tok[P].t != T_NAME) return; ++P; while ((is(".") || is(":")) && F->tok[P + 1].t == T_NAME) P += 2; const bool colon = P > a + 1 && F->text[F->tok[P - 2].a] == ':'; Node* n = target(a, P, d, true); Node* own = n ? n->up : nullptr; if (n) dress(n, d); if (own == G) own = nullptr;
            if (n && P > a + 1) { const std::string b = str(*F, a); if (!find(C, F->tok[a].a, b)) { Use u; u.name = b; u.pos = F->tok[a].a; u.file = fi; u.scope = C; u.call = false; uses.push_back(u); } } Func* f = body(n, d, colon, own); if (n && (!n->fn || files[n->file].fixed)) { n->fn = f; } return;
        }
        if (eat("local")) {
            if (eat("function")) { if (F->tok[P].t != T_NAME) return; Node* n = local(P++); dress(n, d); n->fn = body(n, d, false, nullptr); return; }
            std::vector<int> v; while (F->tok[P].t == T_NAME) { v.push_back(P++); if (is("<")) { while (!eof() && !is(">")) ++P; eat(">"); } if (!eat(",")) break; } std::vector<Node*> n; const bool has = eat("="); for (int k : v) { Node* q = mk(str(*F, k)); q->local = true; place(q, k); n.push_back(q); } if (!n.empty()) dress(n[0], d); if (has) { const int at = P; assign(n, n, d); loads(at); } for (auto* q : n) { q->from = F->tok[P > 0 ? P - 1 : 0].b; C->names.push_back(q); } return;
        }
        // an assignment or a call
        std::vector<std::pair<int, int>> left; if (F->tok[P].t != T_NAME && !is("(")) { if (F->tok[P].t == T_OP || F->tok[P].t == T_NUM || F->tok[P].t == T_STR || F->tok[P].t == T_KEY) ++P; return; }
        const size_t had = uses.size(); for (;;) { const int a = P; primary(); left.push_back({a, P}); if (!eat(",")) break; if (F->tok[P].t != T_NAME) break; }
        if (!is("=")) { if (left.size() == 1 && is("(")) suffix(); if (str(*F, s) == "require") for (int k = s + 1; k < P; ++k) if (F->tok[k].t == T_STR) { const std::string q = str(*F, k); if (q.size() > 2) F->requires_.push_back({q.substr(1, q.size() - 2), F->tok[k].a}); break; } return; }
        ++P; for (size_t i = had; i < uses.size();) { bool plain = false; for (auto& l : left) if (F->tok[l.first].a == uses[i].pos && l.second == l.first + 1) plain = true; if (plain) uses.erase(uses.begin() + i); else ++i; }
        std::vector<Node*> n, own; for (auto& l : left) { Node* q = target(l.first, l.second, d, false); n.push_back(q); own.push_back(q && q->up != G ? q->up : q); } if (n[0]) dress(n[0], d); { const int at = P; assign(n, own, d); loads(at); }
    }
    int add(const std::string& name, const std::string& text, bool fixed) {
        files.emplace_back(); File& f = files.back(); f.name = name; f.text = text; f.fixed = fixed; F = &f; fi = (int)files.size() - 1; if (!G) { G = mk(""); G->table = true; } split(f);
        for (auto& d : f.docs) {
            if (!d.cls.empty()) { auto& c = classes[d.cls]; if (!c.fields) c.fields = mk(d.cls); if (c.text.empty()) c.text = d.text; if (c.file < 0) { c.file = fi; c.pos = std::max(0, (int)f.text.rfind("---@class", d.pos)); c.line = d.end; } for (auto& b : d.bases) c.bases.push_back(b); for (auto& q : d.fields) { Node* n = kid(c.fields, q.name); n->type = q.type; n->text = q.text; if (n->pos < 0) { n->file = fi; const size_t at = f.text.rfind("@field " + q.name, d.pos); n->pos = at == std::string::npos ? c.pos : (int)at + 7; n->line = 1 + (int)std::count(f.text.begin(), f.text.begin() + n->pos, '\n'); } } }
            if (!d.alias.empty()) aliases[d.alias] = {d.text, d.values};
        }
        P = 0; depth = 0; fstack.clear(); C = nullptr; C = f.top = push(nullptr); while (!eof()) { block(); if (!eof()) ++P; } C->b = (int)f.text.size() + 1; return fi;
    }

    // ---- types
    typedef std::map<std::string, Ty> Bind;
    Ty typeOf(std::string s, const Bind* b = nullptr, int deep = 0) const {
        s = trim(s); while (!s.empty() && s.back() == '?') s.pop_back(); Ty t; if (s.empty() || deep > 8) return t; { int d = 0; for (size_t i = 0; i < s.size(); ++i) { if (s[i] == '<' || s[i] == '(') ++d; else if (s[i] == '>' || s[i] == ')') --d; else if (s[i] == '|' && !d) { Ty a = typeOf(s.substr(0, i), b, deep + 1); return a.k == Y_NIL || a.k == Y_NONE ? typeOf(s.substr(i + 1), b, deep + 1) : a; } } }
        if (b) { auto i = b->find(s); if (i != b->end()) return i->second; } if (s.size() > 2 && s.compare(s.size() - 2, 2, "[]") == 0) { t.k = Y_LIST; t.item = std::make_shared<Ty>(typeOf(s.substr(0, s.size() - 2), b, deep + 1)); return t; }
        if (s.compare(0, 6, "table<") == 0 && s.back() == '>') { int d = 0; for (size_t i = 6; i < s.size(); ++i) { if (s[i] == '<') ++d; else if (s[i] == '>') --d; else if (s[i] == ',' && !d) { t.k = Y_MAP; t.key = std::make_shared<Ty>(typeOf(s.substr(6, i - 6), b, deep + 1)); t.item = std::make_shared<Ty>(typeOf(s.substr(i + 1, s.size() - i - 2), b, deep + 1)); return t; } } }
        if (s == "number" || s == "integer") t.k = Y_NUM; else if (s == "string") t.k = Y_STR; else if (s == "boolean" || s == "true" || s == "false") t.k = Y_BOOL; else if (s == "nil") t.k = Y_NIL; else if (s == "table") t.k = Y_TAB; else if (s == "function" || s.compare(0, 4, "fun(") == 0) t.k = Y_FN; else if (classes.count(s)) { t.k = Y_CLS; } else if (aliases.count(s)) t.k = aliases.at(s).values.empty() || aliases.at(s).values[0].first[0] != '"' ? Y_NUM : Y_STR; else t.k = Y_ANY; t.name = s; return t;
    }
    std::string show(const Ty& t) const { switch (t.k) { case Y_NUM: return t.name.empty() ? "number" : t.name; case Y_STR: return t.name.empty() ? "string" : t.name; case Y_BOOL: return "boolean"; case Y_NIL: return "nil"; case Y_FN: return "function"; case Y_TAB: return "table"; case Y_CLS: return t.name; case Y_LIST: return t.item ? show(*t.item) + "[]" : "table"; case Y_MAP: return "table<" + (t.key ? show(*t.key) : "") + ", " + (t.item ? show(*t.item) : "") + ">"; case Y_ANY: return t.name.empty() ? "any" : t.name; default: return ""; } }
    int hops = 0;
    Ty resolve(Node* n, const Bind* b = nullptr) {
        Ty t; if (!n || n->busy || hops > 60) return t; n->busy = true; ++hops;
        if (!n->type.empty()) t = typeOf(n->type, b); else if (n->fn) { t.k = Y_FN; t.fn = n->fn; } else if (!n->cls.empty()) { t.k = Y_CLS; t.name = n->cls; t.node = n; } else if (n->self) { t = resolve(n->self); }
        else if (n->loop.file >= 0) t = looped(n->loop);
        else { for (auto& e : n->exprs) if (e.file >= 0) { Ty q = eval(e.file, e.tok, e.nth, e.scope); if (q.k != Y_NONE && q.k != Y_NIL && q.k != Y_ANY) { t = q; break; } if (t.k == Y_NONE) t = q; } if ((t.k == Y_NONE || t.k == Y_NIL || (t.k == Y_TAB && !t.node)) && (n->table || !n->kids.empty())) { t.k = Y_TAB; t.node = n; } if (t.k == Y_TAB && t.node == n) for (auto& e : n->exprs) if (e.file <= -2) { Ty q = eval(-2 - e.file, e.tok, 0, e.scope); if (q.k != Y_NONE) { t.item = std::make_shared<Ty>(q); break; } } }
        if (n->fn && !t.fn && t.k == Y_FN) t.fn = n->fn; if (t.k != Y_NONE && t.node != n) t.more = n; --hops; n->busy = false; return t;
    }
    Ty looped(const Expr& e) {
        const File& f = files[e.file]; if (f.tok[e.tok].t != T_NAME) return {}; const std::string w = str(f, e.tok); if ((w != "ipairs" && w != "pairs") || f.text[f.tok[e.tok + 1].a] != '(') return {}; Ty t = eval(e.file, e.tok + 2, 0, e.scope), r; if (e.nth == 0) { if (w == "ipairs" || t.k == Y_LIST) r.k = Y_NUM; else if (t.key) r = *t.key; else if (t.node && !t.node->kids.empty()) r.k = Y_STR; return r; } if (e.nth == 1) { if (t.item) return *t.item; if (t.node) for (auto& k : t.node->kids) { r = resolve(k.second); break; } } return r;
    }
    Node* memberIn(const std::string& cls, const std::string& name, int deep = 0) const { auto c = classes.find(cls); if (c == classes.end() || deep > 8) return nullptr; for (auto* t : c->second.tables) { auto i = t->kids.find(name); if (i != t->kids.end() && (i->second->fn || !c->second.fields || !c->second.fields->kids.count(name))) return i->second; } if (c->second.fields) { auto i = c->second.fields->kids.find(name); if (i != c->second.fields->kids.end()) return i->second; } for (auto& b : c->second.bases) if (Node* n = memberIn(b, name, deep + 1)) return n; return nullptr; }
    Node* member(const Ty& t, const std::string& name) const { auto in = [&](Node* n) -> Node* { if (!n) return nullptr; auto i = n->kids.find(name); return i == n->kids.end() ? nullptr : i->second; }; if (t.k == Y_CLS) if (Node* n = memberIn(t.name, name)) return n; if (Node* n = in(t.node)) return n; if (Node* n = in(t.more)) return n; if (t.k == Y_STR && G) { auto s = G->kids.find("string"); if (s != G->kids.end()) return in(s->second); } return nullptr; }
    void all(const Ty& t, std::map<std::string, Node*>& o, int deep = 0) const { auto put = [&](Node* n) { if (n) for (auto& k : n->kids) o.insert(k); }; if (deep > 8) return; if (t.k == Y_CLS) { auto c = classes.find(t.name); if (c != classes.end()) { for (auto* q : c->second.tables) for (auto& k : q->kids) if (k.second->fn) o.insert(k); put(c->second.fields); for (auto* q : c->second.tables) put(q); for (auto& b : c->second.bases) { Ty u; u.k = Y_CLS; u.name = b; all(u, o, deep + 1); } } } put(t.node); put(t.more); if (t.k == Y_STR && G) { auto s = G->kids.find("string"); if (s != G->kids.end()) put(s->second); } }
    // what a call gives. args: token behind the bracket, self: what stood left of the colon
    Ty result(Node* n, Func* fn, int file, int args, int nth, Scope* sc, const Ty* self) {
        if (!fn) return {}; Bind b; if (!fn->generics.empty()) { std::vector<Ty> given; if (self && !fn->colon) given.push_back(*self); if (args >= 0) { const File& f = files[file]; int k = args; const int end = args > 0 && f.pair[args - 1] > 0 ? f.pair[args - 1] : (int)f.tok.size() - 1; while (k < end && given.size() < 12) { int e = k; given.push_back(eval(file, k, 0, sc, &e)); int d = 0; if (e <= k) e = k; while (e < end && (d || f.text[f.tok[e].a] != ',')) { if (f.pair[e] > e) e = f.pair[e]; ++e; } k = e + 1; } } for (size_t i = 0; i < fn->params.size() && i < given.size(); ++i) { std::string y = fn->params[i].type; while (!y.empty() && y.back() == '?') y.pop_back(); const bool list = y.size() > 2 && y.compare(y.size() - 2, 2, "[]") == 0; if (list) y.resize(y.size() - 2); if (std::find(fn->generics.begin(), fn->generics.end(), y) != fn->generics.end()) b[y] = list && given[i].item ? *given[i].item : given[i]; } }
        (void)n; if (!fn->rets.empty()) return nth < (int)fn->rets.size() ? typeOf(fn->rets[nth].type, &b) : Ty(); for (auto& r : fn->returns) if (r.nth == nth) { Ty t = eval(r.file, r.tok, 0, r.scope); if (t.k != Y_NONE && t.k != Y_NIL) return t; } if (nth && !fn->returns.empty()) { const Expr& r = fn->returns.back(); if (r.nth < nth) return eval(r.file, r.tok, nth - r.nth, r.scope); } return {};
    }
    // type of the expression that begins at a token. nth: which one, if it is a call that gives several
    Ty eval(int file, int k, int nth, Scope* sc, int* end = nullptr, int stop = 1 << 30, Node** last = nullptr) {
        Ty t; if (hops > 60 || k < 0) return t; ++hops; const File& f = files[file]; auto op = [&](int i) { return f.tok[i].t == T_STR || f.tok[i].t == T_EOF ? std::string() : str(f, i); }; Node* at = nullptr; std::string u = op(k); bool neg = false; TyK un = Y_NONE; while (k < stop && (u == "not" || u == "-" || u == "#" || u == "~")) { un = u == "not" ? Y_BOOL : Y_NUM; neg = true; u = op(++k); }
        const Token& x = f.tok[k]; if (k >= stop) { --hops; return t; }
        if (x.t == T_NUM) { t.k = Y_NUM; t.name = f.text.find_first_of(".eExX", x.a) < (size_t)x.b ? "number" : "integer"; ++k; } else if (x.t == T_STR) { t.k = Y_STR; ++k; } else if (u == "true" || u == "false") { t.k = Y_BOOL; ++k; } else if (u == "nil") { t.k = Y_NIL; ++k; }
        else if (u == "require" && x.t == T_NAME) {   // what the file gives back
            int q = k + 1; const bool b = f.text[f.tok[q].a] == '('; if (b) ++q; std::string m = f.tok[q].t == T_STR ? str(f, q) : ""; if (m.size() > 2) { m = mc::ModuleName(m.substr(1, m.size() - 2)); for (auto& g : files) if (g.name == m && !g.gives.empty()) { t = eval(g.gives[0].file, g.gives[0].tok, 0, g.gives[0].scope); break; } if (t.k == Y_NONE) t.k = Y_ANY; } k = b && f.pair[k + 1] > 0 ? f.pair[k + 1] + 1 : q + 1;
        }
        else if (u == "function") { auto i = f.funcs.find(k); t.k = Y_FN; if (i != f.funcs.end()) { t.fn = i->second; k = t.fn->end + 1; } else ++k; }
        else if (u == "{") { auto i = f.tables.find(k); t.k = Y_TAB; if (i != f.tables.end()) { t.node = i->second; for (auto& e : t.node->exprs) if (e.file <= -2) { Ty q = eval(-2 - e.file, e.tok, 0, e.scope); if (q.k != Y_NONE) { t.item = std::make_shared<Ty>(q); break; } } } k = f.pair[k] > 0 ? f.pair[k] + 1 : (int)f.tok.size() - 1; }
        else if (u == "(") { t = eval(file, k + 1, 0, sc); k = f.pair[k] > 0 ? f.pair[k] + 1 : (int)f.tok.size() - 1; }
        else if (x.t == T_NAME) { at = find(sc, x.a, u); if (!at && G) { auto i = G->kids.find(u); if (i != G->kids.end()) at = i->second; } if (at) t = resolve(at); ++k; }
        else { --hops; return t; }
        while (k < stop) {
            const std::string s = op(k); if ((s == "." || s == ":") && k + 1 < stop && f.tok[k + 1].t == T_NAME) { const std::string m = str(f, k + 1); Node* q = member(t, m); const Ty self = t; Bind b; if (q) { t = resolve(q); at = q; } else { t = {}; at = nullptr; } k += 2; if (s == ":" && k < stop && (op(k) == "(")) { const int close = f.pair[k]; if (close > 0 && close >= stop) break; Func* fn = t.fn; t = result(q, fn, file, k + 1, nth, sc, &self); at = nullptr; k = close > 0 ? close + 1 : (int)f.tok.size() - 1; } }
            else if (s == "[") { const int close = f.pair[k]; if (close > 0 && close >= stop) break; Ty i; if (t.item) i = *t.item; else if (f.tok[k + 1].t == T_STR) { const std::string m = str(f, k + 1); if (Node* q = m.size() > 2 ? member(t, m.substr(1, m.size() - 2)) : nullptr) i = resolve(q); } t = i; at = nullptr; k = close > 0 ? close + 1 : (int)f.tok.size() - 1; }
            else if (s == "(" || f.tok[k].t == T_STR || s == "{") { const int close = s.empty() ? k : f.pair[k]; if (close > 0 && close >= stop) break; Func* fn = t.fn; const std::string y = at && at->name == "tostring" ? "" : ""; (void)y; t = result(at, fn, file, s == "(" ? k + 1 : -1, nth, sc, nullptr); at = nullptr; k = close > 0 ? close + 1 : (int)f.tok.size() - 1; }
            else break;
        }
        if (last) *last = at; if (neg) { t = {}; t.k = un; at = nullptr; }
        while (k < stop && f.tok[k].t != T_STR && f.tok[k].t != T_EOF && binary(op(k))) { const std::string s = op(k); int e = k + 1; const Ty r = eval(file, k + 1, 0, sc, &e); if (s == "or") { if (t.k == Y_NONE || t.k == Y_NIL || (t.k == Y_ANY && r.k != Y_NONE)) t = r; } else if (s == "and") { t = r.k == Y_NONE ? t : r; } else { Ty q; q.k = s == ".." ? Y_STR : s == "==" || s == "~=" || s == "<" || s == ">" || s == "<=" || s == ">=" ? Y_BOOL : Y_NUM; t = q; } k = std::max(e, k + 1); }
        if (end) *end = k; --hops; return t;
    }

    // ---- asking about a place in a text
    int tokenAt(int file, int pos) const { auto& t = files[file].tok; int a = 0, b = (int)t.size() - 1; while (a < b) { const int m = (a + b) / 2; if (t[m].b < pos) a = m + 1; else b = m; } return a; }   // the first token that ends at or behind pos
    Scope* scopeAt(int file, int pos) const { Scope* r = files[file].top; for (auto* s : files[file].scopes) if (s->a <= pos && pos <= s->b && (!r || s->a >= r->a)) r = s; return r; }
    bool quiet(int file, int pos, bool* str_ = nullptr) const {   // inside a comment or a text
        const std::string& s = files[file].text; const int k = tokenAt(file, pos); const Token& t = files[file].tok[k]; if (t.t == T_STR && t.a < pos && (pos < t.b || t.b - t.a < 2 || s[t.b - 1] != s[t.a])) { if (str_) *str_ = true; return true; } const size_t l = pos ? s.rfind('\n', pos - 1) : std::string::npos; const int from = l == std::string::npos ? 0 : (int)l + 1; for (int i = from; i + 1 < pos; ++i) if (s[i] == '-' && s[i + 1] == '-') { bool in = false; for (int q = k; q >= 0 && files[file].tok[q].b > i; --q) if (files[file].tok[q].t == T_STR && files[file].tok[q].a < i) in = true; if (!in) return true; } return false;
    }
    int chain(int file, int k) const {   // first token of a.b(c).d that ends at token k
        const File& f = files[file]; for (;;) { if (k < 0) return 0; const Token& t = f.tok[k]; const char c = f.text[t.a]; if (t.t == T_OP && (c == ')' || c == ']' || c == '}') && f.pair[k] >= 0) { k = f.pair[k]; const bool more = k > 0 && (f.tok[k - 1].t == T_NAME || f.tok[k - 1].t == T_STR || (f.tok[k - 1].t == T_OP && strchr(")]", f.text[f.tok[k - 1].a]) && f.tok[k - 1].b - f.tok[k - 1].a == 1)); if (!more) return k; --k; continue; } if (t.t == T_NAME && k > 1 && (f.text[f.tok[k - 1].a] == '.' || f.text[f.tok[k - 1].a] == ':') && f.tok[k - 1].b - f.tok[k - 1].a == 1 && f.tok[k - 1].line == t.line) { k -= 2; continue; } return k; }
    }
    // the name under a place, with what it means
    Node* nameAt(int file, int pos, int* a, int* b, Ty* type) {
        const File& f = files[file]; int k = tokenAt(file, pos); if (k < (int)f.tok.size() && f.tok[k].b == pos && k + 1 < (int)f.tok.size() && f.tok[k + 1].a == pos && f.tok[k + 1].t == T_NAME) ++k; if (f.tok[k].t != T_NAME || f.tok[k].a > pos) return nullptr; *a = f.tok[k].a; *b = f.tok[k].b; Scope* sc = scopeAt(file, *a); Node* n = nullptr; const bool dotted = k > 1 && (f.text[f.tok[k - 1].a] == '.' || f.text[f.tok[k - 1].a] == ':') && f.tok[k - 1].b - f.tok[k - 1].a == 1;
        if (dotted) { hops = 0; const Ty t = eval(file, chain(file, k - 2), 0, sc, nullptr, k - 1); n = member(t, str(f, k)); } else { const std::string w = str(f, k); for (Scope* s = sc; s && !n; s = s->up) for (auto* q : s->names) if (q->pos == *a) n = q; for (auto& t : f.tables) if (!n) for (auto& q : t.second->kids) if (q.second->pos == *a && q.second->file == file) n = q.second; if (!n) n = find(sc, *a + 1, w); if (!n && G) { auto i = G->kids.find(w); if (i != G->kids.end()) n = i->second; } } if (n && type) { hops = 0; *type = resolve(n); } return n;
    }
    std::string head(const Node* n, Func* fn, int bold = -1, int* ba = nullptr, int* bb = nullptr, bool skip = false) const {   // name(a: number, b: string): result
        std::string s = n ? path(n) : "function"; s += "("; int i = 0; bool first = true; for (auto& p : fn->params) { if (skip && !i) { ++i; continue; } if (!first) s += ", "; first = false; if (i == bold && ba) *ba = (int)s.size(); s += p.name; std::string y = p.type; if (!y.empty() && y.back() == '?') { y.pop_back(); s += "?"; } if (!y.empty()) s += ": " + y; if (i == bold && bb) *bb = (int)s.size(); ++i; } s += ")"; for (size_t k = 0; k < fn->rets.size(); ++k) { s += k ? ", " : ": "; s += fn->rets[k].type; } return s;
    }
    std::string path(const Node* n) const { std::string s = n->name; const char* dot = n->fn && n->fn->colon ? ":" : "."; for (const Node* u = n->up; u && u != G; u = u->up) { std::string w = u->name; if (w.empty()) break; s = w + dot + s; dot = "."; } return s; }

    // ---- completion
    static int fits(const std::string& have, const std::string& typed) {   // 0: no. Higher is better
        if (typed.empty()) return 1; auto low = [](char c) { return (char)tolower((unsigned char)c); }; size_t n = 0; while (n < typed.size() && n < have.size() && low(have[n]) == low(typed[n])) ++n; if (n == typed.size()) return have.compare(0, n, typed) == 0 ? 100 : 90; std::string a, b; for (char c : have) a += low(c); for (char c : typed) b += low(c); const size_t i = a.find(b); if (i != std::string::npos) return isupper((unsigned char)have[i]) || (i && have[i - 1] == '_') ? 70 : typed.size() > 1 ? 50 : 0; size_t k = 0; for (size_t q = 0; q < a.size() && k < b.size(); ++q) if (a[q] == b[k]) ++k; return k == b.size() && typed.size() > 2 ? 10 : 0;
    }
    std::string detail(Node* n, Ty* t = nullptr) { hops = 0; Ty y = resolve(n); if (t) *t = y; if (y.k == Y_FN && y.fn) { std::string s = "("; bool first = true; for (size_t i = 0; i < y.fn->params.size(); ++i) { auto& p = y.fn->params[i]; if (!i && (p.name == "self" || p.name == "cls" || p.name == "this")) continue; s += (first ? "" : ", ") + p.name; first = false; } s += ")"; if (!y.fn->rets.empty()) s += " " + y.fn->rets[0].type; return s; } return show(y); }
    // from: where the word begins that will be replaced
    std::vector<Item> complete(int file, int pos, int* from, const std::vector<std::string>& modules, const std::function<std::vector<std::string>(const std::string&)>& labels, bool all_) {
        std::vector<Item> r; const File& f = files[file]; const std::string& s = f.text; int a = pos; while (a > 0 && word(s[a - 1])) --a; *from = a; const std::string typed = s.substr(a, pos - a); bool instr = false, strcut = false; const bool hush = quiet(file, pos, &instr);
        auto put = [&](Item i) { const int q = fits(i.label, typed); if (q) { i.score += q * 10; if (i.insert.empty()) i.insert = i.label; r.push_back(std::move(i)); } }; auto node = [&](const std::string& name, Node* n, int plus) { Item i; i.label = name; Ty t; i.detail = detail(n, &t); i.text = n->text; i.kind = n->event ? K_EVENT : t.k == Y_FN ? K_FUNC : t.k == Y_CLS || t.k == Y_TAB ? K_CLASS : n->param ? K_PARAM : n->up && n->up != G ? K_FIELD : K_VAR; i.score = plus; if (strcut && i.detail.compare(0, 2, "(s") == 0) i.detail = "(" + i.detail.substr(i.detail.compare(0, 4, "(s, ") == 0 ? 4 : 2); put(i); };
        auto done = [&] { std::stable_sort(r.begin(), r.end(), [](const Item& x, const Item& y) { return x.score != y.score ? x.score > y.score : x.label < y.label; }); if (r.size() == 1 && r[0].insert == typed && r[0].need.empty()) r.clear(); return r; };
        const size_t nl = pos ? s.rfind('\n', pos - 1) : std::string::npos; const int ls = nl == std::string::npos ? 0 : (int)nl + 1;
        if (instr) {   // require("..."), property.getNumber("...")
            const int k = tokenAt(file, pos); if (k < 1) return r; int c = k - 1; if (f.text[f.tok[c].a] == '(') --c; if (c < 0 || f.tok[c].t != T_NAME) return r; const std::string fn = str(f, c), tab = c > 1 ? str(f, c - 2) : ""; *from = f.tok[k].a + 1; const std::string have = s.substr(*from, pos - *from); std::vector<std::string> v; if (fn == "require") v = modules; else if (tab == "property" && labels) v = labels(fn); for (auto& m : v) { const int q = fits(m, have); if (q) { Item i; i.label = i.insert = m; i.kind = K_FILE; i.score = q; i.detail = fn == "require" ? "file" : "on this board"; r.push_back(i); } } if (r.size() == 1 && r[0].label == have) r.clear(); std::stable_sort(r.begin(), r.end(), [](const Item& x, const Item& y) { return x.score > y.score; }); return r;
        }
        if (hush) {   // ---@param name type
            const std::string l = s.substr(ls, pos - ls); const size_t at = l.find("---@"); if (at == std::string::npos) return r; std::vector<std::string> w(1); for (size_t i = at + 4; i < l.size(); ++i) if (l[i] == ' ' || l[i] == ',' || l[i] == '|' || l[i] == '<') w.emplace_back(); else w.back() += l[i]; if (w.size() == 1) { static const char* const tags[][2] = {{"class", "a table with functions and fields"}, {"field", "a field of the class: name, type, text"}, {"param", "a parameter of the function below: name, type, text"}, {"return", "what the function below gives back"}, {"type", "the type of the variable below"}, {"generic", "a name that stands for any type"}, {"alias", "a name for a type"}, {"overload", "another way to call it"}, {"section", "left out of the game's file if nothing uses this name"}, {"endsection", "end of a section"}}; for (auto& t : tags) { Item i; i.label = t[0]; i.detail = t[1]; i.kind = K_WORD; put(i); } return done(); }
            if (w[0] == "param" && w.size() == 2) { size_t z = pos; for (;;) { z = s.find('\n', z); if (z == std::string::npos) break; ++z; size_t q = z; while (q < s.size() && (s[q] == ' ' || s[q] == '\t')) ++q; if (s.compare(q, 2, "--") == 0) continue; const size_t o = s.find('(', q), e = s.find('\n', q); if (o != std::string::npos && (e == std::string::npos || o < e) && s.find("function", q) < o) { const size_t c = s.find(')', o); std::string p; for (size_t i = o + 1; i < s.size() && i <= c; ++i) if (s[i] == ',' || s[i] == ')') { if (!trim(p).empty()) { Item it; it.label = trim(p); it.kind = K_PARAM; it.score = 5; put(it); } p.clear(); } else p += s[i]; } break; } return done(); }
            if (w[0] == "section" || w[0] == "endsection" || w[0] == "generic" || (w[0] == "class" && w.size() == 2) || (w[0] == "field" && w.size() == 2)) { return r; }
            for (const char* t : {"number", "integer", "string", "boolean", "table", "function", "any", "nil"}) { Item i; i.label = t; i.kind = K_WORD; put(i); } for (auto& c : classes) { Item i; i.label = c.first; i.kind = K_CLASS; i.text = c.second.text; i.detail = "class"; i.score = c.second.file >= 0 && files[c.second.file].fixed ? 0 : 4; put(i); } return done();
        }
        int k = tokenAt(file, a > 0 ? a : 0); if (a > 0 && f.tok[k].b > a) --k; else if (f.tok[k].a >= a) --k; const bool dot = a > 0 && (s[a - 1] == '.' || s[a - 1] == ':') && !(a > 1 && s[a - 2] == s[a - 1]); Scope* sc = scopeAt(file, a);
        if (dot) {
            int q = tokenAt(file, a); while (q > 0 && f.tok[q].a >= a) --q; if (f.tok[q].a != a - 1 || q < 1) return r; hops = 0; const Ty t = eval(file, chain(file, q - 1), 0, sc, nullptr, q); std::map<std::string, Node*> m; all(t, m); const bool colon = s[a - 1] == ':'; strcut = colon && t.k == Y_STR;
            for (auto& i : m) { if (i.first.empty()) continue; hops = 0; const Ty y = resolve(i.second); if (colon && y.k != Y_FN) continue; const bool self = y.fn && (y.fn->colon || (!y.fn->params.empty() && (y.fn->params[0].name == "self" || y.fn->params[0].name == "cls" || y.fn->params[0].name == "this"))); const size_t before = r.size(); node(i.first, i.second, (colon == self ? 6 : y.k == Y_FN ? -3 : 0) + (colon && (i.first == "new" || i.first == "New"))); if (r.size() > before) r.back().need = needs(i.second); } return done();
        }
        if (k > 0) { const std::string w = str(f, k); if (w == "local" || w == "for" || w == "function" || w == "goto") { if (w == "function" && G) for (auto& g : G->kids) if (g.second->event) { Item i; i.label = g.first; i.detail = detail(g.second); i.text = g.second->text; i.kind = K_EVENT; i.insert = g.first + i.detail.substr(0, i.detail.find(')') + 1) + "\n\t\nend"; put(i); } return done(); } }
        if (typed.empty() && !all_) return r; if (!typed.empty() && isdigit((unsigned char)typed[0])) return r; std::set<std::string> had;
        for (Scope* q = sc; q; q = q->up) for (size_t i = q->names.size(); i--;) { Node* n = q->names[i]; if (n->from <= a && had.insert(n->name).second) node(n->name, n, 8); }
        if (G) for (auto& g : G->kids) { Node* n = g.second; if (n->file == file && n->pos == a) { bool other = !n->kids.empty(); for (auto& u : uses) other |= u.name == g.first && u.pos != a; if (!other && n->exprs.size() <= 1 && !n->fn) continue; } if (had.count(g.first) || n->file < 0) continue; had.insert(g.first); if (n->event) { bool mine = !files[n->file].fixed; Item i; i.label = g.first; i.detail = detail(n); i.text = n->text; i.kind = K_EVENT; const bool start = trim(s.substr(ls, a - ls)).empty(); if (start && !mine) i.insert = "function " + g.first + i.detail.substr(0, i.detail.find(')') + 1) + "\n\t\nend"; i.score = 1; put(i); continue; } const bool far_ = !files[n->file].seen; const size_t before = r.size(); node(g.first, n, files[n->file].fixed ? 3 : far_ ? 1 : 6); if (r.size() > before && far_) r.back().need = needs(n); }
        static const char* const words[] = {"and", "break", "do", "else", "elseif", "end", "false", "for", "function", "if", "in", "local", "nil", "not", "or", "repeat", "return", "then", "true", "until", "while"}; for (auto* w : words) { Item i; i.label = w; i.kind = K_KEY; i.score = 2; put(i); }
        static const char* const snips[][3] = {{"if", "if ... then ... end", "if  then\n\t\nend"}, {"fori", "for i = 1, n do ... end", "for i = 1, 10 do\n\t\nend"}, {"forp", "for each entry of a table", "for i, v in ipairs() do\n\t\nend"}, {"func", "function ... end", "function ()\n\t\nend"}, {"while", "while ... do ... end", "while  do\n\t\nend"}}; if (trim(s.substr(ls, a - ls)).empty()) for (auto& x : snips) { Item i; i.label = x[0]; i.detail = x[1]; i.insert = x[2]; i.kind = K_SNIP; i.score = 1; put(i); }
        return done();
    }
    // ---- mistakes
    void tell(int file, int a, int b, int level, const std::string& text, const std::string& fix = "", int fa = 0, int fb = 0, const std::string& with = "") { Note n{file, a, b, 1 + (int)std::count(files[file].text.begin(), files[file].text.begin() + std::min<size_t>(a, files[file].text.size()), '\n'), level, text, fix, with, fa, fb}; for (auto& o : notes) if (o.file == file && o.pos == a && o.text == text) return; notes.push_back(n); }
    // The file a script has to load for this name, or "". A table that several files add to belongs to the file of its own name.
    std::string needs(const Node* n) const {
        if (n->file < 0 || files[n->file].fixed || files[n->file].seen) return ""; std::set<int> in; for (auto& q : n->made) { if (files[q.first].seen) return ""; in.insert(q.first); } for (auto& f : files) if (f.name == n->name && !f.fixed) return f.name; return in.size() > 1 ? "" : files[n->file].name;
    }
    int headEnd(int file) const { const std::string& s = files[file].text; int at = 0; for (auto& q : files[file].requires_) { const size_t e = s.find('\n', q.second); at = e == std::string::npos ? (int)s.size() : (int)e + 1; } return at; }   // where another require goes
    void sections(int file) {
        const std::string& s = files[file].text; struct M { bool begin; int a, b; std::vector<std::string> w; bool used; }; std::vector<M> m; for (size_t i = 0; (i = s.find("---@", i)) != std::string::npos; i += 4) { const bool begin = s.compare(i + 4, 7, "section") == 0; if (!begin && s.compare(i + 4, 10, "endsection") != 0) continue; size_t e = s.find('\n', i); if (e == std::string::npos) e = s.size(); M x{begin, (int)i, (int)e, std::vector<std::string>(1), false}; for (size_t k = i + (begin ? 11 : 14); k < e; ++k) if (isspace((unsigned char)s[k])) { if (!x.w.back().empty()) x.w.emplace_back(); } else x.w.back() += s[k]; if (x.w.back().empty()) x.w.pop_back(); m.push_back(x); }
        auto big = [](std::string q) { for (char& c : q) c = (char)toupper((unsigned char)c); return q; };
        for (size_t i = 0; i < m.size(); ++i) if (m[i].begin) {
            std::vector<std::string> w = m[i].w; if (!w.empty() && w[0] == "PATTERN") { continue; } if (!w.empty() && w[0] == "EXACT") w.erase(w.begin()); if (w.empty()) { tell(file, m[i].a, m[i].b, 1, "This section needs the name of what is in it: ---@section New"); continue; }
            size_t at = 1; if (at < w.size() && isdigit((unsigned char)w[at][0])) ++at; const std::string label = at < w.size() ? w[at] : ""; size_t z = m.size(), inner = m.size(); for (size_t k = i + 1; k < m.size(); ++k) { if (m[k].begin) { size_t q = 1; if (q < m[k].w.size() && isdigit((unsigned char)m[k].w[q][0])) ++q; if (inner == m.size() && (label.empty() ? q >= m[k].w.size() : q < m[k].w.size() && m[k].w[q] == label)) inner = k; continue; } if ((m[k].w.empty() ? "" : m[k].w[0]) == label) { z = k; break; } }
            // what stands behind the section line: Vehicle for "FCS.Vehicle = {"
            std::string first; bool table = false; { int k = tokenAt(file, m[i].b); const File& f = files[file]; while (k < (int)f.tok.size() && f.tok[k].a < m[i].b) ++k; if (str(f, k) == "local" || str(f, k) == "function") ++k; while (f.tok[k].t == T_NAME) { first = str(f, k); if (k + 2 < (int)f.tok.size() && (f.text[f.tok[k + 1].a] == '.' || f.text[f.tok[k + 1].a] == ':')) k += 2; else { ++k; break; } } table = str(f, k) == "=" && k + 1 < (int)f.tok.size() && (str(f, k + 1) == "{" || (k + 3 < (int)f.tok.size() && str(f, k + 3) == "{")); }
            const bool classy = w[0].size() > 5 && w[0].compare(w[0].size() - 5, 5, "CLASS") == 0; const std::string name = classy ? w[0] : big(w[0]) + "CLASS"; int bare = -1; for (size_t k = i + 1; k < m.size() && bare < 0; ++k) if (!m[k].begin && !m[k].w.empty() && m[k].w[0] == w[0]) bare = (int)k;
            if (label.empty() && (bare >= 0 || (inner < z && z < m.size()))) { if (!first.empty() && (table || classy)) tell(file, m[i].a, m[i].b, 1, "A section around a class needs both names, or it is never left out: ---@section " + first + " 1 " + name + ". The end line gets the same: ---@endsection " + name, "Write it so", m[i].a, m[i].b, "---@section " + first + " 1 " + name); else tell(file, m[i].a, m[i].b, 1, "This section has others inside it, so it needs a name for its end: ---@section " + w[0] + " 1 " + name + " ... ---@endsection " + name); if (bare >= 0) m[bare].used = true; continue; }
            if (z == m.size()) { tell(file, m[i].a, m[i].b, 1, "This section has no end. Missing: ---@endsection" + (label.empty() ? "" : " " + label)); continue; } m[z].used = true;
            bool has = false; for (size_t k = s.find(w[0], m[i].b); k != std::string::npos && (int)k < m[z].a; k = s.find(w[0], k + 1)) if ((!k || !word(s[k - 1])) && (k + w[0].size() >= s.size() || !word(s[k + w[0].size()]))) has = true; if (!has && first.size() && !(w[0].size() > 10)) tell(file, m[i].a, m[i].b, 1, "Nothing in this section is called " + w[0] + ". The name has to be the one that other code uses, or it is left out by mistake.", "Name it " + first, m[i].a, m[i].b, "---@section " + first + (label.empty() ? "" : " 1 " + label));
        }
        for (auto& x : m) if (!x.begin && !x.used) tell(file, x.a, x.b, 1, "No section begins with " + (x.w.empty() ? std::string("an empty name here") : x.w[0]) + ".");
    }
    void check(int file) {
        const File& f = files[file]; if (f.fixed) return; sections(file);
        static const std::set<std::string> gone = {"pcall", "xpcall", "error", "assert", "select", "setmetatable", "getmetatable", "rawget", "rawset", "rawequal", "rawlen", "print", "load", "loadstring", "loadfile", "dofile", "collectgarbage", "os", "io", "utf8", "coroutine", "_G", "_VERSION", "package", "unpack"};
        for (auto& u : uses) { if (u.file != file) continue; const int e = u.pos + (int)u.name.size(); auto g = G->kids.find(u.name); Node* n = g == G->kids.end() || (g->second->file < 0) ? nullptr : g->second; if (u.name == "require" || u.name == "_ENV") continue;
            if (!n) { if (gone.count(u.name)) { tell(file, u.pos, e, 2, "The game does not have " + u.name + (u.name == "unpack" ? ". Use table.unpack." : u.name == "print" ? ". Use debug.log." : "."), u.name == "unpack" ? "table.unpack" : u.name == "print" ? "debug.log" : "", u.pos, e, u.name == "unpack" ? "table.unpack" : "debug.log"); continue; } std::map<std::string, Node*> near_; for (auto& k : G->kids) if (k.second->file >= 0) near_.insert(k); const std::string c = Close(u.name, near_); tell(file, u.pos, e, 1, u.name + " is never set, so it is nil." + (c.empty() ? "" : " Did you mean " + c + "?"), c, u.pos, e, c); continue; }
            if (!files[n->file].seen) { bool other = false; for (auto& q : n->made) other |= files[q.first].seen; if (!other) { const int at = headEnd(file); tell(file, u.pos, e, 1, u.name + " is in " + files[n->file].name + ", which this script does not load.", "Add require(\"" + files[n->file].name + "\")", at, at, "require(\"" + files[n->file].name + "\")\n"); continue; } }
            Node* q = n; for (size_t i = 0; i < u.path.size() && q; ++i) { auto k = q->kids.find(u.path[i].first); if (k != q->kids.end()) { q = k->second; if (!q->type.empty() || (!q->exprs.empty() && !q->table)) break; continue; } const bool lib = files[q->file].fixed && q->table && q->cls.empty() && u.name != "g_savedata"; bool open = false; int fns = 0; for (auto& x : q->exprs) open |= x.file < 0 || !(files[x.file].tok[x.tok].t == T_OP || (x.tok + 1 < (int)files[x.file].tok.size() && str(files[x.file], x.tok + 1) == "or")); for (auto& x : q->kids) fns += x.second->fn != nullptr; if (lib || (!open && fns && u.call && i + 1 == u.path.size())) { const std::string c = Close(u.path[i].first, q->kids); const int a = u.path[i].second, b = a + (int)u.path[i].first.size(); tell(file, a, b, lib ? 2 : 1, path(q) + " has no " + u.path[i].first + "." + (c.empty() ? "" : " Did you mean " + c + "?"), c, a, b, c); } break; }
            if (!addon && files[n->file].fixed && !u.path.empty()) { bool inner = false; for (Scope* c = u.scope; c; c = c->up) inner |= c->fn; const std::string& in = u.scope->in; if (u.name == "screen" && u.call && (!inner || in == "onTick" || in == "httpReply")) tell(file, u.pos, u.path[0].second + (int)u.path[0].first.size(), 2, "screen works in onDraw only. Anywhere else it stops the script."); if ((u.name == "input" || u.name == "output") && u.call && (!inner || in == "onDraw" || in == "httpReply")) tell(file, u.pos, u.path[0].second + (int)u.path[0].first.size(), 2, u.name + " works in onTick only. Anywhere else it stops the script."); }
        }
        for (auto& g : G->kids) if (g.second->event) { int seen = 0; bool kept = false; for (auto& u : uses) kept |= u.name == g.first && !u.call; if (kept) continue;   // somebody keeps the first one and calls it from the second
            for (auto& q : g.second->made) if (files[q.first].seen) { if (seen++ && q.first == file) { size_t at = 0; for (int l = 1; l < q.second; ++l) at = f.text.find('\n', at) + 1; size_t e = f.text.find('\n', at); if (e == std::string::npos) e = f.text.size(); const auto& o = g.second->made[0]; tell(file, (int)at, (int)e, 1, "There is another " + g.first + " in " + files[o.first].name + ", line " + std::to_string(o.second) + ". Only the last one runs."); } } }
        for (auto& c : classes) if (c.second.tables.size() > 1) { Node* a = c.second.tables[0]; for (size_t i = 1; i < c.second.tables.size(); ++i) { Node* b = c.second.tables[i]; if (b->file != file || b == a || b->local || a->local || b->name == a->name) continue; const std::string& t = f.text; const size_t at = t.rfind("---@class " + c.first, b->pos); if (at == std::string::npos) continue; const int p = (int)at + 10; tell(file, p, p + (int)c.first.size(), 0, "Class " + c.first + " already stands for the table " + path(a) + ". This one is " + path(b) + ", so the suggestions for the two get mixed up.", "Call it " + b->name, p, p + (int)c.first.size(), b->name); } }
        std::stable_sort(notes.begin(), notes.end(), [](const Note& a, const Note& b) { return a.file != b.file ? a.file < b.file : a.pos < b.pos; });
    }
    // the call around a place: which function, and which parameter is being written
    bool calling(int file, int pos, Node** n, Func** fn, int* nr, int* open, bool* skip) {
        const File& f = files[file]; int k = tokenAt(file, pos); while (k > 0 && f.tok[k].a >= pos) --k; if (f.tok[k].a >= pos) return false; int d = 0, commas = 0; for (int i = k; i >= 0 && k - i < 4000; --i) { if (f.tok[i].t == T_KEY) { const std::string w = str(f, i); if (w == "end" || w == "then" || w == "do" || w == "local" || w == "return" || w == "function") return false; } if (f.tok[i].t != T_OP || f.tok[i].b - f.tok[i].a != 1) continue; const char c = f.text[f.tok[i].a]; if ((c == ')' || c == '}' || c == ']') && !(i == k && f.tok[i].a >= pos)) { ++d; continue; } if (c == ',' && !d) ++commas; if (c == '(' || c == '{' || c == '[') { if (d) { --d; continue; } if (c != '(') { commas = 0; if (c == '{') continue; continue; } if (i < 1 || (f.tok[i - 1].t != T_NAME && f.text[f.tok[i - 1].a] != ')' && f.text[f.tok[i - 1].a] != ']')) { commas = 0; continue; } if (i > 1 && str(f, i - 2) == "function") return false; { int b = i - 1; while (b > 1 && (f.text[f.tok[b - 1].a] == '.' || f.text[f.tok[b - 1].a] == ':')) b -= 2; if (b > 0 && str(f, b - 1) == "function") return false; } Scope* sc = scopeAt(file, f.tok[i].a); hops = 0; Node* q = nullptr; const Ty t = eval(file, chain(file, i - 1), 0, sc, nullptr, i, &q); if (!t.fn) return false; const bool colon = i > 1 && f.text[f.tok[i - 2].a] == ':'; *n = q; *fn = t.fn; *skip = colon && !t.fn->colon && !t.fn->params.empty(); *nr = commas + (*skip ? 1 : 0); *open = f.tok[i].a; return true; } }
        return false;
    }
};
}  // namespace ls
