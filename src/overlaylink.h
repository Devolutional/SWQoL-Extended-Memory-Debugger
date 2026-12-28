// The shared memory the overlay DLL opens in the game: its settings, its messages and the length of every frame.
// The layout is the one in overlay/src/link.rs.
#pragma once
#include <deque>
#include "mem.h"

struct OverlayLink {
    enum : u32 { MAGIC = 0x4B4E4C53, VERSION = 1, SIZE = 0x4000, FRAMES = 2048, SAVE = 1000, UNLOAD = 1001, O_BUILD = 0x20, O_FRAME = 8, O_ALIVE = 0xC, O_WIND = 0x10, O_WINDSTAMP = 0x18, O_REQUEST = 0x24, O_DONE = 0x28, O_INDEX = 0x2C, O_VALUE = 0x30, O_VALUES = 0x40, O_PRESENT = 0xC0, O_NOTE = 0x140, NOTE_SIZE = 0x1C0, O_FRAMES = 0x310 };
    enum { VIEW_ON, VIEW_M, PARTS_ON, PARTS_M, TREES_ON, TREES_M, WORLD_M, RADAR_FOV, RADAR_SWEEP, RADAR_TARGETS, TRAJECTORIES, EDITOR_FOV, JOINTS, LOADED_ON, LOADED_M, TEXT, TEXT_RADAR, TEXT_SWEEP, TEXT_NAME, TEXT_STATE, TEXT_DATA, TEXT_WEAPON, TEXT_IMPACT, RADAR_ACTIVE, BODIES, COUNT };

    // Call it every frame with the game that is attached.
    void update(DWORD id) {
        const double now = GetTickCount64() / 1000.0;
        if (id != pid || (p && word(0) != MAGIC)) { close(); pid = id; tried = 0; }
        if (!p && pid && now - tried > 1) {
            tried = now;
            wchar_t name[64]; swprintf(name, 64, L"Local\\SWMemOverlay-%lu", pid);
            map = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, name);
            if (map) p = (volatile u8*)MapViewOfFile(map, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, SIZE);
            if (p && (word(0) != MAGIC || word(4) != VERSION)) close();
        }
        if (!p || queue.empty() || word(O_REQUEST) != word(O_DONE)) return;
        set(O_INDEX, queue.front().first); setf(O_VALUE, queue.front().second); queue.pop_front();
        MemoryBarrier(); set(O_REQUEST, word(O_REQUEST) + 1);
    }
    // The game stops drawing frames while it loads, so give it some time.
    bool on() const { return p && word(O_ALIVE) && GetTickCount() - word(O_ALIVE) < 3000; }
    bool has(int i) const { return p && word(O_PRESENT + i * 4); }
    float value(int i) const { for (auto it = queue.rbegin(); it != queue.rend(); ++it) if ((int)it->first == i) return it->second; return p ? getf(O_VALUES + i * 4) : 0; }
    void request(u32 i, float v) { for (auto& q : queue) if (q.first == i) { q.second = v; return; } queue.push_back({i, v}); }
    void wind(float x, float z) { if (!p) return; setf(O_WIND, x); setf(O_WIND + 4, z); MemoryBarrier(); DWORD t = GetTickCount(); set(O_WINDSTAMP, t ? t : 1); }
    std::string note() const { char b[NOTE_SIZE + 1] = {}; if (p) for (u32 i = 0; i < NOTE_SIZE; ++i) b[i] = (char)p[O_NOTE + i]; return b; }
    u32 frames() const { return p ? word(O_FRAME) : 0; }
    float frame(u32 i) const { return getf(O_FRAMES + i % FRAMES * 4); }
    void close() { if (p) UnmapViewOfFile((const void*)p); if (map) CloseHandle(map); p = nullptr; map = nullptr; queue.clear(); }

private:
    HANDLE map = nullptr; volatile u8* p = nullptr; DWORD pid = 0; double tried = 0;
    std::deque<std::pair<u32, float>> queue;
    u32 word(u32 o) const { return *(volatile u32*)(p + o); }
    void set(u32 o, u32 v) { *(volatile u32*)(p + o) = v; }
    float getf(u32 o) const { u32 v = word(o); float f; memcpy(&f, &v, 4); return f; }
    void setf(u32 o, float f) { u32 v; memcpy(&v, &f, 4); set(o, v); }
};
