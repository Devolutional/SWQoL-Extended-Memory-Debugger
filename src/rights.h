// The game's own "?add_admin" and "?remove_admin": they set the right, remember it, and tell every player's game.
#pragma once
#include "hand.h"
#include "world.h"

struct Rights {
    DWORD pid = 0; u64 add = 0, remove = 0;
    bool find(const Proc& P) {
        if (pid == P.pid) return add && remove;
        pid = P.pid; add = remove = 0; int na = 0, nr = 0; std::vector<u8> m(P.imgSize); P.readLoose(P.base, m.data(), m.size());
        for (size_t i = 0x1000; i + 0x100 < m.size(); ++i) {   // both begin with "nothing to do for peer 0", then look for the peer in the list and write its admin right
            auto* q = (const u8*)memchr(&m[i], 0x45, m.size() - 0x100 - i); if (!q) break; i = q - &m[0];
            if (m[i + 1] != 0x85 || m[i + 2] != 0xC0 || m[i + 3] != 0x0F || m[i + 4] != 0x84 || m[i + 9] != 0x48 || m[i + 10] != 0x89 || m[i - 1] != 0xCC) continue;
            for (size_t k = i + 0x30; k < i + 0xA0; ++k) {
                if (memcmp(&m[k + 2], "\x9A\x01\x00\x00", 4)) continue;
                if (m[k] == 0xC6 && m[k + 6] == 1) { add = P.base + i; ++na; break; }
                if (m[k] == 0x88) { remove = P.base + i; ++nr; break; }
            }
        }
        if (na != 1 || nr != 1) add = remove = 0;
        return add && remove;
    }
    std::string set(Hand& H, const Proc& P, const World& w, u64 character, int peer, bool on, const std::string& what) {
        if (!find(P) || !Proc::isPtr(w.data)) return "This version of the game is not known, so this can't be done.";
        if (!character) return "Nobody has a character in the world yet.";
        u64 files = 0; std::vector<u64> b(0x1000); P.readLoose(w.data - 0x4000, (u8*)b.data(), b.size() * 8);   // a dedicated server saves its admins through this object
        for (size_t i = 0; i < b.size() && !files; ++i) if (auto* c = P.classOf(b[i])) if (c->cls == "mm_platform") files = w.data - 0x4000 + i * 8;
        if (!files) { if (!_stricmp(P.exe.c_str(), "server64.exe")) return "This version of the game is not known, so this can't be done."; files = w.data; }   // the game itself doesn't use it
        Hand::Ask a; a.fn = on ? add : remove; a.reg[0] = w.data + 0x280; a.reg[1] = files; a.reg[2] = (u32)peer; return H.call(P, character, a, what);
    }
};
