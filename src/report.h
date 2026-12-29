// Report a bug: sends a message, the Steam ID, the version and what is ticked (crash dump, snapshot, vehicle) to the server of report-server/. Nothing
// is sent without a click on Send.
//
// A crash dump holds folder paths and scraps of the game's memory, so the names of the Windows user and the PC and the network addresses in it
// are blanked out before it leaves. They are overwritten in place, which keeps the dump readable for a debugger.
#pragma once
#include <memory>

namespace rep {
constexpr size_t kMostDump = 20u << 20, kMostText = 4000, kMostAll = 60u << 20;   // the server takes no more either

// ---- names in a dump
using Bytes = std::string;
inline Bytes Bytes16(const std::wstring& w) { return Bytes((const char*)w.data(), w.size() * 2); }
inline Bytes Bytes8(const std::wstring& w, UINT page) { Bytes s(WideCharToMultiByte(page, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr), 0); WideCharToMultiByte(page, 0, w.c_str(), (int)w.size(), &s[0], (int)s.size(), nullptr, nullptr); return s; }
inline char Low(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
// A character of text at a place, for text with one or two bytes for each. 0: no such character.
inline unsigned At(const Bytes& d, size_t i, int step) { if (i + step > d.size()) return 0; const unsigned a = (unsigned char)d[i]; return step == 1 ? a : a | (unsigned)(unsigned char)d[i + 1] << 8; }
inline bool Letter(unsigned c) { return c < 128 ? isalnum((int)c) != 0 : true; }
inline bool Digit(unsigned c) { return c >= '0' && c <= '9'; }
inline void Blank(Bytes& d, size_t i, size_t n, int step) { for (size_t k = 0; k < n; ++k) { d[i + k * step] = 'x'; if (step == 2) d[i + k * step + 1] = 0; } }

inline std::vector<std::wstring> Names() {
    std::vector<std::wstring> r; wchar_t b[512]; DWORD n = 512; auto add = [&](std::wstring s) { if (s.size() > 3 && std::find(r.begin(), r.end(), s) == r.end()) r.push_back(s); };   // shorter ones would hit other words; in paths they are found anyway
    if (GetUserNameW(b, &n) && n) add(std::wstring(b, n - 1)); n = 512; if (GetComputerNameW(b, &n)) add(std::wstring(b, n)); n = 512; if (GetComputerNameExW(ComputerNameDnsHostname, b, &n)) add(std::wstring(b, n));
    n = GetEnvironmentVariableW(L"USERPROFILE", b, 512); if (n && n < 512) { const std::wstring s(b, n); add(s.substr(s.find_last_of(L'\\') + 1)); } return r;
}
inline void Clean(Bytes& d, const std::vector<std::wstring>& names) {
    for (auto& name : names) for (int kind = 0; kind < 3; ++kind) {
        const int step = kind ? 1 : 2; Bytes want = kind == 0 ? Bytes16(name) : Bytes8(name, kind == 1 ? CP_UTF8 : CP_ACP); for (char& c : want) c = Low(c); if (want.empty()) continue;
        for (size_t i = 0; i + want.size() <= d.size(); ++i) {
            if (Low(d[i]) != want[0]) continue; size_t k = 1; while (k < want.size() && Low(d[i + k]) == want[k]) ++k; if (k < want.size()) continue;
            const unsigned before = i >= (size_t)step ? At(d, i - step, step) : 0, after = At(d, i + want.size(), step);
            if ((before && before < 128 && Letter(before)) || (after && after < 128 && Letter(after))) continue; Blank(d, i, want.size() / step, step);
        }
    }
    for (int step : {1, 2}) for (size_t i = 0; i + step <= d.size(); ++i) {
        const unsigned c = At(d, i, step);
        if (c == 'U' || c == 'u') {   // whoever is in C:\Users\...
            static const char* k = "users"; int n = 0; while (n < 5 && At(d, i + n * step, step) < 128 && Low((char)At(d, i + n * step, step)) == k[n]) ++n; if (n < 5) continue;
            size_t p = i + 5 * step; unsigned s = At(d, p, step); if (s != '\\' && s != '/') continue; while (s == '\\' || s == '/') s = At(d, p += step, step);
            for (int m = 0; m < 64 && s >= 32 && !(s < 128 && strchr("\\/\"<>|:*?", (int)s)); ++m) { Blank(d, p, 1, step); s = At(d, p += step, step); } i = p - 1;
        } else if (Digit(c) && !(i >= (size_t)step && Digit(At(d, i - step, step)))) {
            size_t n = 0; while (n < 18 && Digit(At(d, i + n * step, step))) ++n;
            size_t p = i; int parts = 0; for (;; ) { int v = 0, m = 0; while (m < 4 && Digit(At(d, p, step))) { v = v * 10 + (int)At(d, p, step) - '0'; p += step; ++m; } if (!m || m > 3 || v > 255) { parts = 0; break; } if (++parts == 4) break; if (At(d, p, step) != '.') { parts = 0; break; } p += step; }
            if (parts == 4 && !Digit(At(d, p, step)) && At(d, p, step) != '.') Blank(d, i, (p - i) / step, step);   // a network address
        }
    }
}

// ---- who sends it
// The Steam account that is signed in. Without Steam running: the one that was used last. Empty: not found.
inline std::string SteamId() {
    DWORD user = 0, n = sizeof user; if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam\\ActiveProcess", L"ActiveUser", RRF_RT_REG_DWORD, nullptr, &user, &n) == ERROR_SUCCESS && user) return std::to_string(76561197960265728ull + user);
    wchar_t at[MAX_PATH]; n = sizeof at; if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, at, &n) != ERROR_SUCCESS) return "";
    const std::string t = upd::ReadAll(std::wstring(at) + L"\\config\\loginusers.vdf"); std::string id, before;   // "7656119...." { ... "MostRecent" "1" }
    for (size_t i = t.find('"'); i != std::string::npos; i = t.find('"', i + 1)) {
        const size_t e = t.find('"', i + 1); if (e == std::string::npos) break; const std::string w = t.substr(i + 1, e - i - 1); i = e;
        if (w.size() == 17 && !w.compare(0, 7, "7656119") && w.find_first_not_of("0123456789") == std::string::npos) id = w; else if (w == "1" && !_stricmp(before.c_str(), "MostRecent")) return id; before = w;
    }
    return "";
}

// ---- the latest dump
struct Dump { std::wstring path; FILETIME time{}; size_t size = 0; bool fresh() const { FILETIME n; GetSystemTimeAsFileTime(&n); auto t = [](FILETIME f) { return (u64)f.dwHighDateTime << 32 | f.dwLowDateTime; }; return t(n) - t(time) < 864000000000ull; } };   // fresh: of the last 24 hours
inline Dump Latest(const std::wstring& game, const std::wstring& home) {
    Dump r; wchar_t local[MAX_PATH] = {}; const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    auto look = [&](const std::wstring& dir, const wchar_t* what) {
        WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW((dir + L"\\" + what).c_str(), &f); if (h == INVALID_HANDLE_VALUE) return;
        do if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !f.nFileSizeHigh && f.nFileSizeLow > 32 && f.nFileSizeLow <= kMostDump && (r.path.empty() || CompareFileTime(&f.ftLastWriteTime, &r.time) > 0)) r = {dir + L"\\" + f.cFileName, f.ftLastWriteTime, f.nFileSizeLow}; while (FindNextFileW(h, &f)); FindClose(h);
    };
    if (!game.empty()) look(game, L"*.dmp"); look(home, L"app_crash.dmp"); if (n && n < MAX_PATH) for (auto w : {L"stormworks*.dmp", L"SWQoL*.dmp"}) look(std::wstring(local) + L"\\CrashDumps", w);   // where Windows puts them, if it is told to keep them
    return r;
}

// ---- what a vehicle file holds
inline std::string Boards(const VFile& f) {   // every microcontroller as the game wrote it
    std::string o = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<microcontrollers>\n"; int n = 0;
    for (size_t b = 0; b < f.now.bodies.size(); ++b) for (auto& c : f.now.bodies[b]) if (auto* q = VFile::o(c)) if (auto* m = q->child("microprocessor_definition")) { const V3i p = VFile::pos(c); o += Fmt("<!-- %d: body %d, voxel %d %d %d -->\n", ++n, (int)b, p.x, p.y, p.z); m->write(o); o += "\n"; }
    return n ? o + "</microcontrollers>\n" : "";
}

// ---- sending
struct Part { std::string name, data; };   // names the server knows: see FILES in bug_report_server.py
struct Job { std::atomic<int> state{0}; std::string error; };   // 0 on its way, 1 arrived, 2 failed. error is written before state.
inline bool Post(std::string url, const std::vector<Part>& parts, const std::string& steam, std::string& error) {
    if (url.find("://") == std::string::npos) url = "http://" + url; while (!url.empty() && url.back() == '/') url.pop_back(); const std::wstring w = upd::Wide(url + "/report");
    wchar_t host[256], path[1024]; URL_COMPONENTS u{}; u.dwStructSize = sizeof u; u.lpszHostName = host; u.dwHostNameLength = 256; u.lpszUrlPath = path; u.dwUrlPathLength = 1024;
    if (!WinHttpCrackUrl(w.c_str(), 0, 0, &u)) { error = "The address of the report server is not valid."; return false; }
    std::string body, list; for (auto& p : parts) { list += (list.empty() ? "" : ";") + p.name + "=" + std::to_string(p.data.size()); body += p.data; } if (body.size() > kMostAll) { error = "The report is too large. Leave the vehicle file or the crash dump out."; return false; }
    const std::wstring head = L"Content-Type: application/octet-stream\r\nX-Files: " + upd::Wide(list) + (steam.empty() ? L"" : L"\r\nX-Steam-Id: " + upd::Wide(steam));
    HINTERNET s = WinHttpOpen(L"SWQoL", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0); if (!s) s = WinHttpOpen(L"SWQoL", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0); if (s) WinHttpSetTimeouts(s, 10000, 10000, 300000, 60000);
    HINTERNET c = s ? WinHttpConnect(s, host, u.nPort, 0) : nullptr, r = c ? WinHttpOpenRequest(c, L"POST", path, nullptr, nullptr, nullptr, u.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : nullptr;
    if (r) { DWORD off = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_REDIRECTS; WinHttpSetOption(r, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off); }
    DWORD code = 0, n = sizeof code; bool ok = r && WinHttpSendRequest(r, head.c_str(), (DWORD)-1, (void*)body.data(), (DWORD)body.size(), (DWORD)body.size(), 0) && WinHttpReceiveResponse(r, nullptr) && WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &n, nullptr);
    if (!ok) error = "The report server can't be reached. Check your internet connection or try again later."; else if (code != 200) { ok = false; error = code == 429 ? "Too many reports are coming in right now. Try again in a minute." : code == 413 ? "The report is too large. Leave the vehicle file or the crash dump out." : "The report server answered with error " + std::to_string(code) + "."; }
    if (r) WinHttpCloseHandle(r); if (c) WinHttpCloseHandle(c); if (s) WinHttpCloseHandle(s); return ok;
}
struct Want { std::string url, message, steam, info, vehicle; std::wstring dump, before; bool whole = false, logic = false, boards = false, snapshot = false; std::string csv; ses::State now; };
inline std::shared_ptr<Job> Send(Want q) {
    auto j = std::make_shared<Job>(); std::thread([q, j] {   // on its own: closing the program does not wait for a slow server
        std::string e; std::vector<Part> p; auto add = [&](const char* n, std::string d) { if (!d.empty()) p.push_back({n, std::move(d)}); }; add("message.txt", q.message); add("info.txt", q.info);
        if (!q.dump.empty()) { std::string d = upd::ReadAll(q.dump); if (d.compare(0, 4, "MDMP")) e = "The crash dump can't be read. Send the report without it."; else { Clean(d, Names()); add("crash.dmp", d); } }
        if (q.snapshot) { if (q.now.veh || q.now.snap || q.before.empty()) add("snapshot.json", ses::Json(q.now)); if (!q.before.empty()) add("snapshot_before_crash.json", upd::ReadAll(q.before)); }
        if (e.empty() && !q.vehicle.empty()) { std::string t; VFile f; if (!ReadAll(q.vehicle, t)) e = "The vehicle file can't be read."; else { if (q.boards) { const std::string bad = VFile::parse(t, f); if (bad.empty()) add("microcontrollers.xml", Boards(f)); } if (q.whole) add("vehicle.xml", t); add("logic.csv", q.csv); } }
        const bool ok = e.empty() && Post(q.url, p, q.steam, e); if (ok && !q.before.empty()) DeleteFileW(q.before.c_str()); j->error = e; j->state = ok ? 1 : 2;
    }).detach(); return j;
}
// report_server.txt next to the program comes before the address that was built in.
inline std::string Server(const std::wstring& home) {
    std::string t = upd::ReadAll(home + L"\\report_server.txt"); if (!t.compare(0, 3, "\xEF\xBB\xBF")) t.erase(0, 3);
    for (size_t i = 0; i < t.size();) { size_t e = t.find('\n', i); if (e == std::string::npos) e = t.size(); std::string l = t.substr(i, e - i); i = e + 1; while (!l.empty() && isspace((unsigned char)l.back())) l.pop_back(); while (!l.empty() && isspace((unsigned char)l[0])) l.erase(0, 1); if (!l.empty() && l[0] != '#') return l; }
    return REPORT_SERVER;
}
}

static void ReportWindow() {
    static char text[rep::kMostText + 1]; static bool with = true, snap = true, whole = true, logic = true, boards = true, before = false; static rep::Dump dump; static std::string server, steam, error, vehicle; static std::vector<Entry> files; static std::shared_ptr<rep::Job> job; static bool done = false; const float fs = ImGui::GetFontSize();
    if (gReportAsk) {
        gReportAsk = done = false; ImGui::OpenPopup("Report a bug"); dump = rep::Latest(upd::Wide(gGameKnown), HomeFolder()); with = dump.fresh(); server = rep::Server(HomeFolder()); steam = rep::SteamId(); if (!job) error.clear(); before = upd::Exists(ses::Path(L"crashed_session.json"));
        files.clear(); if (!gPlaces.data.empty()) for (auto& e : ListFolder(gPlaces.data + "\\vehicles")) if (!e.folder && EndsWith(e.name, ".xml")) files.push_back(e); std::sort(files.begin(), files.end(), [](const Entry& a, const Entry& b) { return a.time > b.time; });
        // The one that is being worked on: open in the block editor, or saved under the name of the one on screen.
        if (vehicle.empty()) { if (BU.open && !BU.f.path.empty()) vehicle = BU.f.path; else if (!ses::gLast.name.empty()) for (auto& e : files) if (!_stricmp(BareName(e.name).c_str(), ses::gLast.name.c_str())) { vehicle = gPlaces.data + "\\vehicles\\" + e.name; break; } }
    }
    if (job && job->state) {   // also while the window is closed
        if (job->state == 1) { text[0] = 0; vehicle.clear(); done = true; error.clear(); Toast("Report sent. Thank you."); } else { error = "Not sent. " + job->error; if (!ImGui::IsPopupOpen("Report a bug")) Toast(error); } job.reset();
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(.5f, .5f)); bool open = true;
    if (!ImGui::BeginPopupModal("Report a bug", &open, ImGuiWindowFlags_AlwaysAutoResize)) return;
    if (done) { done = false; ImGui::CloseCurrentPopup(); ImGui::EndPopup(); return; }
    const float w = fs * 36, in = fs * 1.6f; ImGui::TextUnformatted("What went wrong, and what did you do just before?"); ImGui::BeginDisabled(job != nullptr);
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere(); ImGui::InputTextMultiline("##text", text, sizeof text, ImVec2(w, fs * 7));
    ImGui::Spacing(); ImGui::TextUnformatted("Send with it");
    // the crash dump
    ImGui::BeginDisabled(dump.path.empty()); bool none = false; ImGui::Checkbox("Latest crash dump", dump.path.empty() ? &none : &with); ImGui::EndDisabled(); ImGui::SameLine();
    if (dump.path.empty()) ImGui::TextColored(cDim, "none found");
    else {
        SYSTEMTIME u, l; FileTimeToSystemTime(&dump.time, &u); SystemTimeToTzSpecificLocalTime(nullptr, &u, &l); wchar_t day[64] = L"", at[32] = L""; GetDateFormatW(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &l, nullptr, day, 64); GetTimeFormatW(LOCALE_USER_DEFAULT, TIME_NOSECONDS, &l, nullptr, at, 32);
        ImGui::TextColored(dump.fresh() ? cDim : cWarn, "%s %s, %d KB%s", upd::Thin(day).c_str(), upd::Thin(at).c_str(), (int)(dump.size >> 10), dump.fresh() ? "" : ", from an earlier crash"); Tip("%s\nWindows name, PC name and network addresses in it are blanked out first.", upd::Thin(dump.path).c_str());
    }
    // the snapshot
    ImGui::Checkbox("Snapshot of data", &snap); ImGui::SameLine(); const auto& L = ses::gLast;
    ImGui::TextColored(cDim, "%s", (before ? std::string("from before the program closed by itself") + (L.veh ? ", and from now" : "") : L.veh ? (L.running ? std::string("what the editor shows now") : "from " + L.clock + ", before the game closed") : std::string("without a vehicle, none was loaded yet")).c_str());
    Tip("Versions, graphics card, overlay settings, a list of the vehicles, and the vehicle on screen with its blocks, node values, microcontrollers and problems. It is kept while the program runs, so it is there after a crash of the game, and after one of this program too.");
    // the vehicle
    ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Vehicle"); ImGui::SameLine(fs * 4.2f); ImGui::SetNextItemWidth(w - ImGui::GetCursorPosX() + ImGui::GetStyle().WindowPadding.x);
    if (ImGui::BeginCombo("##vehicle", vehicle.empty() ? "None. Choose one if the bug has to do with it" : BareName(vehicle).c_str(), ImGuiComboFlags_HeightLarge)) {
        static char find[80]; if (ImGui::IsWindowAppearing()) { find[0] = 0; ImGui::SetKeyboardFocusHere(); } ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##find", "Find", find, sizeof find);
        if (ImGui::Selectable("None", vehicle.empty())) vehicle.clear(); if (ImGui::Selectable("Another file...")) { const std::string p = AskFile(false, L"Stormworks vehicle\0*.xml\0", gPlaces.data + "\\vehicles", "", L"xml"); if (!p.empty()) vehicle = p; } ImGui::Separator();
        int n = 0; for (auto& e : files) { const std::string b = BareName(e.name); if (find[0] && !ImStristr(b.c_str(), nullptr, find, nullptr)) continue; if (++n > 200) break; const std::string p = gPlaces.data + "\\vehicles\\" + e.name; ImGui::PushID(n); if (ImGui::Selectable(b.c_str(), p == vehicle)) vehicle = p; ImGui::PopID(); } ImGui::EndCombo();
    }
    if (!vehicle.empty()) { ImGui::SetCursorPosX(ImGui::GetCursorPosX() + in); ImGui::Checkbox("Vehicle file", &whole); Tip("The whole .xml. The game writes the Steam names of its authors into it."); ImGui::SameLine(0, fs); ImGui::Checkbox("Logic", &logic); Tip("A table of all logic nodes and what they are wired to."); ImGui::SameLine(0, fs); ImGui::Checkbox("Microcontrollers", &boards); Tip("Every microcontroller in it, with its scripts."); }
    ImGui::EndDisabled(); ImGui::Spacing(); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
    if (steam.empty()) ImGui::TextColored(cDim, "Your Steam ID was not found, so the report goes without one."); else ImGui::TextColored(cDim, "The report is marked with your Steam ID, %s, and the version of the program.", steam.c_str());
    if (!server.empty()) ImGui::TextColored(cDim, "It goes to %s.", server.c_str());
    if (server.empty() && !job) ImGui::TextColored(cWarn, "No report server is set. Write its address into report_server.txt next to this program, then open this window again."); else if (!error.empty()) ImGui::TextColored(cBad, "%s", error.c_str());
    ImGui::PopTextWrapPos(); ImGui::Spacing(); const bool dumped = with && !dump.path.empty(); bool any = false; for (const char* c = text; *c; ++c) any |= !isspace((unsigned char)*c);
    ImGui::BeginDisabled(job || server.empty() || !(any || dumped)); if (ImGui::Button(job ? "Sending..." : "Send", ImVec2(fs * 7, 0))) {
        error.clear(); rep::Want q; q.url = server; q.message = any ? text : ""; q.steam = steam; if (dumped) q.dump = dump.path; q.now = L; q.snapshot = snap; if (snap && before) q.before = ses::Path(L"crashed_session.json");
        q.info = Fmt("program: " APP_VERSION "\noverlay: %s, build %d of %d\ngame: %s, build %08X, %s\n", L.overlay.c_str(), L.overlayBuild, kOverlayBuild, L.exe.empty() ? "not seen" : L.exe.c_str(), L.stamp, L.running ? "running" : "not running") + (vehicle.empty() ? "" : "vehicle: " + BareName(vehicle) + "\n");
        if (!vehicle.empty() && (whole || logic || boards)) { q.vehicle = vehicle; q.whole = whole; q.logic = logic; q.boards = boards; if (logic) { VFile f; if (VFile::load(vehicle, f).empty()) q.csv = NodesCsv(*f.vehicle(gLib), false); } }
        job = rep::Send(std::move(q));
    } ImGui::EndDisabled();
    ImGui::SameLine(); if (ImGui::Button(job ? "Close" : "Cancel", ImVec2(fs * 7, 0)) || !open || (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsAnyItemActive())) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}
