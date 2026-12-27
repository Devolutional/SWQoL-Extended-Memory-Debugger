// Changes as a guest on somebody else's server. A guest only has a copy of the world, so a change has to be sent to the
// server. This uses the game's own requests, the ones its menus send: c_client_to_server_request_...
// The server checks rights for only some of them, so what may be sent is decided by MemBlocked (memui.h).
#pragma once
#include <deque>
#include "hand.h"
#include "world.h"

class Post {
public:
    enum { QUEUE = 0x5C0, BODY = 0x10 };   // the list of waiting requests, from the application data; where the content of a request starts
    // The settings in the order the game sends them, from its own sender (v1.15.33).
    static const u8* settingOrder(int* n) { static const u8 o[] = {0x32, 0x4A, 0x4C, 0x4B, 0x4D, 0x4E, 0x4F, 0x53, 0x08, 0x33, 0x34, 0x35, 0x36, 0x37, 0x58, 0x59, 0x5A, 0x48, 0x49, 0x5B, 0x38, 0x39, 0x51, 0x50, 0x3D, 0x3E, 0x3A, 0x3B, 0x3C, 0x3F, 0x40, 0x41, 0x0A}; *n = sizeof o; return o; }
    static bool sendsSetting(u32 off) { int n; const u8* o = settingOrder(&n); for (int i = 0; i < n; ++i) if (o[i] == off) return true; return false; }

    template <class T> void one(const char* cls, u32 type, u32 size, T v, const std::string& what) { send(cls, type, size, &v, sizeof v, what); }
    // size: the whole request as the game allocates it. A waiting request with the same key is replaced, so dragging a slider sends the last value.
    void send(const char* cls, u32 type, u32 size, const void* body, size_t n, const std::string& what, u32 key = 0) {
        Item i; i.cls = cls; i.type = type; i.what = what; i.key = key; i.bytes.assign(size, 0); memcpy(&i.bytes[BODY], body, std::min(n, size_t(size - BODY)));
        for (size_t k = stage ? 1 : 0; k < todo.size(); ++k) if (todo[k].type == type && todo[k].key == key) { todo[k] = i; return; }
        if (todo.size() < 64) todo.push_back(i);
    }
    void clear() { todo.clear(); stage = 0; }
    bool waiting() const { return !todo.empty(); }

    // Once per frame. character: one the game is stepping, normally your own. Returns what to tell the user.
    std::string tick(Hand& H, const Proc& P, const World& w, u64 character) {
        if (todo.empty() || H.busy()) return "";
        if (!find(P)) { clear(); return "This version of the game is not known, so nothing can be sent."; }
        const Item& i = todo[0]; auto v = tables.find(i.cls);
        if (v == tables.end() || !Proc::isPtr(w.data)) { clear(); return "This version of the game is not known, so nothing can be sent."; }
        if (!character) { clear(); return "Not sent: you have no character in the world right now."; }
        std::string e; Hand::Ask a;
        if (!stage) { a.fn = make; a.reg[0] = i.bytes.size(); e = H.call(P, character, a, ""); if (e.empty()) stage = 1; }   // the game frees it later, so the game has to allocate it
        else {
            const u64 at = H.result; if (!H.worked || !Proc::isPtr(at)) { clear(); return "Not sent: the game did not answer."; }
            if (stage == 2) { const std::string t = i.what; todo.pop_front(); stage = 0; return t; }
            std::vector<u8> b = i.bytes; memcpy(&b[0], &v->second, 8); memcpy(&b[8], &i.type, 4);
            if (!H.write(at, b.data(), b.size())) e = "Not sent: the game could not be written to.";
            else { a.fn = queue; a.reg[0] = w.data + QUEUE; a.reg[1] = at; e = H.call(P, character, a, ""); if (e.empty()) stage = 2; }
        }
        if (!e.empty()) clear();
        return e;
    }

private:
    struct Item { std::string cls; u32 type = 0, key = 0; std::vector<u8> bytes; std::string what; };
    std::deque<Item> todo; int stage = 0; DWORD pid = 0; u64 make = 0, queue = 0; std::map<std::string, u64> tables;

    // The game's functions that send a character's health and an item. Both allocate a request, fill it and end with a jump to the
    // function that puts it into the list. Copies of them inside bigger functions don't end like that.
    bool find(const Proc& P) {
        if (pid == P.pid) return make && queue;
        pid = P.pid; make = queue = 0; tables.clear();
        for (auto& v : P.vt) if (!v.second.cls.compare(0, 27, "c_client_to_server_request_")) tables[v.second.cls.substr(27)] = v.first;
        std::vector<u8> m(P.imgSize); P.readLoose(P.base, m.data(), m.size());
        u64 a[2], b[2]; if (!sender(P, m, "sync_character_health", 0x39, a[0], b[0]) || !sender(P, m, "sync_item_slot", 0x4C, a[1], b[1]) || a[0] != a[1] || b[0] != b[1]) return false;
        make = a[0]; queue = b[0]; return true;
    }
    bool sender(const Proc& P, const std::vector<u8>& m, const char* cls, u8 type, u64& alloc, u64& push) const {
        const u8 want[] = {0x48, 0xC7, 0x40, 0x08, type, 0x00, 0x00, 0x00};   // mov qword [rax+8], type
        auto h = tables.find(cls); if (h == tables.end()) return false; int hits = 0;
        auto rel = [&](size_t at) { int d; memcpy(&d, &m[at + 1], 4); return P.base + at + 5 + d; };
        auto code = [&](u64 a) { return a >= P.base + 0x1000 && a < P.base + P.imgSize; };
        for (size_t i = 0x100; i + 0x100 < m.size();) {
            auto* q = (const u8*)memchr(&m[i], want[0], m.size() - 0x100 - i); if (!q) break; const size_t at = q - &m[0]; i = at + 1; if (memcmp(q, want, sizeof want)) continue;
            bool ours = false; for (size_t k = at; k < at + 0x20 && !ours; ++k) if (m[k] == 0x48 && m[k + 1] == 0x8D && (m[k + 2] & 0xC7) == 5) { int d; memcpy(&d, &m[k + 3], 4); ours = P.base + k + 7 + d == h->second; }
            size_t n = at - 1; while (n > at - 0x20 && m[n] != 0xE8) --n;
            size_t j = at + 0x20; while (j < at + 0xA0 && !(m[j] == 0xE9 && m[j - 1] >= 0x5B && m[j - 1] <= 0x5F && m[j + 5] == 0xCC)) ++j;
            if (!ours || m[n] != 0xE8 || j == at + 0xA0 || !code(rel(n)) || !code(rel(j))) continue;
            alloc = rel(n); push = rel(j); ++hits;
        }
        return hits == 1;
    }
};
