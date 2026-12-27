// The game's own profiler, the one behind its F1 graph: what each part of a frame cost. Only the game has it, the dedicated server does not.
#pragma once
#include <atomic>
#include <deque>
#include <map>
#include <mutex>
#include <thread>
#include "model.h"

class FrameWatch {
public:
    enum { KEEP = 1200, SECTION = 0x98, THREAD = 0x58, SAMPLE = 0x40 };
    enum : u32 { GRAPHICS_RVA = 0xDDBB00, NETWORK_RVA = 0xDDA820 };
    // Track 0 is the main thread, the others are the game's own threads. Milliseconds.
    struct Frame { u64 id = 0; float total = 0, before = 0, present = 0; std::vector<std::vector<float>> parts; };
    struct Track { std::string name; std::vector<std::string> names; int fps = 0; };
    struct Numbers { bool graphics = false, network = false; u32 programs = 0, buffers = 0, textures = 0, targets = 0, composites = 0, bufferBytes = 0, textureBytes = 0, targetBytes = 0, clients = 0, servers = 0, peers = 0, sent = 0, received = 0, lost = 0; };
    struct View { std::vector<Track> tracks; std::vector<Frame> frames; Numbers numbers; int fps = 0; };

    // Where the kernel object is, 0 if this process has none.
    static u64 find(const Proc& P) {
        if (P.stamp != L::KERNEL_STAMP) return 0;
        const u64 k = P.ptr(P.base + L::KERNEL_RVA);
        return Proc::isPtr(k) ? k : 0;
    }
    void start(std::shared_ptr<Proc> p, u64 kernel, u64 graphics, u64 network) {
        stop(); attach(std::move(p), kernel, graphics, network);
        if (!kernel) return;
        run = true;
        t = std::thread([this] { while (run) { if (!poll()) Sleep(200); else Sleep(1); } });
    }
    void attach(std::shared_ptr<Proc> p, u64 kernel, u64 graphics, u64 network) {   // tests call poll() by hand
        std::lock_guard<std::mutex> g(m); P = std::move(p); at = kernel; gfx = graphics; net = network;
        tracks.clear(); frames.clear(); known.clear(); numbers = {}; count = {}; fps = 0; pending = {}; first = true;
    }
    void stop() { run = false; if (t.joinable()) t.join(); P.reset(); at = 0; }
    View view() { std::lock_guard<std::mutex> g(m); View v; v.tracks = tracks; v.frames.assign(frames.begin(), frames.end()); v.numbers = numbers; v.fps = fps; return v; }
    ~FrameWatch() { stop(); }

    // One look. A frame counts once it is about to be shown, before that its lists are not complete.
    bool poll() {
        u8 k[0x2C8]; if (!P->read(at, k, sizeof k)) return false;
        auto q = [&](u32 o) { u64 v; memcpy(&v, k + o, 8); return v; }; auto d = [&](u32 o) { u32 v; memcpy(&v, k + o, 4); return v; };
        readNumbers();
        const u64 began = q(0x2B8), updated = q(0x2A8), shown = q(0x2B0);
        if (!began) return false;
        if (pending.id && began != pending.id) {   // the next frame started, so now its length is known
            const float ms = (began - pending.id) / 1e6f;
            if (began > pending.id && ms < 10000) { pending.total = ms; pending.present = std::max(0.f, (float)((double)began - (double)pendingShown) / 1e6f); std::lock_guard<std::mutex> g(m); frames.push_back(std::move(pending)); while (frames.size() > KEEP) frames.pop_front(); }
            pending = {};
        }
        if (began == pending.id || shown < began || updated < began) return true;
        const u64 list = q(0x1A0); const u32 cap = d(0x1A8), head = d(0x1AC), n = d(0x1B0);
        if (n > 256 || cap > 4096 || n > cap || (n && !Proc::isPtr(list))) return true;
        std::vector<u8> b(cap * (size_t)SECTION); if (n && !P->read(list, b.data(), b.size())) return true;
        if (GetTickCount64() - knownAt > 5000) { knownAt = GetTickCount64(); known.clear(); }
        Frame f; f.id = began; f.before = (updated - began) / 1e6f; f.parts.resize(1);
        for (u32 i = 0; i < n; ++i) {
            const u8* s = &b[(head + i) % cap * (size_t)SECTION]; u32 c; memcpy(&c, s + 0x90, 4); float ms = 0;
            for (u32 j = 0; j < std::min(c, 8u); ++j) ms += span(s + 0x10 + j * 16);
            add(f, 0, "Main", text(s, Fmt("part %d", i + 1)), ms);
        }
        const u64 threads = q(0x1B8); const u32 tn = d(0x1C0);
        if (tn && tn <= 64 && Proc::isPtr(threads)) {
            std::vector<u8> tb(tn * (size_t)THREAD);
            if (P->read(threads, tb.data(), tb.size()))
                for (u32 i = 0; i < tn; ++i) {
                    const u8* s = &tb[i * (size_t)THREAD]; u64 p; u32 c; int rate; memcpy(&p, s, 8); memcpy(&c, s + 8, 4); memcpy(&rate, s + 0x50, 4);
                    const std::string name = text(s + 0x10, Fmt("Thread %d", i + 1));
                    add(f, i + 1, name, "", 0, rate);
                    if (!c || c > 512 || !Proc::isPtr(p)) continue;
                    std::vector<u8> j(c * (size_t)SAMPLE); if (!P->read(p, j.data(), j.size())) continue;
                    // The game copies the last complete round here once a frame, and draws that.
                    for (u32 e = 0; e < c; ++e) add(f, i + 1, name, text(&j[e * (size_t)SAMPLE + 0x30], Fmt("part %d", e + 1)), span(&j[e * (size_t)SAMPLE + 0x20]), rate);
                }
        }
        pending = std::move(f); pendingShown = shown;
        std::lock_guard<std::mutex> g(m); fps = (int)d(0x2C0);
        return true;
    }

private:
    std::shared_ptr<Proc> P; u64 at = 0, gfx = 0, net = 0; std::thread t; std::atomic<bool> run{false}; std::mutex m;
    std::vector<Track> tracks; std::deque<Frame> frames; Numbers numbers, count; int fps = 0; bool first = true;
    Frame pending; u64 pendingShown = 0, knownAt = 0; std::map<std::pair<u64, u32>, std::string> known;

    static float span(const u8* p) { u64 a[2]; memcpy(a, p, 16); return a[1] > a[0] && a[1] - a[0] < 10000000000ull ? (a[1] - a[0]) / 1e6f : 0; }
    // Parts keep their place by name. Some only show up in some frames.
    void add(Frame& f, size_t track, const std::string& name, const std::string& part, float ms, int rate = 0) {
        std::lock_guard<std::mutex> g(m);
        while (tracks.size() <= track) tracks.emplace_back();
        if (f.parts.size() <= track) f.parts.resize(track + 1);
        Track& t = tracks[track]; if (t.name != name) { t = {}; t.name = name; for (auto& o : frames) if (track < o.parts.size()) o.parts[track].clear(); }
        t.fps = rate;
        if (part.empty()) return;
        const size_t i = std::find(t.names.begin(), t.names.end(), part) - t.names.begin();
        if (i == t.names.size()) { if (i > 200) return; t.names.push_back(part); }
        auto& p = f.parts[track]; if (p.size() <= i) p.resize(i + 1); p[i] += ms;
    }
    // A name in the game: pointer, length.
    std::string text(const u8* s, const std::string& other) {
        u64 p; u32 n; memcpy(&p, s, 8); memcpy(&n, s + 8, 4);
        if (!Proc::isPtr(p) || !n || n > 64) return other;
        auto k = known.find({p, n}); if (k != known.end()) return k->second;
        std::string r(n, 0); if (!P->read(p, &r[0], n)) return other;
        for (char c : r) if (c < 32 || c > 126) return other;
        return known[{p, n}] = r;
    }
    // Network counters start over every second, so what they reached before that is the number for the second.
    void readNumbers() {
        u32 g[13] = {}, n[0x70 / 4] = {}; const bool a = gfx && P->read(gfx, g, 0x28), b = net && P->read(net + 0x50, n, 0x20);
        std::lock_guard<std::mutex> l(m); Numbers& o = numbers; o.graphics = a; o.network = b;
        if (a) { o.programs = g[0]; o.buffers = g[1]; o.textures = g[2]; o.targets = g[3]; o.composites = g[4]; o.bufferBytes = g[7]; o.textureBytes = g[8]; o.targetBytes = g[9]; }
        if (b) {
            o.clients = n[5]; o.servers = n[6]; o.peers = n[7]; const u32 sent = n[3], received = n[4], lost = n[2];
            if (sent < count.sent || received < count.received || lost < count.lost || first) { if (!first) { o.sent = count.sent; o.received = count.received; o.lost = count.lost; } first = false; }
            count.sent = sent; count.received = received; count.lost = lost;
            const u64 now = GetTickCount64(); if (sent || received || lost) quietAt = now; else if (now - quietAt > 2500) o.sent = o.received = o.lost = 0;
        }
    }
    u64 quietAt = 0;
};

// What the whole process and each of its threads take from the CPU.
class ProcessLoad {
public:
    struct Thread { DWORD id; std::string name; float cpu; };
    float cpu = 0; double workMB = 0, peakMB = 0, commitMB = 0; int threads = 0, cores = 1; std::vector<Thread> top; std::vector<float> history;
    void update(const Proc& P) {
        const u64 now = GetTickCount64(); if (of == P.pid && now - last < 1000) return;
        if (of != P.pid) { history.clear(); before.clear(); lastTotal = 0; }
        const double sec = of == P.pid ? (now - last) / 1000.0 : 0; of = P.pid; last = now;
        SYSTEM_INFO si; GetSystemInfo(&si); cores = (int)si.dwNumberOfProcessors;
        PROCESS_MEMORY_COUNTERS_EX mc{}; mc.cb = sizeof mc;
        if (GetProcessMemoryInfo(P.h, (PROCESS_MEMORY_COUNTERS*)&mc, sizeof mc)) { workMB = mc.WorkingSetSize / 1048576.0; peakMB = mc.PeakWorkingSetSize / 1048576.0; commitMB = mc.PrivateUsage / 1048576.0; }
        FILETIME a, b, k, u; if (GetProcessTimes(P.h, &a, &b, &k, &u)) { const u64 t = n(k) + n(u); if (sec > 0 && lastTotal) { cpu = float((t - lastTotal) / 1e5 / sec); history.push_back(cpu); if (history.size() > 180) history.erase(history.begin()); } lastTotal = t; }
        top.clear(); threads = 0; std::unordered_map<DWORD, u64> seen;
        typedef HRESULT(WINAPI * Desc)(HANDLE, PWSTR*); static const Desc desc = (Desc)(void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetThreadDescription");
        HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); THREADENTRY32 e{}; e.dwSize = sizeof e;
        if (s != INVALID_HANDLE_VALUE) {
            for (BOOL ok = Thread32First(s, &e); ok; ok = Thread32Next(s, &e)) {
                if (e.th32OwnerProcessID != P.pid) continue;
                ++threads; HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, e.th32ThreadID); if (!h) continue;
                if (GetThreadTimes(h, &a, &b, &k, &u)) {
                    const u64 t = n(k) + n(u); seen[e.th32ThreadID] = t; auto o = before.find(e.th32ThreadID);
                    const float c = o != before.end() && sec > 0 ? float((t - o->second) / 1e5 / sec) : 0;
                    if (c >= 0.5f) { std::string name; PWSTR w = nullptr; if (desc && SUCCEEDED(desc(h, &w)) && w) { name = Narrow(w); LocalFree(w); } top.push_back({e.th32ThreadID, name, c}); }
                }
                CloseHandle(h);
            }
            CloseHandle(s);
        }
        before.swap(seen); std::sort(top.begin(), top.end(), [](const Thread& x, const Thread& y) { return x.cpu > y.cpu; }); if (top.size() > 12) top.resize(12);
    }

private:
    DWORD of = 0; u64 last = 0, lastTotal = 0; std::unordered_map<DWORD, u64> before;
    static u64 n(FILETIME f) { return (u64)f.dwHighDateTime << 32 | f.dwLowDateTime; }
};
