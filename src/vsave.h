// Turns a vehicle that is in the world back into a vehicle file. The game has a function that writes a vehicle as XML, the one it saves
// worlds with; it is called for the vehicle, and the text is read out of the game.
#pragma once
#include "hand.h"
#include "xmldoc.h"

struct VehicleSaver {
    enum { WHOLE = 23, COPY_AT = 0x800 };   // so many bytes at the start of the function are whole instructions that work anywhere
    std::vector<u8> start0; bool changed = false;
    DWORD pid = 0; u64 writer = 0, room = 0; HANDLE h = nullptr; bool waiting = false; double since = 0;
    std::string text, error; int id = -1; std::string name;   // the result: the XML, or what went wrong

    void close() { if (h) CloseHandle(h); h = nullptr; pid = 0; writer = room = 0; waiting = false; }
    bool find(const Proc& P) {
        if (pid == P.pid) return writer != 0;
        close(); pid = P.pid; const std::vector<u8> m = P.image(); int hits = 0;
        static const u8 k[] = {0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7C,0x24,0x20,0x55,0x48,0x8B,0xEC,0x48,0x83,0xEC,0x70,0x49,0x8B,0xF9,0x48,0x8B,0xD9,0x4C,0x89,0x45,0xC0,0x48,0x89,0x55,0xC8,0xC7,0x45,0xD0,0x01,0,0,0};
        for (size_t i = 0x1000; i + 0x100 < m.size();) {
            auto* q = (const u8*)memchr(&m[i], k[0], m.size() - 0x100 - i); if (!q) break; i = q - &m[0]; if (memcmp(q, k, sizeof k)) { ++i; continue; }
            for (size_t o = i + sizeof k; o < i + 0xA0; ++o) if (m[o] == 0x4C && m[o + 1] == 0x8D && m[o + 2] == 0x0D) { int r; memcpy(&r, &m[o + 3], 4); const size_t t = o + 7 + r; if (t + 8 <= m.size() && !memcmp(&m[t], "vehicle", 8)) { writer = P.base + i; ++hits; } break; }
            ++i;
        }
        if (hits != 1) writer = 0;
        // A mod may have put a jump over the start. Then the start is run from a copy of our own, which goes on in the game's function
        // behind that jump: the plain function, without what the mod makes of it.
        start0.clear(); changed = false; u8 now[sizeof k]; if (writer && P.read(writer, now, sizeof now) && memcmp(now, k, sizeof k)) { if (memcmp(now + WHOLE, k + WHOLE, sizeof k - WHOLE)) { writer = 0; changed = true; } else start0.assign(k, k + WHOLE); }
        return writer != 0;
    }
    std::string start(Hand& H, const Proc& P, const Vehicle& v, u64 character, double now) {
        if (waiting) return "Still writing the last one."; if (!find(P)) return changed ? "Another mod has changed the function of the game that writes vehicles, so this can't be done while it runs." : "This version of the game is not known, so this can't be done.";
        if (!v.addr || v.bodies.empty()) return "This vehicle is not loaded. Go closer to it first."; if (!character) return "No loaded character: the game does this in the moment it moves one. Load into the world first.";
        if (!h) h = OpenProcess(PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION, FALSE, P.pid);
        if (h && !room) room = (u64)VirtualAllocEx(h, nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, start0.empty() ? PAGE_READWRITE : PAGE_EXECUTE_READWRITE); if (!room) return "The game did not allow it. Start this program as administrator.";
        const u32 none = 0; SIZE_T k; if (!WriteProcessMemory(h, (void*)(room + 8), &none, 4, &k)) return "Could not write to the game.";   // it adds to what is there
        Hand::Ask a; a.fn = writer;
        if (!start0.empty()) {
            std::vector<u8> c(start0); const u64 on = writer + WHOLE; for (u8 b : {0xFF, 0x25, 0, 0, 0, 0}) c.push_back(b); c.insert(c.end(), (const u8*)&on, (const u8*)&on + 8);   // jmp [the address behind it]
            if (!WriteProcessMemory(h, (void*)(room + COPY_AT), c.data(), c.size(), &k)) return "Could not write to the game."; FlushInstructionCache(h, (void*)(room + COPY_AT), c.size()); a.fn = room + COPY_AT;
        }
        a.reg[0] = v.addr; a.reg[1] = a.reg[2] = room + 0x100; a.reg[3] = room;   // room: the game's own text, {address, length, space}. It is kept, so that the next one goes into the same place.
        const std::string e = H.call(P, character, a, "Vehicle written"); if (!e.empty()) return e; waiting = true; since = now; id = v.id; name = v.name; text.clear(); error.clear(); return {};
    }
    // True once it is there, in `text` or as `error`. Call it every frame, after Hand::poll.
    bool poll(const Hand& H, const Proc& P) {
        if (!waiting || H.busy()) return false; waiting = false;
        const u64 at = P.ptr(room); const u32 n = P.rd<u32>(room + 8); std::string s; if (P.pid == pid && at && n > 60 && n < (256u << 20)) { s.resize(n); if (!P.read(at, &s[0], n)) s.clear(); }
        text = clean(s); if (text.empty()) error = "The game did not write this vehicle."; return true;
    }
    // Without what belongs to the moment: how the bodies were turned to each other when it was written.
    static std::string clean(const std::string& s) {
        std::string head, e; auto root = s.empty() ? nullptr : XParser::parse(s, &e, &head); if (!root || root->tag != "vehicle" || !root->child("bodies")) return {};
        for (auto& b : root->child("bodies")->kids) for (size_t i = 0; i < b->kids.size();) { const std::string& t = b->kids[i]->tag; if (t == "local_transform" || t == "body_physics" || t == "outer_compartment_fires") b->kids.erase(b->kids.begin() + i); else ++i; }
        std::string o = head.empty() ? "<?xml version=\"1.0\" encoding=\"UTF-8\"?>" : head; root->write(o); return o;
    }
};
