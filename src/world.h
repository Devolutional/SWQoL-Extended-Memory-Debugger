// Reads the running world: seed, clock, settings, weather, map tiles, objects, characters, players, vehicles, zones, projectiles.
// Offsets were read out of the game's own addon functions (getTile, getObjectData, getWeather...) and checked against their answers.
#pragma once
#include "model.h"
#include <deque>
#include <mutex>

namespace WL {
// c_scene
enum : u32 {
    S_ENTITIES = 0x30, S_PROJECTILES = 0x6090, S_RADIOS = 0x6340, S_OBJECTS = 0x6418, S_TILES = 0x6550, S_WEATHER = 0xBB000, S_TICK = 0xBB0D4, S_DAYTICK = 0xBB0D8,
    S_DAYS = 0xBB0E0, S_SEED = 0xBB0E8, S_OIL = 0xBB2F8, S_VOLCANOS = 0xBB5B8, S_ZONES = 0xBB7C0, S_ZONES_SERVER = 0xBB758   // the dedicated server keeps a little less in front of these
};
// a vehicle in the world, loaded or not
enum : u32 { E_ID = 4, E_GROUP = 8, E_KIND = 0xC, E_XFORM = 0x10, E_AUTHORS = 0xA8, E_NAME = 0xC0, E_ONMAP = 0xD0, E_PLAYERMADE = 0xD1, E_STATIC = 0xD2, E_EDITABLE = 0xD6, E_INVULNERABLE = 0xD7, E_MISSION = 0xD8, E_REF = 0xE0, E_TAGS = 0x120, E_MISSIONPATH = 0x130, E_TEAM = 0x160, E_SIZE = 0x170 };
// an object: characters, animals, items, fires
enum : u32 {
    O_STATUS = 0, O_TYPE = 8, O_XFORM = 0x10, O_BODIES = 0x90, O_ID = 0x98, O_OUTFIT = 0x120, O_INTERACT = 0x128, O_ITEM = 0x240, O_ITEMS = 0x24C, O_AI = 0x3AD, O_DEST = 0x3B0,
    O_TGTVEH = 0x3C8, O_TGTCHAR = 0x3CC, O_TEAM = 0x3D0, O_HOSTILE = 0x3D4, O_AISTATE = 0x3D8, O_AIPHASE = 0x3DC, O_HP = 0x3F4, O_LIFE = 0x418, LIFE_FULL = 36000, O_NAME = 0x4C8, O_CREATURE = 0x580, O_SCALE = 0x584, O_SIZE = 0x588
};
// an active character: what a hand weapon is pointed at, and the seat it uses
enum : u32 { A_AIMCHAR = 0x804, A_AIMVEH = 0x808, A_SEAT = 0x2100, A_LOOK = 0x23F0 /* yaw, pitch */, SEAT_TYPE = 0x161C };
// c_application_data and a player in it
// On somebody else's server the game only fills the lists of the client: its own list of players, the vehicles near you and the marks on the map.
enum : u32 { D_PLAYERS_CLIENT = 0x458, D_PEER = 0x5B8, O_PEER = 0x42C, S_MARKS = 0x6030, M_LOADED = 0, M_POS = 8, M_ID = 0x5C, M_AUTHOR = 0xE0, M_NAME = 0xF0, M_ORIGIN = 0x100, M_EDITABLE = 0x101, LE_GROUP = 0x40, LE_NAME = 0x68 };
enum : u32 { D_PLAYERS = 0x410, D_ME = 0x470, P_PEER = 0x178, P_LINK = 0x218, P_NAME = 0x180, P_OBJECT = 0x190, P_ADMIN = 0x19A, P_AUTH = 0x19B, P_STEAM = 0x250 };
// Every radio in the world has a small record: it sits inside the radio block, or inside the character for a handheld radio.
enum : u32 {
    RX_BLOCK = 0x9B0, RX_CHARACTER = 0x2748, C_PEER = 0x2398, RX_FREQ_RECV = 0x900, RX_FREQ_SEND = 0x904,
    R_POS = 0, R_DIR = 0x18, R_FLAGS = 0x24, R_FREQ = 0x28, R_RANGE = 0x2C, R_POWER = 0x30, R_TX = 0x34, R_AUDIO_IN = 0x38, R_AUDIO_OUT = 0x40, R_VIDEO_IN = 0x48, R_VIDEO_OUT = 0x50, R_DATA_IN = 0x58, R_DATA_OUT = 0x60, R_SIGNAL = 0x68, R_SIZE = 0x70
};
enum : u32 { T_NAME = 0xD8, T_FLOOR = 0xC4, T_OWNED = 0xCD, T_COST = 0xD0 };
}

struct SettingDef { u32 off; const char* name; };
const SettingDef kSettings[] = {
    {0x48, "third_person"}, {0x49, "third_person_vehicle"}, {0x4A, "vehicle_damage"}, {0x4B, "player_damage"}, {0x4C, "npc_damage"}, {0x4D, "sharks"}, {0x4E, "megalodon"},
    {0x4F, "lightning"}, {0x50, "teleport_vehicle"}, {0x51, "fast_travel"}, {0x52, "rogue_mode"}, {0x58, "map_show_players"}, {0x59, "map_show_vehicles"},
    {0x5A, "show_3d_waypoints"}, {0x5B, "show_name_plates"}, {0x08, "infinite_money"}, {0x09, "unlock_all_islands"}, {0x0A, "settings_menu"}, {0x30, "despawn_on_leave"},
    {0x31, "unlock_all_components"}, {0x32, "settings_menu_lock"}, {0x33, "infinite_batteries"}, {0x34, "infinite_fuel"}, {0x35, "engine_overheating"}, {0x36, "ceasefire"},
    {0x37, "infinite_ammo"}, {0x38, "no_clip"}, {0x39, "map_teleport"}, {0x3A, "vehicle_spawning"}, {0x3B, "photo_mode"}, {0x3C, "respawning"}, {0x3D, "cleanup_vehicle"},
    {0x3E, "clear_fow"}, {0x3F, "override_weather"}, {0x40, "override_time"}, {0x41, "override_wind"}};

const char* const kObjTypes[] = {"none", "character", "small crate", "collectable", "basketball", "television", "barrel", "schematic", "debris", "chair", "food trolley", "med trolley", "clothing", "office chair",
    "book", "bottle", "frying pan", "mug", "saucepan", "stool", "telescope", "log", "bin", "book 2", "loot", "blue barrel", "buoyancy ring", "container", "gas canister", "pallet", "storage bin",
    "fire extinguisher", "tool trolley", "cafetiere", "tool drawers", "glass", "microwave", "plate", "closed box", "open box", "desk lamp", "eraser board", "folder", "funnel", "lamp", "microscope",
    "notebook", "pen marker", "pencil", "scales", "science beaker", "science cylinder", "science flask", "tub 1", "tub 2", "file stack", "toxic barrel", "flare", "fire", "animal", "map label", "iceberg",
    "gun flare", "vehicle flare", "ammo shell", "binoculars", "C4", "grenade", "vehicle chaff", "coal / resource", "meteorite", "glowstick", "creature", "drill rod", "fishing lure", "fishing hook"};
const char* const kCreatures[] = {"badger", "grizzly bear", "black bear", "polar bear", "chicken (barnevelder)", "chicken (marans)", "chicken (orpington)", "chicken (sussex)", "cow (angus)", "cow (hereford)",
    "cow (highland)", "cow (holstein)", "sasquatch", "yeti", "red deer (f)", "red deer (m)", "sika deer (f)", "sika deer (m)", "dog (beagle)", "dog (border collie)", "dog (boxer)", "dog (corgi)", "dog (dachshund)",
    "dog (dalmatian)", "dog (dobermann)", "dog (german shepherd)", "dog (greyhound)", "dog (jack russell)", "dog (labrador)", "dog (newfoundland)", "dog (pug)", "dog (shiba)", "dog (husky)", "dog (st bernard)",
    "dog (vizsla)", "dog (yorkshire terrier)", "red fox", "arctic fox", "goat (alpine)", "goat (bengal)", "goat (oberhasli)", "goat (saanen)", "arctic hare", "irish hare", "mountain hare", "horse (clydesdale)",
    "horse (friesian)", "horse (haflinger)", "horse (welara)", "muntjac (f)", "muntjac (m)", "penguin", "pig (saddleback)", "pig (old spot)", "pig (tamworth)", "pig (yorkshire)", "polar seal", "sheep (black nose)",
    "sheep (highlander)", "sheep (mule)", "wildcat", "arctic wolf", "coastal wolf", "plains wolf", "zombie", "zombie a", "zombie b", "zombie c", "zombie d", "zombie e", "zombie f", "zombie g", "zombie nurse",
    "zombie arctic", "zombie firefighter", "zombie pilot", "zombie police", "zombie ranger", "zombie scuba", "zombie tree surgeon", "zombie (f)", "zombie a (f)", "zombie b (f)", "zombie c (f)", "zombie d (f)",
    "zombie e (f)", "zombie f (f)", "zombie arctic (f)", "zombie firefighter (f)", "zombie hazmat (f)", "zombie pilot (f)", "zombie pirate (f)", "zombie police (f)", "zombie safari (f)", "zombie sar (f)",
    "zombie scuba (f)", "zombie surgeon (f)", "buffalo", "bighorn sheep", "roadrunner", "mountain lion", "crocodile", "coyote", "gila monster", "desert tortoise"};
const char* const kOutfits[] = {"none", "worker", "fishing", "waiter", "swimsuit", "military", "office", "police", "science", "medical", "wetsuit", "civilian"};
template <size_t N> inline std::string NameOf(const char* const (&t)[N], u32 i) { return i < N ? t[i] : "type " + std::to_string(i); }

// What setAIState numbers mean depends on the seat.
inline const char* SeatName(int t) { static const char* n[] = {"seat", "ship pilot", "helicopter pilot", "plane pilot", "gunner", "designator"}; return t >= 0 && t < 6 ? n[t] : "seat"; }
inline std::string AiStateName(int seat, int st) {
    if (st == 0) return "idle";
    if (seat == 2) return st == 1 ? "path to destination" : st == 2 ? "precise path (landing)" : st == 3 ? "gun run" : "state " + std::to_string(st);
    if (seat == 3) return st == 1 ? "path to destination" : st == 2 ? "gun run" : "state " + std::to_string(st);
    if (seat == 4) return st == 1 ? "fire at target" : "state " + std::to_string(st);
    if (seat == 5) return st == 1 ? "aim at target" : "state " + std::to_string(st);
    return st == 1 ? "path to destination" : "state " + std::to_string(st);
}

struct P3 { double x = 0, y = 0, z = 0; };
inline double Dist(const P3& a, const P3& b) { double x = a.x - b.x, y = a.y - b.y, z = a.z - b.z; return sqrt(x * x + y * y + z * z); }
inline double Bearing(const P3& a, const P3& b) { double d = atan2(b.x - a.x, b.z - a.z) * 57.29577951308232; return d < 0 ? d + 360 : d; }  // 0 = north (+Z), 90 = east (+X)

struct WTile { int x = 0, z = 0, grid = 0; u64 addr = 0; std::string name; float floor = 0; bool owned = false; u32 cost = 0; };
struct WObj {
    u64 addr = 0; u32 id = 0; int type = 0; P3 pos; float yaw = 0; bool active = false;
    std::string name; int outfit = 0, creature = -1, interact = 0; float scale = 1, hp = 100;
    bool ai = false; int aiState = 0, phase = 0, team = 0; u32 hostile = 0;   // hostile: one bit per team it attacks
    int tgtVeh = -1, tgtChar = -1; P3 dest;                                    // set by addons with setAITarget...
    int aimChar = -1, aimVeh = -1;                                             // what a hand weapon points at right now
    u64 body = 0, seat = 0, seatVeh = 0; int seatType = 0, seatVehId = -1;
    int items[11] = {}, item = 0;
    int peer = -1;                                                             // player using this character
    float ax[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, look[3] = {0, 0, 1}, pitch = 0;   // right, up and front of the body in the world, where the eyes point, and how high
    bool person() const { return type == 1; }
    bool alive() const { return hp > 0; }
    std::string title() const {
        if (!name.empty()) return name;
        if (type == 1) return Label("NPC", id);
        if (type == 72) return Label(creature >= 0 ? NameOf(kCreatures, creature).c_str() : "creature", id);
        return Label(NameOf(kObjTypes, type).c_str(), id);
    }
    static std::string Label(const char* a, u32 id) { return std::string(a) + " #" + std::to_string(id); }
};
struct WPlayer { int peer = -1; std::string name; bool admin = false, auth = false; u64 steam = 0, addr = 0, object = 0; u32 objId = 0; P3 pos; bool placed = false; };
struct WVeh {
    u64 addr = 0, vehicle = 0; int id = -1, group = 0, team = 0; P3 pos; float yaw = 0;
    bool isStatic = false, editable = false, invulnerable = false, loaded = false;
    bool bench = false;     // came from a workbench, so a player spawned it. False: an addon, a script or the map did.
    std::string mission;    // the addon it belongs to
    std::string name, tags; std::vector<std::pair<u64, std::string>> authors;
    int crewAi = 0, crewPlayers = 0;
    std::string title() const { return name.empty() ? "Vehicle " + std::to_string(id) : name + " (" + std::to_string(id) + ")"; }
};
// A radio, as the game's own radio step sees it.
struct WRadio {
    enum : u32 { LISTENS = 2, SENDS = 4, VIDEO = 8, DATA = 0x10, DISH = 0x20 };  // LISTENS and SENDS: does so all the time, no matter the transmit input
    u64 rec = 0, comp = 0, vehicle = 0;
    P3 pos; float dir[3] = {}; u32 flags = 0; int freq = 0, freqRecv = 0, freqSend = 0; float range = 0, power = 0, signal = 0; bool tx = false;
    Val sent, got; Slot in, out;               // composite going in and coming out
    std::string name; V3i voxel;
    int vehId = -1, peer = -1; u32 objId = 0;  // on a vehicle, or carried by a character
    int from = -1;                             // index of the radio it hears
    bool on() const { return power > 0; }
    bool sends() const { return on() && (tx || flags & SENDS); }
    bool listens() const { return on() && (flags & LISTENS || (!tx && !(flags & SENDS))); }
    bool oldType() const { return !(flags & (VIDEO | DATA)); }
};
inline double AirDensity(double y) { return y > 40000 ? 0 : pow(1 - y * 2.2413792976294644e-05, 5.35950231552124); }
// The game's formula. 0..1 is a link, below 0 is out of range. aimA, aimB: how well a dish points at the other radio, 1 for ordinary antennas.
struct RadioLink { double signal = 0, reach = 0, dist = 0, aimA = 1, aimB = 1; };
inline RadioLink LinkOf(const WRadio& a, const WRadio& b) {
    RadioLink l;
    auto c = [](double v) { return std::max(0.0, std::min(1.0, v)); };
    auto aim = [&](const WRadio& f, const WRadio& t) {
        double d = Dist(f.pos, t.pos), n = sqrt(f.dir[0] * f.dir[0] + f.dir[1] * f.dir[1] + f.dir[2] * f.dir[2]);
        if (!(f.flags & WRadio::DISH) || d < 1e-6 || n < 1e-6) return 1.0;
        return c(((f.dir[0] * (t.pos.x - f.pos.x) + f.dir[1] * (t.pos.y - f.pos.y) + f.dir[2] * (t.pos.z - f.pos.z)) / (d * n) - 0.9987499713897705) * 800);
    };
    l.dist = Dist(a.pos, b.pos); l.aimA = aim(a, b); l.aimB = aim(b, a);
    double thin = c(1 - (AirDensity(b.pos.y) * .5 + AirDensity(a.pos.y)));  // thin air carries further
    l.reach = (a.range + b.range + 2 * thin * thin * 128000) * a.power * b.power;
    double lo = std::min(a.pos.y, b.pos.y), hi = std::max(a.pos.y, b.pos.y);
    l.reach *= 1 - .75 * c(-lo / std::max(1.0, hi - lo));                   // water takes up to three quarters
    if (l.reach > 0) l.signal = (1 - l.dist / l.reach) * l.aimA * l.aimB;
    return l;
}
inline bool SameKind(const WRadio& a, const WRadio& b) { u32 x = a.flags ^ b.flags; return !(x & WRadio::VIDEO) || !(x & WRadio::DATA); }
struct WZone { u64 addr = 0; std::string name, tags; P3 pos, size; float radius = 0, yaw = 0; int type = 0; };
struct WSpot { u64 addr = 0; P3 pos; float r = 0, amount = 0; };
struct WShot { int type = 0, ammo = 0, age = 0, owner = 0; P3 pos, vel; };

struct WeatherMap { int n = 0; std::vector<u8> px; };
struct Weather { float temp = 0, rain = 0, fog = 0, dir = 0, wind = 0; float vx = 0, vz = 0, speed = 0, celsius = 0; };
struct WeatherField {
    WeatherMap a, b;
    float t = 0, k0 = 0, k1 = 0;
    bool forced = false, forcedWind = false;
    float fRain = 0, fFog = 0, fWind = 0, fDir = 0;
    std::vector<WSpot> storms;
    bool ok() const { return a.n > 1 && b.n > 1; }
    static void tex(const WeatherMap& m, double u, double v, float* o) {
        double fu = floor(u), fv = floor(v);
        float x = float(u - fu), y = float(v - fv);
        auto w = [&](double q) { int i = (int)fmod(q, m.n); return i < 0 ? i + m.n : i; };
        int x0 = w(fu), x1 = w(fu + 1), y0 = w(fv), y1 = w(fv + 1);
        const u8 *p = &m.px[(y0 * m.n + x0) * 4], *q = &m.px[(y0 * m.n + x1) * 4], *r = &m.px[(y1 * m.n + x0) * 4], *s = &m.px[(y1 * m.n + x1) * 4];
        for (int i = 0; i < 3; ++i) { float l = p[i] + (r[i] - p[i]) * y, h = q[i] + (s[i] - q[i]) * y; o[i] = (l + (h - l) * x) / 255.f; }
    }
    // Same result as server.getWeather. Swirling wind inside storms is not included in vx, vz.
    Weather at(const P3& p) const {
        Weather w;
        if (!ok()) return w;
        auto c = [](double v) { return (float)std::max(0.0, std::min(1.0, v)); };
        double U = (p.x / 256000 + .5) * 4, zf = p.z / 256000 + .5, V = zf * 4, n = a.n;
        float a1[3], b1[3], a2[3], b2[3];
        tex(a, (U - t * 1000.0) * n, (V + t * 100.0) * n, a1); tex(b, (U - t * 1000.0) * n, (V + t * 100.0) * n, b1);
        tex(a, (U - t * 100.0) * n, (V + t * 10.0) * n, a2); tex(b, (U - t * 100.0) * n, (V + t * 10.0) * n, b2);
        w.temp = c(1 - fabs(zf - .35) * 6 + a2[0] * a1[0] + k1 * .05 + k0 * .475);
        float rain = c((a2[1] * a1[1] - .15) * 5);
        w.fog = c(a2[2] * a1[2] * 3); w.dir = b1[0] * 6.2831855f; w.wind = c(b2[1] * b1[1] * 4);
        const float air = w.wind;
        w.rain = rain;
        for (auto& s : storms) {
            double d = sqrt((p.x - s.pos.x) * (p.x - s.pos.x) + (p.z - s.pos.z) * (p.z - s.pos.z));
            float k = 1 - c(s.r > 0 ? d / s.r : 1);
            w.rain = std::max(w.rain, k); w.wind = std::max(w.wind, k); w.fog = std::max(w.fog, k * .2f);
        }
        if (forcedWind) w.dir = fDir;
        if (forced) { w.fog = fFog; w.rain = fRain; w.wind = fWind; }
        w.speed = p.y <= 40000 ? (w.wind * .3999f + .0001f) * 100 * (float)pow(std::max(0.0, 1 - std::max(0.0, p.y) * 2.2413793e-5), 5.3595023) : 0;
        w.vx = -sinf(w.dir) * w.speed; w.vz = cosf(w.dir) * w.speed;
        float damp = 1 - c(p.y / 10000);
        w.wind *= damp; w.fog *= damp; w.rain *= damp;
        float wet = c((rain - .4) / .6), cold = c((air - .1) / .9), q = wet * .8f + cold * .2f;  // the game cools down in rain and wind
        q = q * q * q;
        float hot = 30 - q * 10, low = -15 - q * 15;
        w.celsius = std::max(-270.f, (low - hot) * (1 - w.temp) + hot - (float)(std::max(0.0, p.y) / 1000 * 6.5));
        return w;
    }
};

struct World {
    u64 scene = 0, state = 0, data = 0, settings = 0;
    double when = 0, readMs = 0;
    u32 seed = 0, tick = 0, dayTick = 0, days = 0;
    int dayLen = 0, nightLen = 0, money = 0, research = 0; u64 moneyAt = 0, researchAt = 0;  // 0: not found in this version
    u8 set[0x60] = {};
    int mePeer = -1; u64 meSteam = 0;
    bool joined = false, hidePlayers = false, hideVehicles = false;  // playing on somebody else's server: its map settings apply here too
    std::shared_ptr<const std::vector<WTile>> tiles;
    std::shared_ptr<const std::vector<WObj>> props;  // the thousands of loot spots that never move
    std::vector<WObj> objs;
    std::vector<WPlayer> players;
    std::vector<WVeh> vehs;
    std::vector<WZone> zones;
    std::vector<WSpot> volcanos, oil;
    std::vector<WShot> shots;
    std::vector<WRadio> radios;
    std::shared_ptr<const WeatherField> sky;
    float hours() const { return dayLen > 0 ? dayTick / (dayLen * 3600.f) * 24 : 0; }
    bool setting(u32 off) const { return off < sizeof set && set[off]; }
    const WObj* obj(u32 id) const { for (auto& o : objs) if (o.id == id) return &o; return nullptr; }
    const WVeh* veh(int id) const { for (auto& v : vehs) if (v.id == id) return &v; return nullptr; }
    const WPlayer* player(int peer) const { for (auto& p : players) if (p.peer == peer) return &p; return nullptr; }
    bool alone() const { int n = 0; for (auto& p : players) n += p.placed; return !joined && n <= 1; }
    // Yours: you sit in it, or a player spawned it from a workbench and that was you (your name is on it, or nobody else is here).
    // The game does not store who spawned a vehicle.
    bool mine(const WVeh& v, const WPlayer& p) const {
        auto* o = p.objId ? obj(p.objId) : nullptr;
        if (o && o->seatVehId == v.id && v.id >= 0) return true;
        if (!v.bench) return false;
        for (auto& a : v.authors) if ((p.steam && a.first == p.steam) || (!a.first && !p.name.empty() && a.second == p.name)) return true;   // a server only sends the name
        return !v.crewAi && alone();
    }
};

// Tables compiled into the game, found by their contents so an update does not break them.
struct GunRow { int id, shot, a, b, delay, delay2, spinUp, belt; float ammoMass, speed, recoil, heat, spread; };
struct ShotRow { int id, life, c; float keep, size, d; int e, f, g, h; float i, j, thrust; };
static_assert(sizeof(GunRow) == 0x34 && sizeof(ShotRow) == 0x34, "table rows are 52 bytes");
struct GameTables {
    u64 guns = 0, shots = 0, settings = 0;
    std::vector<GunRow> gun;
    std::vector<ShotRow> shot;
    static GameTables builtIn() {
        GameTables t;
        t.gun = {{0, 6, 5, 5, 2, 2, 0, 6, .25f, 800, .1f, .0125f, .01f}, {1, 7, 5, 5, 4, 4, 0, 6, .5f, 1000, .2f, .025f, .01f}, {2, 8, 5, 5, 1, 1, 30, 4, 1, 1000, .3f, .01f, .02f},
                 {3, 9, 5, 5, 16, 16, 0, 8, 2, 900, .5f, .08f, .01f}, {4, 12, 0, 3, 75, 75, 0, 16, 10, 800, 2, .02f, .01f}, {5, 13, 1, 5, 250, 250, 0, 16, 15, 700, 4, .02f, .005f},
                 {6, 14, 2, 5, 600, 600, 0, 16, 50, 600, 8, .02f, .005f}};
        const struct { int life; float keep, size, thrust; } s[] = {{1, .7f, .1f, 0}, {3, .8f, .3f, 0}, {8, .9f, .8f, 0}, {600, 1, 4, 0}, {300, .96f, .1f, 0}, {300, .97f, .1f, 0}, {300, .975f, .1f, 0}, {300, .98f, .2f, 0},
            {300, .99f, .3f, 0}, {600, .995f, .6f, 0}, {3600, .996f, .6f, .5f}, {3600, .997f, .8f, .5f}, {3600, .998f, 1, 0}, {3600, .999f, 2, 0}, {3600, .9995f, 4, 0}};
        for (int i = 0; i < 15; ++i) { ShotRow r{}; r.id = i; r.life = s[i].life; r.keep = s[i].keep; r.size = s[i].size; r.thrust = s[i].thrust; t.shot.push_back(r); }
        return t;
    }
    void find(const Proc& P) {
        *this = builtIn();
        IMAGE_DOS_HEADER dos{}; IMAGE_NT_HEADERS64 nt{};
        if (!P.read(P.base, &dos, sizeof dos) || !P.read(P.base + dos.e_lfanew, &nt, sizeof nt)) return;
        std::vector<IMAGE_SECTION_HEADER> sec(nt.FileHeader.NumberOfSections);
        P.read(P.base + dos.e_lfanew + FIELD_OFFSET(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader, sec.data(), sec.size() * sizeof sec[0]);
        const std::vector<u8> img = P.image();
        for (auto& s : sec) {
            bool code = s.Characteristics & IMAGE_SCN_MEM_EXECUTE;
            u32 n = s.Misc.VirtualSize;
            if (n < 64 || n > (64u << 20)) continue;
            if ((u64)s.VirtualAddress + n > img.size()) continue; const std::vector<u8> m(img.begin() + s.VirtualAddress, img.begin() + s.VirtualAddress + n);
            if (code) {  // "ticks / (settings->day_length * 3600)": imul r32,[rax],0E10h right after the call that returns the settings
                std::map<u64, int> votes;
                for (u32 i = 60; i + 8 < n; ++i) {
                    if (m[i] != 0x69 || (m[i + 1] & 0xC7) || m[i + 2] != 0x10 || m[i + 3] != 0x0E || m[i + 4] || m[i + 5]) continue;
                    for (u32 k = i - 40; k < i; ++k) {
                        if (m[k] != 0xE8) continue;
                        int rel; memcpy(&rel, &m[k + 1], 4);
                        int64_t f = (int64_t)k + 5 + rel;
                        if (f < 0 || f + 130 > n) continue;
                        for (int j = 0; j < 120; ++j)
                            if (m[f + j] == 0x48 && m[f + j + 1] == 0x8D && m[f + j + 2] == 0x05) { memcpy(&rel, &m[f + j + 3], 4); votes[P.base + s.VirtualAddress + f + j + 7 + rel]++; break; }
                    }
                }
                int best = 0;
                for (auto& v : votes) if (v.second > best && v.first > P.base && v.first < P.base + P.imgSize) { best = v.second; settings = v.first; }
            } else {
                auto rows = [&](auto& out, u64& at, int count, auto good) {
                    typedef typename std::remove_reference<decltype(out[0])>::type Row;
                    for (u32 i = 0; !at && i + sizeof(Row) * count <= n; i += 4) {
                        const Row* r = (const Row*)&m[i];
                        if (r[0].id != 0 || r[1].id != 1 || r[2].id != 2 || r[3].id != 3) continue;
                        bool ok = true;
                        for (int k = 0; ok && k < count; ++k) ok = r[k].id == k && good(r[k]);
                        if (ok) { out.assign(r, r + count); at = P.base + s.VirtualAddress + i; }
                    }
                };
                rows(gun, guns, 7, [](const GunRow& g) { return g.speed >= 50 && g.speed <= 5000 && g.shot > 0 && g.shot < 32 && g.delay > 0 && g.delay < 10000; });
                rows(shot, shots, 15, [](const ShotRow& g) { return g.keep > .5f && g.keep <= 1 && g.life > 0 && g.life < 100000; });
            }
        }
        if (settings) { int d[2] = {}; P.read(settings, d, 8); if (d[0] < 1 || d[0] > 100000 || d[1] < 1 || d[1] > 100000) settings = 0; }
    }
};
const char* const kGunNames[] = {"Machine gun", "Light autocannon", "Rotary autocannon", "Heavy autocannon", "Battle cannon", "Artillery cannon", "Bertha cannon"};

// Exactly what the game does to a projectile each tick (60 per second).
struct Shot {
    P3 p, v;     // metres, metres per second
    double t = 0;
};
inline double ShotGravity(double y) { double k = 138750.0 / (y + 138750.0); return 0.5 * k * k; }          // metres per second lost per tick: 30 m/s2 at sea level
inline double ShotWind(double keep) { return 1 - std::max(0.0, std::min(1.0, (keep - 0.91) / 0.1)); }     // share of the wind speed that pushes, per second
inline void ShotStep(Shot& s, double keep, double wx, double wz) {
    const double dx = s.v.x / 60, dy = s.v.y / 60, dz = s.v.z / 60, k = ShotWind(keep);
    s.v.x += wx / 60 * k; s.v.z += wz / 60 * k;
    s.p.x += dx; s.p.y += dy; s.p.z += dz;
    s.v.y -= ShotGravity(s.p.y);
    s.v.x *= keep; s.v.y *= keep; s.v.z *= keep;
    s.t += 1 / 60.0;
}

class WorldReader {
public:
    explicit WorldReader(std::shared_ptr<Builder> b) : B(std::move(b)), P(B->P) { tables.find(*P); exe = exePath(); }
    GameTables tables;
    std::string exe;  // folder the game runs from: tile shapes and constants are in rom\data next to it

    // 0 your own world, 1 a guest on somebody else's server, 2 a guest the server made admin, -1 when that can't be told yet.
    std::atomic<bool> menuOpen{false};   // the server lets everybody use the settings menu
    std::atomic<int> myPeer{-1};
    int guest(u64 scene) {
        if (scene != lastScene) { lastScene = scene; tiles.reset(); props.reset(); sky.reset(); data = 0; propAt = tileAt = skyAt = 0; still.clear(); }
        if (!data) findData(scene - L::STATE_SCENE);
        World w; w.settings = tables.settings; players(w); meSteam = 0; if (!data) return -1;
        if (w.joined) { meSteam = w.meSteam; for (auto& q : w.players) if (q.peer == w.mePeer) meName = q.name; }
        myPeer = w.mePeer; menuOpen = w.settings && !w.setting(0x32);
        const u64 me = P->ptr(data + WL::D_ME); const bool admin = Proc::isPtr(me) && P->rd<u8>(me + WL::P_ADMIN);
#ifdef CHECKS
        if (getenv("SW_AS_ADMIN")) return 2;
        if (getenv("SW_MENU_OPEN")) menuOpen = true; else if (w.joined) menuOpen = false; if (getenv("SW_AS_CLIENT")) return 1;
#endif
        return !w.joined ? 0 : admin ? 2 : 1;
    }
    // Whether this server has a player with this Steam ID and number.
    bool hasPlayer(u64 scene, u64 steam, int peer) {
        if (scene != lastScene) { lastScene = scene; data = 0; } if (!data) findData(scene - L::STATE_SCENE);
        World w; players(w); for (auto& q : w.players) if (q.steam == steam && q.peer == peer) return true; return false;
    }
    u64 meSteam = 0; std::string meName;                     // set by guest(), 0 unless you joined a server
    std::atomic<u64> lookFor{0};                             // on a server: the player who is sitting at this PC
    std::shared_ptr<World> read(u64 scene, double now) {
        auto w = std::make_shared<World>();
        LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
        w->when = now; w->scene = scene; w->state = scene - L::STATE_SCENE;
        if (scene != lastScene) { lastScene = scene; tiles.reset(); props.reset(); sky.reset(); data = 0; propAt = tileAt = skyAt = 0; still.clear(); }
        if (!data) findData(w->state);
        w->data = data; w->settings = tables.settings;
        struct { u32 tick, day; } tk = P->rd<decltype(tk)>(scene + WL::S_TICK);
        w->tick = tk.tick; w->dayTick = tk.day;
        w->days = P->rd<u32>(scene + WL::S_DAYS); w->seed = P->rd<u32>(scene + WL::S_SEED);
        if (tables.settings) { P->read(tables.settings, w->set, sizeof w->set); memcpy(&w->dayLen, w->set, 4); memcpy(&w->nightLen, w->set + 4, 4); }
        findMoney(); if (moneyAt) { w->moneyAt = scene + moneyAt; w->researchAt = scene + researchAt; w->money = P->rd<int>(w->moneyAt); w->research = P->rd<int>(w->researchAt); }
        players(*w);
        objects(*w, now);
        vehicles(*w);
        if (!tiles || now - tileAt > 10) { tiles = readTiles(scene); tileAt = now; }
        w->tiles = tiles; w->props = props;
        zones(*w); spots(*w); shots(*w); radios(*w);
        if (!sky || now - skyAt > 1) { sky = readSky(scene + WL::S_WEATHER); skyAt = now; }
        w->sky = sky;
        link(*w);
        QueryPerformanceCounter(&b);
        w->readMs = (b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart;
        return w;
    }

private:
    std::shared_ptr<Builder> B;
    std::shared_ptr<Proc> P;
    u64 lastScene = 0, data = 0;
    std::shared_ptr<const std::vector<WTile>> tiles;
    std::shared_ptr<const std::vector<WObj>> props;
    std::shared_ptr<const WeatherField> sky;
    double propAt = 0, tileAt = 0, skyAt = 0;
    std::unordered_set<u64> still;  // entries known to be loot spots

    u32 moneyAt = 0, researchAt = 0; bool moneyDone = false;
    // From the game's own server.getCurrency and getResearchPoints: mov rax,[rcx+10h]; mov eax,[rax+offset]; ret
    void findMoney() {
        if (moneyDone) return;
        moneyDone = true; u64 ops = 0; for (auto& v : P->vt) if (v.second.cls == "c_script_operators") ops = v.first;
        auto get = [&](int slot) -> u32 { u8 b[11]; u32 o; u64 f = ops ? P->ptr(ops + slot * 8) : 0; if (!f || !P->read(f, b, 11) || memcmp(b, "\x48\x8B\x41\x10\x8B\x80", 6) || b[10] != 0xC3) return 0; memcpy(&o, b + 6, 4); return o; };
        moneyAt = get(61); researchAt = get(63); if (researchAt != moneyAt + 4) moneyAt = researchAt = 0;
    }
    std::string exePath() const {
        wchar_t p[MAX_PATH * 2]; DWORD n = MAX_PATH * 2;
        if (!QueryFullProcessImageNameW(P->h, 0, p, &n)) return {};
        std::string s = Narrow(p);
        return s.substr(0, s.find_last_of("\\/"));
    }
    void findData(u64 state) {
        for (u64 a = state - 0x10000; a < state; a += 8) {
            static std::vector<u64> buf(0x2000);
            if (a == state - 0x10000) P->readLoose(a, (u8*)buf.data(), 0x10000);
            auto* c = P->classOf(buf[(a - (state - 0x10000)) / 8]);
            if (c && c->cls == "c_application_data") { data = a; return; }
        }
        // The game keeps it in the application object instead, right before the running state's pointer.
        if (P->stamp != L::KERNEL_STAMP) return;
        u64 k = P->ptr(P->base + L::KERNEL_RVA);
        if (!Proc::isPtr(k)) return;
        u64 app = k - L::APP_KERNEL;
        std::vector<u64> buf(0x4000);
        P->readLoose(app, (u8*)buf.data(), buf.size() * 8);
        for (size_t i = 0; i < buf.size(); ++i) {
            auto* c = P->classOf(buf[i]);
            if (c && c->cls == "c_application_data") { data = app + i * 8; return; }
        }
        for (size_t i = 0; i < buf.size(); ++i) if (Proc::isPtr(buf[i]) && B->cls(buf[i]) == "c_application_data") { data = buf[i]; return; }
    }
    static P3 at(const u8* m) { P3 p; memcpy(&p, m + 0x60, 24); return p; }
    static float yawOf(const u8* m) { double x, z; memcpy(&x, m + 0x40, 8); memcpy(&z, m + 0x50, 8); float d = (float)(atan2(x, z) * 57.29577951308232); return d < 0 ? d + 360 : d; }
    template <class T> static T get(const u8* b, u32 o) { T v; memcpy(&v, b + o, sizeof v); return v; }
    static bool finite(const P3& p) { return fabs(p.x) < 1e8 && fabs(p.y) < 1e8 && fabs(p.z) < 1e8; }

    void players(World& w) {
        if (!data) return;
        const u64 me = P->ptr(data + WL::D_ME); const bool host = !_stricmp(P->exe.c_str(), "server64.exe");
        const uint16_t mine = Proc::isPtr(me) ? P->rd<uint16_t>(me + WL::P_PEER) : P->rd<uint16_t>(data + WL::D_PEER);
        w.joined = !host && mine && mine != 0xFFFF;
#ifdef CHECKS
        if (getenv("SW_AS_CLIENT")) w.joined = true;
#endif
        auto list = B->ringPtrs(data + (w.joined ? WL::D_PLAYERS_CLIENT : WL::D_PLAYERS)); if (list.empty() && !host) list = B->ringPtrs(data + (w.joined ? WL::D_PLAYERS : WL::D_PLAYERS_CLIENT));
        if (w.joined && Proc::isPtr(me) && std::find_if(list.begin(), list.end(), [&](u64 p) { return P->rd<uint16_t>(p + WL::P_PEER) == mine; }) == list.end()) list.push_back(me);
        for (u64 p : list) {
            WPlayer q;
            q.addr = p; q.peer = P->rd<uint16_t>(p + WL::P_PEER); q.name = B->text(p + WL::P_NAME, 200);
            q.admin = P->rd<u8>(p + WL::P_ADMIN); q.auth = P->rd<u8>(p + WL::P_AUTH); q.steam = P->rd<u64>(p + WL::P_STEAM);
            q.object = P->ptr(p + WL::P_OBJECT);
            if ((p == me && !(host && lookFor && w.meSteam == lookFor)) || (w.joined && q.peer == mine)) {
                w.mePeer = q.peer; w.meSteam = q.steam;
                if (Proc::isPtr(me) && p != me) { if (!q.steam) w.meSteam = q.steam = P->rd<u64>(me + WL::P_STEAM); if (!Proc::isPtr(q.object)) q.object = P->ptr(me + WL::P_OBJECT); if (q.name.empty()) q.name = B->text(me + WL::P_NAME, 200); }
            }
            if (host && lookFor && q.steam == lookFor) { w.mePeer = q.peer; w.meSteam = q.steam; }
            w.players.push_back(q);
        }
        w.hidePlayers = w.joined && !w.setting(0x58);
        w.hideVehicles = w.joined && !w.setting(0x59);
#ifdef CHECKS
        if (const char* t = getenv("SW_AS_CLIENT")) { if (*t == '2') w.hidePlayers = w.hideVehicles = false; WPlayer q; q.peer = 2; q.name = "BobTheTester"; for (u64 o : B->ringPtrs(w.scene + WL::S_OBJECTS)) if (P->rd<int>(o + WL::O_TYPE) == 1) { q.object = o; break; } w.mePeer = 2; w.players.push_back(q); }
#endif
    }
    WObj object(u64 a) const {
        WObj o;
        u8 b[WL::O_SIZE];
        if (!P->read(a, b, sizeof b)) return o;
        o.addr = a; o.id = get<u32>(b, WL::O_ID); o.type = get<int>(b, WL::O_TYPE); o.pos = at(b + WL::O_XFORM); o.yaw = yawOf(b + WL::O_XFORM);
        for (int i = 0; i < 3; ++i) for (int k = 0; k < 3; ++k) { const float q = (float)get<double>(b, WL::O_XFORM + i * 32 + k * 8); if (fabsf(q) <= 1.01f) o.ax[i][k] = q; }
        memcpy(o.look, o.ax[2], 12);
        // While loaded it has a holder with four places, one per kind of body. The character comes first.
        u64 hold = get<u64>(b, WL::O_BODIES), body[4] = {}, act = 0;
        if (Proc::isPtr(hold) && P->read(hold, body, sizeof body)) { for (u64 q : body) o.active |= Proc::isPtr(q); act = body[0]; }
        o.hp = get<float>(b, WL::O_HP); o.scale = get<float>(b, WL::O_SCALE);
        if (o.type == 72) o.creature = get<int>(b, WL::O_CREATURE);
        if (o.type != 1) return o;
        o.outfit = get<int>(b, WL::O_OUTFIT); o.interact = get<int>(b, WL::O_INTERACT);
        o.ai = b[WL::O_AI]; o.aiState = get<int>(b, WL::O_AISTATE); o.phase = get<int>(b, WL::O_AIPHASE); o.team = get<int>(b, WL::O_TEAM); o.hostile = get<u32>(b, WL::O_HOSTILE);
        o.tgtVeh = get<int>(b, WL::O_TGTVEH); o.tgtChar = get<int>(b, WL::O_TGTCHAR); o.dest = get<P3>(b, WL::O_DEST);
        o.item = get<int>(b, WL::O_ITEM);
        for (int i = 0; i < 11; ++i) o.items[i] = get<int>(b, WL::O_ITEMS + i * 0x1C);
        if (get<u64>(b, WL::O_NAME)) o.name = B->text(a + WL::O_NAME, 200);
        if (Proc::isPtr(act)) {
            // The body itself only turns along with a seat. On foot the facing is in the look angles alone.
            float q[2]; if (P->read(act + WL::A_LOOK, q, 8) && fabsf(q[0]) < 100 && fabsf(q[1]) < 100) {
                const float s = sinf(q[0]), c = cosf(q[0]), u = sinf(q[1]), v = cosf(q[1]), t[4][3] = {{c, 0, -s}, {0, 1, 0}, {s, 0, c}, {s * v, -u, c * v}}; float r[4][3];
                for (int i = 0; i < 4; ++i) for (int k = 0; k < 3; ++k) r[i][k] = t[i][0] * o.ax[0][k] + t[i][1] * o.ax[1][k] + t[i][2] * o.ax[2][k];
                memcpy(o.ax, r, 36); memcpy(o.look, r[3], 12); o.yaw = atan2f(r[2][0], r[2][2]) * 57.29578f; if (o.yaw < 0) o.yaw += 360; o.pitch = asinf(std::max(-1.f, std::min(1.f, o.look[1]))) * 57.29578f;
            }
            o.body = act; int aim[2]; if (P->read(act + WL::A_AIMCHAR, aim, 8)) { o.aimChar = aim[0]; o.aimVeh = aim[1]; }
            u64 seat = P->ptr(act + WL::A_SEAT);
            if (Proc::isPtr(seat) && B->cls(seat).compare(0, 26, "c_scene_vehicle_component_") == 0) {
                o.seat = seat; o.seatVeh = P->ptr(P->ptr(seat + B->lay.compBody) + B->lay.bodyVehicle);
                o.seatType = P->rd<int>(seat + WL::SEAT_TYPE);
                if (o.seatType < 0 || o.seatType > 5) o.seatType = 0;
            }
        }
        return o;
    }
    void objects(World& w, double now) {
        auto list = B->ringPtrs(w.scene + WL::S_OBJECTS);
        bool all = !props || now - propAt > 8;
        std::shared_ptr<std::vector<WObj>> fresh;
        if (all) { fresh = std::make_shared<std::vector<WObj>>(); still.clear(); propAt = now; }
        for (u64 a : list) {
            if (!all && still.count(a)) continue;
            WObj o = object(a);
            if (!o.addr || !finite(o.pos)) continue;
            if (o.type == 24 && !o.active) { still.insert(a); if (fresh) { fresh->push_back(o); continue; } }
            w.objs.push_back(std::move(o));
        }
        if (fresh) props = fresh;
    }
    void vehicles(World& w) {
        for (u64 e : B->ringPtrs(w.scene + WL::S_ENTITIES)) {
#ifdef CHECKS
            if (getenv("SW_AS_CLIENT")) break;
#endif
            u8 b[WL::E_SIZE];
            if (!P->read(e, b, sizeof b) || get<int>(b, WL::E_KIND) != 2) continue;
            WVeh v;
            v.addr = e; v.id = get<int>(b, WL::E_ID); v.group = get<int>(b, WL::E_GROUP); v.team = get<int>(b, WL::E_TEAM);
            v.pos = at(b + WL::E_XFORM); v.yaw = yawOf(b + WL::E_XFORM);
            v.isStatic = b[WL::E_STATIC]; v.editable = b[WL::E_EDITABLE]; v.invulnerable = b[WL::E_INVULNERABLE];
            if (!finite(v.pos)) continue;
            v.mission = B->text(e + WL::E_MISSIONPATH, 400);
            v.bench = b[WL::E_ONMAP] && !b[WL::E_MISSION] && !v.isStatic && v.mission.empty() && (w.joined || b[WL::E_PLAYERMADE]);  // the last flag stays on the server
            struct { u8 removed, pad[3]; int id; u64 veh; u32 type; } z{};
            u64 ref = get<u64>(b, WL::E_REF);
            if (Proc::isPtr(ref) && P->read(ref, &z, 20) && z.type == L::VE_IS_VEHICLE && !z.removed && Proc::isPtr(z.veh)) {
                Ring r;
                if (B->ring(z.veh, r) && r.count) { v.vehicle = z.veh; v.loaded = true; }
            }
            v.name = B->text(e + WL::E_NAME, 300); v.tags = B->text(e + WL::E_TAGS, 2000);
            Ring r;
            if (B->ring(e + WL::E_AUTHORS, r) && r.count < 64)
                for (u32 i = 0; i < r.count; ++i) { u64 x = r.data + (r.head + i) % r.cap * 0x18ull; v.authors.push_back({P->ptr(x), B->text(x + 8, 200)}); }
            if (v.name.empty() && v.vehicle) v.name = B->text(v.vehicle + L::V_NAME, 300);
            w.vehs.push_back(std::move(v));
        }
        if (!w.joined) return;
        for (u64 m : B->ringPtrs(w.scene + WL::S_MARKS)) {
            WVeh v; v.addr = m; v.id = P->rd<int>(m + WL::M_ID); v.pos = P->rd<P3>(m + WL::M_POS); if (w.veh(v.id) || !finite(v.pos)) continue;
            v.name = B->text(m + WL::M_NAME, 300); v.editable = P->rd<u8>(m + WL::M_EDITABLE); v.bench = P->rd<u8>(m + WL::M_ORIGIN) == 1;
            const std::string by = B->text(m + WL::M_AUTHOR, 200); if (!by.empty()) v.authors.push_back({0, by}); w.vehs.push_back(std::move(v));
        }
        for (u64 e : B->ringPtrs(w.scene + L::SCENE_VEHICLES)) {
            struct { u8 removed, pad[3]; int id; u64 veh; u32 type; } z{}; u8 m[0x80]; Ring r;
            if (!P->read(e, &z, 20) || z.type != L::VE_IS_VEHICLE || z.removed || !Proc::isPtr(z.veh) || !B->ring(z.veh, r) || !r.count || !P->read(z.veh + L::V_XFORM, m, sizeof m) || !finite(at(m))) continue;
            WVeh* v = const_cast<WVeh*>(w.veh(z.id)); if (!v) { w.vehs.push_back({}); v = &w.vehs.back(); v->id = z.id; }
            v->addr = e; v->vehicle = z.veh; v->loaded = true; v->group = P->rd<int>(e + WL::LE_GROUP); v->pos = at(m); v->yaw = yawOf(m);
            if (v->name.empty()) v->name = B->text(e + WL::LE_NAME, 300); if (v->name.empty()) v->name = B->text(z.veh + L::V_NAME, 300);
        }
    }
    void walk(std::vector<WTile>& out, int grid, u64 n, int x, int z, int size, int depth) const {
        if (!Proc::isPtr(n) || depth > 12) return;
        if (size == 1) {
            u64 t = P->ptr(n);
            u8 b[0xF0];
            if (!Proc::isPtr(t) || !P->read(t, b, sizeof b)) return;
            WTile k;
            k.x = x; k.z = z; k.grid = grid; k.addr = t; k.name = B->text(t + WL::T_NAME, 300);
            k.floor = get<float>(b, WL::T_FLOOR); k.owned = b[WL::T_OWNED]; k.cost = get<u32>(b, WL::T_COST);
            size_t s = k.name.find_last_of("\\/"); if (s != std::string::npos) k.name = k.name.substr(s + 1);
            if (k.name.size() > 4 && k.name.compare(k.name.size() - 4, 4, ".xml") == 0) k.name.resize(k.name.size() - 4);
#ifdef CHECKS
            { static const char* q = getenv("SW_TILE_SHIFT"); int dx = 0, dz = 0; if (q && sscanf(q, "%d,%d", &dx, &dz) == 2) { k.x += dx; k.z += dz; } }   // test builds: brings land next to the test vehicles
#endif
            if (!k.name.empty()) out.push_back(k);
            return;
        }
        u64 c[4];
        if (!P->read(n, c, 32)) return;
        for (int q = 0; q < 4; ++q) walk(out, grid, c[q], x + (q & 1 ? size / 2 : 0), z + (q & 2 ? size / 2 : 0), size / 2, depth + 1);
    }
    std::shared_ptr<const std::vector<WTile>> readTiles(u64 scene) const {
        auto out = std::make_shared<std::vector<WTile>>();
        Ring r;
        if (B->ring(scene + WL::S_TILES, r))
            for (u32 i = 0; i < std::min(r.count, 4u); ++i) {
                u64 g = r.data + (r.head + i) % r.cap * 0x270ull;
                struct { u64 c[4]; int w, h, cx, cz; } z;
                if (!P->read(g + 8, &z, 48)) continue;
                for (int q = 0; q < 4; ++q) walk(*out, i, z.c[q], z.cx + (q & 1 ? 0 : -128), z.cz + (q & 2 ? 0 : -128), 128, 0);
            }
        return out;
    }
    void zones(World& w) const {
        for (u64 z : B->ringPtrs(w.scene + (_stricmp(P->exe.c_str(), "server64.exe") ? WL::S_ZONES : WL::S_ZONES_SERVER))) {
            WZone q;
            q.addr = z; q.name = B->text(z + 0x58, 300); q.tags = B->text(z + 0x68, 2000);
            u8 m[0x80];
            if (!P->read(z + 0x98, m, sizeof m)) continue;  // world transform, kept up to date for zones on vehicles too
            P3 lo = P->rd<P3>(z + 0x120), hi = P->rd<P3>(z + 0x138);
            q.pos = at(m); q.yaw = yawOf(m); q.size = {hi.x - lo.x, hi.y - lo.y, hi.z - lo.z}; q.radius = P->rd<float>(z + 0x150); q.type = P->rd<int>(z + 0x118);
            if (finite(q.pos)) w.zones.push_back(q);
        }
    }
    void spots(World& w) const {
        Ring r;
        if (B->ring(w.scene + WL::S_VOLCANOS, r) && r.count < 500)
            for (u32 i = 0; i < r.count; ++i) { WSpot s; s.addr = r.data + (r.head + i) % r.cap * 0x100ull; s.pos = P->rd<P3>(s.addr + 8); if (finite(s.pos)) w.volcanos.push_back(s); }
        if (B->ring(w.scene + WL::S_OIL, r) && r.count < 5000)
            for (u64 o : B->ringPtrs(w.scene + WL::S_OIL)) {
                WSpot s; s.addr = P->ptr(o + 0x38);
                if (!Proc::isPtr(s.addr)) continue;
                s.pos = P->rd<P3>(s.addr); s.r = P->rd<float>(s.addr + 0x18); s.amount = P->rd<float>(s.addr + 0x20) * 10;
                if (finite(s.pos) && s.r >= 0 && s.r < 1e6f) w.oil.push_back(s);
            }
    }
    void shots(World& w) const {
        Ring r;
        if (!B->ring(w.scene + WL::S_PROJECTILES, r) || r.count > 20000 || !r.count) return;
        std::vector<u8> b(r.cap * 0x78ull);
        P->readLoose(r.data, b.data(), b.size());
        for (u32 i = 0; i < r.count; ++i) {
            const u8* p = &b[(r.head + i) % r.cap * 0x78ull];
            WShot s;
            s.type = get<int>(p, 0); s.ammo = get<int>(p, 4); s.age = get<int>(p, 8); s.pos = get<P3>(p, 0x10); s.vel = get<P3>(p, 0x28); s.owner = get<int>(p, 0x50);
            if (finite(s.pos)) w.shots.push_back(s);
        }
    }
    void radios(World& w) const {
        for (u64 a : B->ringPtrs(w.scene + WL::S_RADIOS)) {
            u8 b[WL::R_SIZE];
            if (!P->read(a, b, sizeof b)) continue;
            WRadio r;
            r.rec = a; r.pos = get<P3>(b, WL::R_POS); memcpy(r.dir, b + WL::R_DIR, 12); r.flags = get<u32>(b, WL::R_FLAGS); r.freq = r.freqRecv = r.freqSend = get<int>(b, WL::R_FREQ);
            r.range = get<float>(b, WL::R_RANGE); r.power = get<float>(b, WL::R_POWER); r.tx = b[WL::R_TX];
            if (!finite(r.pos) || BadF(r.range) || BadF(r.power)) continue;
            u64 sig = get<u64>(b, WL::R_SIGNAL);
            if (Proc::isPtr(sig)) r.signal = P->rd<float>(sig + L::S_VALUE);
            if (BadF(r.signal)) r.signal = 0;
            r.in.kind = r.out.kind = K_COMPOSITE; r.out.output = true; r.in.addr = get<u64>(b, WL::R_DATA_IN); r.out.addr = get<u64>(b, WL::R_DATA_OUT);
            if (Proc::isPtr(r.in.addr)) r.sent = B->slotValue(r.in);
            if (Proc::isPtr(r.out.addr)) r.got = B->slotValue(r.out);
            u64 c = a - WL::RX_BLOCK;
            if (B->cls(c) == "c_scene_vehicle_component_rx") {
                r.comp = c; r.vehicle = P->ptr(P->ptr(c + B->lay.compBody) + B->lay.bodyVehicle); r.voxel = P->rd<V3i>(c + L::C_VOXEL);
                r.freqRecv = P->rd<int>(c + WL::RX_FREQ_RECV); r.freqSend = P->rd<int>(c + WL::RX_FREQ_SEND);
                std::string own = B->text(c + L::C_NAME, 200); auto d = B->definition(P->ptr(c + L::C_DEF));
                r.name = !own.empty() ? own : !d->name.empty() ? d->name : "Radio";
            } else { r.name = "Handheld radio"; int q = P->rd<uint16_t>(a - WL::RX_CHARACTER + WL::C_PEER); r.peer = q == 0xFFFF ? -1 : q; }
            w.radios.push_back(std::move(r));
        }
    }
    std::shared_ptr<const WeatherField> readSky(u64 a) const {
        auto s = std::make_shared<WeatherField>();
        auto img = [&](u64 m, WeatherMap& o) {
            if (sky && sky->a.n) { o = m == a ? sky->a : sky->b; return; }  // the pictures never change while a world is loaded
            int n = P->rd<uint16_t>(m + 6);
            auto l = B->ringPtrs(m + 0x10);
            if (n < 2 || n > 4096 || l.empty()) return;
            o.px.resize((size_t)n * n * 4);
            if (P->read(P->ptr(l[0]), o.px.data(), o.px.size())) o.n = n;
        };
        img(a, s->a); img(a + 0x28, s->b);
        float t[3]; if (P->read(a + 0xAC, t, 12)) { s->t = t[0]; s->k0 = t[1]; s->k1 = t[2]; }
        if (tables.settings) { s->forced = P->rd<u8>(tables.settings + 0x3F); s->forcedWind = P->rd<u8>(tables.settings + 0x41); }
        s->fFog = P->rd<float>(a + 0x90); s->fRain = P->rd<float>(a + 0x98); s->fWind = P->rd<float>(a + 0xA0); s->fDir = P->rd<float>(a + 0xA8);
        Ring r;
        if (B->ring(a + 0x78, r) && r.count < 100)
            for (u32 i = 0; i < r.count; ++i) { WSpot q; q.addr = r.data + (r.head + i) % r.cap * 0x98ull; P3 p = P->rd<P3>(q.addr + 0x18); q.pos = p; q.r = P->rd<float>(q.addr + 0x4C); if (finite(p)) s->storms.push_back(q); }
        return s;
    }
    void link(World& w) const {
        std::unordered_map<u64, WVeh*> byAddr;
        for (auto& v : w.vehs) if (v.vehicle) byAddr[v.vehicle] = &v;
        std::unordered_map<u64, WPlayer*> byObj;
        for (auto& p : w.players) if (Proc::isPtr(p.object)) byObj[p.object] = &p;
        if (w.joined) for (auto& o : w.objs) if (o.person() && !byObj.count(o.addr)) { const uint16_t n = P->rd<uint16_t>(o.addr + WL::O_PEER); for (auto& p : w.players) if (n != 0xFFFF && p.peer == n && !Proc::isPtr(p.object)) { p.object = o.addr; byObj[o.addr] = &p; } }
        for (auto& o : w.objs) {
            auto p = byObj.find(o.addr);
            if (p != byObj.end()) { o.peer = p->second->peer; o.name = p->second->name; p->second->objId = o.id; p->second->pos = o.pos; p->second->placed = true; }
            auto v = byAddr.find(o.seatVeh);
            if (o.seatVeh && v != byAddr.end()) { o.seatVehId = v->second->id; (o.peer >= 0 ? v->second->crewPlayers : v->second->crewAi)++; }
        }
        for (auto& r : w.radios) {
            auto v = byAddr.find(r.vehicle);
            if (r.comp && v != byAddr.end()) r.vehId = v->second->id;
            if (r.comp) continue;
            u64 body = r.rec - WL::RX_CHARACTER;
            for (auto& o : w.objs) if (o.person() && o.active && (P->ptr(o.addr) == body || P->ptr(P->ptr(o.addr + WL::O_BODIES)) == body)) { r.objId = o.id; r.peer = o.peer; break; }
        }
        auto* me = w.player(w.mePeer);
        // Other people's frequencies and data are theirs: on somebody else's server only your own radios are listed.
        if (w.joined) w.radios.erase(std::remove_if(w.radios.begin(), w.radios.end(), [&](const WRadio& r) { auto* v = r.comp ? w.veh(r.vehId) : nullptr; return r.comp ? !me || !v || !w.mine(*v, *me) : r.peer < 0 || r.peer != w.mePeer; }), w.radios.end());
        for (auto& r : w.radios) {
            if (!r.listens() || r.signal <= 0) continue;
            double best = 0;
            for (size_t i = 0; i < w.radios.size(); ++i) {
                auto& q = w.radios[i];
                if (&q == &r || q.freq != r.freq || !q.sends() || !SameKind(r, q)) continue;
                double s = LinkOf(r, q).signal;
                if (s > best) { best = s; r.from = (int)i; }
            }
        }
        if (!w.joined) return;
        // What the server's map hides is only shown where you could walk over and see it.
        const bool here = me && me->placed; const P3 my = here ? me->pos : P3{};
        auto close = [&](const P3& p) { const double x = p.x - my.x, y = p.y - my.y, z = p.z - my.z; return here && x * x + y * y + z * z < 100.0 * 100; };
        if (w.hideVehicles) w.vehs.erase(std::remove_if(w.vehs.begin(), w.vehs.end(), [&](const WVeh& v) { return !(me && w.mine(v, *me)) && !close(v.pos); }), w.vehs.end());
        if (w.hidePlayers) w.objs.erase(std::remove_if(w.objs.begin(), w.objs.end(), [&](const WObj& o) { return o.peer >= 0 && o.peer != w.mePeer && !close(o.pos); }), w.objs.end());
        if (w.hideVehicles) w.objs.erase(std::remove_if(w.objs.begin(), w.objs.end(), [&](const WObj& o) { return o.seatVeh && o.peer != w.mePeer && !close(o.pos) && !w.veh(o.seatVehId); }), w.objs.end());
        if (w.hidePlayers) for (auto& p : w.players) if (p.peer != w.mePeer && !close(p.pos)) p.placed = false;
        if (w.hideVehicles) w.shots.clear();
    }
};
