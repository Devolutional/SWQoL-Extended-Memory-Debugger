// Records which class functions the running game calls, on which object and from where.
// The entries of the function tables are pointed at a small counter that goes straight on to the original function.
// Nothing about the call changes, and stopping puts the entries back.
#pragma once
#include "codemap.h"
#include "mem.h"
#include <mutex>

// At a function's first instruction rax, r10, r11 and the flags are free to use. r11 points to the TraceDesc.
extern "C" const unsigned char SwTraceBegin[], SwTraceEnd[];
asm(R"(
    .text
    .balign 16
    .globl SwTraceBegin
    .globl SwTraceEnd
SwTraceBegin:
    push %rbx
    push %rsi
    push %rdi
    push %rbp
    mov 16(%r11), %rbx
    mov 8(%r11), %esi
    mov 32(%rsp), %rdi
    mov %rcx, %rax
    shr $4, %rax
    imul $0x1E3779B1, %rdi, %r10
    shr $7, %r10
    xor %r10, %rax
    imul $0x5EBCA77, %rsi, %r10
    xor %r10, %rax
    shl $6, %rax
    and 12(%r11), %eax
    mov $48, %ebp
1:  lea (%rbx,%rax), %r10
    cmp %esi, 8(%r10)
    jne 2f
    cmp %rcx, (%r10)
    jne 2f
    cmp %rdi, 16(%r10)
    je 4f
    jmp 3f
2:  cmpq $0, (%r10)
    jne 3f
    push %rax
    xor %eax, %eax
    lock cmpxchg %rcx, (%r10)
    pop %rax
    jne 1b
    mov %rdi, 16(%r10)
    mov %esi, 8(%r10)
    jmp 4f
3:  add $64, %eax
    and 12(%r11), %eax
    dec %ebp
    jnz 1b
    lock incl 24(%r11)
    jmp 5f
4:  lock incl 12(%r10)
    mov %rdx, 24(%r10)
    mov %r8, 32(%r10)
    mov %r9, 40(%r10)
    movsd %xmm1, 48(%r10)
    movsd %xmm2, 56(%r10)
5:  pop %rbp
    pop %rdi
    pop %rsi
    pop %rbx
    jmp *(%r11)
SwTraceEnd:
    .balign 16
)");

struct TraceDesc { u64 orig; u32 index, mask; u64 table; u32 lost, pad; };          // index counts from 1
struct TraceEntry { u64 self; u32 index, count; u64 from, rdx, r8, r9, x1, x2; };
struct TraceHead { char magic[8]; u32 count, descs; u64 table; };
static_assert(sizeof(TraceEntry) == 64 && sizeof(TraceDesc) == 32, "layout is shared with the code above");

struct TraceRec { u64 self, from, arg[3]; double f[2]; float fs[2]; int cls, slot; u32 count; float rate; bool hot; };

class Tracer {
public:
    enum { ENTRIES = 1 << 18, CODE_AT = 0x100 };
    struct Hook { int cls, slot; u64 at, orig; };
    struct Result {
        std::vector<TraceRec> recs;
        std::unordered_map<u64, std::vector<int>> byObject;
        u64 total = 0; double perSecond = 0; u32 lost = 0; double seconds = 0;
    };

    bool on() const { return running; }
    size_t watched() const { return hooks.size(); }
    std::shared_ptr<const Result> get() { std::lock_guard<std::mutex> g(mu); return res; }
    void forget() { if (on()) return; std::lock_guard<std::mutex> g(mu); res = nullptr; }   // the result belongs to a game that is gone

    std::string start(const Proc& P, const cm::CodeMap& m, const std::vector<int>& classes) {
        stop();
        h = OpenProcess(PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION | PROCESS_QUERY_INFORMATION | SYNCHRONIZE, FALSE, P.pid);
        if (!h) return "The game did not allow it. Start the debugger as administrator.";
        base = P.base;
        std::vector<Hook> hk;
        for (int c : classes) {
            auto& k = m.cls[c];
            if (!k.vt || k.slots.empty()) continue;
            std::vector<u64> now(k.slots.size());
            if (!P.read(base + k.vt, now.data(), now.size() * 8)) continue;
            for (int s = 0; s < (int)now.size(); ++s) if (now[s] >= 0x10000) hk.push_back({c, s, base + k.vt + s * 8ull, now[s]});
        }
        if (hk.empty()) { close(); return "None of these have functions to record."; }
        if (hk.size() > 60000) { close(); return "Too many classes at once."; }
        const size_t code = SwTraceEnd - SwTraceBegin, thunks = (CODE_AT + code + 63) & ~63ull, descs = (thunks + hk.size() * 32 + 63) & ~63ull, size = descs + hk.size() * sizeof(TraceDesc);
        block = (u64)VirtualAllocEx(h, nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        table = (u64)VirtualAllocEx(h, nullptr, ENTRIES * 64ull, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!block || !table) { release(); return "The game has no memory left for this."; }
        std::vector<u8> b(size, 0xCC);
        TraceHead hd{}; memcpy(hd.magic, "SWTRACE1", 8); hd.count = (u32)hk.size(); hd.descs = (u32)descs; hd.table = table; memcpy(&b[0], &hd, sizeof hd);
        memcpy(&b[CODE_AT], SwTraceBegin, code);
        for (size_t i = 0; i < hk.size(); ++i) {
            u8* t = &b[thunks + i * 32]; u64 d = block + descs + i * sizeof(TraceDesc), c = block + CODE_AT;
            t[0] = 0x49; t[1] = 0xBB; memcpy(t + 2, &d, 8);                       // mov r11, desc
            t[10] = 0x49; t[11] = 0xBA; memcpy(t + 12, &c, 8);                    // mov r10, code
            t[20] = 0x41; t[21] = 0xFF; t[22] = 0xE2;                             // jmp r10
            TraceDesc x{hk[i].orig, (u32)i + 1, (ENTRIES - 1) * 64u, table, 0, 0}; memcpy(&b[descs + i * sizeof x], &x, sizeof x);
        }
        SIZE_T done = 0;
        if (!WriteProcessMemory(h, (void*)block, b.data(), b.size(), &done) || done != b.size()) { release(); return "Could not write to the game."; }
        FlushInstructionCache(h, (void*)block, b.size());
        descAt = block + descs;
        hooks = hk;
        size_t bad = 0;
        for (size_t i = 0; i < hooks.size(); ++i) bad += !poke(hooks[i].at, block + thunks + i * 32);
        if (bad) { std::string e = "Could not change the game's function tables."; unhook(); release(); return e; }
        began = tick(); last.clear();
        { std::lock_guard<std::mutex> g(mu); res = std::make_shared<Result>(); }
        running = true;
        th = std::thread([this] { while (running) { for (int i = 0; i < 10 && running; ++i) Sleep(50); if (running) collect(); } });
        return "";
    }
    // Puts everything back. The recorded numbers stay visible.
    void stop() {
        if (running) { running = false; th.join(); collect(); unhook(); Sleep(120); release(); }
        else if (h) release();
    }
    void drop() { std::lock_guard<std::mutex> g(mu); res.reset(); }
    ~Tracer() { stop(); }

    // Tables still pointing at a recorder of an earlier run, for example after the debugger was killed. Returns how many were put back.
    static int recover(const Proc& P, const cm::CodeMap& m, int* foreign) {
        int back = 0, other = 0; HANDLE w = nullptr;
        for (auto& k : m.cls) {
            if (!k.vt) continue;
            std::vector<u64> now(k.slots.size());
            if (now.empty() || !P.read(P.base + k.vt, now.data(), now.size() * 8)) continue;
            for (size_t s = 0; s < now.size(); ++s) {
                u64 want = P.base + k.slots[s], q = now[s];
                if (q == want) continue;
                MEMORY_BASIC_INFORMATION mi; TraceHead hd{}; u8 t[32];
                if (q >= P.base && q < P.base + P.imgSize) { ++other; continue; }
                if (!VirtualQueryEx(P.h, (void*)q, &mi, sizeof mi) || !P.read((u64)mi.AllocationBase, &hd, sizeof hd) || memcmp(hd.magic, "SWTRACE1", 8) || !P.read(q, t, 32)) { ++other; continue; }
                u64 d, orig = 0; memcpy(&d, t + 2, 8); orig = P.ptr(d);
                if (!w) w = OpenProcess(PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION | PROCESS_QUERY_INFORMATION, FALSE, P.pid);
                if (w && orig >= 0x10000 && pokeAt(w, P.base + k.vt + s * 8, orig)) ++back;
            }
        }
        if (w) CloseHandle(w);
        if (foreign) *foreign = other;
        return back;
    }

private:
    HANDLE h = nullptr;
    u64 base = 0, block = 0, table = 0, descAt = 0;
    std::vector<Hook> hooks;
    std::atomic<bool> running{false};
    std::thread th;
    std::mutex mu;
    std::shared_ptr<const Result> res;
    std::unordered_map<u32, u32> last;  // place in the table -> count at the last look
    double began = 0, lastAt = 0;

    static double tick() { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart / f.QuadPart; }
    static bool pokeAt(HANDLE h, u64 at, u64 v) {
        DWORD old; SIZE_T n = 0;
        if (!VirtualProtectEx(h, (void*)at, 8, PAGE_READWRITE, &old)) return false;
        bool ok = WriteProcessMemory(h, (void*)at, &v, 8, &n) && n == 8;  // aligned, so the game sees either the old or the new value
        VirtualProtectEx(h, (void*)at, 8, old, &old);
        return ok;
    }
    bool poke(u64 at, u64 v) const { return pokeAt(h, at, v); }
    void unhook() {
        if (WaitForSingleObject(h, 0) != WAIT_TIMEOUT) return;  // the game is gone
        for (auto& k : hooks) {
            u64 now = 0; SIZE_T n = 0; ReadProcessMemory(h, (void*)k.at, &now, 8, &n);
            if (now >= block && now < block + 0x1000000) poke(k.at, k.orig);
        }
    }
    void close() { if (h) CloseHandle(h); h = nullptr; }
    // The small code block stays in the game: a thread could still be inside it. Only the big table goes, once nobody can be writing to it.
    void release() {
        if (h && table) { if (block) { u8 z = 0; ReadProcessMemory(h, (void*)block, &z, 1, nullptr); } Sleep(80); VirtualFreeEx(h, (void*)table, 0, MEM_RELEASE); }
        table = block = 0; close();
    }
    void collect() {
        std::vector<TraceEntry> t(ENTRIES);
        SIZE_T n = 0;
        if (!ReadProcessMemory(h, (void*)table, t.data(), t.size() * 64, &n)) return;
        double now = tick(), dt = std::max(0.05, now - (lastAt > began ? lastAt : began)); lastAt = now;
        auto r = std::make_shared<Result>();
        for (u32 i = 0; i < ENTRIES; ++i) {
            auto& e = t[i];
            if (!e.self || !e.index || e.index > hooks.size()) continue;
            u32& was = last[i];
            TraceRec x; x.self = e.self; x.from = e.from; x.arg[0] = e.rdx; x.arg[1] = e.r8; x.arg[2] = e.r9; memcpy(x.f, &e.x1, 16); memcpy(&x.fs[0], &e.x1, 4); memcpy(&x.fs[1], &e.x2, 4);
            x.cls = hooks[e.index - 1].cls; x.slot = hooks[e.index - 1].slot; x.count = e.count; x.rate = (float)((e.count - was) / dt); x.hot = e.count != was;
            was = e.count;
            r->total += e.count; r->perSecond += x.rate;
            r->byObject[e.self].push_back((int)r->recs.size()); r->recs.push_back(x);
        }
        std::vector<TraceDesc> d(hooks.size());
        if (ReadProcessMemory(h, (void*)descAt, d.data(), d.size() * sizeof(TraceDesc), &n)) for (auto& q : d) r->lost += q.lost;
        r->seconds = now - began;
        std::lock_guard<std::mutex> g(mu);
        res = r;
    }
};
