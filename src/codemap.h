// Works out the classes and functions of the game from its exe: names and inheritance from RTTI, everything else from the machine code.
// Reads the file on disk, not the running game, so patches of other mods do not get in the way. No Windows API in here.
#pragma once
#define ZYDIS_STATIC_BUILD
#define ZYCORE_STATIC_BUILD
#include "Zydis.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace cm {
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;

enum Type : u8 { T_NONE, T_VEC, T_I64, T_I32, T_I16, T_I8, T_BOOL, T_F32, T_F64, T_PTR, T_OBJ };  // later ones win when two functions disagree
inline const char* TypeName(int t) { static const char* n[] = {"?", "16 bytes", "int64", "int32", "int16", "byte", "bool", "float", "double", "pointer", "object"}; return n[t]; }
inline int TypeSize(int t) { static const int n[] = {0, 16, 8, 4, 2, 1, 1, 4, 8, 8, 0}; return n[t]; }

enum : u8 { A_READ = 1, A_WRITE = 2, A_ADDRESS = 4, A_INDEXED = 8, A_NOTBOOL = 16 };
struct Access { int off; u8 arg, type, flags; };                  // through parameter `arg`; 0 is the object itself for a method
struct Call { u32 to; u8 self; u8 pass; u16 n; int off; u8 give[4]; int field[4]; };  // give: which own parameter goes into each of its first four, 255 none. field: not the parameter but what it points to at this offset
struct Via { int field, off; u8 arg, type, flags; };               // through the pointer at `field` of a parameter
struct Guest { int fn, arg, field; };
         // self: 1 on the same object, 2 on something inside it at off. pass: parameters handed on untouched
struct VCall { int field; int slot; u16 n; u8 give[4]; };                      // field -1: on the object itself, -2: unknown object, else the object that field points to
enum FnKind : u8 { FN_FREE, FN_VIRTUAL, FN_CTOR, FN_DTOR, FN_METHOD };
struct Fn {
    u32 rva = 0, end = 0;
    int cls = -1, slot = -1;     // slot: place in the function table of cls
    u8 kind = FN_FREE, shared = 0;  // shared: the compiler merged identical functions of unrelated classes
    u8 args = 0;                 // number of parameters, the object included
    u8 arg[10] = {};             // their types
    u8 ret = T_NONE, retSure = 0;
    u32 instr = 0;
    std::vector<Access> acc; std::vector<Via> via;
    std::vector<Call> calls;
    std::vector<VCall> vcalls;
    std::vector<u32> strings, imports, tables;  // rva of texts, import slots, function tables it stores
    std::vector<int> callers;
    std::string brief;
};
struct User { int fn; u8 flags; };
struct Field { int off; u8 type, flags; int cls; int obj = -1; std::vector<User> users; };
struct Class {
    std::string name;
    std::vector<std::pair<int, int>> bases;  // direct ones: class, offset
    std::vector<int> derived;
    u32 vt = 0;                              // rva of the function table
    std::vector<u32> slots;                  // rva
    std::vector<std::pair<int, u32>> more;   // further tables: offset in the object, rva
    int size = 0;
    std::vector<int> fns;                    // functions that belong to it: overridden or introduced here, constructors, methods
    std::vector<Guest> guests;               // functions of others that get one as a parameter, or find one through a parameter (field >= 0)
    std::vector<std::pair<int, int>> holds;  // offset, class: objects inside it
};

class CodeMap {
public:
    std::vector<Class> cls;
    std::vector<Fn> fns;
    std::unordered_map<u32, int> fnAt, clsAt;      // by rva: function start, function table
    std::unordered_map<std::string, int> clsBy;
    std::map<u32, std::string> imports;
    u32 stamp = 0, text0 = 0, text1 = 0;
    u64 prefBase = 0;
    std::vector<u8> img;
    std::string error;
    std::atomic<float> progress{0};
    std::atomic<bool> ready{false}, stop{false};

    // ---- lookups
    int fnOf(u32 rva) const {  // the function around an address
        auto it = std::upper_bound(order.begin(), order.end(), rva, [&](u32 r, int f) { return r < fns[f].rva; });
        if (it == order.begin()) return -1;
        int f = *--it; return rva < fns[f].end ? f : -1;
    }
    int classNamed(const std::string& n) const { auto it = clsBy.find(n); return it == clsBy.end() ? -1 : it->second; }
    bool isA(int c, int base) const { if (c == base) return true; for (auto& b : cls[c].bases) if (isA(b.first, base)) return true; return false; }
    std::vector<int> chain(int c) const { std::vector<int> r; for (; c >= 0; c = cls[c].bases.empty() ? -1 : cls[c].bases[0].first) r.push_back(c); return r; }  // itself first
    // Class a function table slot was first declared in.
    int slotOrigin(int c, int slot) const { int o = c; for (int k : chain(c)) if ((int)cls[k].slots.size() > slot) o = k; return o; }
    int slotFn(int c, int slot) const { if (c < 0 || slot < 0 || slot >= (int)cls[c].slots.size()) return -1; auto it = fnAt.find(cls[c].slots[slot]); return it == fnAt.end() ? -1 : it->second; }
    std::string str(u32 rva, size_t most = 200) const { std::string s; while (rva < img.size() && img[rva] && s.size() < most) s += (char)img[rva++]; return s; }

    // Classes that are never made on their own: their fields end where the code of the base stops writing in its constructor.
    int baseSize(int c) const {
        int e = 0;
        for (int f : cls[c].fns) for (auto& a : fns[f].acc) if (!a.arg && a.off >= 0 && a.off < 0x100000 && (a.type || (a.flags & A_WRITE))) e = std::max(e, a.off + std::max(1, TypeSize(a.type)));
        return (e + 7) & ~7;
    }
    // Everything known about the memory of an object, base classes included.
    std::vector<Field> fields(int c) const {
        std::map<int, Field> m;
        auto ch = chain(c);
        auto one = [&](int k, int f, int off, u8 type, u8 flags) {
            if (off < 0 || off > 0x200000) return;
            auto it = m.find(off);
            if (it == m.end()) it = m.emplace(off, Field{off, T_NONE, 0, k, -1, {}}).first;
            auto& x = it->second;
            x.type = std::max(x.type, type); x.flags |= flags;
            int at = ch[0]; for (int b : ch) { int n = cls[b].size ? cls[b].size : baseSize(b); if (n && off < n) at = b; }  // smallest base that is large enough holds it
            x.cls = at;
            if (x.users.empty() || x.users.back().fn != f) x.users.push_back({f, flags}); else x.users.back().flags |= flags;
        };
        for (int k : ch) {
            for (int f : cls[k].fns) for (auto& a : fns[f].acc) if (!a.arg) one(k, f, a.off, a.type, a.flags);
            for (auto& g : cls[k].guests) { if (g.field < 0) { for (auto& a : fns[g.fn].acc) if (a.arg == g.arg) one(k, g.fn, a.off, a.type, a.flags); } else for (auto& v : fns[g.fn].via) if (v.arg == g.arg && v.field == g.field) one(k, g.fn, v.off, v.type, v.flags); }
        }
        for (int k : ch) for (auto& h : cls[k].holds) { auto it = m.find(h.first); if (it == m.end()) it = m.emplace(h.first, Field{h.first, T_NONE, A_ADDRESS, k, -1, {}}).first; it->second.type = T_OBJ; it->second.obj = h.second; }
        std::vector<Field> out;
        for (auto& x : m) { if (x.second.type == T_BOOL && (x.second.flags & A_NOTBOOL)) x.second.type = T_I8; out.push_back(std::move(x.second)); }
        return out;
    }
    // Parameters of a table slot: what any version of the function uses.
    Fn signature(int f) const {
        const Fn& a = fns[f];
        if (a.slot < 0 || a.cls < 0) return a;
        return slotSignature(a.cls, a.slot, f);
    }
    Fn slotSignature(int c, int slot, int f) const {
        Fn s = fns[f];
        auto it = family.find({slotOrigin(c, slot), slot});
        if (it == family.end()) return s;
        for (int i = 0; i < 10; ++i) s.arg[i] = std::max(s.arg[i], it->second.arg[i]);
        s.args = std::max(s.args, it->second.args);
        if (it->second.ret && !s.retSure) { s.ret = it->second.ret; s.retSure = it->second.retSure; }
        return s;
    }

    bool load(const std::string& path) {
        FILE* f = openFile(path);
        if (!f) { error = "Could not open " + path; return false; }
        std::vector<u8> d; fseek(f, 0, SEEK_END); d.resize(ftell(f)); fseek(f, 0, SEEK_SET); size_t got = fread(d.data(), 1, d.size(), f); fclose(f);
        auto r32 = [&](size_t o) { u32 v = 0; if (o + 4 <= d.size()) memcpy(&v, &d[o], 4); return v; };
        auto r16 = [&](size_t o) { u16 v = 0; if (o + 2 <= d.size()) memcpy(&v, &d[o], 2); return v; };
        if (got != d.size() || d.size() < 0x1000 || r16(0) != 0x5A4D) { error = "Not an exe"; return false; }
        u32 nt = r32(0x3C), opt = nt + 24, ns = r16(nt + 6), so = r16(nt + 20);
        stamp = r32(nt + 8);
        memcpy(&prefBase, &d[opt + 24], 8);
        u32 size = r32(opt + 56);
        if (size > 512u << 20) { error = "Not a usable exe"; return false; }
        img.assign(size, 0);
        for (u32 i = 0; i < ns; ++i) {
            u32 h = opt + so + i * 40, vs = r32(h + 8), va = r32(h + 12), rs = r32(h + 16), rp = r32(h + 20);
            u32 n = std::min(vs, rs);
            if ((size_t)rp + n <= d.size() && (size_t)va + n <= img.size()) memcpy(&img[va], &d[rp], n);
            if (!memcmp(&d[h], ".text", 5)) { text0 = va; text1 = va + vs; }
            if (!memcmp(&d[h], ".rdata", 6)) { rd0 = va; rd1 = va + vs; }
        }
        pdata = r32(opt + 112 + 3 * 8); pdataN = r32(opt + 112 + 3 * 8 + 4);
        importDir = r32(opt + 112 + 8);
        if (!text0 || !rd0 || !pdata) { error = "This exe has no function list"; return false; }
        return true;
    }
    void run() {
        readImports(); classes(); if (stop) return;
        functions(); if (stop) return;
        analyse(); if (stop) return;
        owners();
        // A vehicle and its bodies are plain structures without a function table. The functions that go through their blocks show what they look like.
        std::vector<Guest> blocks, bodies; int base = classNamed("c_scene_vehicle_component_base");
        for (int i = 0; i < (int)fns.size(); ++i) if (fns[i].cls >= 0 && base >= 0 && isA(fns[i].cls, base)) blocks.push_back({i, 0, 0x28});
        for (auto& b : plain("vehicle_body", {{106, 123}, {133}}, blocks)) if (b.field < 0) bodies.push_back({b.fn, b.arg, 0x1F8});
        plain("vehicle", {{121, 132}, {104}}, bodies);
        finish();
        ready = true;
    }

private:
    u32 rd0 = 0, rd1 = 0, pdata = 0, pdataN = 0, importDir = 0;
    std::vector<int> order;  // functions by address
    struct Family { u8 args = 0, arg[10] = {}, ret = 0, retSure = 0; };
    std::map<std::pair<int, int>, Family> family;
    struct Made { int cls; u32 callee; int size; };
    std::vector<Made> made;                                   // new T: class, operator new, size
    std::vector<Made> built;                                  // new T(...): constructor (rva), operator new, size
    std::vector<Made> freed;                                  // delete this: function, operator delete, size
    std::unordered_map<u32, std::array<u16, 11>> usedAs;      // how callers use what a function returns

    static FILE* openFile(const std::string& p) {
#ifdef _WIN32
        int n = MultiByteToWideChar(65001, 0, p.c_str(), -1, nullptr, 0); std::wstring w(n, 0); MultiByteToWideChar(65001, 0, p.c_str(), -1, &w[0], n);
        return _wfopen(w.c_str(), L"rb");
#else
        return fopen(p.c_str(), "rb");
#endif
    }
    u32 r32(u32 a) const { u32 v = 0; if ((size_t)a + 4 <= img.size()) memcpy(&v, &img[a], 4); return v; }
    u64 r64(u32 a) const { u64 v = 0; if ((size_t)a + 8 <= img.size()) memcpy(&v, &img[a], 8); return v; }
    u32 toRva(u64 q) const { return q > prefBase && q - prefBase < img.size() ? (u32)(q - prefBase) : 0; }
    bool inText(u32 r) const { return r >= text0 && r < text1; }

    void readImports() {
        for (u32 d = importDir; d && r32(d + 12); d += 20) {
            std::string dll = str(r32(d + 12)); size_t dot = dll.rfind('.'); if (dot != std::string::npos) dll.resize(dot);
            u32 names = r32(d) ? r32(d) : r32(d + 16), at = r32(d + 16);
            for (u32 i = 0; i < 5000; ++i) {
                u64 q = r64(names + i * 8); if (!q) break;
                imports[at + i * 8] = q >> 63 ? dll + "!#" + std::to_string(q & 0xFFFF) : dll + "!" + str((u32)q + 2);
            }
        }
    }

    void classes() {
        std::unordered_map<u32, int> byDesc;
        for (u32 i = 16; i + 8 < img.size(); ++i) {
            if (img[i] != '.' || img[i + 1] != '?' || img[i + 2] != 'A' || (img[i + 3] != 'U' && img[i + 3] != 'V')) continue;
            size_t n = strnlen((char*)&img[i], std::min<size_t>(400, img.size() - i));
            if (n < 6 || n >= 400 || img[i + n - 1] != '@') continue;
            std::string s((char*)&img[i + 4], n - 4);
            while (!s.empty() && s.back() == '@') s.pop_back();
            byDesc[i - 16] = (int)cls.size();
            clsBy.emplace(s, (int)cls.size());
            Class c; c.name = s; cls.push_back(std::move(c));
            i += (u32)n;
        }
        std::unordered_map<u32, u32> col;
        for (u32 r = rd0; r + 24 <= rd1; r += 4) if (r32(r) == 1 && r32(r + 20) == r && byDesc.count(r32(r + 12))) col[r] = r32(r + 12);
        std::vector<u8> based(cls.size());
        for (auto& c : col) {
            int me = byDesc[c.second]; u32 h = r32(c.first + 16), n = r32(h + 8), arr = r32(h + 12);
            if (based[me] || !n || n > 200) continue;
            based[me] = 1;
            for (u32 i = 1; i < n;) {
                u32 d = r32(arr + i * 4); auto it = byDesc.find(r32(d));
                if (it != byDesc.end() && it->second != me) { cls[me].bases.push_back({it->second, (int)r32(d + 8)}); cls[it->second].derived.push_back(me); }
                i += 1 + r32(d + 4);
            }
        }
        for (u32 r = rd0 & ~7u; r + 16 <= rd1; r += 8) {
            auto it = col.find(toRva(r64(r)));
            if (it == col.end()) continue;
            int me = byDesc[it->second], off = (int)r32(it->first + 4);
            if (off) { cls[me].more.push_back({off, r + 8}); clsAt[r + 8] = me; continue; }
            if (cls[me].vt) continue;
            cls[me].vt = r + 8; clsAt[r + 8] = me;
            for (u32 k = r + 8; k + 8 <= rd1; k += 8) { u32 f = toRva(r64(k)); if (!inText(f)) break; cls[me].slots.push_back(f); }
        }
        // A class can lack its own table when it is only ever a base. Keep the relation, there is just nothing to list.
    }

    void functions() {
        std::map<u32, u32> f;  // start -> end
        for (u32 a = pdata; a + 12 <= pdata + pdataN; a += 12) {
            u32 s = r32(a), e = r32(a + 4), u = r32(a + 8);
            if (!inText(s) || e <= s) continue;
            for (int guard = 0; guard < 32 && (img[u] >> 3 & 4); ++guard) {  // a later part of another function
                u32 codes = img[u + 2]; u32 c = u + 4 + ((codes + 1) & ~1u) * 2; s = r32(c); u = r32(c + 8);
                if (u >= img.size()) break;
            }
            u32& end = f[s]; end = std::max(end, e);
        }
        pd = f;
        auto add = [&](u32 r) { if (inText(r) && !f.count(r)) { auto it = f.upper_bound(r); if (it != f.begin()) { auto p = std::prev(it); if (r < p->second) return; } f[r] = 0; } };
        for (auto& c : cls) { for (u32 s : c.slots) add(s); for (auto& m : c.more) for (u32 k = m.second; k + 8 <= rd1; k += 8) { u32 q = toRva(r64(k)); if (!inText(q)) break; add(q); } }
        // Leaf functions have no entry in the list. They are found where something calls them.
        for (u32 i = text0; i + 5 <= text1; ++i) if (img[i] == 0xE8) { u32 t = i + 5 + r32(i + 1); if (inText(t) && !f.count(t) && (img[t - 1] == 0xCC || img[t - 1] == 0xC3)) add(t); }
        for (auto it = f.begin(); it != f.end(); ++it) {
            Fn x; x.rva = it->first; x.end = it->second;
            if (!x.end) { auto n = std::next(it); u32 lim = n == f.end() ? text1 : n->first; u32 e = x.rva; while (e < lim && !(img[e] == 0xCC && (e + 1 >= lim || img[e + 1] == 0xCC || (e + 1) % 16 == 0))) ++e; x.end = e; }
            fnAt[x.rva] = (int)fns.size(); order.push_back((int)fns.size()); fns.push_back(std::move(x));
        }
    }
    std::map<u32, u32> pd;

    // ---- one pass over a function, following what each register holds
    enum TagKind : u8 { K_NONE, K_PARAM, K_STACK, K_LOADED, K_RET, K_TABLE, K_IMM, K_VTOF };
    struct Tag { u8 k = 0, a = 0; u16 c = 0; int off = 0; bool operator==(const Tag& o) const { return k == o.k && a == o.a && off == o.off && c == o.c; } };
    struct State { Tag r[16], x[6]; std::vector<std::pair<int, Tag>> mem; };
    struct Site { u32 to; int size; };

    static int gpr(ZydisRegister r) {
        ZydisRegister f = ZydisRegisterGetLargestEnclosing(ZYDIS_MACHINE_MODE_LONG_64, r);
        return f >= ZYDIS_REGISTER_RAX && f <= ZYDIS_REGISTER_R15 ? f - ZYDIS_REGISTER_RAX : -1;
    }
    static int xmm(ZydisRegister r) { return r >= ZYDIS_REGISTER_XMM0 && r <= ZYDIS_REGISTER_XMM5 ? r - ZYDIS_REGISTER_XMM0 : -1; }
    static int argOf(int g) { return g == 1 ? 0 : g == 2 ? 1 : g == 8 ? 2 : g == 9 ? 3 : -1; }  // rcx rdx r8 r9
    static u8 typeOf(const ZydisDecodedOperand& o, bool other128) {
        if (o.element_type == ZYDIS_ELEMENT_TYPE_FLOAT32) return o.size == 32 ? T_F32 : T_VEC;
        if (o.element_type == ZYDIS_ELEMENT_TYPE_FLOAT64) return o.size == 64 ? T_F64 : T_VEC;
        (void)other128;
        return o.size >= 128 ? T_VEC : o.size == 64 ? T_I64 : o.size == 32 ? T_I32 : o.size == 16 ? T_I16 : o.size == 8 ? T_BOOL : T_NONE;
    }
    void touch(Fn& f, u8 arg, int off, u8 type, u8 flags) {
        for (auto& a : f.acc) if (a.off == off && a.arg == arg) { a.type = std::max(a.type, type); a.flags |= flags; return; }
        f.acc.push_back({off, arg, type, flags});
    }
    static void uses(Fn& f, int arg, u8 type) { if (arg < 0 || arg >= 10) return; f.arg[arg] = std::max(f.arg[arg], type); f.args = std::max<u8>(f.args, arg + 1); }

    void analyse() {
        ZydisDecoder dec; ZydisDecoderInit(&dec, ZYDIS_MACHINE_MODE_LONG_64, ZYDIS_STACK_WIDTH_64);
        std::unordered_map<u32, State> later;
        for (size_t i = 0; i < fns.size() && !stop; ++i) {
            if (i % 256 == 0) progress = 0.05f + 0.9f * i / fns.size();
            one(dec, fns[i], (int)i, later);
        }
    }

    void one(ZydisDecoder& dec, Fn& f, int self, std::unordered_map<u32, State>& later) {
        later.clear();
        State s; bool known = true;
        s.r[4] = {K_STACK, 0, 0, 0};
        for (int k = 0; k < 4; ++k) { static const int g[] = {1, 2, 8, 9}; s.r[g[k]] = {K_PARAM, (u8)k, 0, 0}; s.x[k] = {K_PARAM, (u8)k, 0, 0}; }
        std::vector<Site> sites; Tag chk;
        u8 lastRet = T_NONE; int votes[11] = {}; int rets = 0;   // what is in rax or xmm0 when it returns
        ZydisDecodedInstruction in; ZydisDecodedOperand op[ZYDIS_MAX_OPERAND_COUNT];
        std::unordered_map<int, int> at; if (f.end - f.rva > 4000) at.reserve(64);
        auto slot = [&](State& q, int off) -> Tag* { for (auto& m : q.mem) if (m.first == off) return &m.second; return nullptr; };
        auto put = [&](int off, const Tag& t) { if (auto* p = slot(s, off)) *p = t; else if (t.k && s.mem.size() < 40) s.mem.push_back({off, t}); };
        auto killVolatile = [&] { for (int g : {0, 1, 2, 8, 9, 10, 11}) s.r[g] = Tag(); for (auto& x : s.x) x = Tag(); };
        auto branch = [&](u32 to) {
            if (to <= f.rva || to >= f.end || !known) return;
            auto it = later.find(to);
            if (it == later.end()) { later.emplace(to, s); return; }
            for (int g = 0; g < 16; ++g) if (!(it->second.r[g] == s.r[g])) it->second.r[g] = Tag();
            for (int g = 0; g < 6; ++g) if (!(it->second.x[g] == s.x[g])) it->second.x[g] = Tag();
            for (auto& m : it->second.mem) { auto* p = slot(s, m.first); if (!p || !(*p == m.second)) m.second = Tag(); }
        };
        auto retUse = [&](const Tag& t, u8 type) { if (t.k == K_RET && t.off >= 0 && t.off < (int)sites.size() && sites[t.off].to) { auto& u = usedAs[sites[t.off].to]; u[type]++; } };
        auto vcall = [&](int field, int sl) { for (auto& v : f.vcalls) if (v.field == field && v.slot == sl) { v.n++; return; } if (f.vcalls.size() < 400) { VCall v{field, sl, 1, {255, 255, 255, 255}}; for (int k = 0; k < 4; ++k) { static const int g[] = {1, 2, 8, 9}; const Tag& t = s.r[g[k]]; if (t.k == K_PARAM && !t.off) v.give[k] = t.a; } f.vcalls.push_back(v); } };

        for (u32 pc = f.rva; pc < f.end;) {
            auto l = later.find(pc);
            if (l != later.end()) {
                if (!known) { s = l->second; known = true; lastRet = T_NONE; }
                else {
                    for (int g = 0; g < 16; ++g) if (!(l->second.r[g] == s.r[g])) s.r[g] = Tag();
                    for (int g = 0; g < 6; ++g) if (!(l->second.x[g] == s.x[g])) s.x[g] = Tag();
                    for (auto& m : s.mem) { auto* p = slot(l->second, m.first); if (!p || !(*p == m.second)) m.second = Tag(); }
                }
                later.erase(l);
            }
            if (ZYAN_FAILED(ZydisDecoderDecodeFull(&dec, &img[pc], std::min<size_t>(f.end - pc, 15), &in, op))) { ++pc; continue; }
            const u32 next = pc + in.length;
            f.instr++;
            const auto M = in.mnemonic;
            if (M == ZYDIS_MNEMONIC_INT3) { known = false; pc = next; continue; }
            // zeroing is not a use
            const bool zero = (M == ZYDIS_MNEMONIC_XOR || M == ZYDIS_MNEMONIC_XORPS || M == ZYDIS_MNEMONIC_XORPD || M == ZYDIS_MNEMONIC_SUB) && in.operand_count_visible == 2 && op[0].type == ZYDIS_OPERAND_TYPE_REGISTER && op[1].type == ZYDIS_OPERAND_TYPE_REGISTER && op[0].reg.value == op[1].reg.value;

            // memory operands
            Tag loaded; bool isLoad = false; Tag memTag; int memOp = -1;
            for (int k = 0; k < in.operand_count_visible; ++k) {
                auto& o = op[k];
                if (o.type != ZYDIS_OPERAND_TYPE_MEMORY) continue;
                memOp = k;
                const bool lea = M == ZYDIS_MNEMONIC_LEA;
                const int disp = o.mem.disp.has_displacement ? (int)o.mem.disp.value : 0;
                if (o.mem.base == ZYDIS_REGISTER_RIP) {
                    u32 t = next + disp;
                    if (lea) {
                        auto c = clsAt.find(t);
                        if (c != clsAt.end()) loaded = {K_TABLE, 0, 0, (int)t};
                        else if (t >= rd0 && t < rd1 && text(t)) { if (f.strings.size() < 200 && std::find(f.strings.begin(), f.strings.end(), t) == f.strings.end()) f.strings.push_back(t); }
                        isLoad = true;
                    }
                    memTag = {K_IMM, 1, 0, (int)t};
                    continue;
                }
                const int b = gpr(o.mem.base); const bool indexed = o.mem.index != ZYDIS_REGISTER_NONE;
                if (b < 0) continue;
                Tag t = s.r[b];
                if (indexed) { int x = gpr(o.mem.index); if (x >= 0) { if (s.r[x].k == K_PARAM && !s.r[x].off) uses(f, s.r[x].a, T_I64); retUse(s.r[x], T_I64); } }
                retUse(t, T_PTR);
                if (t.k == K_PARAM) uses(f, t.a, T_PTR);
                memTag = t; memTag.off += disp;
                if (lea) {
                    isLoad = true;
                    if (!indexed && (t.k == K_PARAM || t.k == K_STACK)) { loaded = t; loaded.off += disp; if (t.k == K_PARAM) touch(f, t.a, loaded.off, T_NONE, A_ADDRESS); }
                    continue;
                }
                const bool rd = o.actions & ZYDIS_OPERAND_ACTION_MASK_READ, wr = o.actions & ZYDIS_OPERAND_ACTION_MASK_WRITE;
                u8 ty = typeOf(o, false), fl = (rd ? A_READ : 0) | (wr ? A_WRITE : 0) | (indexed ? A_INDEXED : 0);
                if (ty == T_BOOL) {
                    for (int j = 0; j < in.operand_count_visible; ++j) if (op[j].type == ZYDIS_OPERAND_TYPE_IMMEDIATE && (op[j].imm.value.u & 0xFF) > 1) fl |= A_NOTBOOL;
                    if (M == ZYDIS_MNEMONIC_ADD || M == ZYDIS_MNEMONIC_SUB || M == ZYDIS_MNEMONIC_INC || M == ZYDIS_MNEMONIC_DEC || M == ZYDIS_MNEMONIC_MOVSX) fl |= A_NOTBOOL;
                }
                if (t.k == K_PARAM && in.meta.category != ZYDIS_CATEGORY_CALL) touch(f, t.a, t.off + disp, ty, fl);
                if (t.k == K_LOADED) {
                    touch(f, t.a, t.off, T_PTR, A_READ);
                    if (in.meta.category != ZYDIS_CATEGORY_CALL && disp >= 0) { bool hit = false; for (auto& v : f.via) if (v.arg == t.a && v.field == t.off && v.off == disp) { v.type = std::max(v.type, ty); v.flags |= fl; hit = true; break; } if (!hit && f.via.size() < 600) f.via.push_back({t.off, disp, t.a, ty, fl}); }
                }
                if (t.k == K_STACK && !indexed) {
                    int off = t.off + disp;
                    if (rd && !wr) {
                        if (auto* p = slot(s, off)) { if (o.size == 64) { loaded = *p; isLoad = true; } }
                        else if (off >= 0x28 && off < 0x28 + 6 * 8) uses(f, 4 + (off - 0x28) / 8, ty);
                    }
                }
                if (rd && !indexed && o.size == 64 && t.k == K_PARAM) { loaded = {K_LOADED, t.a, 0, t.off + disp}; isLoad = true; }
                if (rd && !indexed && o.size == 64 && t.k == K_LOADED && disp == 0) { loaded = {K_VTOF, t.a, 0, t.off}; isLoad = true; }
            }

            // registers that are read
            for (int k = 0; k < in.operand_count; ++k) {
                auto& o = op[k];
                if (o.type != ZYDIS_OPERAND_TYPE_REGISTER || zero || !(o.actions & ZYDIS_OPERAND_ACTION_MASK_READ)) continue;
                if (o.visibility == ZYDIS_OPERAND_VISIBILITY_HIDDEN && (M == ZYDIS_MNEMONIC_CALL || M == ZYDIS_MNEMONIC_PUSH || M == ZYDIS_MNEMONIC_POP || M == ZYDIS_MNEMONIC_RET)) continue;
                const int g = gpr(o.reg.value), x = xmm(o.reg.value);
                if (g >= 0) {
                    const Tag t = s.r[g]; const int w = ZydisRegisterGetWidth(ZYDIS_MACHINE_MODE_LONG_64, o.reg.value);
                    const u8 ty = w == 64 ? T_I64 : w == 32 ? T_I32 : w == 16 ? T_I16 : T_BOOL;
                    if (t.k == K_PARAM && !t.off && M != ZYDIS_MNEMONIC_LEA) uses(f, t.a, ty);
                    if (M != ZYDIS_MNEMONIC_LEA) retUse(t, ty);
                } else if (x >= 0) {
                    const Tag t = s.x[x]; const u8 ty = o.element_type == ZYDIS_ELEMENT_TYPE_FLOAT64 || M == ZYDIS_MNEMONIC_MOVSD ? T_F64 : o.element_type == ZYDIS_ELEMENT_TYPE_FLOAT32 ? T_F32 : T_VEC;
                    if (t.k == K_PARAM) uses(f, t.a, M == ZYDIS_MNEMONIC_MOVAPS ? T_F32 : ty);
                    if (t.k == K_RET) retUse(t, M == ZYDIS_MNEMONIC_MOVAPS ? T_F32 : ty == T_VEC ? T_F32 : ty);
                }
            }

            // stores
            if (memOp == 0 && in.operand_count_visible == 2 && (op[0].actions & ZYDIS_OPERAND_ACTION_MASK_WRITE)) {
                Tag v; if (op[1].type == ZYDIS_OPERAND_TYPE_REGISTER) { int g = gpr(op[1].reg.value); if (g >= 0 && op[0].size == 64) v = s.r[g]; }
                if (memTag.k == K_STACK && op[0].mem.index == ZYDIS_REGISTER_NONE) put(memTag.off, v);
                if (v.k == K_TABLE) {
                    if (memTag.k == K_PARAM && memTag.a == 0) { if (memTag.off == 0) f.tables.push_back(v.off); else heldAt.push_back({self, memTag.off, clsAt[v.off]}); }
                    if (memTag.k == K_RET && memTag.off - 0 >= 0 && memTag.c == 0) { int site = memTag.off; if (site < (int)sites.size() && sites[site].size > 0 && in.operand_count_visible == 2 && !op[0].mem.disp.value) made.push_back({clsAt[v.off], sites[site].to, sites[site].size}); }
                }
            }

            if (M == ZYDIS_MNEMONIC_CALL || (M == ZYDIS_MNEMONIC_JMP && in.operand_count_visible == 1)) {
                const bool call = M == ZYDIS_MNEMONIC_CALL;
                u32 to = 0; bool out = false;
                if (op[0].type == ZYDIS_OPERAND_TYPE_IMMEDIATE) { to = next + (int)op[0].imm.value.s; out = call || to < f.rva || to >= f.end; }
                if (out) {
                    u8 pass = 0; for (int k = 0; k < 4; ++k) { static const int g[] = {1, 2, 8, 9}; if (s.r[g[k]].k == K_PARAM && s.r[g[k]].a == k && !s.r[g[k]].off) pass |= 1 << k; if (s.x[k].k == K_PARAM && s.x[k].a == k) pass |= 16 << k; }
                    u8 how = 0; int off = 0;
                    if (s.r[1].k == K_PARAM && s.r[1].a == 0) { how = s.r[1].off ? 2 : 1; off = s.r[1].off; }
                    u8 give[4]; int gf[4]; for (int k = 0; k < 4; ++k) { static const int g[] = {1, 2, 8, 9}; const Tag& t = s.r[g[k]]; give[k] = (t.k == K_PARAM && !t.off) || t.k == K_LOADED ? t.a : 255; gf[k] = t.k == K_LOADED ? t.off : -1; }
                    bool hit = false;
                    for (auto& c : f.calls) if (c.to == to && c.self == how && c.off == off) { c.n++; c.pass |= pass; for (int k = 0; k < 4; ++k) if (c.give[k] == 255) { c.give[k] = give[k]; c.field[k] = gf[k]; } hit = true; break; }
                    if (!hit) f.calls.push_back({to, how, pass, 1, off, {give[0], give[1], give[2], give[3]}, {gf[0], gf[1], gf[2], gf[3]}});
                    if (call && s.r[1].k == K_RET && s.r[1].off < (int)sites.size() && sites[s.r[1].off].size > 0) built.push_back({(int)to, sites[s.r[1].off].to, sites[s.r[1].off].size});
                    if (how == 1 && s.r[2].k == K_IMM && !s.r[2].a && s.r[2].off > 0) freed.push_back({self, to, s.r[2].off});
                }
                if (op[0].type == ZYDIS_OPERAND_TYPE_MEMORY) {
                    if (op[0].mem.base == ZYDIS_REGISTER_RIP) { u32 t = memTag.off; if (imports.count(t) && std::find(f.imports.begin(), f.imports.end(), t) == f.imports.end()) f.imports.push_back(t); }
                    else {
                        int b = gpr(op[0].mem.base); Tag t = b >= 0 ? s.r[b] : Tag(); int d = op[0].mem.disp.has_displacement ? (int)op[0].mem.disp.value : 0;
                        if (d >= 0 && d < 0x2000 && op[0].mem.index == ZYDIS_REGISTER_NONE) vcall(t.k == K_LOADED && !t.off && !t.a ? -1 : t.k == K_VTOF && !t.a ? t.off : -2, d / 8);
                    }
                }
                if (call) {
                    chk = s.r[0].k == K_IMM && !s.r[0].a ? s.r[0] : Tag();
                    int size = s.r[1].k == K_IMM && !s.r[1].a ? s.r[1].off : 0;
                    sites.push_back({to, size});
                    killVolatile();
                    s.r[0] = {K_RET, 0, 0, (int)sites.size() - 1}; s.x[0] = {K_RET, 0, 0, (int)sites.size() - 1};
                    lastRet = T_NONE;
                } else { if (op[0].type == ZYDIS_OPERAND_TYPE_IMMEDIATE && !out) branch(to); known = false; }
                pc = next; continue;
            }
            if (in.meta.category == ZYDIS_CATEGORY_COND_BR) { if (op[0].type == ZYDIS_OPERAND_TYPE_IMMEDIATE) branch(next + (int)op[0].imm.value.s); pc = next; continue; }
            if (M == ZYDIS_MNEMONIC_RET) { if (known) { votes[lastRet]++; ++rets; } known = false; pc = next; continue; }

            // stack pointer
            if (M == ZYDIS_MNEMONIC_PUSH) { if (s.r[4].k == K_STACK) { s.r[4].off -= 8; int g = op[0].type == ZYDIS_OPERAND_TYPE_REGISTER ? gpr(op[0].reg.value) : -1; put(s.r[4].off, g >= 0 && s.r[g].k == K_PARAM ? s.r[g] : Tag{K_IMM, 2, 0, 0}); } pc = next; continue; }
            if (M == ZYDIS_MNEMONIC_POP) { int g = op[0].type == ZYDIS_OPERAND_TYPE_REGISTER ? gpr(op[0].reg.value) : -1; if (g >= 0) s.r[g] = Tag(); if (s.r[4].k == K_STACK) s.r[4].off += 8; pc = next; continue; }

            // what the written registers hold now
            Tag src; bool haveSrc = false;
            if (M == ZYDIS_MNEMONIC_MOV && op[1].type == ZYDIS_OPERAND_TYPE_REGISTER && op[0].type == ZYDIS_OPERAND_TYPE_REGISTER && op[0].size == 64) { int g = gpr(op[1].reg.value); if (g >= 0) { src = s.r[g]; haveSrc = true; } }
            else if ((M == ZYDIS_MNEMONIC_MOV || M == ZYDIS_MNEMONIC_LEA) && isLoad && op[0].size == 64) { src = loaded; haveSrc = true; }
            else if (M == ZYDIS_MNEMONIC_MOV && op[1].type == ZYDIS_OPERAND_TYPE_IMMEDIATE && op[0].size >= 32 && op[1].imm.value.s >= 0 && op[1].imm.value.s < 0x7FFFFFFF) { src = {K_IMM, 0, 0, (int)op[1].imm.value.s}; haveSrc = true; }
            else if (zero) { src = {K_IMM, 0, 0, 0}; haveSrc = true; }
            else if ((M == ZYDIS_MNEMONIC_ADD || M == ZYDIS_MNEMONIC_SUB) && op[0].type == ZYDIS_OPERAND_TYPE_REGISTER && op[0].size == 64) {
                int g = gpr(op[0].reg.value); int d = 0; bool ok = false;
                if (op[1].type == ZYDIS_OPERAND_TYPE_IMMEDIATE) { d = (int)op[1].imm.value.s; ok = true; }
                else if (g == 4 && op[1].type == ZYDIS_OPERAND_TYPE_REGISTER && chk.k == K_IMM) { d = chk.off; ok = true; }
                if (g >= 0 && ok && (s.r[g].k == K_PARAM || s.r[g].k == K_STACK)) { src = s.r[g]; src.off += M == ZYDIS_MNEMONIC_ADD ? d : -d; haveSrc = true; }
            }
            Tag xsrc; if ((M == ZYDIS_MNEMONIC_MOVAPS || M == ZYDIS_MNEMONIC_MOVSS || M == ZYDIS_MNEMONIC_MOVSD) && op[1].type == ZYDIS_OPERAND_TYPE_REGISTER) { int x = xmm(op[1].reg.value); if (x >= 0) xsrc = s.x[x]; }
            for (int k = 0; k < in.operand_count; ++k) {
                auto& o = op[k];
                if (o.type != ZYDIS_OPERAND_TYPE_REGISTER || !(o.actions & ZYDIS_OPERAND_ACTION_MASK_WRITE)) continue;
                int g = gpr(o.reg.value), x = xmm(o.reg.value);
                if (g >= 0) {
                    s.r[g] = haveSrc && k == 0 ? src : Tag();
                    if (g == 0) { int w = ZydisRegisterGetWidth(ZYDIS_MACHINE_MODE_LONG_64, o.reg.value); lastRet = w == 8 ? T_BOOL : w == 64 ? (src.k == K_PARAM || src.k == K_LOADED || src.k == K_TABLE || M == ZYDIS_MNEMONIC_LEA ? T_PTR : T_I64) : T_I32; }
                }
                if (x >= 0) { s.x[x] = k == 0 ? xsrc : Tag(); if (x == 0) lastRet = o.element_type == ZYDIS_ELEMENT_TYPE_FLOAT64 || M == ZYDIS_MNEMONIC_MOVSD || M == ZYDIS_MNEMONIC_CVTSS2SD ? T_F64 : T_F32; }
            }
            pc = next;
        }
        if (rets) { int best = 0; for (int k = 1; k < 11; ++k) if (votes[k] > votes[best] || (votes[k] && !best && votes[k] * 2 >= rets)) best = k; f.ret = votes[best] * 2 > rets ? best : T_NONE; }
        f.brief = brief(dec, f);
    }
    std::vector<std::array<int, 3>> heldAt;  // function, offset, class: a table stored inside the object

    bool text(u32 a) const {
        int n = 0; while (a + n < rd1 && n < 400) { u8 c = img[a + n]; if (!c) break; if ((c < 32 && c != '\n' && c != '\t' && c != '\r') || c > 126) return false; ++n; }
        return n >= 3 && n < 400;
    }

    // One sentence for functions that are too small to do more than one thing.
    std::string brief(ZydisDecoder& dec, const Fn& f) const {
        if (f.end - f.rva > 40) return {};
        ZydisDecodedInstruction in[4]; ZydisDecodedOperand op[4][ZYDIS_MAX_OPERAND_COUNT]; int n = 0;
        for (u32 pc = f.rva; pc < f.end && n < 4;) { if (ZYAN_FAILED(ZydisDecoderDecodeFull(&dec, &img[pc], f.end - pc, &in[n], op[n]))) return {}; pc += in[n].length; if (in[n].mnemonic == ZYDIS_MNEMONIC_NOP) continue; ++n; if (in[n - 1].mnemonic == ZYDIS_MNEMONIC_RET || in[n - 1].mnemonic == ZYDIS_MNEMONIC_JMP) break; }
        char b[96];
        if (!n) return {};
        auto ends = [&](int k) { return n == k + 1 && in[k].mnemonic == ZYDIS_MNEMONIC_RET; };
        if (ends(0)) return "does nothing";
        if (n == 1 && in[0].mnemonic == ZYDIS_MNEMONIC_JMP) return "goes straight on to another function";
        if (!ends(1)) return {};
        auto& I = in[0]; auto* o = op[0];
        const bool toRet = o[0].type == ZYDIS_OPERAND_TYPE_REGISTER && (gpr(o[0].reg.value) == 0 || o[0].reg.value == ZYDIS_REGISTER_XMM0);
        auto own = [&](const ZydisDecodedOperand& m) { return m.type == ZYDIS_OPERAND_TYPE_MEMORY && gpr(m.mem.base) == 1 && m.mem.index == ZYDIS_REGISTER_NONE; };
        if (I.mnemonic == ZYDIS_MNEMONIC_XOR && toRet && o[1].type == ZYDIS_OPERAND_TYPE_REGISTER && gpr(o[1].reg.value) == 0) return o[0].size == 8 ? "returns false" : "returns 0";
        if (I.mnemonic == ZYDIS_MNEMONIC_MOV && toRet && o[1].type == ZYDIS_OPERAND_TYPE_REGISTER && o[1].reg.value == ZYDIS_REGISTER_RCX) return "returns itself";
        if (I.mnemonic == ZYDIS_MNEMONIC_XORPS && toRet) return "returns 0";
        if (I.mnemonic == ZYDIS_MNEMONIC_MOV && toRet && o[1].type == ZYDIS_OPERAND_TYPE_IMMEDIATE) { if (o[0].size == 8) return o[1].imm.value.u & 1 ? "returns true" : "returns false"; snprintf(b, sizeof b, "returns %lld", (long long)o[1].imm.value.s); return b; }
        if (I.mnemonic == ZYDIS_MNEMONIC_LEA && toRet && own(o[1])) { snprintf(b, sizeof b, "returns the address of +0x%X", (u32)o[1].mem.disp.value); return b; }
        if (I.mnemonic == ZYDIS_MNEMONIC_LEA && toRet && o[1].mem.base == ZYDIS_REGISTER_RIP) return "returns a fixed address";
        if (toRet && own(o[1])) { snprintf(b, sizeof b, "returns +0x%X", (u32)o[1].mem.disp.value); return b; }
        if ((I.mnemonic == ZYDIS_MNEMONIC_MOVSS || I.mnemonic == ZYDIS_MNEMONIC_MOVSD) && toRet && o[1].type == ZYDIS_OPERAND_TYPE_MEMORY && o[1].mem.base == ZYDIS_REGISTER_RIP) {
            u32 a = f.rva + I.length + (int)o[1].mem.disp.value; if (o[1].size == 32) { float v; u32 q = r32(a); memcpy(&v, &q, 4); snprintf(b, sizeof b, "returns %g", v); } else { double v; u64 q = r64(a); memcpy(&v, &q, 8); snprintf(b, sizeof b, "returns %g", v); } return b;
        }
        if (own(o[0]) && (o[0].actions & ZYDIS_OPERAND_ACTION_MASK_WRITE)) {
            if (o[1].type == ZYDIS_OPERAND_TYPE_REGISTER) { snprintf(b, sizeof b, "sets +0x%X to its parameter", (u32)o[0].mem.disp.value); return b; }
            if (o[1].type == ZYDIS_OPERAND_TYPE_IMMEDIATE) { snprintf(b, sizeof b, "sets +0x%X to %lld", (u32)o[0].mem.disp.value, (long long)o[1].imm.value.s); return b; }
        }
        return {};
    }

    // ---- which class a function belongs to
    int common(int a, int b) const { if (a < 0 || b < 0) return -1; auto x = chain(a); for (int k : x) if (isA(b, k)) return k; return -1; }

    void owners() {
        std::unordered_map<int, std::vector<std::pair<int, int>>> in;  // function -> (class, slot)
        for (int c = 0; c < (int)cls.size(); ++c) for (int k = 0; k < (int)cls[c].slots.size(); ++k) in[fnAt[cls[c].slots[k]]].push_back({c, k});
        for (auto& x : in) {
            Fn& f = fns[x.first]; int o = x.second[0].first, sl = x.second[0].second; bool same = true;
            for (auto& u : x.second) { if (u.second != sl) same = false; if (o >= 0) o = common(o, u.first); }
            f.kind = FN_VIRTUAL;
            if (o >= 0 && same) { f.cls = o; f.slot = sl; } else f.shared = 1;
        }
        // operator new and operator delete are the functions most of these calls go to
        auto most = [](const std::vector<Made>& v) { std::unordered_map<u32, int> n; u32 best = 0; for (auto& m : v) if (++n[m.callee] > n[best]) best = m.callee; return best; };
        u32 opNew = most(made), opDel = most(freed);
        // delete is told the exact size. new too, but an object also passes through the tables of its base classes, so the smallest counts.
        std::vector<u8> exact(cls.size());
        for (auto& m : freed) if (m.callee == opDel && fns[m.cls].cls >= 0) { cls[fns[m.cls].cls].size = m.size; exact[fns[m.cls].cls] = 1; }
        auto fits = [&](int c, int n) { if (!exact[c] && (!cls[c].size || n < cls[c].size)) cls[c].size = n; };
        for (auto& m : made) if (m.callee == opNew) fits(m.cls, m.size);
        // constructors and destructors store the function table of their class
        for (auto& f : fns) if (!f.tables.empty()) {
            if (f.kind == FN_VIRTUAL) { if (f.cls >= 0) f.kind = FN_DTOR; continue; }
            int first = clsAt[f.tables.front()], last = clsAt[f.tables.back()];
            bool up = first != last && isA(first, last);  // own table first, then the base's: taking it apart
            f.kind = up ? FN_DTOR : FN_CTOR; f.cls = up ? first : last;
        }
        for (auto& f : fns) if (f.kind == FN_DTOR && f.slot >= 0) for (auto& c : f.calls) { auto t = fnAt.find(c.to); if (c.self == 1 && t != fnAt.end() && fns[t->second].kind == FN_CTOR && fns[t->second].cls == f.cls) fns[t->second].kind = FN_DTOR; }
        for (auto& h : heldAt) if (fns[h[0]].cls >= 0 && h[1] > 0) { auto& v = cls[fns[h[0]].cls].holds; std::pair<int, int> p{h[1], h[2]}; if (std::find(v.begin(), v.end(), p) == v.end()) v.push_back(p); }
        for (auto& b : built) if (b.callee == opNew) { auto t = fnAt.find((u32)b.cls); if (t != fnAt.end() && fns[t->second].kind == FN_CTOR) fits(fns[t->second].cls, b.size); }
        // functions a method calls on its own object are methods too
        for (int round = 0; round < 6; ++round) {
            std::unordered_map<int, int> claim;
            for (auto& f : fns) if (f.cls >= 0) for (auto& c : f.calls) {
                auto t = fnAt.find(c.to);
                if (c.self != 1 || t == fnAt.end() || (c.to == opNew || c.to == opDel)) continue;
                Fn& g = fns[t->second];
                if (g.kind != FN_FREE && g.kind != FN_METHOD) continue;
                auto it = claim.find(t->second);
                if (it == claim.end()) claim[t->second] = f.cls; else it->second = it->second < 0 ? -1 : common(it->second, f.cls);
            }
            bool changed = false;
            for (auto& c : claim) { Fn& g = fns[c.first]; int o = c.second; if (g.cls != o) { g.cls = o; g.kind = o >= 0 ? FN_METHOD : FN_FREE; changed = true; } }
            if (!changed) break;
        }
        for (auto& f : fns) if (f.cls >= 0) for (auto& c : f.calls) if (c.self == 2) {  // an object inside this one
            auto t = fnAt.find(c.to); if (t == fnAt.end()) continue;
            Fn& g = fns[t->second]; if (g.kind != FN_CTOR || g.cls < 0 || c.off <= 0) continue;
            auto& v = cls[f.cls].holds; std::pair<int, int> p{c.off, g.cls}; if (std::find(v.begin(), v.end(), p) == v.end()) v.push_back(p);
        }
    }

    std::vector<Guest> plain(const char* name, const std::vector<std::vector<int>>& calls, const std::vector<Guest>& holders) {
        std::vector<Guest> in, out; std::vector<u8> is(fns.size());  // bit per parameter
        auto real = [&](int f, int p) { for (auto& a : fns[f].acc) if (a.arg == p && a.off >= 0x28) return true; return false; };  // small ones are lists and texts of any object
        auto add = [&](int f, int p) { if (p > 3 || (is[f] >> p & 1) || !real(f, p) || (!p && fns[f].cls >= 0)) return; is[f] |= 1 << p; in.push_back({f, p, -1}); };
        const int base = classNamed("c_scene_vehicle_component_dynamic_base"); std::map<std::pair<int, int>, bool> done;
        auto slot = [&](int sl, int j) {
            if (base < 0 || sl >= (int)cls[base].slots.size() || done[{sl, j}]) return; done[{sl, j}] = true;
            for (int c = 0; c < (int)cls.size(); ++c) if (cls[c].vt && sl < (int)cls[c].slots.size() && isA(c, base)) add(fnAt[cls[c].slots[sl]], j);
            for (int i = 0; i < (int)fns.size(); ++i) for (auto& v : fns[i].vcalls) if (v.slot == sl && v.field != -1 && v.give[j] < 4) add(i, v.give[j]);
        };
        std::vector<std::vector<int>> from(fns.size());
        for (int i = 0; i < (int)fns.size(); ++i) for (auto& c : fns[i].calls) { auto t = fnAt.find(c.to); if (t != fnAt.end()) { auto& v = from[t->second]; if (v.empty() || v.back() != i) v.push_back(i); } }
        for (auto& want : calls) { int hit = -1; for (int i = 0; i < (int)fns.size(); ++i) { auto& f = fns[i]; if (from[i].empty()) continue; size_t h = 0; for (int w : want) for (auto& v : f.vcalls) if (v.field != -1 && v.slot == w) { ++h; break; } if (h == want.size() && (hit < 0 || f.end - f.rva > fns[hit].end - fns[hit].rva)) hit = i; } if (hit >= 0) add(hit, 0); }
        for (auto& h : holders) {
            bool any = false; for (auto& v : fns[h.fn].via) any |= v.arg == h.arg && v.field == h.field;
            for (auto& c : fns[h.fn].calls) for (int j = 0; j < 4; ++j) if (c.give[j] == h.arg && c.field[j] == h.field) { auto t = fnAt.find(c.to); if (t != fnAt.end()) add(t->second, j); }
            if (any) out.push_back(h);
        }
        for (size_t k = 0; k < in.size() && in.size() < 2000; ++k) {
            const int f = in[k].fn, p = in[k].arg;
            for (auto& c : fns[f].calls) for (int j = 0; j < 4; ++j) if (c.give[j] == p && c.field[j] < 0) { auto t = fnAt.find(c.to); if (t != fnAt.end()) add(t->second, j); }
            for (int q : from[f]) for (auto& c : fns[q].calls) if (c.to == fns[f].rva && c.give[p] < 4 && c.field[p] < 0) add(q, c.give[p]);
            // handed to, or received by, a function every block has its own version of
            for (auto& v : fns[f].vcalls) if (v.field != -1 && v.slot >= 88) for (int j = 1; j < 4; ++j) if (v.give[j] == p) slot(v.slot, j);
            if (p && fns[f].slot >= 88 && base >= 0 && fns[f].cls >= 0 && isA(fns[f].cls, base)) slot(fns[f].slot, p);
        }
        if (in.empty()) return in;
        Class c; c.name = name; const int id = (int)cls.size(); clsBy.emplace(name, id);
        for (auto& x : in) if (!x.arg) { fns[x.fn].cls = id; fns[x.fn].kind = FN_METHOD; } else c.guests.push_back(x);
        c.guests.insert(c.guests.end(), out.begin(), out.end());
        cls.push_back(std::move(c));
        return in;
    }

    void finish() {
        // parameters that are only handed on to another function
        for (int round = 0; round < 4; ++round) for (auto& f : fns) for (auto& c : f.calls) {
            auto t = fnAt.find(c.to); if (t == fnAt.end() || !c.pass) continue;
            const Fn& g = fns[t->second];
            for (int k = 0; k < 4 && k < g.args; ++k) { bool fl = g.arg[k] == T_F32 || g.arg[k] == T_F64; if (g.arg[k] && (c.pass >> (fl ? k + 4 : k) & 1)) uses(f, k, g.arg[k]); }
        }
        for (auto& f : fns) {
            for (auto& a : f.acc) if (a.arg < 10) uses(f, a.arg, T_PTR);
            if (f.cls >= 0) uses(f, 0, T_PTR);
            auto u = usedAs.find(f.rva);
            if (u != usedAs.end()) { int best = 0; for (int k = 1; k < 11; ++k) if (u->second[k] > u->second[best]) best = k; if (best) { bool fl = best == T_F32 || best == T_F64, had = f.ret == T_F32 || f.ret == T_F64; if (!f.ret || fl == had || u->second[best] > 2) f.ret = best == T_I64 && f.ret == T_PTR ? T_PTR : best; f.retSure = 1; } }
        }
        for (int i = 0; i < (int)fns.size(); ++i) { Fn& f = fns[i]; if (f.cls >= 0) cls[f.cls].fns.push_back(i); for (auto& c : f.calls) { auto t = fnAt.find(c.to); if (t != fnAt.end()) fns[t->second].callers.push_back(i); } }
        for (auto& f : fns) { std::sort(f.callers.begin(), f.callers.end()); f.callers.erase(std::unique(f.callers.begin(), f.callers.end()), f.callers.end()); std::sort(f.acc.begin(), f.acc.end(), [](auto& a, auto& b) { return a.arg != b.arg ? a.arg < b.arg : a.off < b.off; }); }
        for (auto& c : cls) std::sort(c.fns.begin(), c.fns.end(), [&](int a, int b) { auto &x = fns[a], &y = fns[b]; if ((x.slot >= 0) != (y.slot >= 0)) return x.slot >= 0; return x.slot != y.slot ? x.slot < y.slot : x.rva < y.rva; });
        std::map<std::pair<int, int>, std::array<int, 11>> rv;
        for (int c = 0; c < (int)cls.size(); ++c) for (int k = 0; k < (int)cls[c].slots.size(); ++k) {
            const Fn& f = fns[fnAt[cls[c].slots[k]]]; std::pair<int, int> key{slotOrigin(c, k), k}; auto& m = family[key];
            m.args = std::max(m.args, f.args); for (int i = 0; i < 10; ++i) m.arg[i] = std::max(m.arg[i], f.arg[i]);
            rv[key][f.ret] += f.retSure ? 3 : 1; m.retSure |= f.retSure;
        }
        for (auto& r : rv) { int best = 0; for (int k = 1; k < 11; ++k) if (r.second[k] > r.second[best]) best = k; family[r.first].ret = best; }
        progress = 1;
    }
};
}  // namespace cm
