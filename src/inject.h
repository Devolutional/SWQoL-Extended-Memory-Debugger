// Loads the overlay DLL into the running game (CreateRemoteThread + LoadLibraryW).
// This is the only part of the tool that changes the game process.
#pragma once
#include "mem.h"
#include <atomic>
#include <mutex>
#include <set>
#include <thread>

static const wchar_t* const kOverlayDll = L"SWOverlay.dll";
enum { kOverlayBuild = 21 };  // the DLL that belongs to this program, see overlay/src/link.rs

inline std::wstring OverlayPath() {
    wchar_t p[32768]; DWORD n = GetModuleFileNameW(nullptr, p, 32768);
    std::wstring s(p, n);
    return s.substr(0, s.find_last_of(L"\\/") + 1) + kOverlayDll;
}

// Full path of a module loaded in the process, empty if it is not loaded.
inline std::wstring LoadedModule(DWORD pid, const wchar_t* name) {
    std::wstring out;
    HANDLE s;
    do s = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid); while (s == INVALID_HANDLE_VALUE && GetLastError() == ERROR_BAD_LENGTH);
    if (s == INVALID_HANDLE_VALUE) return out;
    MODULEENTRY32W e{}; e.dwSize = sizeof e;
    for (BOOL ok = Module32FirstW(s, &e); ok; ok = Module32NextW(s, &e))
        if (!_wcsicmp(e.szModule, name)) { out = e.szExePath; break; }
    CloseHandle(s);
    return out;
}

// The build number written into a DLL of ours: 0 for one from before they had numbers, -1 without a file.
inline int OverlayFileBuild(const std::wstring& path) {
    FILE* f = _wfopen(path.c_str(), L"rb"); if (!f) return -1;
    std::string s; char b[65536]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
    fclose(f);
    static const char mark[] = "SWOVERLAY_BUILD"; const size_t i = s.find(std::string(mark) + "=");
    return i == std::string::npos ? 0 : atoi(s.c_str() + i + sizeof mark);
}
// What the overlay in the game says about itself, through its shared memory (overlay/src/link.rs). -1: it says nothing.
// The file on disk may have been replaced since it was loaded. `unload` asks it to leave the game.
inline int OverlayLiveBuild(DWORD pid, bool unload = false) {
    wchar_t name[64]; swprintf(name, 64, L"Local\\SWMemOverlay-%lu", pid);
    HANDLE m = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, name); if (!m) return -1;
    int r = -1;
    if (auto* p = (volatile DWORD*)MapViewOfFile(m, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, 0x4000)) {
        if (p[0] == 0x4B4E4C53) { r = (int)p[8]; if (unload && p[9] == p[10]) { p[11] = 1001; MemoryBarrier(); p[9] = p[9] + 1; } }
        UnmapViewOfFile((const void*)p);
    }
    CloseHandle(m); return r;
}
inline std::string FileDay(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA a; SYSTEMTIME u, l; if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a) || !FileTimeToSystemTime(&a.ftLastWriteTime, &u) || !SystemTimeToTzSpecificLocalTime(nullptr, &u, &l)) return "?";
    char b[40]; snprintf(b, sizeof b, "%04d-%02d-%02d %02d:%02d", l.wYear, l.wMonth, l.wDay, l.wHour, l.wMinute); return b;
}

// Returns an empty string on success, otherwise what went wrong and what to do about it.
inline std::string InjectOverlay(DWORD pid, const std::wstring& dll) {
    if (GetFileAttributesW(dll.c_str()) == INVALID_FILE_ATTRIBUTES)
        return "SWOverlay.dll was not found. Keep it in the same folder as SWQoL + Memory Live Editor.exe. If it was there before, your antivirus may have removed it.";
    std::wstring name = dll.substr(dll.find_last_of(L"\\/") + 1);
    if (!LoadedModule(pid, name.c_str()).empty()) return "The overlay is already running. Press ~ in the game to open its menu.";
    if (!LoadedModule(pid, L"swqols.dll").empty())
        return "swQolSuite is already loaded in this game. The overlay includes all of its features, and both patch the same code. Press Eject in its window first.";

    struct Handle { HANDLE h; ~Handle() { if (h) CloseHandle(h); } };
    Handle p{OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ, FALSE, pid)};
    if (!p.h) return GetLastError() == ERROR_ACCESS_DENIED ? "Access denied. If the game runs as administrator, start this tool as administrator too."
                                                           : "Could not open the game, error " + std::to_string(GetLastError()) + ".";
    size_t bytes = (dll.size() + 1) * sizeof(wchar_t);
    void* mem = VirtualAllocEx(p.h, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!mem) return "Could not allocate memory in the game, error " + std::to_string(GetLastError()) + ".";
    std::string err;
    if (!WriteProcessMemory(p.h, mem, dll.c_str(), bytes, nullptr)) err = "Could not write to the game, error " + std::to_string(GetLastError()) + ".";
    else {
        // kernel32 is mapped at the same address in every process of the same bitness.
        auto load = (LPTHREAD_START_ROUTINE)(void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW");
        Handle t{CreateRemoteThread(p.h, nullptr, 0, load, mem, 0, nullptr)};
        if (!t.h) err = "Could not start a thread in the game, error " + std::to_string(GetLastError()) + ". Antivirus software may be blocking it.";
        else if (WaitForSingleObject(t.h, 20000) != WAIT_OBJECT_0) return "The game did not answer within 20 seconds. It may still be loading. Check the game before trying again.";  // the thread may still read `mem`
        else if (LoadedModule(pid, name.c_str()).empty()) err = "The game refused to load SWOverlay.dll. The file may be damaged or blocked.";
    }
    VirtualFreeEx(p.h, mem, 0, MEM_RELEASE);
    return err;
}

// Watches for the game and loads the overlay once per game start. Runs on its own thread, so it also
// works while the tool is minimized.
struct OverlayLoader {
    enum State { NO_GAME, STARTING, LOADING, RUNNING, FAILED, NOT_LOADED, OLD };  // OLD: an earlier version of the DLL is in the game

    std::atomic<bool> autoLoad{true};
    std::atomic<bool> loadNow{false};  // set by the button

    struct View { State state = NO_GAME; std::string error; int loads = 0, failures = 0; DWORD pid = 0; };
    View view() { std::lock_guard<std::mutex> g(mu); return v; }

    void start() { autoLoad = !(GetFileAttributesW(offFile().c_str()) != INVALID_FILE_ATTRIBUTES); std::thread([this] { run(); }).detach(); }

    void setAuto(bool on) {
        autoLoad = on;
        if (on) DeleteFileW(offFile().c_str());
        else if (FILE* f = _wfopen(offFile().c_str(), L"wb")) { fputs("The overlay is not loaded automatically while this file exists.\n", f); fclose(f); }
    }

private:
    std::mutex mu;
    View v;
    ULONGLONG seenAt = 0;

    static std::wstring offFile() { std::wstring p = OverlayPath(); return p.substr(0, p.find_last_of(L"\\/") + 1) + L"overlay_manual.txt"; }

    void set(State s) { std::lock_guard<std::mutex> g(mu); v.state = s; if (s != FAILED) v.error.clear(); }

    // The game's window is up and its main loop answers, so it is past its own startup.
    static bool answering(DWORD pid) {
        struct Find { DWORD pid; HWND h; } f{pid, nullptr};
        EnumWindows([](HWND h, LPARAM l) -> BOOL {
            auto& f = *(Find*)l;
            DWORD p = 0; GetWindowThreadProcessId(h, &p);
            wchar_t c[16] = L""; GetClassNameW(h, c, 16);
            if (p != f.pid || !IsWindowVisible(h) || !wcscmp(c, L"#32770")) return TRUE;  // #32770: message box
            f.h = h;
            return FALSE;
        }, (LPARAM)&f);
        DWORD_PTR r;
        return f.h && SendMessageTimeoutW(f.h, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 500, &r);
    }

    void run() {
        DWORD pid = 0;
        bool handled = false;  // loaded or tried in this game process: Eject has to stay ejected
        ULONGLONG since = 0;
        for (;; Sleep(500)) {
            DWORD now = 0;
            for (auto& p : FindStormworks()) if (!_stricmp(p.exe.c_str(), "stormworks64.exe")) { now = p.pid; break; }
            if (now != pid) { pid = now; handled = false; since = 0; seenAt = 0; set(pid ? STARTING : NO_GAME); std::lock_guard<std::mutex> g(mu); v.pid = pid; }
            if (!pid) { loadNow = false; continue; }
            if (const std::wstring in = LoadedModule(pid, kOverlayDll); !in.empty()) {
                if (!seenAt) seenAt = GetTickCount64();
                loadNow = false;
                const int live = OverlayLiveBuild(pid);
                if (live >= kOverlayBuild) { handled = true; set(RUNNING); continue; }
                if (live < 0 && GetTickCount64() - seenAt < 6000) { set(LOADING); continue; }  // just loaded, it needs a moment
                handled = false;  // once it is out of the game, the new one goes in
                const std::wstring own = OverlayPath(); const int file = OverlayFileBuild(own); const bool ready = file >= kOverlayBuild;
                if (live > 0 && ready) OverlayLiveBuild(pid, true);
                std::lock_guard<std::mutex> g(mu); v.state = OLD;
                v.error = "The game still runs an older overlay. That is why the old menu shows up.\n" + (ready ? std::string("Restart the game, or press Eject in the overlay's window. The new one then loads by itself.")
                    : "SWOverlay.dll in this folder is old too, from " + FileDay(own) + ". Close the game, then extract all files of the download again (or run build.bat to the end) so that it gets replaced.");
                continue;
            }
            seenAt = 0;

            bool byHand = loadNow;
            if (!byHand) {
                if (handled || !autoLoad) { if (view().state != FAILED) set(NOT_LOADED); since = 0; continue; }
                set(STARTING);
                if (!answering(pid)) { since = 0; continue; }
                if (!since) since = GetTickCount64();
                if (GetTickCount64() - since < 3000) continue;
            }
            set(LOADING);
            handled = true;
            const int build = OverlayFileBuild(OverlayPath());
            std::string e = build >= 0 && build < kOverlayBuild ? "SWOverlay.dll in this folder is an older version, from " + FileDay(OverlayPath()) + ", so it was not loaded. Extract all files of the download again, or run build.bat to the end, then press Try again." : InjectOverlay(pid, OverlayPath());
            loadNow = false;
            std::lock_guard<std::mutex> g(mu);
            v.error = e;
            v.state = e.empty() ? RUNNING : FAILED;
            ++(e.empty() ? v.loads : v.failures);
        }
    }
};
