// Changes values the game works out again every tick, by stepping in at the right moment inside the game.
//
// Microcontroller inputs: every input fetches its value once per tick through its own function table. An input that is
// held gets a private copy of that table, whose fetch puts the wanted value on top right after the game's own fetch.
// The wiring is never touched, so nothing of this ends up in a save.
//
// Inputs and outputs of blocks work the same way: an output hands its value to every input wired to it, through one
// function per input. A held input gets the wanted value right after that, a held output right before it hands it on.
//
// NPCs: moving one, its health and its items go through functions of the game that also update physics and other players.
// They are run once by the game itself, right after it stepped that NPC.
#pragma once
#include "mem.h"
#include <map>

// Both are entered with r11 = HandRec. rcx is the object.
extern "C" const unsigned char SwHandBegin[], SwHandPinB[], SwHandOut[], SwHandCall[], SwHandEnd[];
asm(R"(
    .text
    .balign 16
    .globl SwHandBegin
    .globl SwHandPinB
    .globl SwHandOut
    .globl SwHandCall
    .globl SwHandEnd
SwHandBegin:
    mov (%r11), %rax
    jmp 1f
SwHandPinB:
    mov 8(%r11), %rax
1:  push %rbx
    push %rsi
    sub $0x28, %rsp
    mov %r11, %rbx
    mov %rcx, %rsi
    add 0x28(%r11), %rsi
    call *%rax
    mov 16(%rbx), %ecx
    xor %edx, %edx
2:  mov 0x30(%rbx,%rdx,4), %r8d
    test %r8d, %r8d
    jz 3f
    mov (%rsi,%rdx,4), %eax
    not %r8d
    and %r8d, %eax
    or 0xB8(%rbx,%rdx,4), %eax
    mov %eax, (%rsi,%rdx,4)
3:  inc %edx
    cmp %ecx, %edx
    jb 2b
    add $0x28, %rsp
    pop %rsi
    pop %rbx
    ret
SwHandOut:
    push %rcx
    push %rdx
    push %r8
    add 0x28(%r11), %rcx
    xor %edx, %edx
4:  mov 0x30(%r11,%rdx,4), %r8d
    test %r8d, %r8d
    jz 5f
    mov (%rcx,%rdx,4), %eax
    not %r8d
    and %r8d, %eax
    or 0xB8(%r11,%rdx,4), %eax
    mov %eax, (%rcx,%rdx,4)
5:  inc %edx
    cmp 16(%r11), %edx
    jb 4b
    pop %r8
    pop %rdx
    pop %rcx
    jmp *(%r11)
SwHandCall:
    cmpl $1, 0x30(%r11)
    jne 9f
    mov 0x38(%r11), %rax
    cmp %rax, (%rsp)
    jne 9f
    mov $1, %eax
    mov $2, %r10d
    lock cmpxchg %r10d, 0x30(%r11)
    jne 9f
    push %rbx
    push %rcx
    push %rdx
    sub $0x40, %rsp
    mov %r11, %rbx
    mov 0x70(%rbx), %rax
    mov %rax, 0x20(%rsp)
    mov 0x78(%rbx), %rax
    mov %rax, 0x28(%rsp)
    mov 0x80(%rbx), %rax
    mov %rax, 0x30(%rsp)
    mov 0x88(%rbx), %rax
    mov %rax, 0x38(%rsp)
    mov 0x48(%rbx), %rcx
    mov 0x50(%rbx), %rdx
    mov 0x58(%rbx), %r8
    mov 0x60(%rbx), %r9
    movsd 0x68(%rbx), %xmm3
    call *0x40(%rbx)
    mov %rax, 0x90(%rbx)
    movl $3, 0x30(%rbx)
    mov %rbx, %r11
    add $0x40, %rsp
    pop %rdx
    pop %rcx
    pop %rbx
9:  jmp *(%r11)
SwHandEnd:
    .balign 16
)");

struct HandRec {
    u64 orig[2];            // the functions the table had in these places
    u32 count, inUse;       // values an input has: 1, or 33 for composite (on/off channels, then numbers)
    u64 table, object, valueAt;   // the object's own function table, the object, and where its value is
    union {
        struct { u32 mask[33], pad, val[33], pad2; } pin;                                              // 0x30, 0xB8
        struct { u32 state, pad; u64 from, fn, reg[4], xmm3, stack[4], result, pad2; u8 data[0x70]; } call; // 0x30: 1 asked for, 2 running, 3 done
    };
    u8 thunk[2][32];        // 0x140
    u64 pad3, locator;
    u64 slots[46];          // 0x190
    u8 rest[0x400 - 0x190 - 46 * 8];
};
static_assert(sizeof(HandRec) == 0x400 && offsetof(HandRec, pin.val) == 0xB8 && offsetof(HandRec, call.stack) == 0x70 && offsetof(HandRec, call.result) == 0x90 && offsetof(HandRec, thunk) == 0x140 && offsetof(HandRec, slots) == 0x190, "layout is shared with the code above");
struct HandHead { char magic[8]; u32 recs, size; };

class Hand {
public:
    enum { RECS = 1000, REC_AT = 0x400, SIZE = REC_AT + RECS * sizeof(HandRec), PIN_VALUE = 0x38, PIN_FETCH_A = 11, PIN_FETCH_B = 12, PIN_SLOTS = 16, PORT_VALUE = 0x18, PORT_SET_BOOL = 10, PORT_SET_NUMBER = 11, PORT_SET_COMPOSITE = 12, PORT_GIVE = 5, PORT_SLOTS = 27, NPC_SLOTS = 46, NPC_HOOK = 38 };
    enum How { ELEMENT, BLOCK_IN, BLOCK_OUT };   // an input of a microcontroller element, or an input or output of a block
    struct Pin { int rec = 0; u32 mask[33] = {}, val[33] = {}; int count = 1; u64 table = 0; How how = ELEMENT; u32 first[33] = {}; u32 at() const { return how == ELEMENT ? PIN_VALUE : PORT_VALUE; } };

    std::map<u64, Pin> pins;   // input object -> what it is held at

    // Holds the parts of an input's value given by the mask. An empty mask lets go of it.
    std::string hold(const Proc& P, u64 pin, int count, const u32* mask, const u32* val, How how = ELEMENT, bool isBool = false) {
        bool any = false; for (int i = 0; i < count; ++i) any |= mask[i] != 0;
        if (!any) { drop(P, pin); return ""; }
        std::string e = open(P); if (!e.empty()) return e;
        auto it = pins.find(pin);
        if (it == pins.end()) {
            u64 table = P.ptr(pin);
            if (!P.classOf(table)) return "This input is gone.";
            HandRec r{}; Pin p; p.how = how;
            if (how == ELEMENT) e = build(P, r, pin, table, PIN_SLOTS, PIN_FETCH_A, SwHandBegin, PIN_FETCH_B, SwHandPinB);
            else e = build(P, r, pin, table, PORT_SLOTS, how == BLOCK_OUT ? PORT_GIVE : count > 1 ? PORT_SET_COMPOSITE : isBool ? PORT_SET_BOOL : PORT_SET_NUMBER, how == BLOCK_OUT ? SwHandOut : SwHandBegin, -1, nullptr);
            if (!e.empty()) return e;
            r.count = count; r.valueAt = p.at(); P.read(pin + p.at(), p.first, count * 4);
            for (int i = 0; i < count; ++i) { r.pin.mask[i] = mask[i]; r.pin.val[i] = val[i] & mask[i]; }
            int n = take(); if (n < 0) return "Too many held values.";
            if (!install(P, r, n)) return "Could not change the game.";
            p.rec = n; p.table = table; p.count = count; it = pins.emplace(pin, p).first;
        }
        Pin& p = it->second; const u64 at = rec(p.rec);
        for (int i = 0; i < count; ++i) {
            u32 v = val[i] & mask[i];
            if (p.mask[i] & ~mask[i]) put(at + offsetof(HandRec, pin.mask) + i * 4, &mask[i], 4);   // never a moment with a mask and somebody else's value
            put(at + offsetof(HandRec, pin.val) + i * 4, &v, 4); put(at + offsetof(HandRec, pin.mask) + i * 4, &mask[i], 4);
            p.mask[i] = mask[i]; p.val[i] = v;
            // An input without a wire is never fetched, so its value is written here.
            if (mask[i]) { u32 now = P.rd<u32>(pin + p.at() + i * 4); now = (now & ~mask[i]) | v; put(pin + p.at() + i * 4, &now, 4); }
        }
        return "";
    }
    void drop(const Proc& P, u64 pin) {
        auto it = pins.find(pin); if (it == pins.end()) return;
        Pin p = it->second; pins.erase(it);
        if (h && P.ptr(pin) == slotsOf(p.rec)) {
            put(pin, &p.table, 8);
            // Without a wire nothing sets it again, so it goes back to what it was.
            if (p.how != ELEMENT) { for (int i = 0; i < p.count; ++i) if (p.mask[i]) { u32 now = P.rd<u32>(pin + p.at() + i * 4); now = (now & ~p.mask[i]) | (p.first[i] & p.mask[i]); put(pin + p.at() + i * 4, &now, 4); } }
            else if (P.rd<u8>(pin + 0x20) || !(P.ptr(pin + 0x30) || P.ptr(pin + 0x28))) { u32 z[33] = {}; put(pin + PIN_VALUE, z, p.count * 4); }  // no wire: back to nothing
        }
        VtAlias::remove(slotsOf(p.rec)); give(p.rec);
    }
    void dropAll(const Proc& P) { while (!pins.empty()) drop(P, pins.begin()->first); }
    // Forgets inputs whose vehicle is gone. Returns how many.
    int tidy(const Proc& P) {
        int n = 0;
        for (auto it = pins.begin(); it != pins.end();) if (P.ptr(it->first) != slotsOf(it->second.rec)) { VtAlias::remove(slotsOf(it->second.rec)); give(it->second.rec); it = pins.erase(it); ++n; } else ++it;
        return n;
    }

    // Has the game call one of its own functions, on its own thread, right after it stepped this character.
    struct Ask { u64 fn = 0, reg[4] = {}, stack[4] = {}; double xmm3 = 0; std::vector<u8> data; std::vector<std::pair<int, u32>> links; };  // links: argument (0-3) = address of data + offset
    std::string call(const Proc& P, u64 character, const Ask& a, const std::string& what) {
        if (busy()) return "The last change is still waiting for the game.";
        std::string e = open(P); if (!e.empty()) return e;
        if (!from) return "This version of the game is not known, so this can't be done.";
        u64 table = P.ptr(character);
        if (!P.classOf(table)) return "This NPC is gone.";
        HandRec r{}; e = build(P, r, character, table, NPC_SLOTS, NPC_HOOK, SwHandCall, -1, nullptr); if (!e.empty()) return e;
        r.call.from = from; r.call.fn = a.fn; memcpy(r.call.reg, a.reg, 32); memcpy(r.call.stack, a.stack, 32); memcpy(&r.call.xmm3, &a.xmm3, 8);
        if (a.data.size() > sizeof r.call.data) return "Too much data."; memcpy(r.call.data, a.data.data(), a.data.size());
        int n = take(); if (n < 0) return "Too many held values.";
        for (auto& l : a.links) r.call.reg[l.first] = rec(n) + offsetof(HandRec, call.data) + l.second;
        r.call.state = 1;
        if (!install(P, r, n)) return "Could not change the game.";
        ask = {n, character, table, tick(), what};
        return "";
    }
    u64 result = 0; bool worked = false;   // of the last call
    bool write(u64 a, const void* v, size_t n) const { return put(a, v, n); }
    bool busy() const { return ask.rec >= 0; }
    // Once per frame. Says what became of the last call, or nothing.
    std::string poll(const Proc& P) {
        if (!busy()) return "";
        u32 st = P.rd<u32>(rec(ask.rec) + offsetof(HandRec, call.state));
        bool gone = P.ptr(ask.object) != slotsOf(ask.rec);
        if (st != 3 && !gone && tick() - ask.at < 3) return "";
        if (!gone) put(ask.object, &ask.table, 8);
        worked = st == 3; result = worked ? P.ptr(rec(ask.rec) + offsetof(HandRec, call.result)) : 0;
        std::string r = st == 3 ? ask.what : gone ? "Not done: the NPC is gone" : "Not done: the game is paused, or this NPC is not being updated";
        VtAlias::remove(slotsOf(ask.rec)); give(ask.rec); ask.rec = -1;
        return r;
    }

    void close(const Proc* P) {
        if (P && P->pid == pid && P->alive()) { dropAll(*P); if (busy()) { if (P->ptr(ask.object) == slotsOf(ask.rec)) put(ask.object, &ask.table, 8); } }
        for (auto& p : pins) VtAlias::remove(slotsOf(p.second.rec));
        pins.clear(); ask.rec = -1;
        if (h) CloseHandle(h);
        h = nullptr; block = 0; pid = 0; from = 0; used.clear();   // the small block stays in the game: a thread could still be inside it
    }

    // Objects that a debugger that was killed left with a private table.
    static int recover(const Proc& P) {
        int back = 0; HANDLE w = nullptr; MEMORY_BASIC_INFORMATION mi;
        for (u64 a = 0x10000; VirtualQueryEx(P.h, (void*)a, &mi, sizeof mi); a = (u64)mi.BaseAddress + mi.RegionSize) {
            if (mi.State != MEM_COMMIT || mi.Type != MEM_PRIVATE || mi.Protect != PAGE_EXECUTE_READWRITE || mi.RegionSize < SIZE) { if ((u64)mi.BaseAddress + mi.RegionSize <= a) break; continue; }
            HandHead hd{}; if (!P.read((u64)mi.BaseAddress, &hd, sizeof hd) || memcmp(hd.magic, "SWHAND01", 8) || hd.size != sizeof(HandRec) || hd.recs > 100000) continue;
            std::vector<HandRec> r(hd.recs); if (!P.read((u64)mi.BaseAddress + REC_AT, r.data(), r.size() * sizeof(HandRec))) continue;
            for (size_t i = 0; i < r.size(); ++i) if (r[i].object && P.ptr(r[i].object) == (u64)mi.BaseAddress + REC_AT + i * sizeof(HandRec) + offsetof(HandRec, slots)) {
                if (!w) w = OpenProcess(PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION, FALSE, P.pid);
                SIZE_T n; if (w && WriteProcessMemory(w, (void*)r[i].object, &r[i].table, 8, &n)) ++back;
            }
        }
        if (w) CloseHandle(w);
        return back;
    }
    ~Hand() { if (h) CloseHandle(h); }

private:
    HANDLE h = nullptr; u64 block = 0, from = 0; DWORD pid = 0;
    std::vector<double> used;   // per record: 0 free, -1 taken, else when it was given back
    struct { int rec = -1; u64 object = 0, table = 0; double at = 0; std::string what; } ask;

    static double tick() { return GetTickCount64() / 1000.0; }
    u64 rec(int i) const { return block + REC_AT + i * (u64)sizeof(HandRec); }
    u64 slotsOf(int i) const { return rec(i) + offsetof(HandRec, slots); }
    bool put(u64 a, const void* v, size_t n) const { SIZE_T d = 0; return WriteProcessMemory(h, (void*)a, v, n, &d) && d == n; }
    int take() { for (int i = 0; i < RECS; ++i) if (used[i] == 0 || (used[i] > 0 && tick() - used[i] > 2)) { used[i] = -1; return i; } return -1; }
    void give(int i) { if (i >= 0 && i < (int)used.size()) used[i] = tick(); }

    std::string open(const Proc& P) {
        if (h && pid == P.pid) return "";
        close(nullptr);
        h = OpenProcess(PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION | PROCESS_QUERY_INFORMATION, FALSE, P.pid);
        if (!h) return "The game did not allow it. Start the debugger as administrator.";
        block = (u64)VirtualAllocEx(h, nullptr, SIZE, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (!block) { close(nullptr); return "The game has no memory left for this."; }
        std::vector<u8> b(REC_AT); HandHead hd{}; memcpy(hd.magic, "SWHAND01", 8); hd.recs = RECS; hd.size = sizeof(HandRec); memcpy(&b[0], &hd, sizeof hd);
        static_assert(sizeof(HandHead) <= 0x40, "");
        if (SwHandEnd - SwHandBegin > REC_AT - 0x40) { close(nullptr); return "Internal error."; }
        memcpy(&b[0x40], SwHandBegin, SwHandEnd - SwHandBegin);
        if (!put(block, b.data(), b.size())) { close(nullptr); return "Could not write to the game."; }
        FlushInstructionCache(h, (void*)block, b.size());
        pid = P.pid; used.assign(RECS, 0); findCaller(P);
        return "";
    }
    // Where the game asks a character for its position, right after stepping it.
    void findCaller(const Proc& P) {
        static const u8 want[] = {0x4C, 0x8B, 0x26, 0x48, 0x8D, 0x55, 0xA7, 0x49, 0x8B, 0xCC, 0x49, 0x8B, 0x04, 0x24, 0xFF, 0x90, 0x30, 0x01, 0x00, 0x00, 0x44, 0x8B, 0x7B, 0x10, 0x41, 0x8B, 0xFD, 0x0F, 0x10, 0x00, 0xF2, 0x0F, 0x10, 0x48, 0x10};
        from = 0; int hits = 0; std::vector<u8> m(P.imgSize); P.readLoose(P.base, m.data(), m.size());
        for (size_t i = 0; i + sizeof want < m.size();) { auto* q = (const u8*)memchr(&m[i], want[0], m.size() - sizeof want - i); if (!q) break; if (!memcmp(q, want, sizeof want)) { from = P.base + (q - &m[0]) + 20; ++hits; } i = q - &m[0] + 1; }
        if (hits != 1) from = 0;
    }
    std::string build(const Proc& P, HandRec& r, u64 object, u64 table, int n, int a, const u8* codeA, int b, const u8* codeB) {
        if (!P.read(table, r.slots, n * 8) || !P.read(table - 8, &r.locator, 8)) return "This is gone.";
        // While calls are being recorded the table points at the recorder (trace.h), which goes away later. Its originals are what counts.
        for (int i = 0; i < n; ++i) { u64 q = r.slots[i]; if (q >= P.base && q < P.base + P.imgSize) continue; u8 t[32]; u64 d; if (P.read(q, t, 32) && t[0] == 0x49 && t[1] == 0xBB && t[10] == 0x49 && t[11] == 0xBA && t[20] == 0x41 && t[21] == 0xFF) { memcpy(&d, t + 2, 8); u64 o = P.ptr(d); if (o >= 0x10000) r.slots[i] = o; } }
        r.table = table; r.object = object; r.inUse = 1;
        r.orig[0] = r.slots[a]; if (b >= 0) r.orig[1] = r.slots[b];
        if (r.orig[0] < 0x10000 || (b >= 0 && r.orig[1] < 0x10000)) return "This is not what it should be.";
        hookA = a; hookB = b; entry[0] = block + 0x40 + (codeA - SwHandBegin); entry[1] = b >= 0 ? block + 0x40 + (codeB - SwHandBegin) : 0;
        return "";
    }
    int hookA = 0, hookB = -1; u64 entry[2] = {};
    bool install(const Proc& P, HandRec& r, int n) {
        u64 at = rec(n);
        for (int k = 0; k < 2; ++k) {
            u8* t = r.thunk[k]; memset(t, 0xCC, 32); if (!entry[k]) continue;
            t[0] = 0x49; t[1] = 0xBB; memcpy(t + 2, &at, 8);            // mov r11, record
            t[10] = 0x49; t[11] = 0xBA; memcpy(t + 12, &entry[k], 8);   // mov r10, code
            t[20] = 0x41; t[21] = 0xFF; t[22] = 0xE2;                   // jmp r10
        }
        r.slots[hookA] = at + offsetof(HandRec, thunk); if (hookB >= 0) r.slots[hookB] = at + offsetof(HandRec, thunk) + 32;
        if (!put(at, &r, sizeof r)) { give(n); return false; }
        FlushInstructionCache(h, (void*)at, sizeof r);
        u64 t = slotsOf(n); VtAlias::add(t, r.table);
        if (!put(r.object, &t, 8)) { VtAlias::remove(t); give(n); return false; }   // one aligned write: the game sees the old table or the new one
        return true;
    }
};
