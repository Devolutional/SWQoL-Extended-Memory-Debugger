// Changing an NPC the way addons do it. AI state, targets, destination and teams are plain values, exactly as the
// game's own setAIState, setAITarget... write them. Health, items and position go through the game's functions.
#pragma once
#include "hand.h"
#include "world.h"

struct NpcTools {
    enum { SET_DATA = 11, SET_ITEM = 12, SET_POS = 131, PEERS = 0x280, SLOTS = 11, NAME_AT = -0x30, ITEM_SIZE = 0xC8, SLOT_SIZE = 0x1C, CHAR_INTERACT = 0x288 };
    struct Item { std::string name; int kind = 0; };   // kind: 1 small, 2 large, 3 outfit
    u64 ops = 0;                                       // function table with everything addons can do
    std::vector<Item> items;                           // by equipment ID
    DWORD pid = 0; u64 mover = 0;

    void find(const Proc& P) {
        if (pid == P.pid) return;
        pid = P.pid; ops = mover = 0; items.clear();
        for (auto& v : P.vt) if (v.second.cls == "c_script_operators") ops = v.first;
        u8 b[0x140]; u64 f = ops ? P.ptr(ops + SET_ITEM * 8) : 0, table = 0;
        if (f && P.read(f, b, sizeof b)) for (int i = 0; i + 14 < (int)sizeof b; ++i) if (!memcmp(b + i, "\x48\x69\xC8\xC8\x00\x00\x00\x48\x8D\x05", 10)) { int d; memcpy(&d, b + i + 10, 4); table = f + i + 14 + d; }
        if (!table) return;
        for (int id = 0; id < 400; ++id) {
            Item it; it.kind = P.rd<int>(table + id * (u64)ITEM_SIZE);
            if (id) { char t[64] = {}; u64 p = P.ptr(table + id * (u64)ITEM_SIZE + NAME_AT); if (Proc::isPtr(p) && P.read(p, t, 63)) it.name = t; bool ok = !it.name.empty(); for (char c : it.name) ok &= c >= 32 && c < 127; if (!ok) { if (it.kind < 1 || it.kind > 3) break; it.name = "item " + std::to_string(id); } }
            else it.name = "nothing";
            if (id && (it.kind < 1 || it.kind > 3)) break;
            items.push_back(it);
        }
    }
    std::string itemName(int id) const { return id >= 0 && id < (int)items.size() ? items[id].name : "item " + std::to_string(id); }
    static bool fits(int kind, int slot) { return slot == 10 ? kind == 3 : slot == 1 ? kind == 2 : slot >= 2 && slot <= 9 && kind == 1; }
    static const char* slotName(int slot) { static const char* n[] = {"", "Large", "Small 1", "Small 2", "Small 3", "Small 4", "Small 5", "Small 6", "Small 7", "Small 8", "Outfit"}; return slot >= 0 && slot < 11 ? n[slot] : "?"; }

    static u64 character(const Proc& P, const WObj& o) { u64 h = P.ptr(o.addr + WL::O_BODIES), c = Proc::isPtr(h) ? P.ptr(h) : 0; return Proc::isPtr(c) ? c : 0; }

    std::string move(Hand& H, const Proc& P, const World& w, const WObj& o, const P3& to) const {
        Hand::Ask a = base(P, w, SET_POS); a.reg[2] = o.id;
        a.data.resize(0x38); memcpy(&a.data[0x20], &to, 24); a.links.push_back({3, 0x20});
        return go(H, P, o, a, "Moved " + o.title());
    }
    // A player's own game decides where the player is, so it gets a message, just like server.setPlayerPos sends it.
    std::string movePlayer(Hand& H, const Proc& P, const World& w, const WObj& o, const WPlayer& p, const P3& to) {
        if (!mover) {
            static const u8 want[] = {0x48, 0x8B, 0x89, 0x18, 0x02, 0x00, 0x00, 0x48, 0x83, 0xC1, 0x18, 0x45, 0x33, 0xC9, 0x4C, 0x8D, 0x44, 0x24, 0x20, 0x41, 0x0F, 0xB7, 0xD7, 0xE8};
            std::vector<u8> m(P.imgSize); P.readLoose(P.base, m.data(), m.size()); int hits = 0;
            for (size_t i = 0; i + 40 < m.size(); ++i) { auto* q = (const u8*)memchr(&m[i], want[0], m.size() - 40 - i); if (!q) break; i = q - &m[0]; if (memcmp(q, want, sizeof want)) continue; int rel; memcpy(&rel, q + sizeof want, 4); mover = P.base + i + sizeof want + 4 + rel; ++hits; }
            if (hits != 1) mover = 0;
        }
        const u64 link = P.ptr(p.addr + WL::P_LINK);
        if (!mover || !Proc::isPtr(link)) return "This version of the game is not known, so this can't be done.";
        Hand::Ask a; a.fn = mover; a.data.resize(24); memcpy(&a.data[0], &to, 24); a.reg[0] = link + 0x18; a.reg[1] = (u64)(u32)p.peer; a.links.push_back({2, 0});
        return go(H, P, o, a, "Moved " + p.name);
    }
    std::string data(Hand& H, const Proc& P, const World& w, const WObj& o, float hp, bool usable, bool ai) const {
        Hand::Ask a = base(P, w, SET_DATA); a.reg[2] = o.id; memcpy(&a.xmm3, &hp, 4); a.stack[0] = usable; a.stack[1] = ai;
        return go(H, P, o, a, "");
    }
    std::string item(Hand& H, const Proc& P, const World& w, const WObj& o, int slot, int id, bool on, int count, float charge) const {
        Hand::Ask a = base(P, w, SET_ITEM); a.reg[1] = o.id; a.reg[2] = slot; a.reg[3] = id;
        a.stack[0] = on; a.stack[1] = w.data + PEERS; a.stack[2] = (u32)count; memcpy(&a.stack[3], &charge, 4);
        return go(H, P, o, a, "");
    }

private:
    // The game's functions only look at one thing of the object they belong to: the scene.
    Hand::Ask base(const Proc& P, const World& w, int slot) const {
        Hand::Ask a; a.fn = ops ? P.ptr(ops + slot * 8) : 0;
        a.data.resize(0x20); memcpy(&a.data[0], &ops, 8); memcpy(&a.data[0x10], &w.scene, 8);
        a.links.push_back({0, 0}); a.reg[1] = w.data + PEERS;
        return a;
    }
    std::string go(Hand& H, const Proc& P, const WObj& o, const Hand::Ask& a, const std::string& what) const {
        u64 c = character(P, o);
        if (!c) return "This character is not loaded, so the game does not update it. Go closer.";
        if (!a.fn) return "This version of the game is not known, so this can't be done.";
        return H.call(P, c, a, what);
    }
};
