// Local HTTP listeners. One thread serves every port. There are two separate lists:
//   server: addon scripts, server.httpGet
//   client: microcontroller scripts, async.httpGet
// The game sends both the same way (same program, same headers), so a request is sorted by the
// port it arrives on. When both lists use one port, the start of the path decides.
// Sockets are bound to 127.0.0.1 only, so nothing outside this PC can reach them.
#pragma once
#include <winsock2.h>
#include <ws2tcpip.h>
#include "model.h"
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

enum HttpSide { HTTP_SERVER, HTTP_CLIENT };

struct HttpReq {
    u64 id = 0;
    int listener = 0, port = 0;
    double at = 0;             // seconds, GetTickCount64 based
    std::string clock;         // local time as text
    std::string method, target, path, body;
    std::vector<std::pair<std::string, std::string>> params;
};
struct HttpLatest {            // newest value of one parameter
    std::string text;
    bool number = false;
    float num = 0, mn = 0, mx = 0;
    double at = 0;
    u64 count = 0;
    std::deque<float> hist;
};
struct HttpListener {
    int id = 0, port = 0, side = HTTP_CLIENT;
    std::string path;           // only used when both sides listen on this port
    std::string name, reply = "ok", state;
    bool on = true, error = false, open = false;
    u64 count = 0;
    std::deque<double> recent;  // arrival times in the last 5 s
    std::map<std::string, HttpLatest> latest;
    u64 dropped = 0;            // parameters ignored because there were too many different names
    double retryAt = 0;
    SOCKET sock = INVALID_SOCKET;
    float rate(double now) const { int n = 0; for (double t : recent) n += now - t <= 5; return n / 5.f; }
};

inline std::string UrlDecode(const std::string& s, bool plus) {
    std::string o;
    auto hex = [](char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; };
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && hex(s[i + 1]) >= 0 && hex(s[i + 2]) >= 0) { o += (char)(hex(s[i + 1]) * 16 + hex(s[i + 2])); i += 2; }
        else o += plus && s[i] == '+' ? ' ' : s[i];
    }
    return o;
}
inline bool ToNumber(const std::string& s, float& f) {
    if (s.empty() || s.size() > 40) return false;
    char* e = nullptr;
    f = strtof(s.c_str(), &e);
    return e != s.c_str() && *e == 0;
}
inline void ParseParams(const std::string& q, std::vector<std::pair<std::string, std::string>>& out) {
    for (size_t a = 0; a < q.size() && out.size() < 512;) {
        size_t b = q.find('&', a);
        if (b == std::string::npos) b = q.size();
        std::string kv = q.substr(a, b - a);
        a = b + 1;
        if (kv.empty()) continue;
        size_t e = kv.find('=');
        out.push_back({UrlDecode(kv.substr(0, e), true), e == std::string::npos ? std::string() : UrlDecode(kv.substr(e + 1), true)});
    }
}

class HttpHub {
public:
    std::mutex mu;                       // guards everything public below
    std::vector<HttpListener> listeners;
    std::deque<HttpReq> log[2];          // per side, so a busy one cannot push the other out
    size_t maxLog = 2000;

    static double now() { return GetTickCount64() / 1000.0; }

    void start() {
        WSADATA w;
        WSAStartup(MAKEWORD(2, 2), &w);
        load();
        th = std::thread([this] { run(); });
    }
    void stop() { quit = true; if (th.joinable()) th.join(); WSACleanup(); }

    // Returns an error text, empty on success.
    std::string add(int side, int port, const std::string& name) {
        if (port < 1 || port > 65535) return "Port must be between 1 and 65535";
        std::lock_guard<std::mutex> g(mu);
        if (listeners.size() >= 32) return "32 listeners is the maximum";
        for (auto& l : listeners) if (l.port == port && l.side == side) return "There is already a listener on port " + std::to_string(port);
        HttpListener l;
        l.id = ++nextId;
        l.port = port;
        l.side = side;
        l.name = name;
        listeners.push_back(l);
        dirty = true;
        return {};
    }
    void remove(int id) {
        std::lock_guard<std::mutex> g(mu);
        for (size_t i = 0; i < listeners.size(); ++i)
            if (listeners[i].id == id) { closing.push_back(listeners[i].sock); listeners.erase(listeners.begin() + i); break; }
        dirty = true;
    }
    void changed() { dirty = true; }     // call with mu held after editing a listener
    // The listener of the other side on the same port. Call with mu held.
    HttpListener* twin(const HttpListener& l) { for (auto& o : listeners) if (o.port == l.port && o.side != l.side) return &o; return nullptr; }
    // Moves a listener and its requests to the other side. Call with mu held.
    bool move(HttpListener& l) {
        if (twin(l)) return false;
        auto &from = log[l.side], &to = log[1 - l.side];
        for (auto& r : from) if (r.listener == l.id) to.push_back(r);
        from.erase(std::remove_if(from.begin(), from.end(), [&](const HttpReq& r) { return r.listener == l.id; }), from.end());
        std::sort(to.begin(), to.end(), [](const HttpReq& a, const HttpReq& b) { return a.id < b.id; });
        l.side = 1 - l.side;
        dirty = true;
        return true;
    }

private:
    struct Conn { SOCKET s; int port; std::string in, out; size_t sent = 0; double t; bool replied = false; };
    std::thread th;
    std::atomic<bool> quit{false}, dirty{false};
    std::vector<SOCKET> closing;
    std::vector<Conn> conns;
    int nextId = 0;
    u64 nextReq = 0;

    static std::wstring file() {
        wchar_t p[MAX_PATH];
        GetModuleFileNameW(nullptr, p, MAX_PATH);
        std::wstring d(p);
        return d.substr(0, d.find_last_of(L"\\/")) + L"\\http_listeners.txt";
    }
    static std::string esc(const std::string& s) { std::string o; for (char c : s) o += c == '\\' ? "\\\\" : c == '\n' ? "\\n" : c == '\r' ? "" : c == '\t' ? "\\t" : std::string(1, c); return o; }
    static std::string unesc(const std::string& s) { std::string o; for (size_t i = 0; i < s.size(); ++i) { if (s[i] == '\\' && i + 1 < s.size()) { char c = s[++i]; o += c == 'n' ? '\n' : c == 't' ? '\t' : c; } else o += s[i]; } return o; }

    // one line per listener: port, on, name, reply, side, path (tab separated). Files from before
    // the split have no side: those were made for async.httpGet, so they become client listeners.
    void load() {
        FILE* f = _wfopen(file().c_str(), L"rb");
        if (!f) return;
        std::string d; char b[4096];
        for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0 && d.size() < (4u << 20);) d.append(b, n);
        fclose(f);
        std::set<std::pair<int, int>> used;
        for (size_t a = 0; a < d.size() && listeners.size() < 32;) {
            size_t e = d.find('\n', a); if (e == std::string::npos) e = d.size();
            std::string ln = d.substr(a, e - a); a = e + 1;
            while (!ln.empty() && ln.back() == '\r') ln.pop_back();
            std::vector<std::string> p;
            for (size_t x = 0; x <= ln.size();) { size_t y = ln.find('\t', x); if (y == std::string::npos) y = ln.size(); p.push_back(ln.substr(x, y - x)); x = y + 1; }
            int port = p.empty() ? 0 : atoi(p[0].c_str());
            int side = p.size() > 4 && p[4] == "server" ? HTTP_SERVER : HTTP_CLIENT;
            if (p.size() < 4 || port < 1 || port > 65535 || !used.insert({port, side}).second) continue;
            HttpListener l;
            l.id = ++nextId; l.port = port; l.side = side; if (p.size() > 5) l.path = unesc(p[5]); l.on = p[1] == "1"; l.name = unesc(p[2]); l.reply = unesc(p[3]);
            listeners.push_back(l);
        }
    }
    void save() {
        std::string d;
        { std::lock_guard<std::mutex> g(mu); for (auto& l : listeners) d += std::to_string(l.port) + "\t" + (l.on ? "1" : "0") + "\t" + esc(l.name) + "\t" + esc(l.reply) + "\t" + (l.side == HTTP_SERVER ? "server" : "client") + "\t" + esc(l.path) + "\n"; }
        if (FILE* f = _wfopen(file().c_str(), L"wb")) { fwrite(d.data(), 1, d.size(), f); fclose(f); }
    }

    static void openSock(HttpListener& l) {
        auto fail = [&](int e) {
            if (l.sock != INVALID_SOCKET) closesocket(l.sock);
            l.sock = INVALID_SOCKET; l.open = false; l.error = true; l.retryAt = now() + 3;
            l.state = e == WSAEADDRINUSE || e == WSAEACCES ? "Port is already used by another program (or reserved by Windows)" : "Could not open the port, error " + std::to_string(e);
        };
        l.sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (l.sock == INVALID_SOCKET) { fail(WSAGetLastError()); return; }
        BOOL yes = TRUE;
        setsockopt(l.sock, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (char*)&yes, sizeof yes);
        sockaddr_in a{};
        a.sin_family = AF_INET; a.sin_port = htons((u_short)l.port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (bind(l.sock, (sockaddr*)&a, sizeof a) || listen(l.sock, SOMAXCONN)) { fail(WSAGetLastError()); return; }
        u_long nb = 1;
        ioctlsocket(l.sock, FIONBIO, &nb);
        l.open = true; l.error = false; l.state = "Listening";
    }

    static size_t bodyLength(const std::string& head) {
        std::string h = head;
        for (char& c : h) c = (char)tolower((u8)c);
        size_t p = h.find("\r\ncontent-length:");
        return p == std::string::npos ? 0 : (size_t)strtoul(h.c_str() + p + 17, nullptr, 10);
    }

    // Consumes one complete request from c.in. Returns false if more data is needed.
    bool handle(Conn& c) {
        size_t he = c.in.find("\r\n\r\n");
        if (he == std::string::npos) return false;
        size_t bl = bodyLength(c.in.substr(0, he + 2));
        if (bl <= MAXREQ && c.in.size() < he + 4 + bl) return false;
        std::string line = c.in.substr(0, c.in.find("\r\n"));
        size_t a = line.find(' '), b = line.rfind(" HTTP/");
        std::string reply;
        int code = 200;
        if (a == std::string::npos || b == std::string::npos || b <= a || bl > MAXREQ) { code = 400; reply = "bad request"; }
        else {
            HttpReq r;
            r.method = line.substr(0, a);
            r.target = line.substr(a + 1, b - a - 1);  // Lua may send raw spaces, so cut at the last " HTTP/"
            size_t q = r.target.find('?');
            r.path = UrlDecode(r.target.substr(0, q), false);
            if (q != std::string::npos) ParseParams(r.target.substr(q + 1), r.params);
            r.body = c.in.substr(he + 4, bl);
            r.port = c.port; r.at = now();
            SYSTEMTIME st; GetLocalTime(&st);
            char t[32]; snprintf(t, sizeof t, "%02d:%02d:%02d.%03d", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
            r.clock = t;
            std::lock_guard<std::mutex> g(mu);
            r.id = ++nextReq;
            if (HttpListener* l = pick(r)) {
                record(*l, r);
                reply = l->reply;
                r.listener = l->id;
                auto& kept = log[l->side];
                kept.push_back(std::move(r));
                while (kept.size() > maxLog) kept.pop_front();
            }
        }
        c.out = (code == 200 ? "HTTP/1.1 200 OK\r\n" : "HTTP/1.1 400 Bad Request\r\n") + std::string("Content-Type: text/plain; charset=utf-8\r\nContent-Length: ") + std::to_string(reply.size()) + "\r\nConnection: close\r\n\r\n" + reply;
        c.in.clear();
        c.replied = true;
        return true;
    }
    // With two listeners on the port, the longer path that fits wins. One without a path takes the rest.
    HttpListener* pick(const HttpReq& r) {
        HttpListener *best = nullptr, *any = nullptr;
        for (auto& l : listeners) {
            if (!l.on || l.port != r.port) continue;
            if (!any || l.path.empty()) any = &l;
            if (r.path.compare(0, l.path.size(), l.path) == 0 && (!best || l.path.size() > best->path.size())) best = &l;
        }
        return best ? best : any;
    }
    static void record(HttpListener& l, const HttpReq& r) {
        l.count++;
        l.recent.push_back(r.at);
        while (!l.recent.empty() && r.at - l.recent.front() > 5) l.recent.pop_front();
        auto put = [&](const std::string& k, const std::string& v) {
            auto it = l.latest.find(k);
            if (it == l.latest.end()) { if (l.latest.size() >= 1000) { l.dropped++; return; } it = l.latest.emplace(k, HttpLatest()).first; }
            HttpLatest& x = it->second;
            x.text = v; x.at = r.at; x.count++;
            float f;
            x.number = ToNumber(v, f);
            if (!x.number || BadF(f)) return;
            x.num = f;
            x.mn = x.hist.empty() ? f : std::min(x.mn, f);
            x.mx = x.hist.empty() ? f : std::max(x.mx, f);
            x.hist.push_back(f);
            while (x.hist.size() > 600) x.hist.pop_front();
        };
        for (auto& p : r.params) {
            // "d=1,2,3" is a common way to pack telemetry: show each number as d[1], d[2], d[3]
            std::vector<std::string> parts;
            float f;
            bool all = p.second.find(',') != std::string::npos;
            for (size_t a = 0; all && a <= p.second.size() && parts.size() <= 128;) { size_t b = p.second.find(',', a); if (b == std::string::npos) b = p.second.size(); parts.push_back(p.second.substr(a, b - a)); a = b + 1; all = ToNumber(parts.back(), f); }
            if (all && parts.size() <= 128) for (size_t i = 0; i < parts.size(); ++i) put(p.first + Fmt("[%d]", (int)i + 1), parts[i]);
            else put(p.first, p.second);
        }
    }

    static const size_t MAXREQ = 1 << 20;

    void run() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);  // answer the game quickly, uses almost no time
        while (!quit) {
            if (dirty.exchange(false)) save();
            fd_set rd, wr;
            FD_ZERO(&rd); FD_ZERO(&wr);
            std::vector<std::array<u64, 2>> socks;  // socket, port
            {
                std::lock_guard<std::mutex> g(mu);
                for (SOCKET s : closing) if (s != INVALID_SOCKET) closesocket(s);
                closing.clear();
                for (auto& l : listeners) {
                    // A port can only be opened once: the second listener on it goes along with the first.
                    HttpListener* other = twin(l);
                    bool shared = l.on && l.sock == INVALID_SOCKET && other && other->on && other->sock != INVALID_SOCKET;
                    if (shared) { l.open = true; l.error = false; l.state = "Listening"; continue; }
                    if (l.on && l.sock == INVALID_SOCKET && now() >= l.retryAt) openSock(l);
                    if (!l.on && l.sock != INVALID_SOCKET) { closesocket(l.sock); l.sock = INVALID_SOCKET; }
                    if (!l.on) { l.open = l.error = false; l.retryAt = 0; l.state = "Off"; }
                    if (l.sock != INVALID_SOCKET) { FD_SET(l.sock, &rd); socks.push_back({{(u64)l.sock, (u64)l.port}}); }
                }
            }
            for (auto& c : conns) { if (c.replied) FD_SET(c.s, &wr); else FD_SET(c.s, &rd); }
            if (rd.fd_count + wr.fd_count == 0) { Sleep(50); continue; }
            timeval tv{0, 50000};
            if (select(0, &rd, &wr, nullptr, &tv) == SOCKET_ERROR) { Sleep(10); continue; }
            for (auto& l : socks)
                if (FD_ISSET((SOCKET)l[0], &rd))
                    while (conns.size() < MAXCONN) {
                        SOCKET s = accept((SOCKET)l[0], nullptr, nullptr);
                        if (s == INVALID_SOCKET) break;
                        u_long nb = 1; ioctlsocket(s, FIONBIO, &nb);
                        BOOL nd = TRUE; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char*)&nd, sizeof nd);
                        Conn c; c.s = s; c.port = (int)l[1]; c.t = now();
                        conns.push_back(std::move(c));
                    }
            for (size_t i = 0; i < conns.size();) {
                Conn& c = conns[i];
                bool drop = now() - c.t > 10;
                if (!drop && !c.replied && FD_ISSET(c.s, &rd)) {
                    char b[16384];
                    int n = recv(c.s, b, sizeof b, 0);
                    if (n > 0) { c.in.append(b, n); if (!handle(c) && c.in.size() > MAXREQ + 65536) drop = true; }
                    else if (n == 0 || WSAGetLastError() != WSAEWOULDBLOCK) drop = true;
                }
                if (!drop && c.replied) {
                    int n = send(c.s, c.out.data() + c.sent, (int)(c.out.size() - c.sent), 0);
                    if (n > 0) c.sent += n; else if (WSAGetLastError() != WSAEWOULDBLOCK) drop = true;
                    if (c.sent == c.out.size()) { shutdown(c.s, SD_SEND); drop = true; }
                }
                if (drop) { closesocket(c.s); conns.erase(conns.begin() + i); } else ++i;
            }
        }
        if (dirty) save();
        for (auto& c : conns) closesocket(c.s);
        for (auto& l : listeners) if (l.sock != INVALID_SOCKET) closesocket(l.sock);
    }
    static const size_t MAXCONN = 200;
};

// Sends one request the way the game does. Used by the "Send test" button. Returns the reply body or an error.
inline std::string HttpTest(int port, const std::string& target) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return "error: no socket";
    DWORD to = 1500;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char*)&to, sizeof to);
    sockaddr_in a{};
    a.sin_family = AF_INET; a.sin_port = htons((u_short)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    std::string out;
    if (connect(s, (sockaddr*)&a, sizeof a)) out = "error: connection refused";
    else {
        std::string q = "GET " + target + " HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n";
        send(s, q.data(), (int)q.size(), 0);
        char b[4096];
        for (int n; (n = recv(s, b, sizeof b, 0)) > 0;) out.append(b, n);
        size_t h = out.find("\r\n\r\n");
        out = h == std::string::npos ? "error: no reply" : out.substr(h + 4);
    }
    closesocket(s);
    return out;
}

// async.httpGet of the microcontroller simulator: the request the game sends, with the answers the game gives (compared on a server).
inline std::string HttpAsk(int port, const std::string& url, double limit = 1) {
    const char* refused = "connect(): Connection refused"; if (port < 1 || port > 65535) return refused;
    const ULONGLONG end = GetTickCount64() + (ULONGLONG)(limit * 1000); SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP); if (s == INVALID_SOCKET) return refused;
    struct Close { SOCKET s; ~Close() { closesocket(s); } } shut{s}; u_long nb = 1; ioctlsocket(s, FIONBIO, &nb);
    auto wait = [&](bool write) { const ULONGLONG t = GetTickCount64(); if (t >= end) return 0; fd_set a, b; FD_ZERO(&a); FD_ZERO(&b); FD_SET(s, &a); FD_SET(s, &b); const long ms = (long)(end - t); timeval tv{ms / 1000, ms % 1000 * 1000}; const int n = select(0, write ? nullptr : &a, write ? &a : nullptr, &b, &tv); return n <= 0 ? 0 : FD_ISSET(s, &a) ? 1 : -1; };
    sockaddr_in to{}; to.sin_family = AF_INET; to.sin_port = htons((u_short)port); to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(s, (sockaddr*)&to, sizeof to) && (WSAGetLastError() != WSAEWOULDBLOCK || wait(true) != 1)) return refused;   // Windows itself needs longer than the limit to report a closed port
    const std::string q = "GET " + url + " HTTP/1.1\r\nHost: 127.0.0.1\r\nAccept-Encoding: identity\r\nConnection: close\r\nContent-type: application/x-www-form-urlencoded\r\nAccept: text/plain\r\n\r\n";
    for (size_t at = 0; at < q.size();) { const int n = send(s, q.data() + at, (int)(q.size() - at), 0); if (n > 0) at += n; else if (WSAGetLastError() != WSAEWOULDBLOCK) return "Connection closed unexpectedly"; else if (wait(true) != 1) return "timeout"; }
    std::string in; size_t body = std::string::npos, want = std::string::npos;
    while (in.size() < (4u << 20)) {
        if (body == std::string::npos && (body = in.find("\r\n\r\n")) != std::string::npos) { body += 4; std::string h = in.substr(0, body); for (char& c : h) c = (char)tolower((u8)c); const size_t l = h.find("\r\ncontent-length:"); if (l != std::string::npos) want = (size_t)strtoul(h.c_str() + l + 17, nullptr, 10); }
        if (body != std::string::npos && want != std::string::npos && in.size() - body >= want) { in.resize(body + want); break; }
        char b[16384]; const int n = recv(s, b, sizeof b, 0); if (n > 0) { in.append(b, n); continue; } if (n == 0 || WSAGetLastError() != WSAEWOULDBLOCK) break; if (!wait(false)) return "timeout";
    }
    return body == std::string::npos || in.size() <= body ? "Connection closed unexpectedly" : in.substr(body);
}
// Sends them on a thread of its own, one after the other.
struct HttpAsker {
    ~HttpAsker() { { std::lock_guard<std::mutex> g(mu); quit = true; } cv.notify_all(); if (th.joinable()) th.join(); }
    void send(int p, const std::string& u) { std::lock_guard<std::mutex> g(mu); if (!th.joinable()) th = std::thread([this] { run(); }); port = p; url = u; ++want; cv.notify_all(); }
    bool done(std::string& r) { std::lock_guard<std::mutex> g(mu); if (have != want) return false; r = reply; return true; }
private:
    std::mutex mu; std::condition_variable cv; std::thread th; bool quit = false; unsigned want = 0, have = 0; int port = 0; std::string url, reply;
    void run() { std::unique_lock<std::mutex> g(mu); while (!quit) { if (have == want) { cv.wait(g); continue; } const unsigned n = want; const int p = port; const std::string u = url; g.unlock(); std::string r = HttpAsk(p, u); g.lock(); if (n == want) { reply = std::move(r); have = n; } } }
};
