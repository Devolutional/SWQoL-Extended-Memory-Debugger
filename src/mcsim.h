// Runs a microcontroller the way the game does: every element reads what the others put out one tick before, so each one adds one tick.
// How the elements behave was compared with a running server, element by element (docs/7-Microcontrollers.md).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "xmldoc.h"
extern "C" {
#include "../lua/lua.h"
#include "../lua/lauxlib.h"
#include "../lua/lualib.h"
}

namespace mc {
struct Sig { float num = 0; bool on = false; uint32_t bits = 0; float ch[32] = {}; bool bit(int i) const { return i >= 0 && i < 32 && bits >> i & 1; } void set(int i, bool v) { if (i >= 0 && i < 32) bits = v ? bits | 1u << i : bits & ~(1u << i); } };
enum Kind { BOOL, NUMBER, COMPOSITE, VIDEO, AUDIO, NONE };

// What the elements look like: inputs in the order of their names in files, outputs, and what can be set on them.
struct Pin { const char* name; Kind kind; const char* tag; };
enum Setting { TEXT, NUM, TICK, CHOICE, COUNT, CODE };         // TEXT, TICK, CHOICE, COUNT: an attribute. NUM: an element of its own with text and value
struct Set { const char *key, *name; Setting how; const char* def; const char* const* names; };
struct Type { const char *title, *group, *about; std::vector<Pin> in, out; std::vector<Set> sets; };
inline const std::vector<Type>& Types() {
    static const char* const units[] = {"Seconds", "Ticks", nullptr}; static const char* const pulse[] = {"On to off", "Off to on", "Always", nullptr}; static const char* const when[] = {"Always", "If on", "If off", nullptr}; static const char* const clampm[] = {"Off", "On", nullptr};
    const Pin A{"A", BOOL, "in1"}, B{"B", BOOL, "in2"}, NA{"A", NUMBER, "in1"}, NB{"B", NUMBER, "in2"}; const Pin ob{"Out", BOOL, ""}, on{"Out", NUMBER, ""}, oc{"Out", COMPOSITE, ""};
    static const std::vector<Type> t = {
        {"NOT", "Logic", "On when the input is off.", {{"In", BOOL, "in1"}}, {ob}, {}}, {"AND", "Logic", "On when both are on.", {A, B}, {ob}, {}}, {"OR", "Logic", "On when at least one is on.", {A, B}, {ob}, {}}, {"XOR", "Logic", "On when exactly one is on.", {A, B}, {ob}, {}}, {"NAND", "Logic", "Off only when both are on.", {A, B}, {ob}, {}}, {"NOR", "Logic", "On only when both are off.", {A, B}, {ob}, {}},
        {"Add", "Math", "A + B", {NA, NB}, {on}, {}}, {"Subtract", "Math", "A - B", {NA, NB}, {on}, {}}, {"Multiply", "Math", "A x B", {NA, NB}, {on}, {}}, {"Divide", "Math", "A / B. The second output is on while B is 0.", {NA, NB}, {on, {"By zero", BOOL, ""}}, {}},
        {"Function, 3 inputs", "Math", "A formula with x, y and z.", {{"x", NUMBER, "in1"}, {"y", NUMBER, "in2"}, {"z", NUMBER, "in3"}}, {on}, {{"e", "Formula", TEXT, "x", nullptr}}},
        {"Clamp", "Math", "Keeps the number between min and max.", {{"In", NUMBER, "in1"}}, {on}, {{"min", "Min", NUM, "-1", nullptr}, {"max", "Max", NUM, "1", nullptr}}},
        {"Threshold", "Math", "On while the number is between min and max.", {{"In", NUMBER, "in1"}}, {ob}, {{"min", "Min", NUM, "0", nullptr}, {"max", "Max", NUM, "1", nullptr}}},
        {"Memory register", "Memory", "Keeps the number while Set is on, and goes to its reset value on Reset.", {{"Set", BOOL, "in1"}, {"Reset", BOOL, "in2"}, {"Number", NUMBER, "in3"}}, {on}, {{"r", "Reset value", NUM, "0", nullptr}}},
        {"Absolute", "Math", "Without its sign.", {{"In", NUMBER, "in1"}}, {on}, {}}, {"Constant number", "Math", "Always the same number.", {}, {on}, {{"n", "Value", NUM, "0", nullptr}}}, {"Constant on", "Logic", "Always on.", {}, {ob}, {}},
        {"Greater than", "Math", "On while A > B.", {NA, NB}, {ob}, {}}, {"Less than", "Math", "On while A < B.", {NA, NB}, {ob}, {}},
        {"Property slider", "Properties", "A slider in the block's menu.", {}, {on}, {{"name", "Name", TEXT, "value", nullptr}, {"min", "Min", NUM, "0", nullptr}, {"max", "Max", NUM, "10", nullptr}, {"int", "Step", NUM, "0", nullptr}, {"v", "Value", NUM, "0", nullptr}}},
        {"Property dropdown", "Properties", "A list to choose from in the block's menu.", {}, {on}, {}},
        {"Numerical junction", "Switches", "Sends the number to one of two outputs, 0 to the other.", {{"In", NUMBER, "in1"}, {"Switch", BOOL, "in2"}}, {{"On", NUMBER, ""}, {"Off", NUMBER, ""}}, {}},
        {"Numerical switchbox", "Switches", "The first number while the switch is on, else the second.", {{"On", NUMBER, "in1"}, {"Off", NUMBER, "in2"}, {"Switch", BOOL, "in3"}}, {on}, {}},
        {"PID controller", "Math", "Output that brings the process variable to the setpoint.", {{"Setpoint", NUMBER, "in1"}, {"Process variable", NUMBER, "in2"}, {"Active", BOOL, "in3"}}, {on}, {{"kp", "P", NUM, "1", nullptr}, {"ki", "I", NUM, "0", nullptr}, {"kd", "D", NUM, "0", nullptr}}},
        {"SR latch", "Memory", "Stays on after Set until Reset.", {{"Set", BOOL, "in1"}, {"Reset", BOOL, "in2"}}, {ob, {"Not", BOOL, ""}}, {}}, {"JK flip flop", "Memory", "Like the SR latch, but switches over when both are on.", {{"Set", BOOL, "in1"}, {"Reset", BOOL, "in2"}}, {ob, {"Not", BOOL, ""}}, {}},
        {"Capacitor", "Timers", "On once it was charged long enough, and until it has run empty.", {{"Charge", BOOL, "in1"}}, {ob}, {{"ct", "Charge, s", TEXT, "1", nullptr}, {"dt", "Discharge, s", TEXT, "1", nullptr}}}, {"Blinker", "Timers", "Goes on and off while its input is on.", {{"Control", BOOL, "in1"}}, {ob}, {{"on", "On, s", TEXT, "1", nullptr}, {"off", "Off, s", TEXT, "1", nullptr}}}, {"Push to toggle", "Memory", "Switches over each time the input goes on.", {{"In", BOOL, "in1"}}, {ob}, {}},
        {"Composite read, on/off", "Composite", "One on/off channel of a composite. Channel 0 is taken from the second input.", {{"Composite", COMPOSITE, "in1"}, {"Channel", NUMBER, "in2"}}, {ob}, {{"i", "Channel", COUNT, "1", nullptr}}}, {"Composite write, on/off (old)", "", "", {{"Composite", COMPOSITE, "in1"}, {"Value", BOOL, "in2"}}, {oc}, {{"i", "Channel", COUNT, "1", nullptr}}},
        {"Composite read, number", "Composite", "One number of a composite. Channel 0 is taken from the second input.", {{"Composite", COMPOSITE, "in1"}, {"Channel", NUMBER, "in2"}}, {on}, {{"i", "Channel", COUNT, "1", nullptr}}}, {"Composite write, number (old)", "", "", {{"Composite", COMPOSITE, "in1"}, {"Value", NUMBER, "in2"}}, {oc}, {{"i", "Channel", COUNT, "1", nullptr}}},
        {"Property toggle", "Properties", "A switch in the block's menu.", {}, {ob}, {{"n", "Name", TEXT, "toggle", nullptr}, {"on", "Text when on", TEXT, "on", nullptr}, {"off", "Text when off", TEXT, "off", nullptr}, {"v", "On", TICK, "false", nullptr}}}, {"Property number", "Properties", "A number in the block's menu.", {}, {on}, {{"n", "Name", TEXT, "number", nullptr}, {"v", "Value", NUM, "0", nullptr}}},
        {"Delta", "Math", "Change since the last tick.", {{"In", NUMBER, "in1"}}, {on}, {}},
        {"Function, 8 inputs", "Math", "A formula with x, y, z, w, a, b, c and d.", {{"x", NUMBER, "in1"}, {"y", NUMBER, "in2"}, {"z", NUMBER, "in3"}, {"w", NUMBER, "in4"}, {"a", NUMBER, "in5"}, {"b", NUMBER, "in6"}, {"c", NUMBER, "in7"}, {"d", NUMBER, "in8"}}, {on}, {{"e", "Formula", TEXT, "x", nullptr}}},
        {"Up/down counter", "Memory", "Counts up and down while its inputs are on.", {{"Up", BOOL, "in1"}, {"Down", BOOL, "in2"}, {"Reset", BOOL, "in3"}}, {on}, {{"m", "Clamp", CHOICE, "0", clampm}, {"min", "Min", NUM, "0", nullptr}, {"max", "Max", NUM, "100", nullptr}, {"r", "Reset value", NUM, "0", nullptr}, {"i", "Step", NUM, "1", nullptr}}},
        {"Modulo", "Math", "What is left after A / B.", {NA, NB}, {on}, {}}, {"PID controller, advanced", "Math", "A PID with its gains as inputs.", {{"Setpoint", NUMBER, "in1"}, {"Process variable", NUMBER, "in2"}, {"P", NUMBER, "in3"}, {"I", NUMBER, "in4"}, {"D", NUMBER, "in5"}, {"Active", BOOL, "in6"}}, {on}, {}},
        {"Composite write, number", "Composite", "Puts numbers into a composite, from the first channel on.", {{"Composite", COMPOSITE, "inc"}}, {oc}, {{"offset", "First channel", COUNT, "1", nullptr}, {"count", "Channels", COUNT, "32", nullptr}}}, {"Composite write, on/off", "Composite", "Puts on/off values into a composite, from the first channel on.", {{"Composite", COMPOSITE, "inc"}}, {oc}, {{"offset", "First channel", COUNT, "1", nullptr}, {"count", "Channels", COUNT, "32", nullptr}}},
        {"Equal", "Math", "On while A and B are at most epsilon apart.", {NA, NB}, {ob}, {{"e", "Epsilon", NUM, "0.0001", nullptr}}},
        {"Tooltip number", "Properties", "Shows a number when you look at the block.", {{"Number", NUMBER, "in1"}, {"Error", BOOL, "in2"}}, {}, {{"l", "Label", TEXT, "value", nullptr}, {"m", "Show", CHOICE, "0", when}}}, {"Tooltip on/off", "Properties", "Shows an on/off value when you look at the block.", {{"On", BOOL, "in1"}}, {}, {{"l", "Label", TEXT, "value", nullptr}, {"on", "Text when on", TEXT, "on", nullptr}, {"off", "Text when off", TEXT, "off", nullptr}, {"m", "Show", CHOICE, "0", when}}},
        {"Function, 1 input", "Math", "A formula with x.", {{"x", NUMBER, "in1"}}, {on}, {{"e", "Formula", TEXT, "x", nullptr}}}, {"Boolean function, 4 inputs", "Logic", "On/off formula with x, y, z and w. & and, | or, ! not.", {{"x", BOOL, "in1"}, {"y", BOOL, "in2"}, {"z", BOOL, "in3"}, {"w", BOOL, "in4"}}, {ob}, {{"e", "Formula", TEXT, "x&y", nullptr}}}, {"Boolean function, 8 inputs", "Logic", "On/off formula with x, y, z, w, a, b, c and d. & and, | or, ! not.", {{"x", BOOL, "in1"}, {"y", BOOL, "in2"}, {"z", BOOL, "in3"}, {"w", BOOL, "in4"}, {"a", BOOL, "in5"}, {"b", BOOL, "in6"}, {"c", BOOL, "in7"}, {"d", BOOL, "in8"}}, {ob}, {{"e", "Formula", TEXT, "x&y", nullptr}}},
        {"Pulse", "Timers", "On for one tick when the input changes.", {{"In", BOOL, "in1"}}, {ob}, {{"m", "When", CHOICE, "1", pulse}}},
        {"Timer TON", "Timers", "On once the input was on for the whole duration.", {{"Enable", BOOL, "in1"}, {"Duration", NUMBER, "in2"}}, {ob}, {{"u", "Unit", CHOICE, "0", units}}}, {"Timer TOF", "Timers", "Stays on for the duration after the input went off.", {{"Enable", BOOL, "in1"}, {"Duration", NUMBER, "in2"}}, {ob}, {{"u", "Unit", CHOICE, "0", units}}}, {"Timer RTO", "Timers", "Like TON, but keeps the time while the input is off.", {{"Enable", BOOL, "in1"}, {"Duration", NUMBER, "in2"}, {"Reset", BOOL, "in3"}}, {ob}, {{"u", "Unit", CHOICE, "0", units}}}, {"Timer RTF", "Timers", "Like TOF, but keeps the time.", {{"Enable", BOOL, "in1"}, {"Duration", NUMBER, "in2"}, {"Reset", BOOL, "in3"}}, {ob}, {{"u", "Unit", CHOICE, "0", units}}},
        {"Composite switchbox", "Switches", "The first composite while the switch is on, else the second.", {{"On", COMPOSITE, "in1"}, {"Off", COMPOSITE, "in2"}, {"Switch", BOOL, "in3"}}, {oc}, {}}, {"Number to composite bits", "Composite", "The bits of a whole number as on/off channels.", {{"Number", NUMBER, "in1"}}, {oc}, {}}, {"Composite bits to number", "Composite", "On/off channels as the bits of a number.", {{"Composite", COMPOSITE, "in1"}}, {on}, {}},
        {"Lua script", "Lua", "Your own code: onTick for the logic, onDraw for a monitor.", {{"Data", COMPOSITE, "in1"}, {"Video", VIDEO, "in2"}}, {{"Data", COMPOSITE, ""}, {"Video", VIDEO, ""}}, {{"script", "Script", CODE, "", nullptr}}}, {"Video switchbox", "Switches", "The first picture while the switch is on, else the second.", {{"On", VIDEO, "in1"}, {"Off", VIDEO, "in2"}, {"Switch", BOOL, "in3"}}, {{"Out", VIDEO, ""}}, {}},
        {"Property text", "Properties", "A text in the block's menu, for scripts.", {}, {}, {{"n", "Name", TEXT, "Label", nullptr}, {"v", "Text", TEXT, "", nullptr}}}, {"Audio switchbox", "Switches", "The first sound while the switch is on, else the second.", {{"On", AUDIO, "in1"}, {"Off", AUDIO, "in2"}, {"Switch", BOOL, "in3"}}, {{"Out", AUDIO, ""}}, {}}};
    return t;
}
inline Kind BridgeKind(int type) { static const Kind k[] = {BOOL, NUMBER, COMPOSITE, VIDEO, AUDIO}; return type >= 0 && type < 10 ? k[type / 2] : NONE; }

// ---- formulas
struct Formula {   // x y z w a b c d. boolean: only & | ! ( )
    std::string s, error; size_t i = 0; const double* v = nullptr; bool logic = false; int deep = 0;
    static double run(const std::string& f, const double* v, bool logic, std::string* err = nullptr) { Formula q; q.s = f; q.v = v; q.logic = logic; const double r = logic ? q.either() : q.sum(); q.skip(); if (q.error.empty() && q.i < q.s.size()) q.error = "not understood from \"" + q.s.substr(q.i, 12) + "\" on"; if (err) *err = q.error; return q.error.empty() ? r : 0; }
    void skip() { while (i < s.size() && isspace((unsigned char)s[i])) ++i; }
    bool eat(char c) { skip(); if (i < s.size() && s[i] == c) { ++i; return true; } return false; }
    double fail(const std::string& e) { if (error.empty()) error = e; i = s.size(); return 0; }
    double either() { double r = both(); while (eat('|')) { const double q = both(); r = r != 0 || q != 0; } return r; }
    double both() { double r = no(); for (;;) { if (eat('&')) { const double q = no(); r = r != 0 && q != 0; } else if (eat('^')) { const double q = no(); r = (r != 0) != (q != 0); } else return r; } }
    double no() { if (eat('!')) return no() == 0; return atom(); }
    double sum() { double r = product(); for (;;) { if (eat('+')) r += product(); else if (eat('-')) r -= product(); else return r; } }
    double product() { double r = power(); for (;;) { if (eat('*')) r *= power(); else if (eat('/')) r /= power(); else if (eat('%')) r = fmod(r, power()); else return r; } }
    double sign() { int n = 0; for (;;) { if (eat('-')) n ^= 1; else if (!eat('+')) break; } const double r = atom(); return n ? -r : r; }
    double power() { double r = sign(); while (eat('^')) r = pow(r, sign()); return r; }   // tinyexpr goes from left to right, and a sign binds closer
    double atom() {
        skip(); if (++deep > 200) return fail("too deep"); if (i >= s.size()) return fail("ends too early"); if (eat('(')) { const double r = logic ? either() : sum(); if (!eat(')')) return fail("a ) is missing"); --deep; return r; }
        if (isdigit((unsigned char)s[i]) || s[i] == '.') { char* e; const double r = strtod(s.c_str() + i, &e); i = e - s.c_str(); --deep; return r; }
        size_t k = i; while (k < s.size() && (isalnum((unsigned char)s[k]) || s[k] == '_')) ++k; const std::string n = s.substr(i, k - i); if (n.empty()) return fail(std::string("\"") + s[i] + "\" doesn't belong here"); i = k; --deep;
        static const std::string names = "xyzwabcd"; if (n.size() == 1) { const size_t q = names.find(n[0]); if (q != std::string::npos) return v[q]; } if (n == "true") return 1; if (n == "false") return 0;
        if (n == "pi") return 3.14159265358979323846; if (n == "pi2") return 6.283185307179586; if (n == "e") return 2.71828182845904523536;
        double a[4] = {}; int c = 0; if (eat('(')) { if (!eat(')')) { do { const double q = sum(); if (c < 4) a[c] = q; ++c; } while (eat(',')); if (!eat(')')) return fail("a ) is missing"); } } else a[0] = power(), c = 1;
        struct F { const char* n; int args; double (*f)(const double*); }; static const F f[] = {{"sin", 1, [](const double* a) { return sin(a[0]); }}, {"cos", 1, [](const double* a) { return cos(a[0]); }}, {"tan", 1, [](const double* a) { return tan(a[0]); }}, {"asin", 1, [](const double* a) { return asin(a[0]); }}, {"acos", 1, [](const double* a) { return acos(a[0]); }}, {"atan", 1, [](const double* a) { return atan(a[0]); }}, {"atan2", 2, [](const double* a) { return atan2(a[0], a[1]); }}, {"sinh", 1, [](const double* a) { return sinh(a[0]); }}, {"cosh", 1, [](const double* a) { return cosh(a[0]); }}, {"tanh", 1, [](const double* a) { return tanh(a[0]); }},
            {"sqrt", 1, [](const double* a) { return sqrt(a[0]); }}, {"abs", 1, [](const double* a) { return fabs(a[0]); }}, {"ceil", 1, [](const double* a) { return ceil(a[0]); }}, {"floor", 1, [](const double* a) { return floor(a[0]); }}, {"round", 1, [](const double* a) { return round(a[0]); }}, {"exp", 1, [](const double* a) { return exp(a[0]); }}, {"ln", 1, [](const double* a) { return log(a[0]); }}, {"log", 1, [](const double* a) { return log10(a[0]); }}, {"log10", 1, [](const double* a) { return log10(a[0]); }}, {"pow", 2, [](const double* a) { return pow(a[0], a[1]); }}, {"sgn", 1, [](const double* a) { return a[0] > 0 ? 1. : a[0] < 0 ? -1. : 0.; }}, {"min", 2, [](const double* a) { return a[0] < a[1] ? a[0] : a[1]; }}, {"max", 2, [](const double* a) { return a[0] > a[1] ? a[0] : a[1]; }}, {"clamp", 3, [](const double* a) { return a[0] < a[1] ? a[1] : a[0] > a[2] ? a[2] : a[0]; }}, {"lerp", 3, [](const double* a) { return a[0] + (a[1] - a[0]) * a[2]; }}};
        for (auto& q : f) if (n == q.n) return c == q.args ? q.f(a) : fail(n + " needs " + std::to_string(q.args) + (q.args == 1 ? " value" : " values")); return fail("\"" + n + "\" is not known");
    }
};
}  // namespace mc

namespace mc {
struct Wire { int el = -1, out = 0; };
struct El {
    int id = 0, type = 0; bool bridge = false; XNode* x = nullptr; std::string label; float px = 0, py = 0;
    std::vector<Pin> in, out; std::vector<Wire> from; std::vector<std::string> names;   // names: of pins that are made up, such as the channels of a composite write
    float p[6] = {}; int i0 = 0, i1 = 0; std::string text, text2; double m[4] = {}; bool s[3] = {}; int t = 0;   // settings, then what it remembers
    lua_State* L = nullptr; bool draws = false, ticks = false, dead = false; std::string trouble; int cost = 0, badLine = 0;
    std::string key() const { return std::to_string(id) + (bridge ? "b" : ""); }
};
struct Sim;
// Where async.httpGet goes. One request at a time: send starts it, done is true once its answer is there.
struct Net { virtual ~Net() {} virtual void send(int port, const std::string& url) = 0; virtual bool done(std::string& reply) = 0; };
// What a script draws goes here. The window that shows it lives elsewhere (mcscreen.h).
struct Canvas { virtual ~Canvas() {} virtual int width() = 0; virtual int height() = 0; virtual void color(float, float, float, float) = 0; virtual void clear() = 0; virtual void line(float, float, float, float) = 0; virtual void circle(float, float, float, bool) = 0; virtual void rect(float, float, float, float, bool) = 0; virtual void tri(float, float, float, float, float, float, bool) = 0; virtual void text(float, float, const std::string&) = 0; virtual void box(float, float, float, float, const std::string&, int, int) = 0; virtual void map(float, float, float) = 0; virtual void mapColor(int, float, float, float, float) = 0; };

struct Sim {
    std::vector<El> el; std::vector<std::vector<Sig>> now, next; long tick = 0; std::vector<std::pair<long, std::string>> log; std::map<std::string, std::string> props;
    Canvas* canvas = nullptr; const Sig* touch = nullptr; bool stopOnTrouble = false; std::string changes;
    struct Ask { int k, port; std::string url; }; struct Port { long sent = 0, answered = 0; bool failed = false; std::string url, reply; };
    Net* net = nullptr; std::vector<Ask> asks; bool flying = false; std::map<int, Port> ports;   // asks: requests in line, the first one may be on its way. ports: what the log shows
    Sim() {} Sim(const Sim&) = delete; ~Sim() { close(); }
    void close() { for (auto& e : el) if (e.L) { lua_close(e.L); e.L = nullptr; } el.clear(); now.clear(); next.clear(); }
    void say(const std::string& s) { if (log.size() > 400) log.erase(log.begin(), log.begin() + 100); log.push_back({tick, s}); }
    int find(int id, bool bridge) const { for (size_t i = 0; i < el.size(); ++i) if (el[i].id == id && el[i].bridge == bridge) return (int)i; return -1; }

    // ---- the elements of a board, from its file
    static std::vector<Pin> insOf(int type, const XNode* o, std::vector<std::string>* made = nullptr) {
        std::vector<Pin> r = Types()[type].in; if (type != 40 && type != 41) { if ((type == 29 || type == 31) && o && o->integer("i") >= 0) r.resize(1); return r; }
        if (o && o->integer("offset") < 0) r.push_back({"First channel", NUMBER, "inoff"}); static std::vector<std::string> tags; if (tags.empty()) for (int i = 1; i <= 32; ++i) tags.push_back("in" + std::to_string(i)); static std::vector<std::string> nums; if (nums.empty()) for (int i = 1; i <= 64; ++i) nums.push_back(std::to_string(i));
        const int n = o ? std::max(1, std::min(32, o->integer("count", 32))) : 32, at = o ? std::max(0, o->integer("offset")) : 0; (void)made; for (int i = 0; i < n; ++i) r.push_back({nums[std::min(63, at + i)].c_str(), type == 40 ? NUMBER : BOOL, tags[i].c_str()}); return r;
    }
    static float prop(const XNode* o, const char* k, float def) { auto* c = o->child(k); return c ? c->raw("value") ? c->num("value") : (float)atof(c->get("text", "0").c_str()) : def; }
    std::string load(const XPtr& root) {
        close(); tick = 0; log.clear(); props.clear(); asks.clear(); ports.clear(); flying = false; XNode* g = root ? root->child("group") : nullptr; if (!g) return "This is not a microcontroller."; std::map<int, std::pair<std::string, std::string>> label; if (auto* n = root->child("nodes")) for (auto& k : n->kids) if (auto* q = k->child("node")) label[k->integer("component_id")] = {q->get("label"), q->get("description")};
        for (const char* list : {"components_bridge", "components"}) if (auto* l = g->child(list)) for (auto& c : l->kids) if (XNode* o = c->tag == "c" ? c->child("object") : nullptr) {
            El e; e.x = o; e.id = o->integer("id"); e.type = c->integer("type"); e.bridge = !strcmp(list, "components_bridge"); if (e.type < 0 || e.type >= (e.bridge ? 10 : 60)) { say("Element " + std::to_string(e.id) + " has a type this program doesn't know, it is left out."); continue; } if (auto* q = o->child("pos")) { e.px = q->num("x"); e.py = q->num("y"); }
            if (e.bridge) { e.label = label[e.id].first; const Kind k = BridgeKind(e.type); if (e.type & 1) e.in = {{"", k, "in1"}}; else e.out = {{"", k, ""}}; } else { e.in = insOf(e.type, o); e.out = Types()[e.type].out; } settings(e); el.push_back(std::move(e));
        }
        std::map<int, int> at; for (int i = 0; i < (int)el.size(); ++i) at[el[i].id] = i;
        for (auto& e : el) { e.from.assign(e.in.size(), {}); for (size_t i = 0; i < e.in.size(); ++i) if (auto* w = e.x->child(e.in[i].tag)) if (w->raw("component_id")) { auto f = at.find(w->integer("component_id")); if (f != at.end() && w->integer("node_index") < (int)el[f->second].out.size()) e.from[i] = {f->second, w->integer("node_index")}; } }
        now.assign(el.size(), {}); for (size_t i = 0; i < el.size(); ++i) now[i].assign(std::max<size_t>(1, el[i].out.size()), {}); next = now;
        for (auto& e : el) if (!e.bridge) { if (e.type == 58) props["t" + e.text] = e.text2; if (e.type == 34 || e.type == 19 || e.type == 20) props["n" + e.text] = std::to_string(e.p[0]); if (e.type == 33) props["b" + e.text] = e.s[0] ? "1" : ""; }
        for (int i = 0; i < (int)el.size(); ++i) if (!el[i].bridge && (el[i].type == 10 || el[i].type == 36 || (el[i].type >= 45 && el[i].type <= 47))) { eval(i); now[i] = next[i]; }   // formulas have their first result right away
        for (int i = 0; i < (int)el.size(); ++i) if (!el[i].bridge && el[i].type == 56) startLua(i); return {};
    }
    void settings(El& e) {
        const XNode* o = e.x; if (e.bridge) return; auto N = [&](const char* k, float d) { return prop(o, k, d); };
        switch (e.type) {
            case 10: case 36: case 45: case 46: case 47: e.text = o->get("e"); { std::string err; const double v[8] = {1, 1, 1, 1, 1, 1, 1, 1}; Formula::run(e.text, v, e.type > 45, &err); e.trouble = err; } break;
            case 11: case 12: e.p[0] = N("min", 0); e.p[1] = N("max", 0); break; case 13: e.p[0] = N("r", 0); break; case 15: e.p[0] = N("n", 0); break;
            case 19: e.text = o->get("name", "value"); e.p[0] = N("v", 0); break; case 34: e.text = o->get("n", "number"); e.p[0] = N("v", 0); break; case 33: e.text = o->get("n", "toggle"); e.s[0] = o->get("v") == "true"; break; case 58: e.text = o->get("n", "Label"); e.text2 = o->get("v"); break;
            case 20: { e.text = o->get("name", "value"); int n = 0; const int want = o->integer("i"); if (auto* l = o->child("items")) for (auto& k : l->kids) if (k->tag == "i" && n++ == want) e.p[0] = prop(k.get(), "v", 0); break; }
            case 23: e.p[0] = N("kp", 0); e.p[1] = N("ki", 0); e.p[2] = N("kd", 0); break; case 26: e.p[0] = o->num("ct", 1); e.p[1] = o->num("dt", 1); break; case 27: e.p[0] = o->num("on", 1); e.p[1] = o->num("off", 1); break;
            case 29: case 30: case 31: case 32: e.i0 = o->integer("i"); break; case 37: e.p[0] = N("min", 0); e.p[1] = N("max", 0); e.p[2] = N("r", 0); e.p[3] = N("i", 1); e.i0 = o->integer("m"); break;
            case 40: case 41: e.i0 = o->integer("offset"); e.i1 = o->integer("count", 32); break; case 42: e.p[0] = N("e", .0001f); break; case 48: e.i0 = o->integer("m", 1); break; case 49: case 50: case 51: case 52: e.i0 = o->integer("u"); break;
        }
    }

    // ---- one tick
    void step() {
        exchange(); for (int i = 0; i < (int)el.size(); ++i) eval(i); now.swap(next); ++tick;
    }
    const Sig& in(const El& e, int i) const { static const Sig none; return i < (int)e.from.size() && e.from[i].el >= 0 ? now[e.from[i].el][e.from[i].out] : none; }
    static int first(float channel) { return std::max(0, std::min(31, (int)channel - 1)); }   // a channel that comes from a wire counts from 1, and 0 is taken as 1
    void eval(int k) {
        El& e = el[k]; auto& o = next[k]; Sig& r = o[0];
        if (e.bridge) { if (e.type & 1) r = in(e, 0); else r = now[k][0]; return; }   // inputs of the board: set from outside
        auto n = [&](int i) { return in(e, i).num; }; auto b = [&](int i) { return in(e, i).on; };
        switch (e.type) {
            case 0: r.on = !b(0); break; case 1: r.on = b(0) && b(1); break; case 2: r.on = b(0) || b(1); break; case 3: r.on = b(0) != b(1); break; case 4: r.on = !(b(0) && b(1)); break; case 5: r.on = !(b(0) || b(1)); break;
            case 6: r.num = n(0) + n(1); break; case 7: r.num = n(0) - n(1); break; case 8: r.num = n(0) * n(1); break; case 9: r.num = n(1) == 0 ? 0 : n(0) / n(1); o[1].on = n(1) == 0; break;
            case 10: case 36: case 45: { double v[8] = {}; for (int i = 0; i < 8; ++i) v[i] = n(i); r.num = (float)Formula::run(e.text, v, false); break; } case 46: case 47: { double v[8] = {}; for (int i = 0; i < 8; ++i) v[i] = b(i); r.on = Formula::run(e.text, v, true) != 0; break; }
            case 11: r.num = std::min(e.p[1], std::max(e.p[0], n(0))); break; case 12: r.on = n(0) >= e.p[0] && n(0) <= e.p[1]; break; case 13: if (b(1)) e.m[0] = e.p[0]; else if (b(0)) e.m[0] = n(2); r.num = (float)e.m[0]; break;
            case 14: r.num = fabsf(n(0)); break; case 15: case 19: case 20: case 34: r.num = e.p[0]; break; case 16: r.on = true; break; case 17: r.on = n(0) > n(1); break; case 18: r.on = n(0) < n(1); break;
            case 21: r.num = b(1) ? n(0) : 0; o[1].num = b(1) ? 0 : n(0); break; case 22: r.num = b(2) ? n(0) : n(1); break;
            case 23: case 39: { const bool adv = e.type == 39, on = b(adv ? 5 : 2); const float kp = adv ? n(2) : e.p[0], ki = adv ? n(3) : e.p[1], kd = adv ? n(4) : e.p[2]; if (!on) { e.m[0] = 0; e.s[0] = false; r.num = 0; break; } const float d = n(0) - n(1); if (!e.s[0]) { e.m[1] = d; e.s[0] = true; } e.m[0] += d * ki; r.num = float(d * kp + e.m[0] + (d - e.m[1]) * kd); e.m[1] = d; break; }
            case 24: if (b(1)) e.s[0] = false; else if (b(0)) e.s[0] = true; r.on = e.s[0]; o[1].on = !e.s[0]; break;
            case 25: { const bool j = b(0), q = b(1); if (j && q) { if (!e.s[1]) e.s[0] = !e.s[0]; } else if (j) e.s[0] = true; else if (q) e.s[0] = false; e.s[1] = j && q; r.on = e.s[0]; o[1].on = !e.s[0]; break; }
            case 26: if (b(0)) { e.m[0] = std::min(1., e.m[0] + 1 / (60. * e.p[0])); if (e.m[0] >= 1) e.s[0] = true; } else if (!e.s[0]) e.m[0] = 0; else { e.m[0] = std::max(0., e.m[0] - 1 / (60. * e.p[1])); if (e.m[0] <= 0) e.s[0] = false; } r.on = e.s[0]; break;
            case 27: { const double on = e.p[0] * 60, all = on + e.p[1] * 60; if (!b(0)) { e.s[0] = false; r.on = false; break; } if (!e.s[0]) { e.s[0] = true; e.m[0] = 0; } else if (++e.m[0] > all + 1e-3) e.m[0] = std::max(0., e.m[0] - std::max(1., all)); r.on = e.m[0] < on - 1e-3; break; }
            case 28: if (b(0) && !e.s[0]) e.s[1] = !e.s[1]; e.s[0] = b(0); r.on = e.s[1]; break; case 29: r.on = in(e, 0).bit(e.i0 >= 0 ? e.i0 : first(n(1))); break; case 31: { const int c = e.i0 >= 0 ? e.i0 : first(n(1)); r.num = c >= 0 && c < 32 ? in(e, 0).ch[c] : 0; break; }
            case 30: r = in(e, 0); r.set(e.i0, b(1)); break; case 32: r = in(e, 0); if (e.i0 >= 0 && e.i0 < 32) r.ch[e.i0] = n(1); break; case 33: r.on = e.s[0]; break; case 35: r.num = n(0) - (float)e.m[0]; e.m[0] = n(0); break;
            case 37: { if (tick == 0) e.m[0] = e.p[2]; if (b(2)) e.m[0] = e.p[2]; else { if (b(0)) e.m[0] += e.p[3]; else if (b(1)) e.m[0] -= e.p[3]; if (e.i0) e.m[0] = std::min((double)e.p[1], std::max((double)e.p[0], e.m[0])); } r.num = (float)e.m[0]; break; }
            case 38: r.num = n(1) == 0 ? 0 : fmodf(n(0), n(1)); break;
            case 40: case 41: { r = in(e, 0); const int from = e.i0 < 0 ? 2 : 1, c = e.i0 < 0 ? first(in(e, 1).num) : e.i0; for (int i = 0; from + i < (int)e.from.size(); ++i) if (c + i >= 0 && c + i < 32 && e.from[from + i].el >= 0) { if (e.type == 40) r.ch[c + i] = n(from + i); else r.set(c + i, b(from + i)); } break; }
            case 42: r.on = fabsf(n(0) - n(1)) <= e.p[0]; break; case 48: { const bool q = b(0); r.on = e.i0 == 0 ? !q && e.s[0] : e.i0 == 1 ? q && !e.s[0] : q != e.s[0]; e.s[0] = q; break; }
            case 49: case 50: case 51: case 52: { const int most = (int)(e.i0 ? n(1) : n(1) * 60); const bool on = b(0); if (e.type > 50 ? b(2) : !on) e.t = 0; else if (on) ++e.t; r.on = on && (e.t >= most) == (e.type == 49 || e.type == 51); break; }
            case 53: r = b(2) ? in(e, 0) : in(e, 1); break; case 54: { const float q = n(0); memcpy(&r.bits, &q, 4); } break;   // the bits of the number as it lies in memory, not of its value
            case 55: memcpy(&r.num, &in(e, 0).bits, 4); break; case 56: tickLua(k); break; case 57: case 59: r.on = b(2); break;
        }
    }

#include "mclua.h"
};
}  // namespace mc
