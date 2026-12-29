// Report a bug: sends a message, the Steam ID and the latest crash dump to the server of report-server/. Nothing else is sent, and nothing without a click on Send.
//
// A crash dump holds folder paths and scraps of the game's memory, so the names of the Windows user and the PC and the network addresses in it
// are blanked out before it leaves. They are overwritten in place, which keeps the dump readable for a debugger.
#pragma once
#include <memory>

namespace rep {
constexpr size_t kMostDump = 20u << 20, kMostText = 4000;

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
struct Dump { std::wstring path; FILETIME time{}; size_t size = 0; };
inline Dump Latest(const std::wstring& game) {
    Dump r; wchar_t local[MAX_PATH] = {}; const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    auto look = [&](const std::wstring& dir, const wchar_t* what) {
        WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW((dir + L"\\" + what).c_str(), &f); if (h == INVALID_HANDLE_VALUE) return;
        do if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !f.nFileSizeHigh && f.nFileSizeLow > 32 && f.nFileSizeLow <= kMostDump && (r.path.empty() || CompareFileTime(&f.ftLastWriteTime, &r.time) > 0)) r = {dir + L"\\" + f.cFileName, f.ftLastWriteTime, f.nFileSizeLow}; while (FindNextFileW(h, &f)); FindClose(h);
    };
    if (!game.empty()) look(game, L"*.dmp"); if (n && n < MAX_PATH) for (auto w : {L"stormworks*.dmp", L"SWQoL*.dmp"}) look(std::wstring(local) + L"\\CrashDumps", w);   // where Windows puts them, if it is told to keep them
    return r;
}

// ---- sending
struct Job { std::atomic<int> state{0}; std::string error; };   // 0 on its way, 1 arrived, 2 failed. error is written before state.
inline bool Post(std::string url, const std::string& message, const std::string& steam, const std::string& dump, std::string& error) {
    if (url.find("://") == std::string::npos) url = "http://" + url; while (!url.empty() && url.back() == '/') url.pop_back(); const std::wstring w = upd::Wide(url + "/report");
    wchar_t host[256], path[1024]; URL_COMPONENTS u{}; u.dwStructSize = sizeof u; u.lpszHostName = host; u.dwHostNameLength = 256; u.lpszUrlPath = path; u.dwUrlPathLength = 1024;
    if (!WinHttpCrackUrl(w.c_str(), 0, 0, &u)) { error = "The address of the report server is not valid."; return false; }
    const std::string body = message + dump; const std::wstring head = L"Content-Type: application/octet-stream\r\nX-Message-Length: " + std::to_wstring(message.size()) + (steam.empty() ? L"" : L"\r\nX-Steam-Id: " + upd::Wide(steam));
    HINTERNET s = WinHttpOpen(L"SWQoL", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0); if (!s) s = WinHttpOpen(L"SWQoL", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0); if (s) WinHttpSetTimeouts(s, 10000, 10000, 60000, 30000);
    HINTERNET c = s ? WinHttpConnect(s, host, u.nPort, 0) : nullptr, r = c ? WinHttpOpenRequest(c, L"POST", path, nullptr, nullptr, nullptr, u.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : nullptr;
    if (r) { DWORD off = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_REDIRECTS; WinHttpSetOption(r, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off); }
    DWORD code = 0, n = sizeof code; bool ok = r && WinHttpSendRequest(r, head.c_str(), (DWORD)-1, (void*)body.data(), (DWORD)body.size(), (DWORD)body.size(), 0) && WinHttpReceiveResponse(r, nullptr) && WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &n, nullptr);
    if (!ok) error = "The report server can't be reached. Check your internet connection or try again later."; else if (code != 200) { ok = false; error = code == 429 ? "Too many reports are coming in right now. Try again in a minute." : code == 413 ? "The report is too large. Send it without the crash dump." : "The report server answered with error " + std::to_string(code) + "."; }
    if (r) WinHttpCloseHandle(r); if (c) WinHttpCloseHandle(c); if (s) WinHttpCloseHandle(s); return ok;
}
inline std::shared_ptr<Job> Send(const std::string& url, const std::string& message, const std::string& steam, const std::wstring& dump) {
    auto j = std::make_shared<Job>(); std::thread([=] {   // on its own: closing the program does not wait for a slow server
        std::string d, e; if (!dump.empty()) { d = upd::ReadAll(dump); if (d.compare(0, 4, "MDMP")) e = "The crash dump can't be read. Send the report without it."; else Clean(d, Names()); }
        const bool ok = e.empty() && Post(url, message, steam, d, e); j->error = e; j->state = ok ? 1 : 2;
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
    static char text[rep::kMostText + 1]; static bool with = true; static rep::Dump dump; static std::string server, steam, error; static std::shared_ptr<rep::Job> job; static bool done = false; const float fs = ImGui::GetFontSize();
    if (gReportAsk) { gReportAsk = false; ImGui::OpenPopup("Report a bug"); dump = rep::Latest(upd::Wide(gGameKnown)); server = rep::Server(HomeFolder()); steam = rep::SteamId(); done = false; if (!job) error.clear(); }
    if (job && job->state) {   // also while the window is closed
        if (job->state == 1) { text[0] = 0; with = done = true; error.clear(); Toast("Report sent. Thank you."); } else { error = "Not sent. " + job->error; if (!ImGui::IsPopupOpen("Report a bug")) Toast(error); } job.reset();
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(.5f, .5f)); bool open = true;
    if (!ImGui::BeginPopupModal("Report a bug", &open, ImGuiWindowFlags_AlwaysAutoResize)) return;
    if (done) { done = false; ImGui::CloseCurrentPopup(); ImGui::EndPopup(); return; }
    const float w = fs * 34; ImGui::TextUnformatted("What went wrong, and what did you do just before?"); ImGui::BeginDisabled(job != nullptr);
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere(); ImGui::InputTextMultiline("##text", text, sizeof text, ImVec2(w, fs * 10));
    if (dump.path.empty()) ImGui::TextColored(cDim, "No crash dump was found, so only your message is sent.");
    else {
        SYSTEMTIME u, l; FileTimeToSystemTime(&dump.time, &u); SystemTimeToTzSpecificLocalTime(nullptr, &u, &l); wchar_t day[64] = L"", at[32] = L""; GetDateFormatW(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &l, nullptr, day, 64); GetTimeFormatW(LOCALE_USER_DEFAULT, TIME_NOSECONDS, &l, nullptr, at, 32);
        ImGui::Checkbox("Send the latest crash dump too", &with); ImGui::SameLine(); ImGui::TextColored(cDim, "%s %s, %d KB", upd::Thin(day).c_str(), upd::Thin(at).c_str(), (int)(dump.size >> 10)); Tip("%s", upd::Thin(dump.path).c_str());
    }
    ImGui::EndDisabled(); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w); if (!dump.path.empty()) ImGui::TextColored(cDim, "Your Windows name, PC name and network addresses are blanked out of the crash dump first.");
    if (steam.empty()) ImGui::TextColored(cDim, "Your Steam ID was not found, so the report goes without one."); else ImGui::TextColored(cDim, "The report is marked with your Steam ID, %s.", steam.c_str());
    if (!server.empty()) ImGui::TextColored(cDim, "It goes to %s.", server.c_str());
    if (server.empty() && !job) ImGui::TextColored(cWarn, "No report server is set. Write its address into report_server.txt next to this program, then open this window again."); else if (!error.empty()) ImGui::TextColored(cBad, "%s", error.c_str());
    ImGui::PopTextWrapPos(); ImGui::Spacing(); const bool dumped = with && !dump.path.empty(); bool any = false; for (const char* c = text; *c; ++c) any |= !isspace((unsigned char)*c);
    ImGui::BeginDisabled(job || server.empty() || !(any || dumped)); if (ImGui::Button(job ? "Sending..." : "Send", ImVec2(fs * 7, 0))) { error.clear(); job = rep::Send(server, any ? text : "", steam, dumped ? dump.path : L""); } ImGui::EndDisabled();
    ImGui::SameLine(); if (ImGui::Button(job ? "Close" : "Cancel", ImVec2(fs * 7, 0)) || !open || (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsAnyItemActive())) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}
