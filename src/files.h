// Files and folders with UTF-8 names, and where Stormworks keeps its things.
#pragma once
#include <shlobj.h>
#include <wincrypt.h>
#include <algorithm>
#include "mem.h"

inline std::wstring Wide(const std::string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); std::wstring w(n, 0); if (n) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n); return w; }
inline std::string FileName(const std::string& p) { size_t i = p.find_last_of("\\/"); return i == std::string::npos ? p : p.substr(i + 1); }
inline std::string FolderOf(const std::string& p) { size_t i = p.find_last_of("\\/"); return i == std::string::npos ? "" : p.substr(0, i); }
inline std::string BareName(const std::string& p) { std::string n = FileName(p); size_t i = n.find_last_of('.'); return i == std::string::npos ? n : n.substr(0, i); }
inline std::string Lower(std::string s) { for (char& c : s) c = (char)tolower((u8)c); return s; }
inline bool EndsWith(const std::string& s, const char* e) { const size_t n = strlen(e); return s.size() >= n && Lower(s.substr(s.size() - n)) == e; }
inline bool IsFile(const std::string& p) { DWORD a = GetFileAttributesW(Wide(p).c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
inline bool IsFolder(const std::string& p) { DWORD a = GetFileAttributesW(Wide(p).c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }

inline bool ReadAll(const std::string& path, std::string& out, u64 from = 0, u64 most = 256u << 20) {
    HANDLE h = CreateFileW(Wide(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER n{}; GetFileSizeEx(h, &n); if ((u64)n.QuadPart < from) { CloseHandle(h); return false; }
    const u64 want = std::min<u64>(n.QuadPart - from, most); out.resize((size_t)want);
    LARGE_INTEGER at; at.QuadPart = from; SetFilePointerEx(h, at, nullptr, FILE_BEGIN);
    u64 got = 0; while (got < want) { DWORD k = 0; if (!::ReadFile(h, &out[(size_t)got], (DWORD)std::min<u64>(want - got, 1u << 24), &k, nullptr) || !k) break; got += k; }
    CloseHandle(h); out.resize((size_t)got); return got == want;
}
// Writes next to the target first, so that a full disk never leaves half a file. Returns an error, empty when it worked.
inline std::string WriteAll(const std::string& path, const std::string& data) {
    const std::wstring to = Wide(path), tmp = to + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return "Could not write in " + FolderOf(path) + Fmt(" (error %lu)", GetLastError());
    DWORD k = 0; bool ok = true; for (size_t at = 0; ok && at < data.size(); at += k) ok = ::WriteFile(h, data.data() + at, (DWORD)std::min<size_t>(data.size() - at, 1u << 24), &k, nullptr) && k;
    CloseHandle(h);
    if (!ok) { DeleteFileW(tmp.c_str()); return "The disk did not take all of it."; }
    if (!MoveFileExW(tmp.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING)) { const DWORD e = GetLastError(); DeleteFileW(tmp.c_str()); return "Could not replace " + path + Fmt(" (error %lu)", e); }
    return {};
}
// Keeps what is there now as name.bak, name.bak2... before it gets replaced, once for each file while the program runs. Returns the name of the copy.
inline std::string BackUp(const std::string& path) {
    static std::map<std::string, std::string> kept; if (!IsFile(path)) return {}; auto& mine = kept[Lower(path)]; if (!mine.empty() && IsFile(FolderOf(path) + "\\" + mine)) return mine;
    for (int i = 1; i < 1000; ++i) { const std::string b = path + (i == 1 ? ".bak" : Fmt(".bak%d", i)); if (!IsFile(b)) return mine = CopyFileW(Wide(path).c_str(), Wide(b).c_str(), TRUE) ? FileName(b) : ""; }
    return {};
}
struct Entry { std::string name; bool folder; u64 size; u64 time; };
inline std::vector<Entry> ListFolder(const std::string& p) {
    std::vector<Entry> r; WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW((Wide(p) + L"\\*").c_str(), &f); if (h == INVALID_HANDLE_VALUE) return r;
    do { std::string n = Narrow(f.cFileName); if (n == "." || n == "..") continue; r.push_back({n, (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0, (u64)f.nFileSizeHigh << 32 | f.nFileSizeLow, (u64)f.ftLastWriteTime.dwHighDateTime << 32 | f.ftLastWriteTime.dwLowDateTime}); } while (FindNextFileW(h, &f));
    FindClose(h); return r;
}
inline std::string TimeText(u64 t) { FILETIME f{(DWORD)t, (DWORD)(t >> 32)}, l; SYSTEMTIME s; FileTimeToLocalFileTime(&f, &l); FileTimeToSystemTime(&l, &s); return Fmt("%04d-%02d-%02d %02d:%02d", s.wYear, s.wMonth, s.wDay, s.wHour, s.wMinute); }
inline std::string SizeText(u64 n) { return n < 10240 ? Fmt("%llu B", (unsigned long long)n) : n < (10u << 20) ? Fmt("%.0f KB", n / 1024.0) : Fmt("%.1f MB", n / 1048576.0); }

inline std::string Md5(const char* p, size_t n) {
    HCRYPTPROV c = 0; HCRYPTHASH h = 0; std::string r; BYTE b[16]; DWORD k = 16;
    if (CryptAcquireContextW(&c, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT) && CryptCreateHash(c, CALG_MD5, 0, 0, &h) && CryptHashData(h, (const BYTE*)p, (DWORD)n, 0) && CryptGetHashParam(h, HP_HASHVAL, b, &k, 0)) for (BYTE x : b) r += Fmt("%02x", x);
    if (h) CryptDestroyHash(h); if (c) CryptReleaseContext(c, 0); return r;
}
struct Places {
    std::string game, data, workshop;   // Stormworks folder, %APPDATA%\Stormworks\data, workshop\content\573090
    void gameAt(const std::string& g) {
        game = g; const size_t i = Lower(g).rfind("\\common\\"); const std::string w = i == std::string::npos ? "" : g.substr(0, i) + "\\workshop\\content\\573090"; if (IsFolder(w)) workshop = w;
    }
    // Without the game running: ask Steam's own list of libraries.
    void find(const std::string& known) {
        wchar_t p[MAX_PATH]; if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, p))) data = Narrow(p) + "\\Stormworks\\data";
        std::vector<std::string> steam; wchar_t b[MAX_PATH]; DWORD n = sizeof b;
        if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, b, &n) == ERROR_SUCCESS) steam.push_back(Narrow(b));
        steam.push_back("C:\\Program Files (x86)\\Steam"); std::vector<std::string> lib = steam;
        for (auto& s : steam) { std::string t; if (!ReadAll(s + "\\steamapps\\libraryfolders.vdf", t)) continue; for (size_t i = 0; (i = t.find("\"path\"", i)) != std::string::npos;) { i = t.find('"', i + 6); size_t e = i == std::string::npos ? i : t.find('"', i + 1); if (e == std::string::npos) break; std::string q = t.substr(i + 1, e - i - 1), o; for (size_t k = 0; k < q.size(); ++k) { if (q[k] == '\\' && k + 1 < q.size() && q[k + 1] == '\\') ++k; o += q[k]; } lib.push_back(o); i = e; } }
        for (auto& l : lib) for (char& c : l) if (c == '/') c = '\\';
        if (!known.empty() && IsFolder(known + "\\rom\\data\\definitions")) { gameAt(known); if (!workshop.empty()) return; }
        for (auto& l : lib) { if (game.empty() && IsFolder(l + "\\steamapps\\common\\Stormworks\\rom\\data\\definitions")) gameAt(l + "\\steamapps\\common\\Stormworks"); if (workshop.empty() && IsFolder(l + "\\steamapps\\workshop\\content\\573090")) workshop = l + "\\steamapps\\workshop\\content\\573090"; }
    }
};
