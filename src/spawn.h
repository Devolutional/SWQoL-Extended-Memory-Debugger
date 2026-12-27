// Putting a vehicle file into the running world, the way an addon's server.spawnVehicle does, and taking a vehicle out of it.
#pragma once
#include "npc.h"

struct SpawnTool {
    enum { SPAWN = 15, DESPAWN_GROUP = 24 };       // places in the table of addon functions
    DWORD pid = 0; u64 self = 0, owner = 0, room = 0; HANDLE h = nullptr;

    void close() { if (h) CloseHandle(h); h = nullptr; pid = 0; self = owner = room = 0; }
    // The object addons talk to, and what an addon hands over with every spawn.
    std::string find(const Proc& P, const World& w, u64 table) {
        if (pid == P.pid && self && P.ptr(self) == table) return {};
        close(); if (!table) return "This version of the game is not known, so this can't be done.";
        std::vector<u64> want{table}; auto all = P.scan(want, 0, nullptr, nullptr);
        std::vector<u64> own; for (auto& q : all) if (P.ptr(q.addr + 0x10) == w.scene) own.push_back(q.addr);
        if (own.empty()) return "No addon is running in this world. The game spawns files through an addon, so one has to be on, for example one of the default missions.";
        for (auto& q : P.scan(own, 0, nullptr, nullptr)) if (P.ptr(q.addr - 8) == w.data && Proc::isPtr(P.ptr(q.addr + 8))) { self = q.vtable; owner = P.ptr(q.addr + 8); break; }
        if (!self) return "The game's spawn function was not found.";
        h = OpenProcess(PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION, FALSE, P.pid);
        if (h) room = (u64)VirtualAllocEx(h, nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!room) { close(); return "The game did not allow it. Start this program as administrator."; }
        pid = P.pid; return {};
    }
    // name: of a file in data\vehicles, without .xml. m: 4x4, position in 12..14.
    std::string spawn(Hand& H, const Proc& P, const World& w, u64 table, u64 character, const std::string& name, const double m[16], const std::string& what) {
        std::string e = find(P, w, table); if (!e.empty()) return e;
        if (!character) return "No loaded character: the game does this in the moment it moves one. Load into the world first.";
        const std::string path = "data/vehicles/" + name + ".xml"; std::vector<u8> b(0x400); if (path.size() > 0x200) return "The name is too long.";
        const u64 text = room + 0x100; const u32 n = (u32)path.size(), cap = n + 1;
        memcpy(&b[0], m, 128); memcpy(&b[0x80], &text, 8); memcpy(&b[0x88], &n, 4); memcpy(&b[0x8C], &cap, 4); memcpy(&b[0x100], path.data(), n);   // 0xA0: the list of what got spawned, filled in by the game
        SIZE_T k; if (!WriteProcessMemory(h, (void*)room, b.data(), b.size(), &k)) return "Could not write to the game.";
        Hand::Ask a; a.fn = P.ptr(table + SPAWN * 8); a.reg[0] = self; a.reg[1] = owner; a.reg[2] = w.data + NpcTools::PEERS; a.reg[3] = room + 0x80;
        a.stack[0] = room; a.stack[1] = 4; a.stack[2] = 0xFFFF; a.stack[3] = room + 0xA0;
        return H.call(P, character, a, what);
    }
    // Every vehicle of a group, as an addon's server.despawnVehicleGroup(id, true). It waits until the game is done with the call before.
    int leaving = -1; u64 fnTable = 0;
    void remove(int group, u64 table) { leaving = group; fnTable = table; }
    std::string tick(Hand& H, const Proc& P, u64 character) {
        if (leaving < 0 || H.busy()) return {}; const int g = leaving; leaving = -1; if (pid != P.pid || !self || !character) return "The old vehicle could not be taken out.";
        Hand::Ask a; a.fn = P.ptr(fnTable + DESPAWN_GROUP * 8); a.reg[0] = self; a.reg[1] = (u32)g; a.reg[2] = 1; return H.call(P, character, a, "Put it in the old one's place");
    }
};
