// Runs the script of a component without the game: its nodes get values from the page, shafts, batteries and tanks are simple stand-ins.
// Matrices are the game's: 16 numbers, the place at 13, 14, 15. Included by studio.h.
#pragma once
extern "C" {
#include "../lua/lualib.h"
}
static const char kComponentLua[] = R"LUA(---@class SWMatrix
---@class SWCompositeData
---@field bool_values boolean[] on/off channels 1 to 32
---@field float_values number[] number channels 1 to 32
---@alias SWFluidType
---| 0 # water
---| 1 # diesel
---| 2 # jet fuel
---| 3 # air
---| 4 # carbon dioxide
---| 5 # oil
---| 6 # seawater
---| 7 # steam
---| 8 # slurry
---| 9 # saturated slurry
---| 10 # oxygen
---| 11 # nitrogen
---| 12 # hydrogen
parser = {}
---Loads and saves an on/off value with the vehicle. Works in onParse only.
---@param id string name in the vehicle file
---@param value boolean what to save
---@return boolean value what was loaded
---@return boolean success
function parser.parseBool(id, value) end
---Loads and saves a number with the vehicle. Works in onParse only.
---@param id string name in the vehicle file
---@param value number what to save
---@return number value what was loaded
---@return boolean success
function parser.parseNumber(id, value) end
---Loads and saves a text with the vehicle. Works in onParse only.
---@param id string name in the vehicle file
---@param value string what to save
---@return string value what was loaded
---@return boolean success
function parser.parseString(id, value) end
matrix = {}
---Both one after the other: b first, then a.
---@param a SWMatrix
---@param b SWMatrix
---@return SWMatrix
function matrix.multiply(a, b) end
---Moves the point x, y, z (w 1) or turns the direction x, y, z (w 0).
---@param m SWMatrix
---@param x number
---@param y number
---@param z number
---@param w number
---@return number x
---@return number y
---@return number z
---@return number w
function matrix.multiplyXYZW(m, x, y, z, w) end
---@param m SWMatrix
---@return SWMatrix
function matrix.transpose(m) end
---Changes nothing: no turn, no move.
---@return SWMatrix
function matrix.identity() end
---@param radians number
---@return SWMatrix
function matrix.rotationX(radians) end
---@param radians number
---@return SWMatrix
function matrix.rotationY(radians) end
---@param radians number
---@return SWMatrix
function matrix.rotationZ(radians) end
---In metres. One block is 0.25.
---@param x number
---@param y number
---@param z number
---@return SWMatrix
function matrix.translation(x, y, z) end
---Where a matrix moves to.
---@param m SWMatrix
---@return number x
---@return number y
---@return number z
function matrix.position(m) end
---@param a SWMatrix
---@param b SWMatrix
---@return number
function matrix.distance(a, b) end
---The turn around y that faces along x, z.
---@param x number
---@param z number
---@return number radians
function matrix.rotationToFaceXZ(x, z) end
component = {}
---Reads an on/off input. Each kind of node counts from 0 on its own.
---@param index integer
---@return boolean value
---@return boolean success
function component.getInputLogicSlotBool(index) end
---Reads a number input.
---@param index integer
---@return number value
---@return boolean success
function component.getInputLogicSlotFloat(index) end
---Reads a composite input.
---@param index integer
---@return SWCompositeData composite
---@return boolean success
function component.getInputLogicSlotComposite(index) end
---@param index integer
---@param value boolean
---@return boolean success
function component.setOutputLogicSlotBool(index, value) end
---@param index integer
---@param value number
---@return boolean success
function component.setOutputLogicSlotFloat(index, value) end
---@param index integer
---@param composite SWCompositeData
---@return boolean success
function component.setOutputLogicSlotComposite(index, composite) end
---@param index integer
---@return boolean connected
---@return boolean success
function component.slotTorqueIsConnected(index) end
---Pulls the shaft towards a speed, like a flywheel of that mass touching it. More mass pulls harder.
---@param index integer
---@param mass number
---@param rps number turns per second to pull it to
---@return number rps the speed of the shaft now
---@return boolean success
function component.slotTorqueApplyMomentum(index, mass, rps) end
---Joins two shafts, like a clutch or gearbox.
---@param index integer
---@param index_other integer
---@return boolean success
function component.slotTorqueCreateBridge(index, index_other) end
---@param index integer
---@return boolean success
function component.slotTorqueDestroyBridge(index) end
---How much goes across the bridge, 0 to 1.
---@param index integer
---@param factor number
---@return boolean success
function component.slotTorqueSetBridgeFactor(index, factor) end
---Gear ratio of the bridge.
---@param index integer
---@param ratio number
---@return boolean success
function component.slotTorqueSetBridgeRatio(index, ratio) end
---Lets fluid run between a pipe and a tank of this component.
---@param index integer fluid node
---@param index_fluid_contents integer tank
---@param pump_pressure number pressure added towards the tank
---@param flow_factor number 0 closed to 1 open
---@param is_one_way_in_to_slot boolean nothing goes from the pipe into the tank
---@param is_one_way_out_of_slot boolean nothing goes from the tank into the pipe
---@param filter integer one bit for each fluid that may pass
---@param index_fluid_contents_transfer integer tank that gets what passes, or -1
---@return boolean success
function component.slotFluidResolveFlow(index, index_fluid_contents, pump_pressure, flow_factor, is_one_way_in_to_slot, is_one_way_out_of_slot, filter, index_fluid_contents_transfer) end
---Lets fluid run between two pipes.
---@param index integer
---@param index_other integer
---@param pump_pressure number
---@param flow_factor number 0 closed to 1 open
---@param is_one_way boolean
---@param filter integer one bit for each fluid that may pass
---@param index_fluid_contents_transfer integer tank that gets what passes, or -1
---@return boolean success
function component.slotFluidResolveFlowToSlot(index, index_other, pump_pressure, flow_factor, is_one_way, filter, index_fluid_contents_transfer) end
---@param index integer
---@return boolean connected
---@return boolean success
function component.slotElectricIsConnected(index) end
---@param index integer
---@param charge number
---@return boolean success
function component.slotElectricAddCharge(index, charge) end
---@param index integer
---@param charge number
---@return number charge_factor how much of it there was, 0 to 1
---@return boolean success
function component.slotElectricRemoveCharge(index, charge) end
---How full the batteries on this wire are, 0 to 1.
---@param index integer
---@return number charge_factor
---@return boolean success
function component.slotElectricGetChargeFactor(index) end
---@param index_src integer
---@param index_dst integer
---@param volume number litres
---@return boolean success
function component.fluidContentsTransferVolume(index_src, index_dst, volume) end
---@param index_src integer
---@param index_dst integer
---@param fluid_type SWFluidType what stays behind
---@param volume number litres
---@return boolean success
function component.fluidContentsTransferVolumeExceptType(index_src, index_dst, fluid_type, volume) end
---@param index integer
---@param fluid_type SWFluidType
---@param volume number litres
---@return boolean success
function component.fluidContentsSetFluidTypeVolume(index, fluid_type, volume) end
---@param index integer
---@param fluid_type SWFluidType
---@return number volume litres
---@return boolean success
function component.fluidContentsGetFluidTypeVolume(index, fluid_type) end
---@param index integer
---@return number volume litres
---@return boolean success
function component.fluidContentsGetVolume(index) end
---@param index integer
---@param capacity number litres
---@return boolean success
function component.fluidContentsSetCapacity(index, capacity) end
---@param index integer
---@return number capacity litres
---@return boolean success
function component.fluidContentsGetCapacity(index) end
---@param index integer
---@return number pressure
---@return boolean success
function component.fluidContentsGetPressure(index) end
---Heats everything in a ball.
---@param offset_x number
---@param offset_y number
---@param offset_z number
---@param radius number
---@return boolean success
function component.heaterSetSphere(offset_x, offset_y, offset_z, radius) end
---Heats everything in a turned box.
---@param local_transform SWMatrix
---@param bounds_x number
---@param bounds_y number
---@param bounds_z number
---@return boolean success
function component.heaterSetOrientedBox(local_transform, bounds_x, bounds_y, bounds_z) end
---@param temperature number
---@return boolean success
function component.heaterSetTemperature(temperature) end
---@param factor number 0 to 1
---@return boolean success
function component.heaterSetFactor(factor) end
---Plays a sound once.
---@param channel_index integer
---@param effect_index integer the sound, in the order of the Sounds list, from 0
---@param offset_x number
---@param offset_y number
---@param offset_z number
---@param radius_inner number full volume up to here
---@param radius_outer number silent from here on
---@param volume number
---@param pitch number
---@param priority number
---@return boolean success
function component.sfxPlayOnce(channel_index, effect_index, offset_x, offset_y, offset_z, radius_inner, radius_outer, volume, pitch, priority) end
---Plays a sound until sfxStop.
---@param channel_index integer
---@param effect_index integer the sound, in the order of the Sounds list, from 0
---@param offset_x number
---@param offset_y number
---@param offset_z number
---@param radius_inner number full volume up to here
---@param radius_outer number silent from here on
---@param volume number
---@param pitch number
---@param priority number
---@return boolean success
function component.sfxPlayLoop(channel_index, effect_index, offset_x, offset_y, offset_z, radius_inner, radius_outer, volume, pitch, priority) end
---@param channel_index integer
---@param offset_x number
---@param offset_y number
---@param offset_z number
---@param radius_inner number
---@param radius_outer number
---@param volume number
---@param pitch number
---@return boolean success
function component.sfxUpdate(channel_index, offset_x, offset_y, offset_z, radius_inner, radius_outer, volume, pitch) end
---@param channel_index integer
---@return boolean success
function component.sfxStop(channel_index) end
---Draws model 0. Works in onRender only.
---@param local_transform SWMatrix
---@return boolean success
function component.renderMesh0(local_transform) end
---Draws model 1. Works in onRender only.
---@param local_transform SWMatrix
---@return boolean success
function component.renderMesh1(local_transform) end
---Draws model 2. Works in onRender only.
---@param local_transform SWMatrix
---@return boolean success
function component.renderMesh2(local_transform) end
---@param offset_x number
---@param offset_y number
---@param offset_z number
---@param col_r number
---@param col_g number
---@param col_b number
---@param range number
---@param is_volume boolean
---@param is_infrared boolean
---@return boolean success
function component.renderLight(offset_x, offset_y, offset_z, col_r, col_g, col_b, range, is_volume, is_infrared) end
---@param local_transform SWMatrix
---@param is_infrared boolean
---@return boolean success
function component.renderLaser(local_transform, is_infrared) end
---Pushes the vehicle at a point, in the directions of this component.
---@param force_x number
---@param force_y number
---@param force_z number
---@param offset_x number
---@param offset_y number
---@param offset_z number
---@param is_activate boolean also wakes a vehicle that lies still
---@return boolean success
function component.physicsImpulse(force_x, force_y, force_z, offset_x, offset_y, offset_z, is_activate) end
---How far it is to the first thing between two points.
---@param offset_x0 number
---@param offset_y0 number
---@param offset_z0 number
---@param offset_x1 number
---@param offset_y1 number
---@param offset_z1 number
---@return number hit_distance
---@return boolean success
function component.physicsRaycast(offset_x0, offset_y0, offset_z0, offset_x1, offset_y1, offset_z1) end
---@return number x
---@return number y
---@return number z
---@return boolean success
function component.physicsGetLinearVelocity() end
---@param offset_x number
---@param offset_y number
---@param offset_z number
---@return number x
---@return number y
---@return number z
---@return boolean success
function component.physicsGetLinearVelocityAtPoint(offset_x, offset_y, offset_z) end
---@return number x
---@return number y
---@return number z
---@return boolean success
function component.physicsGetAngularVelocity() end
---Fires a shell. Kinds: 0-2 fragments, 3 harpoon, 4 pistol, 5 rifle, 6 machine gun, 7 light auto, 8 rotary auto, 9 heavy auto, 10-11 rockets, 12 battle, 13 artillery, 14 bertha.
---@param projectile_type integer
---@param projectile_damage_type integer 0 kinetic, 1 high explosive, 2 fragmentation, 3 armor piercing, 4 incendiary
---@param offset_x number
---@param offset_y number
---@param offset_z number
---@param velocity_x number
---@param velocity_y number
---@param velocity_z number
---@return boolean success
function component.spawnProjectile(projectile_type, projectile_damage_type, offset_x, offset_y, offset_z, velocity_x, velocity_y, velocity_z) end
---How much of a ball around a point is under water, 0 to 1.
---@param offset_x number
---@param offset_y number
---@param offset_z number
---@param radius number
---@return number submergence_factor
---@return boolean success
function component.getSubmergenceFactor(offset_x, offset_y, offset_z, radius) end
---The wind, in the directions of this component.
---@return number x
---@return number y
---@return number z
---@return boolean success
function component.getWindVelocity() end
debug = {}
---Writes a line to DebugView. The Test tab shows it too.
---@param message string
function debug.log(message) end
)LUA";
struct ModSim {
    enum { M = 16 }; struct Node { int kind, in, index; std::string label; };   // kind: as K_BOOL and so on in the definition: 0 on/off 1 number 2 torque 3 fluid 4 electric 5 composite
    struct Mat { double m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; }; struct Comp { bool b[32] = {}; double f[32] = {}; };
    struct Shaft { double rps = 0, mass = 1, load = .02; int to = -1; double factor = 0, ratio = 1; }; struct Wire { double full = .5; bool on = true; double used = 0, made = 0; }; struct Tank { double cap = 0; double v[13] = {}; double all() const { double s = 0; for (double x : v) s += x; return s; } }; struct Pipe { double pressure = 1, moved = 0; int fluid = 0; }; struct Sound { bool on = false; int effect = 0; double vol = 0, pitch = 0; };
    lua_State* L = nullptr; int mode = 0; bool run = true, dead = false; u64 ticks = 0; std::string error; std::vector<std::string> log; int badLine = 0;
    bool inB[M] = {}, outB[M] = {}; double inF[M] = {}, outF[M] = {}; Comp inC[M], outC[M]; Shaft shaft[M]; Wire wire[M]; Tank tank[M]; Pipe pipe[M]; Sound sound[M]; int tanks = 0; std::map<std::string, std::string> kept; bool loading = false;
    double push[3] = {}, vel[3] = {}, spin[3] = {}, wind[3] = {}, under = 0, hit = 100; std::vector<std::pair<int, Mat>> drawn; int lights = 0, shots = 0;
    ~ModSim() { close(); } ModSim() {} ModSim(const ModSim&) = delete;
    void close() { if (L) lua_close(L); L = nullptr; }
    static ModSim* me(lua_State* L) { return *(ModSim**)lua_getextraspace(L); } static double n(lua_State* L, int i) { return lua_tonumber(L, i); } static bool b(lua_State* L, int i) { return lua_toboolean(L, i) != 0; }
    static int slot(lua_State* L, int i) { const double v = lua_tonumber(L, i); return v >= 0 && v < M ? (int)v : -1; } static int ok(lua_State* L, bool q = true) { lua_pushboolean(L, q); return 1; }
    static Mat mat(lua_State* L, int i) { Mat m; if (lua_istable(L, i)) for (int k = 0; k < 16; ++k) { lua_rawgeti(L, i, k + 1); if (lua_isnumber(L, -1)) m.m[k] = lua_tonumber(L, -1); lua_pop(L, 1); } return m; }
    static int give(lua_State* L, const Mat& m) { lua_createtable(L, 16, 0); for (int k = 0; k < 16; ++k) { lua_pushnumber(L, m.m[k]); lua_rawseti(L, -2, k + 1); } return 1; }
    static Mat mul(const Mat& a, const Mat& b) { Mat r; for (int c = 0; c < 4; ++c) for (int q = 0; q < 4; ++q) { double s = 0; for (int k = 0; k < 4; ++k) s += a.m[k * 4 + q] * b.m[c * 4 + k]; r.m[c * 4 + q] = s; } return r; }
    static Mat rot(int ax, double t) { Mat m; const double c = cos(t), s = sin(t); const int u = (ax + 1) % 3, v = (ax + 2) % 3; m.m[u * 4 + u] = c; m.m[u * 4 + v] = s; m.m[v * 4 + u] = -s; m.m[v * 4 + v] = c; return m; }
    void say(const std::string& s) { if (log.size() > 300) log.erase(log.begin(), log.begin() + 100); log.push_back(s); }
    void fail(const char* where) { const char* s = lua_tostring(L, -1); error = std::string(where) + ": " + (s ? s : "error"); const size_t q = error.find("\"]:"); badLine = q == std::string::npos ? 0 : atoi(error.c_str() + q + 3); for (size_t z = error.find("[string \""); z != std::string::npos; z = error.find("[string \"")) { const size_t e = error.find("\"]:", z); if (e == std::string::npos) break; error.replace(z, e + 3 - z, "line "); } lua_pop(L, 1); dead = true; }
    static void hook(lua_State* L, lua_Debug*) { luaL_error(L, "takes too long: an endless loop?"); }
    void call(const char* f, int args = 0) { lua_getglobal(L, f); if (!lua_isfunction(L, -1)) { lua_pop(L, 1); return; } if (args) lua_pushnumber(L, 1); lua_sethook(L, hook, LUA_MASKCOUNT, 20000000); const int r = lua_pcall(L, args, 0, 0); lua_sethook(L, nullptr, 0, 0); if (r != LUA_OK) fail(f); }
    // Starts the script again. What onParse kept stays, like in a vehicle that is loaded a second time.
    void start(const std::string& script, bool fresh = true) {
        close(); dead = false; error.clear(); badLine = 0; ticks = 0; drawn.clear(); lights = shots = 0; if (fresh) kept.clear(); for (int i = 0; i < M; ++i) { outB[i] = false; outF[i] = 0; outC[i] = Comp(); shaft[i].rps = 0; shaft[i].to = -1; sound[i] = Sound(); if (fresh) tank[i] = Tank(); }
        L = luaL_newstate(); *(ModSim**)lua_getextraspace(L) = this; luaL_requiref(L, "_G", luaopen_base, 1); luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 1); luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1); luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1); lua_pop(L, 4); for (const char* q : {"dofile", "loadfile", "load", "collectgarbage"}) { lua_pushnil(L); lua_setglobal(L, q); }
        auto lib = [&](const char* name, std::initializer_list<luaL_Reg> l) { lua_newtable(L); for (auto& f : l) { lua_pushcfunction(L, f.func); lua_setfield(L, -2, f.name); } lua_setglobal(L, name); };
#define S_ ModSim& s = *me(L)
#define SLOT const int i = slot(L, 1); if (i < 0) return luaL_error(L, "there is no slot %d", (int)n(L, 1))
        lib("debug", {{"log", [](lua_State* L) { size_t k; const char* t = luaL_tolstring(L, 1, &k); me(L)->say(std::string(t, k)); return 0; }}}); lua_pushcfunction(L, [](lua_State* L) { std::string o; for (int i = 1; i <= lua_gettop(L); ++i) { size_t k; const char* t = luaL_tolstring(L, i, &k); o += (i > 1 ? "  " : "") + std::string(t, k); lua_pop(L, 1); } me(L)->say(o); return 0; }); lua_setglobal(L, "print");
        lib("parser", {{"parseBool", [](lua_State* L) { S_; const std::string k = luaL_checkstring(L, 1); auto f = s.kept.find(k); if (s.loading && f != s.kept.end()) lua_pushboolean(L, f->second == "true"); else { s.kept[k] = b(L, 2) ? "true" : "false"; lua_pushboolean(L, b(L, 2)); } return 1 + ok(L); }},
            {"parseNumber", [](lua_State* L) { S_; const std::string k = luaL_checkstring(L, 1); auto f = s.kept.find(k); if (s.loading && f != s.kept.end()) lua_pushnumber(L, atof(f->second.c_str())); else { s.kept[k] = Fmt("%.9g", n(L, 2)); lua_pushnumber(L, n(L, 2)); } return 1 + ok(L); }}, {"parseString", [](lua_State* L) { S_; const std::string k = luaL_checkstring(L, 1); auto f = s.kept.find(k); if (s.loading && f != s.kept.end()) lua_pushstring(L, f->second.c_str()); else { const char* t = lua_tostring(L, 2); s.kept[k] = t ? t : ""; lua_pushstring(L, t ? t : ""); } return 1 + ok(L); }}});
        lib("matrix", {{"multiply", [](lua_State* L) { return give(L, mul(mat(L, 1), mat(L, 2))); }}, {"multiplyXYZW", [](lua_State* L) { const Mat a = mat(L, 1); for (int q = 0; q < 4; ++q) lua_pushnumber(L, a.m[q] * n(L, 2) + a.m[4 + q] * n(L, 3) + a.m[8 + q] * n(L, 4) + a.m[12 + q] * n(L, 5)); return 4; }}, {"transpose", [](lua_State* L) { const Mat a = mat(L, 1); Mat r; for (int i = 0; i < 16; ++i) r.m[i] = a.m[i % 4 * 4 + i / 4]; return give(L, r); }},
            {"identity", [](lua_State* L) { return give(L, Mat()); }}, {"rotationX", [](lua_State* L) { return give(L, rot(0, n(L, 1))); }}, {"rotationY", [](lua_State* L) { return give(L, rot(1, n(L, 1))); }}, {"rotationZ", [](lua_State* L) { return give(L, rot(2, n(L, 1))); }}, {"translation", [](lua_State* L) { Mat m; for (int q = 0; q < 3; ++q) m.m[12 + q] = n(L, q + 1); return give(L, m); }}, {"position", [](lua_State* L) { const Mat a = mat(L, 1); for (int q = 0; q < 3; ++q) lua_pushnumber(L, a.m[12 + q]); return 3; }}, {"distance", [](lua_State* L) { const Mat a = mat(L, 1), c = mat(L, 2); double d = 0; for (int q = 12; q < 15; ++q) d += (a.m[q] - c.m[q]) * (a.m[q] - c.m[q]); lua_pushnumber(L, sqrt(d)); return 1; }}, {"rotationToFaceXZ", [](lua_State* L) { lua_pushnumber(L, atan2(n(L, 1), n(L, 2))); return 1; }}});
        lib("component", {
            {"getInputLogicSlotBool", [](lua_State* L) { S_; SLOT; lua_pushboolean(L, s.inB[i]); return 1 + ok(L); }}, {"getInputLogicSlotFloat", [](lua_State* L) { S_; SLOT; lua_pushnumber(L, s.inF[i]); return 1 + ok(L); }}, {"setOutputLogicSlotBool", [](lua_State* L) { S_; SLOT; s.outB[i] = b(L, 2); return ok(L); }}, {"setOutputLogicSlotFloat", [](lua_State* L) { S_; SLOT; s.outF[i] = n(L, 2); return ok(L); }},
            {"getInputLogicSlotComposite", [](lua_State* L) { S_; SLOT; lua_newtable(L); lua_newtable(L); for (int k = 0; k < 32; ++k) { lua_pushboolean(L, s.inC[i].b[k]); lua_rawseti(L, -2, k + 1); } lua_setfield(L, -2, "bool_values"); lua_newtable(L); for (int k = 0; k < 32; ++k) { lua_pushnumber(L, s.inC[i].f[k]); lua_rawseti(L, -2, k + 1); } lua_setfield(L, -2, "float_values"); return 1 + ok(L); }},
            {"setOutputLogicSlotComposite", [](lua_State* L) { S_; SLOT; if (!lua_istable(L, 2)) return luaL_error(L, "the second value has to be a composite table"); if (lua_getfield(L, 2, "bool_values") == LUA_TTABLE) for (int k = 0; k < 32; ++k) { lua_rawgeti(L, -1, k + 1); s.outC[i].b[k] = lua_toboolean(L, -1); lua_pop(L, 1); } lua_pop(L, 1); if (lua_getfield(L, 2, "float_values") == LUA_TTABLE) for (int k = 0; k < 32; ++k) { lua_rawgeti(L, -1, k + 1); s.outC[i].f[k] = lua_tonumber(L, -1); lua_pop(L, 1); } lua_pop(L, 1); return ok(L); }},
            {"slotTorqueIsConnected", [](lua_State* L) { SLOT; lua_pushboolean(L, 1); return 1 + ok(L); }}, {"slotTorqueApplyMomentum", [](lua_State* L) { S_; SLOT; auto& q = s.shaft[i]; const double m = std::max(0., n(L, 2)); q.rps += (n(L, 3) - q.rps) * m / (m + q.mass); lua_pushnumber(L, q.rps); return 1 + ok(L); }}, {"slotTorqueCreateBridge", [](lua_State* L) { S_; SLOT; s.shaft[i].to = slot(L, 2); s.shaft[i].factor = 1; return ok(L); }}, {"slotTorqueDestroyBridge", [](lua_State* L) { S_; SLOT; s.shaft[i].to = -1; return ok(L); }}, {"slotTorqueSetBridgeFactor", [](lua_State* L) { S_; SLOT; s.shaft[i].factor = std::max(0., std::min(1., n(L, 2))); return ok(L); }}, {"slotTorqueSetBridgeRatio", [](lua_State* L) { S_; SLOT; s.shaft[i].ratio = n(L, 2); return ok(L); }},
            {"slotElectricIsConnected", [](lua_State* L) { S_; SLOT; lua_pushboolean(L, s.wire[i].on); return 1 + ok(L); }}, {"slotElectricAddCharge", [](lua_State* L) { S_; SLOT; s.wire[i].made += n(L, 2); return ok(L); }}, {"slotElectricRemoveCharge", [](lua_State* L) { S_; SLOT; const bool there = s.wire[i].on && s.wire[i].full > 0; if (there) s.wire[i].used += n(L, 2); lua_pushnumber(L, there ? 1 : 0); return 1 + ok(L); }}, {"slotElectricGetChargeFactor", [](lua_State* L) { S_; SLOT; lua_pushnumber(L, s.wire[i].on ? s.wire[i].full : 0); return 1 + ok(L); }},
            {"fluidContentsSetCapacity", [](lua_State* L) { S_; SLOT; s.tank[i].cap = std::max(0., n(L, 2)); s.tanks = std::max(s.tanks, i + 1); return ok(L); }}, {"fluidContentsGetCapacity", [](lua_State* L) { S_; SLOT; lua_pushnumber(L, s.tank[i].cap); return 1 + ok(L); }}, {"fluidContentsGetVolume", [](lua_State* L) { S_; SLOT; lua_pushnumber(L, s.tank[i].all()); return 1 + ok(L); }}, {"fluidContentsGetPressure", [](lua_State* L) { S_; SLOT; lua_pushnumber(L, s.tank[i].cap > 0 ? s.tank[i].all() / s.tank[i].cap : 0); return 1 + ok(L); }},
            {"fluidContentsGetFluidTypeVolume", [](lua_State* L) { S_; SLOT; const int t = slot(L, 2); lua_pushnumber(L, t >= 0 && t < 13 ? s.tank[i].v[t] : 0); return 1 + ok(L, t >= 0 && t < 13); }}, {"fluidContentsSetFluidTypeVolume", [](lua_State* L) { S_; SLOT; const int t = slot(L, 2); if (t < 0 || t > 12) return ok(L, false); s.tank[i].v[t] = std::max(0., n(L, 3)); s.tanks = std::max(s.tanks, i + 1); return ok(L); }},
            {"fluidContentsTransferVolume", [](lua_State* L) { S_; SLOT; const int k = slot(L, 2); if (k < 0) return ok(L, false); move(s.tank[i], s.tank[k], n(L, 3), -1); return ok(L); }}, {"fluidContentsTransferVolumeExceptType", [](lua_State* L) { S_; SLOT; const int k = slot(L, 2); if (k < 0) return ok(L, false); move(s.tank[i], s.tank[k], n(L, 4), (int)n(L, 3)); return ok(L); }},
            {"slotFluidResolveFlow", [](lua_State* L) { S_; SLOT; const int k = slot(L, 2); if (k < 0) return ok(L, false); Tank& t = s.tank[k]; Pipe& p = s.pipe[i]; const double in = t.cap > 0 ? t.all() / t.cap : 1; double f = (p.pressure - in + n(L, 3)) * std::max(0., std::min(1., n(L, 4))) * 1; if (f > 0 && b(L, 5)) f = 0; if (f < 0 && b(L, 6)) f = 0; if (f > 0) { if (!((long long)n(L, 7) >> p.fluid & 1)) f = 0; f = std::min(f, std::max(0., t.cap * 60 - t.all())); t.v[p.fluid] += f; } else { const double all = t.all(); f = -std::min(-f, all); if (all > 0) for (double& x : t.v) x += f * x / all; } p.moved = f; s.tanks = std::max(s.tanks, k + 1); return ok(L); }},
            {"slotFluidResolveFlowToSlot", [](lua_State* L) { S_; SLOT; const int k = slot(L, 2); if (k < 0) return ok(L, false); double f = (s.pipe[i].pressure - s.pipe[k].pressure + n(L, 3)) * std::max(0., std::min(1., n(L, 4))); if (f < 0 && b(L, 5)) f = 0; s.pipe[i].moved = f; s.pipe[k].moved = -f; return ok(L); }},
            {"heaterSetSphere", [](lua_State* L) { return ok(L); }}, {"heaterSetOrientedBox", [](lua_State* L) { return ok(L); }}, {"heaterSetTemperature", [](lua_State* L) { return ok(L); }}, {"heaterSetFactor", [](lua_State* L) { return ok(L); }},
            {"sfxPlayOnce", [](lua_State* L) { S_; SLOT; s.say(Fmt("sound %d once, volume %.2f, pitch %.2f", (int)n(L, 2), n(L, 8), n(L, 9))); return ok(L); }}, {"sfxPlayLoop", [](lua_State* L) { S_; SLOT; s.sound[i] = {true, (int)n(L, 2), n(L, 8), n(L, 9)}; return ok(L); }}, {"sfxUpdate", [](lua_State* L) { S_; SLOT; s.sound[i].vol = n(L, 7); s.sound[i].pitch = n(L, 8); return ok(L, s.sound[i].on); }}, {"sfxStop", [](lua_State* L) { S_; SLOT; s.sound[i].on = false; return ok(L); }},
            {"renderMesh0", [](lua_State* L) { return mesh(L, 0); }}, {"renderMesh1", [](lua_State* L) { return mesh(L, 1); }}, {"renderMesh2", [](lua_State* L) { return mesh(L, 2); }}, {"renderLight", [](lua_State* L) { ++me(L)->lights; return ok(L); }}, {"renderLaser", [](lua_State* L) { return ok(L); }},
            {"physicsImpulse", [](lua_State* L) { S_; for (int q = 0; q < 3; ++q) s.push[q] += n(L, q + 1); return ok(L); }}, {"physicsRaycast", [](lua_State* L) { S_; double d = 0; for (int q = 1; q <= 3; ++q) d += (n(L, q + 3) - n(L, q)) * (n(L, q + 3) - n(L, q)); lua_pushnumber(L, std::min(s.hit, sqrt(d))); return 1 + ok(L); }}, {"physicsGetLinearVelocity", [](lua_State* L) { S_; for (double x : s.vel) lua_pushnumber(L, x); return 3 + ok(L); }}, {"physicsGetLinearVelocityAtPoint", [](lua_State* L) { S_; for (double x : s.vel) lua_pushnumber(L, x); return 3 + ok(L); }}, {"physicsGetAngularVelocity", [](lua_State* L) { S_; for (double x : s.spin) lua_pushnumber(L, x); return 3 + ok(L); }},
            {"spawnProjectile", [](lua_State* L) { ++me(L)->shots; return ok(L); }}, {"getSubmergenceFactor", [](lua_State* L) { lua_pushnumber(L, me(L)->under); return 1 + ok(L); }}, {"getWindVelocity", [](lua_State* L) { S_; for (double x : s.wind) lua_pushnumber(L, x); return 3 + ok(L); }}});
#undef S_
#undef SLOT
        if (luaL_loadbufferx(L, script.data(), script.size(), "script", "t") != LUA_OK || lua_pcall(L, 0, 0, 0) != LUA_OK) { fail("start"); return; } loading = !fresh; call("onParse"); loading = false; if (!dead) call("onAddToSimulation");
    }
    static void move(Tank& a, Tank& b, double v, int except) { double all = a.all() - (except >= 0 && except < 13 ? a.v[except] : 0); v = std::max(0., std::min(v, all)); if (all <= 0) return; for (int k = 0; k < 13; ++k) if (k != except) { const double q = a.v[k] / all * v; a.v[k] -= q; b.v[k] += q; } }
    static int mesh(lua_State* L, int k) { ModSim& s = *me(L); if (s.mode != 2) return luaL_error(L, "renderMesh%d works in onRender only", k); if (s.drawn.size() < 200) s.drawn.push_back({k, mat(L, 1)}); return ok(L); }
    void tick() {
        if (!L || dead) return; push[0] = push[1] = push[2] = 0; for (auto& w : wire) w.used = w.made = 0; mode = 1; call("onTick", 1); ++ticks; if (dead) return; for (auto& q : shaft) { q.rps *= 1 - std::max(0., std::min(1., q.load)); if (q.to >= 0 && q.to < M && q.factor > 0) { Shaft& o = shaft[q.to]; const double e = (q.rps * q.ratio + o.rps) / 2; q.rps += (e / (q.ratio ? q.ratio : 1) - q.rps) * q.factor; o.rps += (e - o.rps) * q.factor; } }
        mode = 2; drawn.clear(); lights = 0; call("onRender"); mode = 0;
    }
};
