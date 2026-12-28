// Install.exe: one button that builds (if wanted), copies and starts SWQoL + Memory Live Editor, and shows every step.
// Building is left to build.bat, which also works without this window. This only runs it and reads what it prints.
#include <winsock2.h>
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <tlhelp32.h>
#include <d3d11.h>
#include <atomic>
#include <cstdarg>
#include <cmath>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include "update.h"

static const wchar_t* kApp = L"SWQoL + Memory Live Editor";
static const wchar_t* kExe = L"SWQoL + Memory Live Editor.exe"; static const wchar_t* kDll = L"SWOverlay.dll";
static ImFont *gHead, *gMono; static float gScale = 1;
static const ImVec4 cAccent(.43f, .69f, 1, 1), cDim(.54f, .57f, .61f, 1), cOk(.44f, .85f, .55f, 1), cBad(1, .45f, .42f, 1), cWarn(1, .76f, .36f, 1);

static std::string Narrow(const std::wstring& w) { std::string s(WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr), 0); WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], (int)s.size(), nullptr, nullptr); return s; }
static std::string Fmt(const char* f, ...) { char b[1024]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); return b; }
static bool IsFile(const std::wstring& p) { const DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
static bool IsFolder(const std::wstring& p) { const DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
static std::wstring Known(REFKNOWNFOLDERID id) { PWSTR p = nullptr; std::wstring s; if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) s = p; CoTaskMemFree(p); return s; }
static std::wstring Reason(DWORD e) { wchar_t* t = nullptr; FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, e, 0, (LPWSTR)&t, 0, nullptr); std::wstring s = t ? t : L"error " + std::to_wstring(e); LocalFree(t); while (!s.empty() && (s.back() == L'\n' || s.back() == L'\r' || s.back() == L' ')) s.pop_back(); return s; }

// ---- the steps, filled in by the worker and drawn by the window
enum State { WAITING, RUNNING, DONE, SKIPPED, FAILED };
enum { S_CHECK, S_UPDATE, S_GCC, S_RUST, S_OVERLAY, S_APP, S_COPY, S_LINKS, S_N };
struct Step { const char* name; float weight; State state = WAITING; float part = 0; std::string note; double began = 0, took = 0; bool used = true; };
static Step gStep[S_N] = {{"Look at this PC", 1}, {"Look for a newer version", 8}, {"Get the C++ compiler", 12}, {"Get the Rust compiler", 14}, {"Build the in-game overlay", 48}, {"Build the Live Editor", 18}, {"Copy the files", 3}, {"Make the shortcuts", 1}};
static std::mutex gMu; static std::vector<std::string> gLog; static std::string gError, gHint; static std::atomic<bool> gBusy{false}, gDone{false}, gStop{false}; static HANDLE gJob = nullptr; static std::thread gThread;
static std::wstring gFrom, gTo, gFiles; static bool gKeep = false; static std::string gNewer;   // gFiles: where the finished files are, gFrom or a newer release from GitHub
static bool gBuild = false, gDesk = true, gMenu = true, gStart = true;
static double Now() { static LARGE_INTEGER f; LARGE_INTEGER c; if (!f.QuadPart) QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart / f.QuadPart; }
static void Log(const std::string& s) { std::lock_guard<std::mutex> g(gMu); if (gLog.size() > 20000) gLog.erase(gLog.begin(), gLog.begin() + 5000); gLog.push_back(s); }
static void Begin(int i, const std::string& note = "") { std::lock_guard<std::mutex> g(gMu); auto& s = gStep[i]; s.state = RUNNING; s.part = 0; s.note = note; s.began = Now(); }
static void Note(int i, float part, const std::string& note) { std::lock_guard<std::mutex> g(gMu); auto& s = gStep[i]; if (part >= 0) s.part = std::max(s.part, std::min(part, 1.f)); if (!note.empty()) s.note = note; }
static void End(int i, State st, const std::string& note = "") { std::lock_guard<std::mutex> g(gMu); auto& s = gStep[i]; s.took = s.state == RUNNING ? Now() - s.began : 0; s.state = st; s.part = 1; s.note = note; }
static bool Fail(int i, const std::string& why, const std::string& hint = "") { End(i, FAILED); std::lock_guard<std::mutex> g(gMu); gError = why; gHint = hint; gLog.push_back("Stopped: " + why); return false; }

// ---- step 1
static std::vector<std::wstring> Folders(const std::wstring& in) { std::vector<std::wstring> r; WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW((in + L"\\*").c_str(), &f); if (h == INVALID_HANDLE_VALUE) return r; do if ((f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && f.cFileName[0] != L'.') r.push_back(in + L"\\" + f.cFileName); while (FindNextFileW(h, &f)); FindClose(h); return r; }
static std::wstring Parent(const std::wstring& p) { const size_t i = p.find_last_of(L"\\/"); return i == std::wstring::npos ? p : p.substr(0, i); }
static std::wstring gTools;   // compilers from an earlier version next to this one, so they don't have to be downloaded again
static bool Check() {
    Begin(S_CHECK);
    if (gBuild) {
        for (auto f : {L"build.bat", L"src\\main.cpp", L"imgui\\imgui.cpp", L"zydis\\Zydis.c", L"overlay\\Cargo.toml"}) if (!IsFile(gFrom + L"\\" + f)) return Fail(S_CHECK, "The source code is not complete: " + Narrow(f) + " is missing.", "Extract the whole zip again and start Install.exe from the extracted folder.");
        gTools.clear(); if (!IsFile(gFrom + L"\\tools\\w64devkit.ok")) for (auto& d : Folders(Parent(gFrom))) if (IsFile(d + L"\\tools\\w64devkit.ok") && IsFile(d + L"\\tools\\rust.ok")) { gTools = d + L"\\tools"; Log("Using the compilers in " + Narrow(gTools)); break; }
        ULARGE_INTEGER free{}; const bool have = !gTools.empty() || IsFile(gFrom + L"\\tools\\rust.ok"); if (GetDiskFreeSpaceExW(gFrom.c_str(), &free, nullptr, nullptr) && free.QuadPart < (have ? 1ull : 3ull) << 30) return Fail(S_CHECK, Fmt("Not enough space on this drive: %.1f GB are free and it needs %d GB.", free.QuadPart / 1073741824.0, have ? 1 : 3), "Delete something, or extract the folder on another drive.");
        FILE* f = _wfopen((gFrom + L"\\setup_test.tmp").c_str(), L"wb"); if (!f) return Fail(S_CHECK, "This folder can't be written to.", "Extract the zip to a normal folder such as Downloads. Don't start it from inside the zip."); fclose(f); DeleteFileW((gFrom + L"\\setup_test.tmp").c_str());
    } else for (auto f : {kExe, kDll}) if (!IsFile(gFrom + L"\\" + f)) return Fail(S_CHECK, Narrow(f) + " is not in this folder.", f == kDll ? "Antivirus software often removes files that load into a game. \"Build and install\" makes a new one from the source code on your PC." : "Extract the whole zip again and start Install.exe from the extracted folder.");
    End(S_CHECK, DONE, gBuild ? (gTools.empty() ? "ready to build" : "compilers from an earlier version found") : "all files are here"); return true;
}

// ---- the option to stay up to date: a line in the settings of the Live Editor
static bool KeepIn(const std::wstring& folder) { const std::string s = "\n" + upd::ReadAll(folder + L"\\settings.txt"); return s.find("\nautoupdate 1") != std::string::npos; }
static void SetKeep() {
    const std::wstring p = gTo + L"\\settings.txt"; std::string s = upd::ReadAll(p), o; for (size_t i = 0; i < s.size();) { size_t e = s.find('\n', i); if (e == std::string::npos) e = s.size(); if (s.compare(i, 11, "autoupdate ") && e > i) o += s.substr(i, e - i) + "\n"; i = e + 1; }
    if (gKeep || !s.empty()) upd::WriteAll(p, o + (gKeep ? "autoupdate 1\n" : "autoupdate 0\n")); if (!gNewer.empty()) upd::WriteAll(gTo + L"\\last_update.txt", gNewer);
}
static void Newest() {   // never a reason to stop: without GitHub it installs what is here
    typedef upd::Updater U; Begin(S_UPDATE, "asking GitHub"); static U u; u.start(L"", ""); while (u.busy()) { Sleep(40); if (u.state == U::LOADING) Note(S_UPDATE, u.percent / 100.f, "downloading version " + u.tag() + Fmt(", %d%%", u.percent.load())); }
    if (u.state == U::LOADED) { gFiles = u.folder(); gNewer = u.tag(); Log("Version " + gNewer + " from GitHub"); End(S_UPDATE, DONE, "version " + gNewer); } else if (u.state == U::NEWEST) End(S_UPDATE, DONE, "this is the newest one"); else { Log("GitHub: " + u.error()); End(S_UPDATE, SKIPPED, "no answer from GitHub, using the files here"); }
}

// ---- steps 2 to 5: build.bat
static bool Build() {
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE}; HANDLE rd, wr; if (!CreatePipe(&rd, &wr, &sa, 1 << 16)) return Fail(S_GCC, "Could not start the build."); SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{}; si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW; si.hStdOutput = si.hStdError = wr; si.hStdInput = nul; si.wShowWindow = SW_HIDE; PROCESS_INFORMATION pi{};
    wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH); std::wstring cmd = L"\"" + std::wstring(sys) + L"\\cmd.exe\" /d /c .\\build.bat";   // from its own folder, so that no character in the path matters
    SetEnvironmentVariableW(L"NOPAUSE", L"1"); SetEnvironmentVariableW(L"CARGO_TERM_COLOR", L"never"); SetEnvironmentVariableW(L"RUSTUP_TERM_COLOR", L"never"); SetEnvironmentVariableW(L"SWTOOLS", gTools.empty() ? nullptr : gTools.c_str());
    const BOOL ok = CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, gFrom.c_str(), &si, &pi); const DWORD err = GetLastError(); CloseHandle(wr); if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) { CloseHandle(rd); return Fail(S_GCC, "Could not start build.bat: " + Narrow(Reason(err))); }
    AssignProcessToJobObject(gJob, pi.hProcess); ResumeThread(pi.hThread); CloseHandle(pi.hThread);
    int at = S_GCC, crates = 0; Begin(at); std::string line, last; bool unpack = false; const char* gone = "already here";
    auto to = [&](int next) { if (next == at) return; while (at < next) { End(at, gStep[at].state == RUNNING && !(at <= S_RUST && !unpack && gStep[at].part == 0) ? DONE : SKIPPED, gStep[at].part == 0 && at <= S_RUST ? gone : ""); ++at; if (at < next) Begin(at); } Begin(at); unpack = false; };
    auto take = [&](const std::string& l, bool whole) {
        const size_t b = l.find_first_not_of(" \t"); if (b == std::string::npos) return; const std::string t = l.substr(b);
        if (whole) { Log(l); last = t; }
        if (!t.compare(0, 7, "=== Get")) { if (t.find("Rust") != std::string::npos) to(S_RUST); Note(at, .01f, "downloading"); return; }
        if (!t.compare(0, 9, "=== Build")) { to(t.find("SWOverlay") != std::string::npos ? S_OVERLAY : S_APP); Note(at, .01f, "starting"); return; }
        if (at == S_GCC && !t.compare(0, 9, "Unpacking")) { unpack = true; Note(at, .75f, "unpacking"); return; }
        if (at <= S_RUST && isdigit((unsigned char)t[0])) { int p = atoi(t.c_str()); if (p >= 0 && p <= 100 && t.find_first_not_of("0123456789") != std::string::npos && t[t.find_first_not_of("0123456789")] == ' ') Note(at, at == S_GCC ? p * .0075f : p * .001f, p == 100 ? "checking the download" : Fmt("downloading, %d%%", p)); return; }
        if (at == S_RUST) { const char* say = strstr(t.c_str(), "component"); if (say && (strstr(t.c_str(), "downloading") || strstr(t.c_str(), "installing"))) { static const char* parts[] = {"cargo", "rust-std", "rust-mingw", "rustc"}; int k = strstr(t.c_str(), "installing") ? 4 : 0; for (int i = 0; i < 4; ++i) if (strstr(say, parts[i])) k += i; Note(at, .1f + k * .11f, std::string(k >= 4 ? "installing " : "downloading ") + (strchr(say, ' ') ? strchr(say, ' ') + 1 : "")); } return; }
        if (at == S_OVERLAY && !t.compare(0, 10, "Compiling ")) { ++crates; Note(at, crates / 72.f * .8f, "compiling " + t.substr(10, t.find(' ', 10) - 10)); }
    };
    char buf[4096]; DWORD n; bool cr = false;   // \r alone: a progress line that is written over
    while (ReadFile(rd, buf, sizeof buf, &n, nullptr) && n) for (DWORD i = 0; i < n; ++i) { const char c = buf[i]; if (c == '\n') { take(line, true); line.clear(); cr = false; } else if (c == '\r') cr = true; else { if (cr) { take(line, false); line.clear(); cr = false; } line += c; } }
    if (!line.empty()) take(line, true); CloseHandle(rd); WaitForSingleObject(pi.hProcess, INFINITE); DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code); CloseHandle(pi.hProcess);
    if (gStop) return Fail(at, "Stopped.");
    if (code) {
        std::string why, hint; { std::lock_guard<std::mutex> g(gMu); for (size_t i = gLog.size(); i-- > 0 && gLog.size() - i < 400;) { auto& l = gLog[i]; if (l.find("error") != std::string::npos || l.find("Download failed") != std::string::npos || l.find("is in use") != std::string::npos || l.find("not the expected file") != std::string::npos) { why = l; if (l.find("error[") != std::string::npos || l.find("Download") != std::string::npos || l.find("in use") != std::string::npos) break; } } }
        if (why.find("Download") != std::string::npos || why.find("curl") != std::string::npos) hint = "Check your internet connection, then press Try again. It goes on where it stopped."; else if (why.find("in use") != std::string::npos) hint = "Close the game and the Live Editor, then press Try again."; else hint = "The reason is in the details below. The next try goes on where this one stopped.";
        return Fail(at, why.empty() ? "The build stopped with an error." : why, hint);
    }
    to(S_APP); End(S_APP, DONE); return IsFile(gFrom + L"\\" + kExe) && IsFile(gFrom + L"\\" + kDll) ? true : Fail(S_APP, "The build ended, but the new files are not there.", "Antivirus software may have removed them. Allow this folder in it, then press Try again.");
}

// ---- step 6
static bool Put(const std::wstring& from, const std::wstring& to, std::string& why) {   // a file in use can't be replaced, but it can be renamed
    if (CopyFileW(from.c_str(), to.c_str(), FALSE)) { SetFileAttributesW(to.c_str(), FILE_ATTRIBUTE_NORMAL); return true; }
    const std::wstring old = to + L".old"; DeleteFileW(old.c_str()); if (MoveFileW(to.c_str(), old.c_str()) && CopyFileW(from.c_str(), to.c_str(), FALSE)) return true;
    why = Narrow(to) + ": " + Narrow(Reason(GetLastError())); return false;
}
static bool PutFolder(const std::wstring& from, const std::wstring& to, std::string& why, int& n) {
    CreateDirectoryW(to.c_str(), nullptr); WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW((from + L"\\*").c_str(), &f); if (h == INVALID_HANDLE_VALUE) return true; bool ok = true;
    do { if (f.cFileName[0] == L'.') continue; const std::wstring a = from + L"\\" + f.cFileName, b = to + L"\\" + f.cFileName; if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ok = PutFolder(a, b, why, n); else { ok = Put(a, b, why); ++n; } } while (ok && FindNextFileW(h, &f)); FindClose(h); return ok;
}
static bool Copy() {
    Begin(S_COPY); if (!_wcsicmp(gFiles.c_str(), gTo.c_str())) { SetKeep(); End(S_COPY, SKIPPED, "stays in this folder"); return true; }
    if (SHCreateDirectoryExW(nullptr, gTo.c_str(), nullptr) && !IsFolder(gTo)) return Fail(S_COPY, "Could not make the folder " + Narrow(gTo), "Choose another folder.");
    std::string why; int n = 0;
    for (auto f : {kExe, kDll, L"README.md"}) { if (!IsFile(gFiles + L"\\" + f)) continue; Note(S_COPY, n / 12.f, Narrow(f)); if (!Put(gFiles + L"\\" + f, gTo + L"\\" + f, why)) return Fail(S_COPY, why, "Close the Live Editor and the game, then press Try again."); ++n; }
    if (!PutFolder((IsFolder(gFiles + L"\\docs") ? gFiles : gFrom) + L"\\docs", gTo + L"\\docs", why, n)) return Fail(S_COPY, why);
    // settings of an earlier version, only where there are none yet
    int kept = 0; std::vector<std::wstring> before{gFrom}; for (auto& d : Folders(Parent(gFrom))) if (IsFile(d + L"\\SWMemDebugger.exe") || IsFile(d + L"\\" + kExe)) before.push_back(d);
    for (auto f : {L"settings.txt", L"http_listeners.txt", L"function_names.txt", L"overlay_manual.txt", L"game_folder.txt", L"workshop_names.txt"}) if (!IsFile(gTo + L"\\" + f)) for (auto& d : before) if (_wcsicmp(d.c_str(), gTo.c_str()) && CopyFileW((d + L"\\" + f).c_str(), (gTo + L"\\" + f).c_str(), TRUE)) { ++kept; Log("Kept " + Narrow(f) + " from " + Narrow(d)); break; }
    SetKeep();
    Log(Fmt("%d files copied to ", n) + Narrow(gTo)); End(S_COPY, DONE, Fmt("%d files%s", n, kept ? ", your old settings came along" : "")); return true;
}

// ---- step 7
static std::wstring LinkAt(bool desk) { return Known(desk ? FOLDERID_Desktop : FOLDERID_Programs) + L"\\" + kApp + L".lnk"; }
static bool Link(const std::wstring& at) {
    IShellLinkW* l = nullptr; IPersistFile* f = nullptr; if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&l)))) return false;
    l->SetPath((gTo + L"\\" + kExe).c_str()); l->SetWorkingDirectory(gTo.c_str()); l->SetDescription(kApp); bool ok = SUCCEEDED(l->QueryInterface(IID_PPV_ARGS(&f))) && SUCCEEDED(f->Save(at.c_str(), TRUE)); if (f) f->Release(); l->Release(); return ok;
}
static bool Links() {
    if (!gDesk && !gMenu) { End(S_LINKS, SKIPPED, "not wanted"); return true; } Begin(S_LINKS); std::string s; for (bool desk : {true, false}) if (desk ? gDesk : gMenu) { const bool ok = Link(LinkAt(desk)); s += (s.empty() ? "" : ", ") + std::string(desk ? "desktop" : "start menu") + (ok ? "" : " failed"); Log((ok ? "Shortcut: " : "No shortcut: ") + Narrow(LinkAt(desk))); }
    End(S_LINKS, DONE, s); return true;
}
static bool Running(const wchar_t* exe, const wchar_t* module) {
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0); if (s == INVALID_HANDLE_VALUE) return false; PROCESSENTRY32W p{}; p.dwSize = sizeof p; bool r = false;
    for (BOOL ok = Process32FirstW(s, &p); ok && !r; ok = Process32NextW(s, &p)) { if (_wcsicmp(p.szExeFile, exe)) continue; if (!module) { r = true; break; } HANDLE m = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, p.th32ProcessID); if (m == INVALID_HANDLE_VALUE) continue; MODULEENTRY32W q{}; q.dwSize = sizeof q; for (BOOL k = Module32FirstW(m, &q); k && !r; k = Module32NextW(m, &q)) r = !_wcsicmp(q.szModule, module); CloseHandle(m); }
    CloseHandle(s); return r;
}
static void StartApp() { ShellExecuteW(nullptr, L"open", (gTo + L"\\" + kExe).c_str(), nullptr, gTo.c_str(), SW_SHOWNORMAL); }
static void Work() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); bool ok = Check(); gFiles = gFrom; gNewer.clear(); if (ok && gKeep && !gBuild) Newest(); if (ok && gBuild) ok = Build(); if (ok) ok = Copy(); if (ok) ok = Links();
    if (ok) { { std::lock_guard<std::mutex> g(gMu); gHint = Running(L"stormworks64.exe", kDll) ? "The game is running with the overlay it loaded earlier. Restart the game to get the new one." : Running(kExe, nullptr) || Running(L"SWMemDebugger.exe", nullptr) ? "The Live Editor was still open. Close the old window, it is the earlier version." : ""; } gDone = true; if (gStart) StartApp(); }
    CoUninitialize(); gBusy = false;
}
static void Go(bool build) {
    if (gBusy) return; if (gThread.joinable()) gThread.join(); gBuild = build; gDone = gStop = false; { std::lock_guard<std::mutex> g(gMu); gError.clear(); gHint.clear(); gLog.clear(); for (int i = 0; i < S_N; ++i) { gStep[i].state = WAITING; gStep[i].part = 0; gStep[i].note.clear(); gStep[i].took = 0; gStep[i].used = i == S_UPDATE ? gKeep && !build : build || i < S_GCC || i > S_APP; } } gBusy = true; gThread = std::thread(Work);
}
static std::string Remove() {   // what was copied, and nothing else: settings and exports stay
    int n = 0; for (bool d : {true, false}) DeleteFileW(LinkAt(d).c_str()); std::vector<std::wstring> l; l.push_back(gTo + L"\\last_update.txt"); for (auto f : {kExe, kDll, L"README.md"}) { l.push_back(gTo + L"\\" + f); l.push_back(gTo + L"\\" + f + L".old"); }
    for (auto dir : {L"\\docs\\images", L"\\docs"}) { WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW((gFrom + dir + L"\\*").c_str(), &f); if (h != INVALID_HANDLE_VALUE) { do if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) l.push_back(gTo + dir + L"\\" + f.cFileName); while (FindNextFileW(h, &f)); FindClose(h); } }
    bool all = true; for (auto& f : l) if (IsFile(f)) { if (DeleteFileW(f.c_str())) ++n; else all = false; } for (auto dir : {L"\\docs\\images", L"\\docs", L""}) RemoveDirectoryW((gTo + dir).c_str());
    return !all ? "Some files are in use. Close the Live Editor and the game, then remove it again." : IsFolder(gTo) ? "Removed. Your settings are still in the folder." : Fmt("Removed, %d files.", n);
}

// ---- the window
static ID3D11Device* gDev; static ID3D11DeviceContext* gCtx; static IDXGISwapChain* gSwap; static ID3D11RenderTargetView* gRtv; static UINT gRW, gRH; static HWND gWnd;
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
static void MakeRtv() { ID3D11Texture2D* b = nullptr; gSwap->GetBuffer(0, IID_PPV_ARGS(&b)); if (b) { gDev->CreateRenderTargetView(b, nullptr, &gRtv); b->Release(); } }
static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (ImGui_ImplWin32_WndProcHandler(h, m, w, l)) return 1;
    if (m == WM_SIZE && w != SIZE_MINIMIZED) { gRW = LOWORD(l); gRH = HIWORD(l); return 0; }
    if (m == WM_GETMINMAXINFO) { ((MINMAXINFO*)l)->ptMinTrackSize = {(LONG)(640 * gScale), (LONG)(560 * gScale)}; return 0; }
    if (m == WM_CLOSE && gBusy && gBuild && MessageBoxW(h, L"It is still building. Stop it and close?\n\nThe next start goes on where it stopped.", kApp, MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;
    if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(h, m, w, l);
}
static void Icon(State s, float part) {
    const float r = ImGui::GetFontSize() * .62f; const ImVec2 p = ImGui::GetCursorScreenPos(), c(p.x + r, p.y + ImGui::GetFrameHeight() / 2); auto* d = ImGui::GetWindowDrawList(); const ImU32 col = ImGui::GetColorU32(s == DONE ? cOk : s == FAILED ? cBad : s == RUNNING ? cAccent : ImVec4(.27f, .3f, .34f, 1)); const float w = 2.2f * gScale;
    if (s == DONE) { d->AddCircleFilled(c, r, col); const ImVec2 k[] = {{c.x - r * .45f, c.y}, {c.x - r * .1f, c.y + r * .38f}, {c.x + r * .48f, c.y - r * .36f}}; d->AddPolyline(k, 3, IM_COL32(15, 17, 20, 255), 0, w); }
    else if (s == FAILED) { d->AddCircleFilled(c, r, col); const float q = r * .36f; d->AddLine({c.x - q, c.y - q}, {c.x + q, c.y + q}, IM_COL32(15, 17, 20, 255), w); d->AddLine({c.x - q, c.y + q}, {c.x + q, c.y - q}, IM_COL32(15, 17, 20, 255), w); }
    else if (s == SKIPPED) { d->AddCircle(c, r * .92f, col, 0, w); d->AddLine({c.x - r * .4f, c.y}, {c.x + r * .4f, c.y}, col, w); }
    else { d->AddCircle(c, r * .92f, ImGui::GetColorU32(ImVec4(.27f, .3f, .34f, 1)), 0, w); if (s == RUNNING) { const float a = part > .02f ? -1.5708f : (float)ImGui::GetTime() * 5; d->PathArcTo(c, r * .92f, a, a + (part > .02f ? part * 6.2832f : 1.7f)); d->PathStroke(col, 0, w * 1.4f); } }
    ImGui::Dummy(ImVec2(r * 2, ImGui::GetFrameHeight()));
}
static bool Big(const char* id, const char* head, const char* text, bool main, float width) {
    const float fs = ImGui::GetFontSize(); const ImVec2 p = ImGui::GetCursorScreenPos(), size(width, fs * 5.9f); const bool hit = ImGui::InvisibleButton(id, size); const bool over = ImGui::IsItemHovered(); auto* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, ImVec2(p.x + size.x, p.y + size.y), ImGui::GetColorU32(main ? (over ? ImVec4(.24f, .44f, .7f, 1) : ImVec4(.19f, .36f, .58f, 1)) : (over ? ImVec4(.16f, .18f, .21f, 1) : ImVec4(.12f, .135f, .155f, 1))), 8 * gScale); d->AddRect(p, ImVec2(p.x + size.x, p.y + size.y), ImGui::GetColorU32(main ? cAccent : ImVec4(.22f, .25f, .29f, 1)), 8 * gScale);
    d->AddText(gHead, gHead->FontSize, ImVec2(p.x + fs, p.y + fs * .7f), IM_COL32(240, 243, 247, 255), head); d->AddText(ImGui::GetFont(), fs, ImVec2(p.x + fs, p.y + fs * 2.45f), main ? IM_COL32(205, 220, 240, 255) : IM_COL32(150, 157, 167, 255), text, nullptr, size.x - fs * 2); if (over) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); return hit;
}
static void Choose() { IFileOpenDialog* d = nullptr; if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return; DWORD o = 0; d->GetOptions(&o); d->SetOptions(o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM); d->SetTitle(L"Install into this folder"); if (SUCCEEDED(d->Show(gWnd))) { IShellItem* i = nullptr; if (SUCCEEDED(d->GetResult(&i))) { PWSTR p = nullptr; if (SUCCEEDED(i->GetDisplayName(SIGDN_FILESYSPATH, &p))) { gTo = p; const size_t n = wcslen(kApp); if (gTo.size() < n || _wcsicmp(gTo.c_str() + gTo.size() - n, kApp)) gTo += (gTo.back() == L'\\' ? L"" : L"\\") + std::wstring(kApp); } CoTaskMemFree(p); i->Release(); } } d->Release(); }
static bool gAgain = false;   // started from the main loop, after the frame has let go of the lock
static std::string TimeText(double t) { return t < 1 ? "" : t < 60 ? Fmt("%.0f s", t) : Fmt("%d min %02d s", (int)t / 60, (int)t % 60); }
static void Frame() {
    const ImGuiViewport* vp = ImGui::GetMainViewport(); ImGui::SetNextWindowPos(vp->WorkPos); ImGui::SetNextWindowSize(vp->WorkSize); ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(26 * gScale, 20 * gScale)); ImGui::Begin("s", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings); ImGui::PopStyleVar();
    const float fs = ImGui::GetFontSize(), w = ImGui::GetContentRegionAvail().x; static bool details = false; static std::string removed; const bool begun = gBusy || gDone || gStep[0].state != WAITING; static bool installed = IsFile(gTo + L"\\" + kExe);
    ImGui::PushFont(gHead); ImGui::TextUnformatted("SWQoL + Memory Live Editor"); ImGui::PopFont(); ImGui::TextColored(cDim, "Version " APP_VERSION ", for Stormworks v1.15.33"); ImGui::Dummy(ImVec2(0, fs * .4f));
    if (!begun) {
        const float half = (w - fs * .8f) / 2; if (Big("i", installed ? "Update" : "Install", "Uses the finished files in this folder. Takes a second.", true, half)) Go(false); ImGui::SameLine(0, fs * .8f); if (Big("b", "Build and install", "Compiles the source code on this PC. The first time takes 5 to 15 minutes and 3 GB.", false, half)) Go(true);
        ImGui::Dummy(ImVec2(0, fs * .5f)); ImGui::TextColored(cDim, "Into"); ImGui::SameLine(); std::string t = Narrow(gTo); while (ImGui::CalcTextSize(t.c_str()).x > w - fs * 9 && t.size() > 8) t = "..." + t.substr(8); ImGui::TextUnformatted(t.c_str()); if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Narrow(gTo).c_str()); ImGui::SameLine(); if (ImGui::SmallButton("Change...")) { Choose(); installed = IsFile(gTo + L"\\" + kExe); if (installed) gKeep = KeepIn(gTo); }
        ImGui::Checkbox("Shortcut on the desktop", &gDesk); ImGui::SameLine(0, fs); ImGui::Checkbox("In the start menu", &gMenu); ImGui::SameLine(0, fs); ImGui::Checkbox("Start it when done", &gStart);
        ImGui::Checkbox("Update by itself from GitHub", &gKeep); if (ImGui::IsItemHovered()) ImGui::SetTooltip("Takes the newest release from GitHub now, and looks for a newer one\nevery time the Live Editor starts. You can switch it off in its settings.\n\ngithub.com/" APP_REPO);
        ImGui::Dummy(ImVec2(0, fs * .4f)); ImGui::PushStyleColor(ImGuiCol_Text, cDim); ImGui::PushTextWrapPos(0); ImGui::Bullet(); ImGui::SameLine(); ImGui::TextUnformatted("No administrator rights, nothing goes into the game's folder."); ImGui::Bullet(); ImGui::SameLine(); ImGui::TextUnformatted("Settings of an earlier version are kept."); ImGui::Bullet(); ImGui::SameLine(); ImGui::TextUnformatted("The compilers go into the \"tools\" folder here. Nothing is installed in Windows."); ImGui::PopTextWrapPos(); ImGui::PopStyleColor();
        if (installed) { ImGui::Dummy(ImVec2(0, fs * .4f)); ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0)); if (ImGui::Button("Remove it from this PC")) ImGui::OpenPopup("rm"); ImGui::PopStyleColor(); if (ImGui::BeginPopup("rm")) { ImGui::TextUnformatted("Removes the program and its shortcuts. Your settings stay."); if (ImGui::Button("Remove")) { removed = Remove(); installed = IsFile(gTo + L"\\" + kExe); ImGui::CloseCurrentPopup(); } ImGui::EndPopup(); } }
        if (!removed.empty()) ImGui::TextColored(cWarn, "%s", removed.c_str()); ImGui::End(); return;
    }
    std::lock_guard<std::mutex> g(gMu); float all = 0, have = 0; const Step* now = nullptr;
    for (auto& s : gStep) { if (!s.used) continue; if (s.state == RUNNING) { now = &s; if (&s == &gStep[S_APP]) { const double t = Now() - s.began; s.part = std::max(s.part, float(.95 * (1 - exp(-t / 45)))); if (s.note == "starting") s.note = "compiling"; } if (&s == &gStep[S_OVERLAY] && s.part >= .78f) s.note = "putting it together"; } all += s.weight; have += s.weight * (s.state == DONE || s.state == SKIPPED ? 1 : s.state == RUNNING ? s.part : 0); }
    static float shown = 0; const float want = gDone ? 1 : all > 0 ? have / all : 0; shown = want < shown ? want : shown + (want - shown) * std::min(1.f, ImGui::GetIO().DeltaTime * 6);
    for (auto& s : gStep) {
        if (!s.used) continue; Icon(s.state, s.part); ImGui::SameLine(0, fs * .7f); ImGui::AlignTextToFramePadding(); ImGui::TextColored(s.state == WAITING || s.state == SKIPPED ? cDim : s.state == FAILED ? cBad : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%s", s.name); if (!s.note.empty()) { ImGui::SameLine(fs * 16); ImGui::TextColored(cDim, "%s", s.note.c_str()); }
        const std::string t = TimeText(s.state == RUNNING ? Now() - s.began : s.took); if (!t.empty()) { ImGui::SameLine(w - ImGui::CalcTextSize(t.c_str()).x); ImGui::TextColored(cDim, "%s", t.c_str()); }
    }
    ImGui::Dummy(ImVec2(0, fs * .3f)); { const ImVec2 p = ImGui::GetCursorScreenPos(); const float h = fs * .55f; auto* d = ImGui::GetWindowDrawList(); d->AddRectFilled(p, ImVec2(p.x + w, p.y + h), IM_COL32(35, 40, 46, 255), h / 2); if (shown > .01f) d->AddRectFilled(p, ImVec2(p.x + std::max(h, w * shown), p.y + h), ImGui::GetColorU32(!gError.empty() ? cBad : gDone ? cOk : cAccent), h / 2); ImGui::Dummy(ImVec2(w, h)); }
    ImGui::Dummy(ImVec2(0, fs * .2f)); ImGui::PushTextWrapPos(0);
    if (gDone) { ImGui::PushFont(gHead); ImGui::TextColored(cOk, "Done"); ImGui::PopFont(); ImGui::TextUnformatted(gStart ? "The Live Editor is starting. The overlay loads by itself once the game runs." : "Everything is in place."); if (!gHint.empty()) ImGui::TextColored(cWarn, "%s", gHint.c_str()); }
    else if (!gError.empty()) { ImGui::TextColored(cBad, "%s", gError.c_str()); if (!gHint.empty()) ImGui::TextUnformatted(gHint.c_str()); }
    else if (now) ImGui::TextColored(cDim, "%.0f%%   You can use the PC meanwhile.", shown * 100);
    ImGui::PopTextWrapPos(); ImGui::Dummy(ImVec2(0, fs * .2f)); bool again = false, copy = false;
    if (gDone) { if (ImGui::Button(gStart ? "Start it again" : "Start", ImVec2(fs * 8, 0))) StartApp(); ImGui::SameLine(); if (ImGui::Button("Open the folder", ImVec2(fs * 9, 0))) ShellExecuteW(nullptr, L"open", gTo.c_str(), nullptr, nullptr, SW_SHOWNORMAL); ImGui::SameLine(); if (ImGui::Button("Close", ImVec2(fs * 6, 0))) PostMessageW(gWnd, WM_CLOSE, 0, 0); ImGui::SameLine(); }
    else if (!gError.empty() && !gBusy) { again = ImGui::Button("Try again", ImVec2(fs * 8, 0)); ImGui::SameLine(); if (!gBuild) { if (ImGui::Button("Build and install instead")) { again = true; gBuild = true; } ImGui::SameLine(); } }
    else if (gBusy && gBuild) { if (ImGui::Button("Stop", ImVec2(fs * 6, 0))) { gStop = true; TerminateJobObject(gJob, 1); } ImGui::SameLine(); }
    if (!gLog.empty()) { const bool open = !gError.empty() && gBuild; if (!open && ImGui::Button(details ? "Hide details" : "Show details")) details = !details; if (details || open) { if (!open) ImGui::SameLine(); copy = ImGui::Button("Copy"); } }
    if (copy) { std::string s; for (auto& l : gLog) s += l + "\r\n"; ImGui::SetClipboardText(s.c_str()); }
    if (details || (!gError.empty() && gBuild)) { ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(.043f, .05f, .058f, 1)); ImGui::BeginChild("log", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar); ImGui::PopStyleColor(); if (gMono) ImGui::PushFont(gMono); ImGuiListClipper c; c.Begin((int)gLog.size()); while (c.Step()) for (int i = c.DisplayStart; i < c.DisplayEnd; ++i) { const bool bad = gLog[i].find("error") != std::string::npos; ImGui::TextColored(bad ? cBad : cDim, "%s", gLog[i].c_str()); } if (gMono) ImGui::PopFont(); if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4) ImGui::SetScrollHereY(1); ImGui::EndChild(); }
    ImGui::End(); if (again) gAgain = true;
}
static void Look() {
    auto& s = ImGui::GetStyle(); s = ImGuiStyle(); ImGui::StyleColorsDark(); s.WindowRounding = 0; s.ChildRounding = 6; s.FrameRounding = 5; s.PopupRounding = 7; s.WindowBorderSize = 0; s.FramePadding = ImVec2(10, 5); s.ItemSpacing = ImVec2(8, 7); s.ScrollbarSize = 11; auto C = [&](int i, int r, int g, int b) { s.Colors[i] = ImVec4(r / 255.f, g / 255.f, b / 255.f, 1); };
    C(ImGuiCol_Text, 228, 231, 235); C(ImGuiCol_WindowBg, 15, 17, 20); C(ImGuiCol_PopupBg, 27, 30, 35); C(ImGuiCol_Border, 41, 46, 53); C(ImGuiCol_FrameBg, 35, 40, 46); C(ImGuiCol_FrameBgHovered, 43, 49, 57); C(ImGuiCol_FrameBgActive, 50, 57, 66); C(ImGuiCol_Button, 36, 41, 47); C(ImGuiCol_ButtonHovered, 47, 53, 61); C(ImGuiCol_ButtonActive, 57, 64, 74); C(ImGuiCol_ScrollbarGrab, 52, 58, 67); s.Colors[ImGuiCol_CheckMark] = cAccent; s.Colors[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0); s.ScaleAllSizes(gScale);
    auto& io = ImGui::GetIO(); wchar_t win[MAX_PATH]; GetWindowsDirectoryW(win, MAX_PATH); auto add = [&](std::initializer_list<const wchar_t*> l, float size) -> ImFont* { for (auto f : l) { const std::wstring p = std::wstring(win) + L"\\Fonts\\" + f; if (IsFile(p)) return io.Fonts->AddFontFromFileTTF(Narrow(p).c_str(), size * gScale); } return nullptr; };
    if (!add({L"segoeui.ttf"}, 17)) io.Fonts->AddFontDefault(); gHead = add({L"seguisb.ttf", L"segoeuib.ttf", L"segoeui.ttf"}, 23); if (!gHead) gHead = io.Fonts->Fonts[0]; gMono = add({L"consola.ttf"}, 13);
}
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); wchar_t me[32768]; GetModuleFileNameW(nullptr, me, 32768); gFrom = Parent(me); gTo = Known(FOLDERID_LocalAppData) + L"\\Programs\\" + kApp; int argc = 0, now = 0; LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; i < argc; ++i) { if (!wcscmp(argv[i], L"--install")) now = 1; if (!wcscmp(argv[i], L"--build")) now = 2; if (!wcscmp(argv[i], L"--to") && i + 1 < argc) gTo = argv[++i]; if (!wcscmp(argv[i], L"--no-start")) gStart = false; }
    gKeep = KeepIn(gTo);
    // Everything the build starts ends with this window.
    gJob = CreateJobObjectW(nullptr, nullptr); JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{}; li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE; SetInformationJobObject(gJob, JobObjectExtendedLimitInformation, &li, sizeof li);
    ImGui_ImplWin32_EnableDpiAwareness(); gScale = ImGui_ImplWin32_GetDpiScaleForMonitor(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY)); WNDCLASSEXW wc = {sizeof wc, CS_CLASSDC, WndProc, 0, 0, inst, LoadIconW(inst, MAKEINTRESOURCEW(1)), LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr, L"SWLiveEditorSetup", nullptr}; RegisterClassExW(&wc);
    const int ww = (int)(760 * gScale), wh = (int)(580 * gScale); gWnd = CreateWindowW(wc.lpszClassName, L"Install SWQoL + Memory Live Editor", WS_OVERLAPPEDWINDOW, (GetSystemMetrics(SM_CXSCREEN) - ww) / 2, (GetSystemMetrics(SM_CYSCREEN) - wh) / 2, ww, wh, nullptr, nullptr, inst, nullptr);
    DXGI_SWAP_CHAIN_DESC sd{}; sd.BufferCount = 2; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.OutputWindow = gWnd; sd.SampleDesc.Count = 1; sd.Windowed = TRUE; D3D_FEATURE_LEVEL fl, want[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, want, 2, D3D11_SDK_VERSION, &sd, &gSwap, &gDev, &fl, &gCtx); if (FAILED(hr)) hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, want, 2, D3D11_SDK_VERSION, &sd, &gSwap, &gDev, &fl, &gCtx);
    if (FAILED(hr)) { MessageBoxW(nullptr, L"Direct3D 11 could not be started. Copy the folder where you want it and start the Live Editor from there.", kApp, MB_ICONERROR); return 1; }
    MakeRtv(); ShowWindow(gWnd, SW_SHOWDEFAULT); UpdateWindow(gWnd); ImGui::CreateContext(); ImGui::GetIO().IniFilename = nullptr; Look(); ImGui_ImplWin32_Init(gWnd); ImGui_ImplDX11_Init(gDev, gCtx); if (now) Go(now == 2);
    for (bool run = true; run;) {
        MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); if (msg.message == WM_QUIT) run = false; } if (!run) break; if (IsIconic(gWnd)) { Sleep(50); continue; }
        if (gRW) { if (gRtv) { gRtv->Release(); gRtv = nullptr; } gSwap->ResizeBuffers(0, gRW, gRH, DXGI_FORMAT_UNKNOWN, 0); gRW = 0; MakeRtv(); }
        if (gAgain) { gAgain = false; Go(gBuild); }
        ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame(); Frame(); ImGui::Render(); const float bg[4] = {.059f, .067f, .078f, 1}; gCtx->OMSetRenderTargets(1, &gRtv, nullptr); gCtx->ClearRenderTargetView(gRtv, bg); ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData()); gSwap->Present(1, 0); if (GetForegroundWindow() != gWnd) Sleep(40);
    }
    gStop = true; TerminateJobObject(gJob, 1); if (gThread.joinable()) gThread.join(); ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext(); return 0;
}
