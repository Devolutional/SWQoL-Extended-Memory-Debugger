// When you join a server that runs on this PC, it is your own: finds it, so that nothing has to be locked and the editor can go to it.
// It counts only if that server itself has you in its list of players. Any other server running here at the same time doesn't.
#pragma once
#include <mutex>
#include <thread>
#include "world.h"

class OwnServer {
public:
    std::atomic<DWORD> pid{0};        // server64.exe that you are playing on, or 0
    ~OwnServer() { stop(); }
    void stop() { quit = true; if (th.joinable()) th.join(); }
    // Who you are in the game you joined. steam 0: not joined anywhere.
    void you(u64 steam, const std::string& name, int peer) {
        { std::lock_guard<std::mutex> g(mu); meSteam = steam; meName = name; mePeer = peer; }
        if (!steam) pid = 0; else if (!th.joinable()) th = std::thread([this] { run(); });
    }

private:
    std::thread th; std::atomic<bool> quit{false}; std::mutex mu; u64 meSteam = 0; std::string meName; int mePeer = -1;
    struct Seen { std::shared_ptr<Builder> b; std::unique_ptr<WorldReader> r; u64 at = 0; };
    std::map<DWORD, Seen> seen;

    void run() {
        while (!quit) {
            u64 steam; int peer; { std::lock_guard<std::mutex> g(mu); steam = meSteam; peer = mePeer; }
            DWORD found = 0;
            if (steam) {
                std::set<DWORD> there;
                for (auto& p : FindStormworks()) {
                    if (_stricmp(p.exe.c_str(), "server64.exe")) continue; there.insert(p.pid);
                    auto& s = seen[p.pid];
                    if (!s.b) { auto P = std::make_shared<Proc>(); std::string e; if (!P->open(p, e)) { seen.erase(p.pid); continue; } s.b = std::make_shared<Builder>(P); s.r.reset(new WorldReader(s.b)); }
                    if (!s.b->sceneOk(s.b->scene) && !(s.b->scene = s.b->findScene()) && (!s.at || GetTickCount64() - s.at > 20000)) { s.at = GetTickCount64(); s.b->scan(nullptr); }   // a server's world is only found by a search
                    if (s.b->scene && s.r->hasPlayer(s.b->scene, steam, peer)) { found = p.pid; break; }
                }
                for (auto i = seen.begin(); i != seen.end();) if (there.count(i->first)) ++i; else i = seen.erase(i);
            } else seen.clear();
            { std::lock_guard<std::mutex> g(mu); if (steam == meSteam) pid = found; }
            for (int i = 0; i < 20 && !quit; ++i) Sleep(100);
        }
    }
};
