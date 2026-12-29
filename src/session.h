// What the program knew last, kept for bug reports. It stays in memory when the game goes away, and last_session.json on disk outlives the program
// itself: a file that is still there at the start means that the program did not get to close, and becomes crashed_session.json.
#pragma once
#include <csignal>
#include <dbghelp.h>
#include <dxgi.h>

namespace ses {
struct State {   // shared, unchanging objects, so that writing them down needs no pause
    std::shared_ptr<const Snapshot> snap; std::shared_ptr<const Vehicle> veh; std::vector<Val> slots; std::vector<Body> bodies; std::vector<std::string> problems;
    std::string exe, status, page, overlay, overlayError, gpu, name; u32 stamp = 0; int overlayBuild = -1; bool shifted = false, running = false; std::string at, clock;   // at: UTC. clock: for the window
};
static State gLast; static std::mutex gFile; static std::atomic<bool> gBusy{false};
static std::wstring Path(const wchar_t* n) { return HomeFolder() + L"\\" + n; }

static std::string Json(const State& s) {
    auto num = [](double f) { return std::isfinite(f) ? Fmt("%.6g", f) : std::string("null"); };
    std::string o = "{\"at\":" + J(s.at) + ",\"program\":\"" APP_VERSION "\",\"game\":{\"exe\":" + J(s.exe) + Fmt(",\"build\":\"%08X\",\"running\":%s,\"layout_adjusted\":%s}", s.stamp, s.running ? "true" : "false", s.shifted ? "true" : "false") +
        ",\n\"overlay\":{\"state\":" + J(s.overlay) + Fmt(",\"build\":%d,\"wanted\":%d,\"error\":", s.overlayBuild, kOverlayBuild) + J(s.overlayError) + "},\"status\":" + J(s.status) + ",\"page\":" + J(s.page) + ",\"graphics\":" + J(s.gpu);
    std::string toml; ReadAll(gGameKnown + "\\swEditorOverlay.toml", toml); if (toml.size() < 20000) o += ",\n\"overlay_settings\":" + J(toml);
    o += ",\n\"vehicles\":["; bool first = true;
    if (s.snap) for (auto& v : s.snap->vehicles) { o += (first ? "\n" : ",\n") + Fmt("{\"id\":%d,\"name\":", v->id) + J(v->name) + Fmt(",\"in_world\":%s,\"bodies\":%d,\"blocks\":%d,\"nodes\":%d,\"microcontrollers\":%d,\"mass\":", v->listed ? "true" : "false", (int)v->bodies.size(), (int)v->comps.size(), (int)v->slots.size(), (int)v->mcs.size()) + num(v->mass) + "}"; first = false; }
    o += "]";
    if (s.veh) {
        auto& v = *s.veh; o += ",\n\"vehicle\":{\"id\":" + Fmt("%d", v.id) + ",\"name\":" + J(s.name) + ",\"mass\":" + num(v.mass) + ",\n\"bodies\":[";
        for (size_t i = 0; i < v.bodies.size(); ++i) { auto& b = i < s.bodies.size() ? s.bodies[i] : v.bodies[i]; o += (i ? ",\n" : "\n") + Fmt("{\"id\":%d,\"blocks\":%d,\"mass\":", b.id, v.bodies[i].comps) + num(b.mass) + ",\"at\":[" + num(b.m[12]) + "," + num(b.m[13]) + "," + num(b.m[14]) + "],\"speed\":[" + num(b.lin[0]) + "," + num(b.lin[1]) + "," + num(b.lin[2]) + "],\"spin\":[" + num(b.ang[0]) + "," + num(b.ang[1]) + "," + num(b.ang[2]) + "]}"; }
        o += "],\n\"blocks_are\":\"definition, mirrored, body, x, y, z, rotation, own name\",\"blocks\":[";
        for (size_t i = 0; i < v.comps.size(); ++i) { auto& c = v.comps[i]; o += (i ? ",\n[" : "\n[") + J(c.def ? c.def->key : c.cls) + Fmt(",%d,%d,%d,%d,%d,\"", c.def ? c.def->mirror & 7 : 0, c.body, c.pos.x, c.pos.y, c.pos.z); for (int k = 0; k < 9; ++k) o += Fmt(k ? ",%d" : "%d", c.rot[k]); o += "\"," + J(c.custom) + "]"; }
        o += "],\n\"nodes_are\":\"block, label, type, out, source node, last value\",\"nodes\":[";
        for (size_t i = 0; i < v.slots.size(); ++i) { auto& q = v.slots[i]; o += (i ? ",\n[" : "\n[") + Fmt("%d,", q.comp) + J(q.label) + "," + J(KindName(q.kind)) + Fmt(",%d,%d,", q.output ? 1 : 0, q.source) + (i < s.slots.size() && s.slots[i].ok && q.kind <= K_COMPOSITE ? JV(s.slots[i], q.kind) : "null") + "]"; }
        o += "],\n\"microcontrollers\":[";
        for (size_t i = 0; i < v.mcs.size(); ++i) { auto& m = v.mcs[i]; o += (i ? ",\n" : "\n") + Fmt("{\"block\":%d,\"size\":[%d,%d],\"name\":", m.comp, m.w, m.l) + J(m.name) + ",\"elements\":["; for (size_t e = 0; e < m.elems.size(); ++e) { auto& x = m.elems[e]; o += (e ? ",{" : "{") + Fmt("\"id\":%d,\"type\":", x.id) + J(x.cls) + ",\"info\":" + J(x.info) + (x.script.empty() ? "" : ",\"script\":" + J(x.script)) + "}"; } o += "]}"; }
        o += "],\n\"problems\":["; for (size_t i = 0; i < s.problems.size(); ++i) o += (i ? ",\n" : "\n") + J(s.problems[i]); o += "]}";
    }
    return o + "}\n";
}
static std::string Now() { SYSTEMTIME t; GetSystemTime(&t); return Fmt("%04d-%02d-%02d %02d:%02d:%02d UTC", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond); }

// Every frame. Takes what is on screen anyway; nothing extra is read from the game.
static void Tick() {
    static double looked = -100, wrote = -1000; static const void* seen = nullptr; const double now = ImGui::GetTime(); if (now - looked < 1) return; looked = now;
    auto& L = gLast; const auto ov = Ov.view(); static const char* const kStates[] = {"no game", "game is starting", "loading", "running", "failed", "not loaded", "an older one is in the game"};
    L.running = S.proc && W.attached; L.status = S.status; if (ov.state != OverlayLoader::NO_GAME || L.overlay.empty()) { L.overlay = kStates[std::clamp((int)ov.state, 0, 6)]; L.overlayError = ov.error; } for (auto& g : Pages()) for (auto& p : g.pages) if (p.id == gPage) L.page = p.name;
    if (L.gpu.empty()) { IDXGIDevice* d = nullptr; IDXGIAdapter* a = nullptr; DXGI_ADAPTER_DESC q{}; if (gDev && SUCCEEDED(gDev->QueryInterface(IID_PPV_ARGS(&d))) && SUCCEEDED(d->GetAdapter(&a)) && SUCCEEDED(a->GetDesc(&q))) L.gpu = Narrow(q.Description); if (a) a->Release(); if (d) d->Release(); if (L.gpu.empty()) L.gpu = "?"; }
    if (L.running) {   // what the game was like stays as it is once the game is gone
        L.at = Now(); { SYSTEMTIME t; GetLocalTime(&t); wchar_t b[32] = L""; GetTimeFormatW(LOCALE_USER_DEFAULT, 0, &t, nullptr, b, 32); L.clock = Narrow(b); } L.exe = S.proc->exe; L.stamp = S.proc->stamp; if (const int b = OverlayLiveBuild(S.proc->pid); b >= 0) L.overlayBuild = b;
        if (S.snap && !S.snap->vehicles.empty()) { L.snap = S.snap; L.shifted = S.snap->layout.shifted; }
        if (S.live.veh) { L.veh = S.live.veh; L.slots = S.live.slots; L.bodies = S.live.bodies; L.name = VehName(*S.live.veh); L.problems.clear(); for (auto& p : S.problems) if (p.severity > 0 && L.problems.size() < 300) L.problems.push_back(p.what); }
    }
    if (!L.veh || gBusy || now - wrote < (seen == L.veh.get() ? 60 : 8) || !L.running) return;
    wrote = now; seen = L.veh.get(); gBusy = true; std::thread([s = L] { const std::string t = Json(s); { std::lock_guard<std::mutex> g(gFile); if (upd::WriteAll(Path(L"last_session.tmp"), t)) MoveFileExW(Path(L"last_session.tmp").c_str(), Path(L"last_session.json").c_str(), MOVEFILE_REPLACE_EXISTING); } gBusy = false; }).detach();
}
static void Closed() { std::lock_guard<std::mutex> g(gFile); DeleteFileW(Path(L"last_session.json").c_str()); DeleteFileW(Path(L"last_session.tmp").c_str()); }

// ---- when the program itself crashes: app_crash.dmp next to it. A second copy of the program writes it, because one that has crashed can get stuck doing so.
static wchar_t gHelper[2048];
static LONG WINAPI Crashed(EXCEPTION_POINTERS* e) {
    static LONG once = 0; if (InterlockedExchange(&once, 1)) return EXCEPTION_CONTINUE_SEARCH;
    static wchar_t line[2200]; swprintf(line, 2200, L"%ls --crashed %lu %lu %llu", gHelper, GetCurrentProcessId(), GetCurrentThreadId(), (unsigned long long)e); STARTUPINFOW si{}; si.cb = sizeof si; PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, line, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) WaitForSingleObject(pi.hProcess, 15000); return EXCEPTION_CONTINUE_SEARCH;
}
static int WriteDump(DWORD pid, DWORD thread, u64 at) {   // the second copy
    typedef BOOL(WINAPI* Fn)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE, PMINIDUMP_EXCEPTION_INFORMATION, PMINIDUMP_USER_STREAM_INFORMATION, PMINIDUMP_CALLBACK_INFORMATION);
    HMODULE m = LoadLibraryExW(L"dbghelp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); auto fn = m ? (Fn)(void*)GetProcAddress(m, "MiniDumpWriteDump") : nullptr; HANDLE p = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | PROCESS_DUP_HANDLE, FALSE, pid); if (!fn || !p) return 1;
    const std::wstring part = Path(L"app_crash.tmp"); HANDLE f = CreateFileW(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (f == INVALID_HANDLE_VALUE) return 1;
    MINIDUMP_EXCEPTION_INFORMATION x{thread, (EXCEPTION_POINTERS*)at, TRUE}; const BOOL ok = fn(p, pid, f, (MINIDUMP_TYPE)(MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithThreadInfo), at ? &x : nullptr, nullptr, nullptr); CloseHandle(f);
    if (ok) MoveFileExW(part.c_str(), Path(L"app_crash.dmp").c_str(), MOVEFILE_REPLACE_EXISTING); else DeleteFileW(part.c_str()); return !ok;
}
static void Watch() {   // at the start
    if (upd::Exists(Path(L"last_session.json"))) MoveFileExW(Path(L"last_session.json").c_str(), Path(L"crashed_session.json").c_str(), MOVEFILE_REPLACE_EXISTING);
    wchar_t me[1024]; if (GetModuleFileNameW(nullptr, me, 1024) < 1024) swprintf(gHelper, 2048, L"\"%ls\"", me);
    SetUnhandledExceptionFilter(Crashed); signal(SIGABRT, [](int) { RaiseException(0xE0AB0047, 0, 0, nullptr); });
}
}
