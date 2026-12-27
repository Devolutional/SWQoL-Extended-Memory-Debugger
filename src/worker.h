// Background thread: attaches, scans, keeps live values flowing. The UI only reads published copies.
#pragma once
#include "nets.h"
#include "world.h"
#include "ownserver.h"
#include <condition_variable>
#include <deque>
#include <mutex>

struct Live {
    std::shared_ptr<const Vehicle> veh;
    std::vector<Val> slots;                  // parallel to veh->slots
    std::vector<std::vector<Val>> pins;      // parallel to veh->mcs[i].pins (only the open microcontroller is refreshed)
    std::vector<Body> bodies;
    std::shared_ptr<const Nets> nets;        // only while one of the network tabs is open
    double readMs = 0;
};

struct Watch {
    int uid = 0;
    std::string name;
    u64 addr = 0, vt = 0;     // object address and its vtable: used to notice when the object is gone
    bool isPin = false;
    Slot slot;
    McPin pin;
    float scale = 1;          // for raw values that are shown in another unit
    int channel = 0;          // composite: 1..32 number, -1..-32 on/off
    std::deque<float> hist;
    float last = 0, mn = 0, mx = 0;
    bool alive = true, any = false;
};

class Worker {
public:
    std::mutex mu;
    std::shared_ptr<Proc> proc;
    std::shared_ptr<Builder> builder;
    std::shared_ptr<const Snapshot> snap;
    Live live;
    std::shared_ptr<const World> world;
    std::shared_ptr<const GameTables> tables;
    std::string gameDir;
    std::vector<Watch> watches;
    std::string status = "Looking for Stormworks...";
    bool error = false;
    std::atomic<bool> scanning{false}, attached{false}, wantScan{false}, fullScan{false}, direct{false}, paused{false}, wantWorld{false}, wantNets{false}, guard{false};
    std::atomic<int> guest{-1};              // with guard on: 0 your own world, 1 a guest on somebody else's server, 2 a guest with admin rights, -1 not known yet
    std::atomic<bool> menuOpen{false}; std::atomic<int> myPeer{-1};   // as a guest: whether the server's settings menu is open to all, and your peer ID
    std::atomic<float> progress{0};
    std::atomic<u64> selVeh{0};   // first body address identifies a vehicle
    std::atomic<int> selMc{-1};
    std::atomic<int> rateHz{15}, autoScanSec{30};
    std::atomic<DWORD> wantPid{0};
    OwnServer own;                           // the server on this PC that you joined, if there is one
    std::atomic<u64> youSteam{0}, meSteam{0}; std::atomic<DWORD> gamePid{0};   // you, and the game you came from, while the editor is attached to your server

    void start() { th = std::thread([this] { run(); }); }
    void stop() { own.stop(); quit = true; if (th.joinable()) th.join(); }
    static double now() { return GetTickCount64() / 1000.0; }
    static double preciseNow() { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart / f.QuadPart; }

private:
    std::thread th, scanTh;
    std::shared_ptr<Builder> scanB;
    std::shared_ptr<Snapshot> scanSnap;
    std::atomic<bool> scanDone{false};
    std::atomic<bool> quit{false};
    double lastScan = 0, lastCheck = 0, lastWorld = 0, lastGuest = 0;
    std::unique_ptr<WorldReader> wr;
    NetReader nr;
    u64 serial = 0;

    void say(const std::string& s, bool e = false) { std::lock_guard<std::mutex> g(mu); status = s; error = e; }

    void detach(const std::string& why) {
        endScan(false);
        attached = false; direct = false; guest = -1;
        std::lock_guard<std::mutex> g(mu);
        wr.reset(); world.reset(); tables.reset();
        proc.reset(); builder.reset(); snap.reset(); live = Live(); status = why; error = false;
        for (auto& w : watches) w.alive = false;
    }

    void publish(std::shared_ptr<Snapshot> s) {
        s->serial = ++serial;
        std::lock_guard<std::mutex> g(mu);
        snap = s;
    }

    void tryAttach() {
        auto ps = FindStormworks();
        DWORD pid = wantPid;
        if (pid) {
            auto it = std::find_if(ps.begin(), ps.end(), [&](const ProcInfo& p) { return p.pid == pid; });
            if (it != ps.end()) std::iter_swap(ps.begin(), it); else wantPid = 0;
        }
        if (ps.empty()) { say("Stormworks is not running. Start the game and this will attach by itself."); Sleep(700); return; }
        auto p = std::make_shared<Proc>();
        std::string err;
        if (!p->open(ps[0], err)) { say(err, true); Sleep(1500); return; }
        auto b = std::make_shared<Builder>(p);
        if (b->compVt.empty()) { say("Attached, but no vehicle component classes were found in this executable.", true); Sleep(1500); return; }
        { std::lock_guard<std::mutex> g(mu); proc = p; builder = b; status = "Attached"; error = false; }
        attached = true;
        wantScan = true;
    }

    // The heap scan runs beside the live polling, with its own Builder, so values never freeze.
    void beginScan() {
        if (scanTh.joinable()) return;
        scanning = true; progress = 0; scanDone = false;
        auto p = proc;
        bool full = fullScan.exchange(false);
        scanTh = std::thread([this, p, full] {
            scanB = std::make_shared<Builder>(p);
            scanSnap = scanB->scan(&progress, full);
            scanDone = true;
        });
    }
    void endScan(bool keep) {
        if (!scanTh.joinable()) return;
        scanTh.join();
        scanning = false;
        lastScan = now();
        if (!keep || !proc || !proc->alive()) return;
        builder->lay = scanB->lay;
        builder->scene = scanB->scene;
        direct = scanB->scene != 0;
        say(scanSnap->vehicles.empty() ? "No active vehicles in memory. Spawn one in the game, then press F5." : "Live");
        publish(scanSnap);
    }

    // cheap: notices blocks added/removed and despawned vehicles without scanning the whole heap
    void checkKnown() {
        std::shared_ptr<const Snapshot> cur;
        { std::lock_guard<std::mutex> g(mu); cur = snap; }
        if (!cur) return;
        std::shared_ptr<Snapshot> n;
        std::vector<u64> listed;
        Snapshot seen;
        if (builder->scene) {
            if (builder->sceneOk(builder->scene)) listed = builder->sceneVehicles(&seen);
            else {  // world reloaded or back in the main menu
                builder->scene = builder->findScene();
                direct = builder->scene != 0;
                if (!direct) { wantScan = true; return; }
                listed = builder->sceneVehicles(&seen);
            }
        } else if ((builder->scene = builder->findScene())) { wantScan = true; return; }
        for (size_t i = 0; i < cur->vehicles.size(); ++i) {
            std::vector<u64> bodies;
            bool gone = false;
            bool same = builder->unchanged(*cur->vehicles[i], bodies, gone);
            if (builder->scene && cur->vehicles[i]->listed && !Builder::has(listed, cur->vehicles[i]->addr)) { gone = true; same = false; }
            if (same) continue;
            if (!n) n = std::make_shared<Snapshot>(*cur);
            n->vehicles[i] = gone ? nullptr : builder->buildVehicle(cur->vehicles[i]->addr, bodies);
        }
        for (u64 a : listed) {
            bool known = false;
            for (auto& v : cur->vehicles) known |= v->addr == a;
            if (known) continue;
            auto bodies = builder->ringPtrs(a);
            if (bodies.empty()) continue;
            if (!n) n = std::make_shared<Snapshot>(*cur);
            n->vehicles.push_back(builder->buildVehicle(a, bodies));
        }
        if (!n && builder->scene && (seen.listed != cur->listed || seen.removed != cur->removed || seen.empty != cur->empty || seen.others != cur->others)) n = std::make_shared<Snapshot>(*cur);
        if (!n) return;
        n->listed = seen.listed; n->removed = seen.removed; n->empty = seen.empty; n->others = seen.others;
        auto& v = n->vehicles;
        v.erase(std::remove_if(v.begin(), v.end(), [](auto& x) { return !x || x->bodies.empty(); }), v.end());
        Builder::sortVehicles(*n);
        say(v.empty() ? "No active vehicles. Spawn one in the game." : "Live");
        publish(n);
    }

    void poll() {
        std::shared_ptr<const Snapshot> cur;
        std::vector<Watch> ws;
        { std::lock_guard<std::mutex> g(mu); cur = snap; ws = watches; for (auto& w : ws) w.hist.clear(); }
        if (!cur) return;
        Live l;
        u64 sel = selVeh;
        for (auto& v : cur->vehicles) if (!v->bodies.empty() && (v->bodies[0].addr == sel || (!l.veh && !sel))) l.veh = v;
        LARGE_INTEGER f, a, b;
        QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
        if (l.veh) {
            l.slots.resize(l.veh->slots.size());
            for (size_t i = 0; i < l.slots.size(); ++i) if (l.veh->slots[i].exists) l.slots[i] = builder->slotValue(l.veh->slots[i]);
            l.pins.resize(l.veh->mcs.size());
            int m = selMc;
            if (m >= 0 && m < (int)l.pins.size()) {
                auto& pins = l.veh->mcs[m].pins;
                l.pins[m].resize(pins.size());
                for (size_t i = 0; i < pins.size(); ++i) l.pins[m][i] = builder->pinValue(pins[i]);
            }
            l.bodies = l.veh->bodies;
            for (auto& b : l.bodies) builder->readMotion(b);
            if (wantNets) l.nets = std::make_shared<Nets>(nr.read(*builder, l.veh));
        }
        for (auto& w : ws) {
            w.alive = proc->ptr(w.addr) == w.vt;
            if (!w.alive) continue;
            Val v = w.isPin ? builder->pinValue(w.pin) : builder->slotValue(w.slot);
            Kind k = w.isPin ? w.pin.kind : w.slot.kind;
            w.last = k != K_COMPOSITE ? v.num * w.scale : w.channel > 0 ? v.ch[w.channel - 1] : (float)(v.mask >> (-w.channel - 1) & 1);
        }
        QueryPerformanceCounter(&b);
        l.readMs = (b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart;
        std::lock_guard<std::mutex> g(mu);
        live = std::move(l);
        for (auto& w : ws)
            for (auto& t : watches)
                if (t.uid == w.uid) {
                    t.alive = w.alive;
                    if (!w.alive) continue;
                    t.last = w.last;
                    if (!BadF(w.last)) { t.mn = t.any ? std::min(t.mn, w.last) : w.last; t.mx = t.any ? std::max(t.mx, w.last) : w.last; t.any = true; }
                    t.hist.push_back(BadF(w.last) ? 0 : w.last);
                    while (t.hist.size() > 600) t.hist.pop_front();
                }
    }

    void readWorld(double t) {
        if (!wr) {
            wr.reset(new WorldReader(builder)); wr->lookFor = meSteam.load();
            std::lock_guard<std::mutex> g(mu);
            tables = std::make_shared<GameTables>(wr->tables); gameDir = wr->exe;
        }
        std::shared_ptr<const World> w;
        if (builder->scene && builder->sceneOk(builder->scene)) w = wr->read(builder->scene, t);
        std::lock_guard<std::mutex> g(mu);
        world = w;
    }

    void run() {
        while (!quit) {
            if (!attached) { tryAttach(); continue; }
            if (!proc->alive()) { detach("Stormworks closed. Waiting for it to start again."); continue; }
            if (wantPid && wantPid != proc->pid) { detach("Switching process..."); continue; }
            double t = now();
            if (scanning && scanDone) endScan(true);
            if (!scanning && (wantScan.exchange(false) || (autoScanSec > 0 && !direct && !paused && t - lastScan > autoScanSec))) beginScan();
            if (!paused) {
                if (t - lastCheck > 1.0) { lastCheck = t; checkKnown(); }
                poll();
                if (wantWorld && t - lastWorld > 0.095) { lastWorld = t; readWorld(preciseNow()); }
            }
            if ((guest < 0 || t - lastGuest > 0.5)) {
                lastGuest = t;
                if (!wr) readWorld(preciseNow());
                const bool there = builder->scene && builder->sceneOk(builder->scene); int g = there ? wr->guest(builder->scene) : direct ? 0 : -1; menuOpen = wr->menuOpen.load(); myPeer = wr->myPeer.load();
                const u64 id = there ? wr->meSteam : 0; own.you(id, wr->meName, myPeer); if (id) youSteam = id;
#ifdef CHECKS
                if (getenv("SW_OWN") && g == 1) own.pid = (DWORD)atoi(getenv("SW_OWN"));
#endif
                guest = g == 1 && own.pid ? 2 : g;   // your own server: nothing to ask for
            }
            double end = t + 1.0 / std::max(1, rateHz.load());
            Sleep((DWORD)std::max(5.0, std::min(500.0, (end - now()) * 1000)));
        }
        endScan(false);
    }
};
