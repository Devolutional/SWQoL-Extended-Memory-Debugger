// Read-only access to another process: open, read, parse MSVC RTTI, scan the heap for objects.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#undef FD_SETSIZE
#define FD_SETSIZE 512
#include <winsock2.h>
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

typedef uint64_t u64;
typedef uint32_t u32;
typedef uint16_t u16;
typedef uint8_t u8;

struct ProcInfo { DWORD pid; std::string exe; };

inline std::string Narrow(const wchar_t* w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, 0);
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}

inline std::vector<ProcInfo> FindStormworks() {
    std::vector<ProcInfo> out;
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (s == INVALID_HANDLE_VALUE) return out;
    PROCESSENTRY32W e{}; e.dwSize = sizeof e;
    for (BOOL ok = Process32FirstW(s, &e); ok; ok = Process32NextW(s, &e)) {
        if (!_wcsicmp(e.szExeFile, L"stormworks64.exe") || !_wcsicmp(e.szExeFile, L"server64.exe"))
            out.push_back({e.th32ProcessID, Narrow(e.szExeFile)});
    }
    CloseHandle(s);
    // The game itself first, dedicated servers after it.
    std::stable_sort(out.begin(), out.end(), [](const ProcInfo& a, const ProcInfo& b) {
        return (_stricmp(a.exe.c_str(), "stormworks64.exe") == 0) > (_stricmp(b.exe.c_str(), "stormworks64.exe") == 0);
    });
    return out;
}

struct VTable { std::string cls; };

// Private copies of function tables that this tool gave to single objects (hand.h), so they still show as their class.
struct VtAlias {
    static u64 of(u64 t) { if (!count().load(std::memory_order_relaxed)) return 0; std::lock_guard<std::mutex> g(mu()); auto it = map().find(t); return it == map().end() ? 0 : it->second; }
    static void add(u64 t, u64 real) { std::lock_guard<std::mutex> g(mu()); map()[t] = real; count() = (int)map().size(); }
    static void remove(u64 t) { std::lock_guard<std::mutex> g(mu()); map().erase(t); count() = (int)map().size(); }
private:
    static std::unordered_map<u64, u64>& map() { static std::unordered_map<u64, u64> m; return m; }
    static std::mutex& mu() { static std::mutex m; return m; }
    static std::atomic<int>& count() { static std::atomic<int> n{0}; return n; }
};

struct Proc {
    HANDLE h = nullptr;
    DWORD pid = 0;
    std::string exe;
    u64 base = 0;
    u32 imgSize = 0, stamp = 0;
    std::unordered_map<u64, VTable> vt;  // primary vtable address -> class name
    int rttiClasses = 0;

    ~Proc() { if (h) CloseHandle(h); }

    bool alive() const { return h && WaitForSingleObject(h, 0) == WAIT_TIMEOUT; }

    bool read(u64 a, void* dst, size_t n) const {
        SIZE_T got = 0;
        return a >= 0x10000 && ReadProcessMemory(h, (LPCVOID)a, dst, n, &got) && got == n;
    }
    template <class T> T rd(u64 a) const { T v{}; if (!read(a, &v, sizeof v)) memset((void*)&v, 0, sizeof v); return v; }
    u64 ptr(u64 a) const { return rd<u64>(a); }
    static bool isPtr(u64 p) { return p > 0x10000 && p < 0x7FFFFFFFFFFFull; }

    // Reads as much as possible page by page, zero-filling holes.
    void readLoose(u64 a, u8* dst, size_t n) const {
        if (read(a, dst, n)) return;
        memset(dst, 0, n);
        for (size_t o = 0; o < n;) {
            size_t step = std::min<size_t>(0x1000 - ((a + o) & 0xFFF), n - o);
            read(a + o, dst + o, step);
            o += step;
        }
    }

    // The game's image, with the code as it is in the exe on disk. Mods write jumps over the start of the functions they
    // change, so looking for a function by its bytes in memory finds nothing once such a mod runs.
    std::vector<u8> image(bool* disk = nullptr) const {
        std::vector<u8> m(imgSize); readLoose(base, m.data(), m.size()); if (disk) *disk = false;
        wchar_t path[1024]; if (!GetModuleFileNameExW(h, nullptr, path, 1024)) return m;
        FILE* f = _wfopen(path, L"rb"); if (!f) return m; std::vector<u8> d; fseek(f, 0, SEEK_END); const long n = ftell(f); fseek(f, 0, SEEK_SET);
        if (n > 0x400 && n < (256 << 20)) { d.resize(n); if (fread(d.data(), 1, n, f) != (size_t)n) d.clear(); } fclose(f); if (d.empty()) return m;
        const u32 at = ((IMAGE_DOS_HEADER*)&d[0])->e_lfanew; if (at + sizeof(IMAGE_NT_HEADERS64) + 0x800 > d.size()) return m; auto* nt = (IMAGE_NT_HEADERS64*)&d[at];
        if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.TimeDateStamp != stamp || nt->OptionalHeader.SizeOfImage != imgSize) return m;
        auto* s = IMAGE_FIRST_SECTION(nt); const int count = std::min<int>(nt->FileHeader.NumberOfSections, 40);
        for (int i = 0; i < count; ++i) if ((s[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) && (u8*)(s + i + 1) <= &d[0] + d.size()) {
            const size_t size = std::min(s[i].SizeOfRawData, s[i].Misc.VirtualSize); if (s[i].PointerToRawData + size > d.size() || s[i].VirtualAddress + size > m.size()) continue;
            memcpy(&m[s[i].VirtualAddress], &d[s[i].PointerToRawData], size); if (disk) *disk = true;
        }
        return m;
    }

    const VTable* classOf(u64 vtable) const {
        auto it = vt.find(vtable);
        if (it == vt.end()) { u64 real = VtAlias::of(vtable); if (real) it = vt.find(real); }
        return it == vt.end() ? nullptr : &it->second;
    }

    bool open(const ProcInfo& pi, std::string& err) {
        h = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION | SYNCHRONIZE, FALSE, pi.pid);
        if (!h) {
            DWORD e = GetLastError();
            err = e == ERROR_ACCESS_DENIED ? "Access denied. Run this tool as administrator (the game is probably elevated)."
                                           : "OpenProcess failed, error " + std::to_string(e);
            return false;
        }
        pid = pi.pid; exe = pi.exe;
        HMODULE mods[1]; DWORD need = 0;
        if (!EnumProcessModulesEx(h, mods, sizeof mods, &need, LIST_MODULES_64BIT) || !need) {
            err = "Could not list modules yet (is the game still starting?)";
            return false;
        }
        base = (u64)mods[0];
        return loadRtti(err);
    }

    bool loadRtti(std::string& err) {
        IMAGE_DOS_HEADER dos{};
        IMAGE_NT_HEADERS64 nt{};
        if (!read(base, &dos, sizeof dos) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
            !read(base + dos.e_lfanew, &nt, sizeof nt) || nt.Signature != IMAGE_NT_SIGNATURE) {
            err = "Main module header is not readable";
            return false;
        }
        stamp = nt.FileHeader.TimeDateStamp;
        imgSize = nt.OptionalHeader.SizeOfImage;
        std::vector<u8> m(imgSize);
        std::vector<IMAGE_SECTION_HEADER> sec(nt.FileHeader.NumberOfSections);
        read(base + dos.e_lfanew + FIELD_OFFSET(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader,
             sec.data(), sec.size() * sizeof(IMAGE_SECTION_HEADER));
        u32 rdA = 0, rdN = 0;
        for (auto& s : sec) {
            u32 n = s.Misc.VirtualSize;
            if (s.VirtualAddress >= imgSize) continue;
            n = std::min<u32>(n, imgSize - s.VirtualAddress);
            if (!memcmp(s.Name, ".rdata", 6)) { rdA = s.VirtualAddress; rdN = n; }
            if (!memcmp(s.Name, ".text", 5)) continue;
            readLoose(base + s.VirtualAddress, &m[s.VirtualAddress], n);
        }
        if (!rdN) { err = "No .rdata section"; return false; }
        // 1. type descriptors: ".?AUname@@" strings, descriptor starts 16 bytes earlier
        std::unordered_map<u32, std::string> td;
        for (u32 i = 16; i + 8 < imgSize; ++i) {
            if (m[i] != '.' || m[i + 1] != '?' || m[i + 2] != 'A' || (m[i + 3] != 'U' && m[i + 3] != 'V')) continue;
            size_t n = strnlen((char*)&m[i], std::min<size_t>(400, imgSize - i));
            if (n < 6 || n >= 400 || m[i + n - 1] != '@') continue;
            std::string s((char*)&m[i + 4], n - 4);
            while (!s.empty() && s.back() == '@') s.pop_back();
            td[i - 16] = s;
            i += (u32)n;
        }
        // 2. complete object locators (signature 1, self-relative)
        std::unordered_map<u64, u32> col;  // absolute locator address -> type descriptor
        for (u32 r = rdA; r + 24 <= rdA + rdN; r += 4) {
            const u32* q = (const u32*)&m[r];
            if (q[0] == 1 && q[5] == r && q[1] == 0 && td.count(q[3])) col[base + r] = q[3];
        }
        // 3. a pointer to a locator sits right before each vtable
        for (u32 r = rdA & ~7u; r + 16 <= rdA + rdN; r += 8) {
            u64 q; memcpy(&q, &m[r], 8);
            auto it = q >= base && q < base + imgSize ? col.find(q) : col.end();
            if (it != col.end()) vt[base + r + 8] = {td[it->second]};
        }
        rttiClasses = (int)vt.size();
        if (vt.empty()) { err = "No RTTI class names found in the executable"; return false; }
        return true;
    }

    struct Region { u64 a, n; };
    std::vector<Region> heapRegions() const {
        std::vector<Region> r;
        MEMORY_BASIC_INFORMATION mi;
        for (u64 a = 0x10000; VirtualQueryEx(h, (LPCVOID)a, &mi, sizeof mi) == sizeof mi;) {
            u64 b = (u64)mi.BaseAddress, n = mi.RegionSize;
            DWORD p = mi.Protect & 0xFF;
            bool rw = p == PAGE_READWRITE || p == PAGE_EXECUTE_READWRITE || p == PAGE_WRITECOPY;
            if (mi.State == MEM_COMMIT && rw && !(mi.Protect & PAGE_GUARD) && mi.Type != MEM_IMAGE) r.push_back({b, n});
            if (b + n <= a || b + n >= 0x7FFFFFFF0000ull) break;
            a = b + n;
        }
        return r;
    }

    struct Hit { u64 addr, vtable, body; };
    // Finds every 8-byte aligned pointer to one of the wanted vtables. bodyOff: field grabbed along the way.
    std::vector<Hit> scan(const std::vector<u64>& want, u32 bodyOff, std::atomic<float>* progress, u64* bytes) const {
        std::vector<Hit> out;
        if (want.empty()) return out;
        std::vector<u64> w = want;
        std::sort(w.begin(), w.end());
        const u64 lo = w.front(), span = w.back() - lo;
        std::vector<u8> bit(span / 8 + 1);
        for (u64 v : w) bit[(v - lo) / 8] = 1;
        const u64 CH = 8 << 20;
        std::vector<Region> jobs;
        u64 total = 0;
        for (auto& r : heapRegions())
            for (u64 o = 0; o < r.n; o += CH) { jobs.push_back({r.a + o, std::min(CH, r.n - o)}); total += jobs.back().n; }
        if (bytes) *bytes = total;
        std::atomic<size_t> next{0};
        unsigned nt = std::max(1u, std::min(6u, std::thread::hardware_concurrency() / 2));
        std::vector<std::vector<Hit>> part(nt);
        std::vector<std::thread> th;
        for (unsigned t = 0; t < nt; ++t) th.emplace_back([&, t] {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            std::vector<u64> buf(CH / 8);
            for (size_t j; (j = next++) < jobs.size();) {
                readLoose(jobs[j].a, (u8*)buf.data(), jobs[j].n & ~7ull);
                size_t n = jobs[j].n / 8;
                for (size_t i = 0; i < n; ++i) {
                    u64 d = buf[i] - lo;
                    if (d <= span && !(d & 7) && bit[d / 8]) {
                        u64 a = jobs[j].a + i * 8, k = i + bodyOff / 8;
                        part[t].push_back({a, buf[i], k < n ? buf[k] : ptr(a + bodyOff)});
                    }
                }
                if (progress) *progress = (float)(j + 1) / jobs.size();
            }
        });
        for (auto& x : th) x.join();
        for (auto& p : part) out.insert(out.end(), p.begin(), p.end());
        std::sort(out.begin(), out.end(), [](const Hit& a, const Hit& b) { return a.addr < b.addr; });
        return out;
    }
};
