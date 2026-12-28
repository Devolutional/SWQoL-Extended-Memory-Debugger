// Updates from the releases on GitHub. Used by the Live Editor and by Install.exe. Nothing is sent or asked for unless somebody calls start().
//
// A release is newer if its tag is a higher number than APP_VERSION. The files come from a .zip attached to the release. Without one they are
// taken one by one out of the repository as it was for that release. Either way each file has to match the checksum GitHub gives for it.
#pragma once
#include <windows.h>
#include <winhttp.h>
#include <wincrypt.h>
#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "version.h"

namespace upd {
// ---- just enough JSON for GitHub's answers
struct Json {
    enum Kind { NONE, TEXT, NUMBER, LIST, MAP } kind = NONE; std::string text; double number = 0; std::vector<Json> list; std::vector<std::string> keys;
    const Json& operator[](const char* k) const { static const Json none; for (size_t i = 0; i < keys.size(); ++i) if (keys[i] == k) return list[i]; return none; }
    static Json parse(const std::string& s) { size_t i = 0; Json j; if (!read(s, i, j, 0)) j = Json(); return j; }
private:
    static void gap(const std::string& s, size_t& i) { while (i < s.size() && isspace((unsigned char)s[i])) ++i; }
    static bool word(const std::string& s, size_t& i, std::string& o) {
        if (i >= s.size() || s[i] != '"') return false; ++i;
        while (i < s.size() && s[i] != '"') {
            if (s[i] != '\\') { o += s[i++]; continue; } if (++i >= s.size()) return false; const char c = s[i++];
            if (c == 'u') { if (i + 4 > s.size()) return false; const unsigned u = strtoul(s.substr(i, 4).c_str(), nullptr, 16); i += 4; if (u < 0x80) o += (char)u; else if (u < 0x800) { o += (char)(0xC0 | u >> 6); o += (char)(0x80 | (u & 63)); } else { o += (char)(0xE0 | u >> 12); o += (char)(0x80 | (u >> 6 & 63)); o += (char)(0x80 | (u & 63)); } }
            else o += c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c == 'b' || c == 'f' ? ' ' : c;
        }
        if (i >= s.size()) return false; ++i; return true;
    }
    static bool read(const std::string& s, size_t& i, Json& j, int deep) {
        gap(s, i); if (i >= s.size() || deep > 40) return false; const char c = s[i];
        if (c == '"') { j.kind = TEXT; return word(s, i, j.text); }
        if (c == '{' || c == '[') {
            const bool map = c == '{'; const char end = map ? '}' : ']'; j.kind = map ? MAP : LIST; ++i; gap(s, i); if (i < s.size() && s[i] == end) { ++i; return true; }
            for (;;) {
                if (map) { std::string k; gap(s, i); if (!word(s, i, k)) return false; gap(s, i); if (i >= s.size() || s[i++] != ':') return false; j.keys.push_back(k); }
                Json v; if (!read(s, i, v, deep + 1)) return false; j.list.push_back(std::move(v)); gap(s, i); if (i >= s.size()) return false;
                if (s[i] == ',') { ++i; continue; } if (s[i] == end) { ++i; return true; } return false;
            }
        }
        const size_t from = i; while (i < s.size() && !strchr(",]} \t\r\n", s[i])) ++i; const std::string w = s.substr(from, i - from); if (w.empty()) return false;
        j.kind = NUMBER; j.number = w == "true" ? 1 : atof(w.c_str()); return true;
    }
};

inline std::wstring Wide(const std::string& s) { std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], (int)w.size()); return w; }
inline std::string Thin(const std::wstring& w) { std::string s(WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr), 0); WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], (int)s.size(), nullptr, nullptr); return s; }
inline bool Exists(const std::wstring& p) { const DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
inline std::string ReadAll(const std::wstring& p) { std::string s; if (FILE* f = _wfopen(p.c_str(), L"rb")) { char b[65536]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); fclose(f); } return s; }
inline bool WriteAll(const std::wstring& p, const std::string& s) { FILE* f = _wfopen(p.c_str(), L"wb"); if (!f) return false; const bool ok = fwrite(s.data(), 1, s.size(), f) == s.size(); return (fclose(f) == 0) && ok; }
inline std::string Encode(const std::string& s) { std::string o; for (unsigned char c : s) if (isalnum(c) || strchr("-._~/", c)) o += (char)c; else { char b[4]; snprintf(b, 4, "%%%02X", c); o += b; } return o; }
inline std::string Hash(ALG_ID kind, const std::string& a, const std::string& b = "") {
    HCRYPTPROV p = 0; HCRYPTHASH h = 0; std::string r; BYTE d[32]; DWORD n = sizeof d;
    if (CryptAcquireContextW(&p, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT) && CryptCreateHash(p, kind, 0, 0, &h) && CryptHashData(h, (const BYTE*)a.data(), (DWORD)a.size(), 0) && (b.empty() || CryptHashData(h, (const BYTE*)b.data(), (DWORD)b.size(), 0)) && CryptGetHashParam(h, HP_HASHVAL, d, &n, 0))
        for (DWORD i = 0; i < n; ++i) { char t[3]; snprintf(t, 3, "%02x", d[i]); r += t; }
    if (h) CryptDestroyHash(h); if (p) CryptReleaseContext(p, 0); return r;
}
// The checksum git has for a file.
inline std::string BlobHash(const std::string& s) { return Hash(CALG_SHA1, "blob " + std::to_string(s.size()) + std::string(1, '\0'), s); }

// "v1.10.2" is newer than "1.9". A tag without a number at its start is no version.
inline std::vector<int> Numbers(const std::string& t) { std::vector<int> r; size_t i = 0; if (i < t.size() && (t[i] == 'v' || t[i] == 'V')) ++i; while (i < t.size() && isdigit((unsigned char)t[i])) { r.push_back(atoi(t.c_str() + i)); while (i < t.size() && isdigit((unsigned char)t[i])) ++i; if (i < t.size() && t[i] == '.') ++i; else break; } return r; }
inline bool Newer(const std::string& a, const std::string& b) { auto x = Numbers(a), y = Numbers(b); if (x.empty()) return false; x.resize(8); y.resize(8); return x > y; }

// One page over https. what: said in the error. Follows GitHub to where it keeps its files, never to a page without https.
inline bool Get(const std::string& url, std::string& out, std::string& error, size_t most, const std::atomic<bool>& stop, const std::function<void(size_t, size_t)>& progress = nullptr) {
    std::string u = url; bool plain = false; INTERNET_PORT port = INTERNET_DEFAULT_HTTPS_PORT; out.clear();
#ifdef CHECKS
    if (const char* t = getenv("SW_UPDATE_TEST")) { const size_t a = u.find("//") + 2; u = "http://127.0.0.1/" + u.substr(a); port = (INTERNET_PORT)atoi(t); plain = true; }   // test builds: a server on this PC in place of GitHub
#endif
    const size_t a = u.find("//") + 2, b = u.find('/', a); const std::wstring host = Wide(u.substr(a, b - a)), path = Wide(u.substr(b)); if (!plain && u.compare(0, 8, "https://")) { error = "Not a safe address."; return false; }
    HINTERNET s = WinHttpOpen(L"SWQoL Memory Live Editor/" APP_VERSION, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0); if (!s) s = WinHttpOpen(L"SWQoL Memory Live Editor/" APP_VERSION, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (s) WinHttpSetTimeouts(s, 10000, 10000, 20000, 30000);
    HINTERNET c = s ? WinHttpConnect(s, host.c_str(), port, 0) : nullptr, r = c ? WinHttpOpenRequest(c, L"GET", path.c_str(), nullptr, nullptr, nullptr, plain ? 0 : WINHTTP_FLAG_SECURE) : nullptr;
    const wchar_t* head = u.find("api.github.com") != std::string::npos ? L"Accept: application/vnd.github+json" : L"Accept: */*"; DWORD code = 0, n = sizeof code; bool ok = r && WinHttpSendRequest(r, head, (DWORD)-1, nullptr, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr);
    if (!ok) error = "GitHub can't be reached. Check your internet connection.";
    else { WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &n, nullptr); if (code != 200) { ok = false; error = code == 404 ? "Not found on GitHub." : code == 403 || code == 429 ? "GitHub asks to wait a while. Try again in an hour." : "GitHub answered with error " + std::to_string(code) + "."; } }
    DWORD size = 0; n = sizeof size; if (ok) WinHttpQueryHeaders(r, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &size, &n, nullptr);
    while (ok) {
        DWORD k = 0, got = 0; if (stop) { ok = false; error = "Stopped."; break; } if (!WinHttpQueryDataAvailable(r, &k)) { ok = false; error = "The download was cut off."; break; } if (!k) break;
        if (out.size() + k > most) { ok = false; error = "The download is too large."; break; } const size_t at = out.size(); out.resize(at + k); if (!WinHttpReadData(r, &out[at], k, &got)) { ok = false; error = "The download was cut off."; break; } out.resize(at + got); if (!got) break; if (progress) progress(out.size(), size);
    }
    if (ok && size && out.size() != size) { ok = false; error = "The download was cut off."; }
    if (r) WinHttpCloseHandle(r); if (c) WinHttpCloseHandle(c); if (s) WinHttpCloseHandle(s); return ok;
}

inline const wchar_t* const kFiles[] = {L"SWQoL + Memory Live Editor.exe", L"SWOverlay.dll", L"README.md"};   // the first two are needed
inline void MakeFolders(const std::wstring& p) { for (size_t i = p.find(L'\\', 3); i != std::wstring::npos; i = p.find(L'\\', i + 1)) CreateDirectoryW(p.substr(0, i).c_str(), nullptr); CreateDirectoryW(p.c_str(), nullptr); }
inline void EmptyFolder(const std::wstring& p, int deep = 0) {   // only ever called for our own folder in Temp
    WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW((p + L"\\*").c_str(), &f); if (h == INVALID_HANDLE_VALUE) return;
    do { const std::wstring n = f.cFileName; if (n == L"." || n == L"..") continue; const std::wstring q = p + L"\\" + n; if (f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue; if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (deep < 12) EmptyFolder(q, deep + 1); RemoveDirectoryW(q.c_str()); } else DeleteFileW(q.c_str()); } while (FindNextFileW(h, &f));
    FindClose(h);
}
inline std::wstring Search(const std::wstring& p, const wchar_t* name, int deep = 0) {   // the folder in p that holds this file
    if (Exists(p + L"\\" + name)) return p; WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW((p + L"\\*").c_str(), &f); if (h == INVALID_HANDLE_VALUE) return L""; std::wstring r;
    do if ((f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && f.cFileName[0] != L'.' && deep < 3) r = Search(p + L"\\" + f.cFileName, name, deep + 1); while (r.empty() && FindNextFileW(h, &f)); FindClose(h); return r;
}
// A file that is in use can't be replaced, but it can be renamed. The old one goes away at the next start.
inline bool Put(const std::wstring& from, const std::wstring& to, std::string& why) {
    const std::wstring fresh = to + L".new", old = to + L".old"; if (!CopyFileW(from.c_str(), fresh.c_str(), FALSE)) { why = Thin(to) + " can't be written (error " + std::to_string(GetLastError()) + ")."; return false; } SetFileAttributesW(fresh.c_str(), FILE_ATTRIBUTE_NORMAL);
    if (MoveFileExW(fresh.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
    DeleteFileW(old.c_str()); std::wstring aside = old; for (int i = 2; Exists(aside) && i < 20; ++i) aside = to + L"." + std::to_wstring(i) + L".old";
    if (MoveFileW(to.c_str(), aside.c_str())) { if (MoveFileW(fresh.c_str(), to.c_str())) return true; const DWORD e = GetLastError(); MoveFileW(aside.c_str(), to.c_str()); SetLastError(e); }
    why = Thin(to) + " is in use (error " + std::to_string(GetLastError()) + "). Close the game and try again."; DeleteFileW(fresh.c_str()); return false;
}
inline void Tidy(const std::wstring& in) { for (auto f : {kFiles[0], kFiles[1]}) { DeleteFileW((in + L"\\" + f + L".old").c_str()); for (int i = 2; i < 20; ++i) { const std::wstring p = in + L"\\" + f + L"." + std::to_wstring(i) + L".old"; if (Exists(p)) DeleteFileW(p.c_str()); } } }

class Updater {
public:
    enum State { IDLE, LOOKING, NEWEST, FOUND, LOADING, LOADED, INSTALLED, FAILED };
    std::atomic<int> state{IDLE}; std::atomic<bool> stop{false}; std::atomic<int> percent{0};
    std::string tag() { std::lock_guard<std::mutex> g(mu); return tag_; }        // of the newest release
    std::string error() { std::lock_guard<std::mutex> g(mu); return error_; }
    std::wstring folder() { std::lock_guard<std::mutex> g(mu); return folder_; }  // where the new files are, once LOADED
    bool busy() const { return state == LOOKING || state == LOADING; }
    // into: the folder of the program, to put the new files there. Empty: only download them.
    // skip: a release that was installed before. If its program still calls itself older than its tag, it would come again at every start.
    // look: only say whether there is a newer one (FOUND).
    void start(const std::wstring& into, const std::string& skip, bool look = false) { if (busy()) return; if (work.joinable()) work.join(); stop = false; percent = 0; state = LOOKING; work = std::thread([=] { run(into, skip, look); }); }
    void run(const std::wstring& into, const std::string& skip, bool look = false) { std::string e; const int r = go(into, skip, look, e); { std::lock_guard<std::mutex> g(mu); error_ = e; } state = e.empty() ? r : (int)FAILED; }
    ~Updater() { stop = true; if (work.joinable()) work.join(); }

private:
    std::mutex mu; std::string tag_, error_; std::wstring folder_; std::thread work;

    int go(const std::wstring& into, const std::string& skip, bool look, std::string& e) {
        state = LOOKING; std::string t; if (!Get("https://api.github.com/repos/" APP_REPO "/releases/latest", t, e, 8 << 20, stop)) { if (e == "Not found on GitHub.") e = "There is no release on GitHub yet."; return FAILED; }
        const Json j = Json::parse(t); const std::string tag = j["tag_name"].text; if (tag.empty()) { e = "GitHub's answer could not be read."; return FAILED; } { std::lock_guard<std::mutex> g(mu); tag_ = tag; }
        if (!Newer(tag, APP_VERSION) || tag == skip) return NEWEST; if (look) return FOUND;
        state = LOADING; wchar_t temp[MAX_PATH]; GetTempPathW(MAX_PATH, temp); std::wstring at = std::wstring(temp) + L"SWQoL Live Editor update"; EmptyFolder(at); MakeFolders(at);
        const Json* zip = nullptr; for (auto& a : j["assets"].list) { const std::string& n = a["name"].text; if (n.size() > 4 && !_stricmp(n.c_str() + n.size() - 4, ".zip") && (!zip || n.find("Live") != std::string::npos)) zip = &a; }
        if (!(zip ? fromZip(*zip, at, e) : fromRepo(tag, at, e))) return FAILED;
        { std::lock_guard<std::mutex> g(mu); folder_ = at; } if (into.empty()) return LOADED;
        for (int i = 2; i >= 0; --i) if (Exists(at + L"\\" + kFiles[i]) && !Put(at + L"\\" + kFiles[i], into + L"\\" + kFiles[i], e)) return FAILED;   // the program last: if something goes wrong before it, the old one still runs
        copyDocs(at + L"\\docs", into + L"\\docs"); return INSTALLED;
    }
    bool fromZip(const Json& a, std::wstring& at, std::string& e) {
        const std::string url = a["browser_download_url"].text, digest = a["digest"].text; const double size = a["size"].number; std::string d; if (url.compare(0, 19, "https://github.com/")) { e = "GitHub's answer could not be read."; return false; }
        if (!Get(url, d, e, 400u << 20, stop, [&](size_t n, size_t) { percent = size > 0 ? (int)std::min(99.0, n / size * 100) : 0; })) return false;
        if ((size > 0 && d.size() != (size_t)size) || (!digest.compare(0, 7, "sha256:") && Hash(CALG_SHA_256, d) != digest.substr(7))) { e = "The download is damaged. Try again."; return false; }
        const std::wstring file = at + L"\\release.zip"; if (!WriteAll(file, d)) { e = "No space for the download."; return false; }
        wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH); std::wstring cmd = L"\"" + std::wstring(sys) + L"\\tar.exe\" -xf release.zip"; STARTUPINFOW si{}; si.cb = sizeof si; PROCESS_INFORMATION pi{}; DWORD code = 1;   // part of Windows 10 and 11
        if (CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, at.c_str(), &si, &pi)) { WaitForSingleObject(pi.hProcess, 180000); GetExitCodeProcess(pi.hProcess, &code); CloseHandle(pi.hProcess); CloseHandle(pi.hThread); }
        if (code) { e = "The download could not be unpacked."; return false; } at = Search(at, kFiles[0]); if (at.empty() || !program(at)) { e = "This release has no finished program in its .zip."; return false; } return true;
    }
    bool fromRepo(const std::string& tag, const std::wstring& at, std::string& e) {
        struct File { std::string path, sha; size_t size; }; std::vector<File> all; size_t total = 0, done = 0;
        for (const char* dir : {"", "docs", "docs/images"}) {
            std::string t, x; if (!Get("https://api.github.com/repos/" APP_REPO "/contents/" + std::string(dir) + "?ref=" + Encode(tag), t, x, 8 << 20, stop)) { if (*dir) continue; e = x; return false; }
            for (auto& f : Json::parse(t).list) { const std::string& n = f["name"].text; if (f["type"].text != "file" || n.empty() || n.find_first_of("/\\:") != std::string::npos) continue; bool want = *dir; for (auto k : kFiles) want |= Thin(k) == n; if (want) { all.push_back({(*dir ? std::string(dir) + "/" : "") + n, f["sha"].text, (size_t)f["size"].number}); total += all.back().size; } }
        }
        int have = 0; for (auto& f : all) have += f.path == Thin(kFiles[0]) || f.path == Thin(kFiles[1]); if (have < 2) { e = "This release has no finished program in it."; return false; }
        MakeFolders(at + L"\\docs\\images");
        for (auto& f : all) {
            std::string d; if (!Get("https://raw.githubusercontent.com/" APP_REPO "/" + Encode(tag) + "/" + Encode(f.path), d, e, 200u << 20, stop, [&](size_t n, size_t) { percent = total ? (int)std::min<size_t>(99, (done + n) * 100 / total) : 0; })) return false; done += f.size;
            if (BlobHash(d) != f.sha) { e = "The download is damaged. Try again."; return false; } std::wstring p = Wide(f.path); for (auto& c : p) if (c == L'/') c = L'\\'; if (!WriteAll(at + L"\\" + p, d)) { e = "No space for the download."; return false; }
        }
        if (!program(at)) { e = "This release has no finished program in it."; return false; } return true;
    }
    static bool program(const std::wstring& at) { for (int i = 0; i < 2; ++i) { const std::string s = ReadAll(at + L"\\" + kFiles[i]); if (s.size() < 100000 || s.compare(0, 2, "MZ")) return false; } return true; }
    static void copyDocs(const std::wstring& from, const std::wstring& to, int deep = 0) {
        WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW((from + L"\\*").c_str(), &f); if (h == INVALID_HANDLE_VALUE) return; CreateDirectoryW(to.c_str(), nullptr);
        do { if (f.cFileName[0] == L'.') continue; const std::wstring a = from + L"\\" + f.cFileName, b = to + L"\\" + f.cFileName; if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (deep < 3) copyDocs(a, b, deep + 1); } else CopyFileW(a.c_str(), b.c_str(), FALSE); } while (FindNextFileW(h, &f)); FindClose(h);
    }
};
}
