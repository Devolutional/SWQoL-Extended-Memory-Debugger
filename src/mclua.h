    // The Lua side: the same functions the game gives a script, nothing else. Included inside mc::Sim (mcsim.h).
    static constexpr int LIMIT = 40000000;   // steps for one call, so that an endless loop ends
    struct Ctx { Sim* sim; int k, mode; };   // mode: 1 in onTick, 2 in onDraw
    static Ctx* ctx(lua_State* L) { return *(Ctx**)lua_getextraspace(L); }
    std::vector<std::unique_ptr<Ctx>> owned; std::function<std::string(int id, int line)> where;   // where: what to call a line, for scripts made of several files
    static float num(lua_State* L, int i) { return (float)lua_tonumber(L, i); }   // the game takes nil and words as 0
    static std::string str(lua_State* L, int i) { size_t n = 0; const char* s = lua_tolstring(L, i, &n); return s ? std::string(s, n) : std::string(); }
    static Ctx* onTickOnly(lua_State* L, const char* what) { auto* c = ctx(L); if (c->mode != 1) luaL_error(L, "%s works in onTick only", what); return c; }
    static float opt(lua_State* L, int i, float d) { return lua_isnoneornil(L, i) ? d : num(L, i); }
    void trouble(El& e, const std::string& w) { std::string s = w; e.badLine = 0; for (size_t z = 0; (z = s.find("[string \"", z)) != std::string::npos;) { const size_t q = s.find("\"]:", z); if (q == std::string::npos) break; const int n = atoi(s.c_str() + q + 3); if (!e.badLine) e.badLine = n; size_t t = q + 3; while (t < s.size() && isdigit((unsigned char)s[t])) ++t; const std::string l = where ? where(e.id, n) : "line " + std::to_string(n); s = s.substr(0, z) + l + s.substr(t); z += l.size(); } if (where) { const size_t z = s.find(" at line "); if (z != std::string::npos) { size_t t = z + 9; while (t < s.size() && isdigit((unsigned char)s[t])) ++t; s = s.substr(0, z + 4) + where(e.id, atoi(s.c_str() + z + 9)) + s.substr(t); } } e.trouble = s; e.dead = true; say("Lua " + std::to_string(e.id) + ": " + s); }
    static void hook(lua_State* L, lua_Debug*) { luaL_error(L, "takes too long: an endless loop?"); }
    bool call(El& e, const char* name, int args) {   // the function lies below its arguments
        lua_sethook(e.L, hook, LUA_MASKCOUNT, LIMIT); const int r = lua_pcall(e.L, args, 0, 0); lua_sethook(e.L, nullptr, 0, 0); if (r == LUA_OK) return true;
        const char* s = lua_tostring(e.L, -1); trouble(e, std::string(name) + ": " + (s ? s : "error")); lua_pop(e.L, 1); return false;
    }
    void startLua(int k) {
        El& e = el[k]; e.trouble.clear(); e.dead = false; lua_State* L = e.L = luaL_newstate(); if (!L) { e.dead = true; return; } owned.emplace_back(new Ctx{this, k, 0}); *(Ctx**)lua_getextraspace(L) = owned.back().get();
        luaL_requiref(L, "_G", luaopen_base, 1); luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 1); luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1); luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1); lua_pop(L, 4);
        for (const char* n : {"dofile", "loadfile", "load", "require", "collectgarbage", "print", "pcall", "xpcall", "error", "assert", "select", "getmetatable", "setmetatable", "rawget", "rawset", "rawequal", "rawlen", "_VERSION", "_G"}) { lua_pushnil(L); lua_setglobal(L, n); }
        auto lib = [&](const char* n, std::initializer_list<luaL_Reg> l) { lua_newtable(L); for (auto& f : l) { lua_pushcfunction(L, f.func); lua_setfield(L, -2, f.name); } lua_setglobal(L, n); };
        lib("input", {{"getBool", [](lua_State* L) { auto* c = onTickOnly(L, "input"); lua_pushboolean(L, c->sim->in(c->sim->el[c->k], 0).bit((int)num(L, 1) - 1)); return 1; }}, {"getNumber", [](lua_State* L) { auto* c = onTickOnly(L, "input"); const int i = (int)num(L, 1) - 1; lua_pushnumber(L, i >= 0 && i < 32 ? c->sim->in(c->sim->el[c->k], 0).ch[i] : 0); return 1; }}});
        lib("output", {{"setBool", [](lua_State* L) { auto* c = onTickOnly(L, "output"); c->sim->next[c->k][0].set((int)num(L, 1) - 1, lua_toboolean(L, 2)); return 0; }}, {"setNumber", [](lua_State* L) { auto* c = onTickOnly(L, "output"); const int i = (int)num(L, 1) - 1; if (i >= 0 && i < 32) c->sim->next[c->k][0].ch[i] = num(L, 2); return 0; }}});
        lib("property", {{"getNumber", [](lua_State* L) { auto& p = ctx(L)->sim->props; auto f = p.find("n" + str(L, 1)); lua_pushnumber(L, f == p.end() ? 0 : atof(f->second.c_str())); return 1; }}, {"getBool", [](lua_State* L) { auto& p = ctx(L)->sim->props; auto f = p.find("b" + str(L, 1)); lua_pushboolean(L, f != p.end() && !f->second.empty()); return 1; }}, {"getText", [](lua_State* L) { auto& p = ctx(L)->sim->props; auto f = p.find("t" + str(L, 1)); lua_pushstring(L, f == p.end() ? "" : f->second.c_str()); return 1; }}});
        lib("async", {{"httpGet", [](lua_State* L) { auto* c = ctx(L); const int port = (int)num(L, 1); const std::string u = str(L, 2); c->sim->ask(c->k, port, u); return 0; }}});
        lib("debug", {{"log", [](lua_State* L) { size_t n; const char* s = luaL_tolstring(L, 1, &n); ctx(L)->sim->say(std::string(s, n)); return 0; }}});
#define DRAW auto* c = ctx(L); if (c->mode != 2) return luaL_error(L, "screen works in onDraw only"); Canvas* v = c->sim->canvas; if (!v) return 0;
        lib("screen", {{"getWidth", [](lua_State* L) { DRAW lua_pushnumber(L, v->width()); return 1; }}, {"getHeight", [](lua_State* L) { DRAW lua_pushnumber(L, v->height()); return 1; }},
            {"setColor", [](lua_State* L) { DRAW v->color(num(L, 1), num(L, 2), num(L, 3), opt(L, 4, 255)); return 0; }}, {"drawClear", [](lua_State* L) { DRAW v->clear(); return 0; }}, {"drawLine", [](lua_State* L) { DRAW v->line(num(L, 1), num(L, 2), num(L, 3), num(L, 4)); return 0; }},
            {"drawCircle", [](lua_State* L) { DRAW v->circle(num(L, 1), num(L, 2), num(L, 3), false); return 0; }}, {"drawCircleF", [](lua_State* L) { DRAW v->circle(num(L, 1), num(L, 2), num(L, 3), true); return 0; }}, {"drawRect", [](lua_State* L) { DRAW v->rect(num(L, 1), num(L, 2), num(L, 3), num(L, 4), false); return 0; }}, {"drawRectF", [](lua_State* L) { DRAW v->rect(num(L, 1), num(L, 2), num(L, 3), num(L, 4), true); return 0; }},
            {"drawTriangle", [](lua_State* L) { DRAW v->tri(num(L, 1), num(L, 2), num(L, 3), num(L, 4), num(L, 5), num(L, 6), false); return 0; }}, {"drawTriangleF", [](lua_State* L) { DRAW v->tri(num(L, 1), num(L, 2), num(L, 3), num(L, 4), num(L, 5), num(L, 6), true); return 0; }},
            {"drawText", [](lua_State* L) { DRAW v->text(num(L, 1), num(L, 2), str(L, 3)); return 0; }}, {"drawTextBox", [](lua_State* L) { DRAW v->box(num(L, 1), num(L, 2), num(L, 3), num(L, 4), str(L, 5), (int)opt(L, 6, -1), (int)opt(L, 7, -1)); return 0; }},
            {"drawMap", [](lua_State* L) { DRAW v->map(num(L, 1), num(L, 2), num(L, 3)); return 0; }}, {"setMapColorOcean", [](lua_State* L) { DRAW v->mapColor(0, num(L, 1), num(L, 2), num(L, 3), opt(L, 4, 255)); return 0; }}, {"setMapColorShallows", [](lua_State* L) { DRAW v->mapColor(1, num(L, 1), num(L, 2), num(L, 3), opt(L, 4, 255)); return 0; }}, {"setMapColorLand", [](lua_State* L) { DRAW v->mapColor(2, num(L, 1), num(L, 2), num(L, 3), opt(L, 4, 255)); return 0; }},
            {"setMapColorGrass", [](lua_State* L) { DRAW v->mapColor(3, num(L, 1), num(L, 2), num(L, 3), opt(L, 4, 255)); return 0; }}, {"setMapColorSand", [](lua_State* L) { DRAW v->mapColor(4, num(L, 1), num(L, 2), num(L, 3), opt(L, 4, 255)); return 0; }}, {"setMapColorSnow", [](lua_State* L) { DRAW v->mapColor(5, num(L, 1), num(L, 2), num(L, 3), opt(L, 4, 255)); return 0; }}, {"setMapColorRock", [](lua_State* L) { DRAW v->mapColor(6, num(L, 1), num(L, 2), num(L, 3), opt(L, 4, 255)); return 0; }}, {"setMapColorGravel", [](lua_State* L) { DRAW v->mapColor(7, num(L, 1), num(L, 2), num(L, 3), opt(L, 4, 255)); return 0; }}});
#undef DRAW
        // x, y of the map's middle and zoom in km across the screen's width; world metres on the map, pixels on the screen
        lib("map", {{"screenToMap", [](lua_State* L) { const double x = num(L, 1), y = num(L, 2), z = num(L, 3), w = num(L, 4), h = num(L, 5), k = z * 1000 / w; lua_pushnumber(L, x + (num(L, 6) - w / 2) * k); lua_pushnumber(L, y - (num(L, 7) - h / 2) * k); return 2; }}, {"mapToScreen", [](lua_State* L) { const double x = num(L, 1), y = num(L, 2), z = num(L, 3), w = num(L, 4), h = num(L, 5), k = z * 1000 / w; lua_pushnumber(L, (num(L, 6) - x) / k + w / 2); lua_pushnumber(L, (y - num(L, 7)) / k + h / 2); return 2; }}});
        const std::string s = e.x->get("script"); if (const int n = e.x->integer("built", (int)s.size()); n > 8192) say("Lua " + std::to_string(e.id) + ": the game takes 8192 characters, this script has " + std::to_string(n) + ".");
        if (luaL_loadbufferx(L, s.data(), s.size(), "script", "t") != LUA_OK) { trouble(e, lua_tostring(L, -1)); lua_pop(L, 1); return; } if (!call(e, "start", 0)) return;
        lua_getglobal(L, "onTick"); e.ticks = lua_isfunction(L, -1); lua_pop(L, 1); lua_getglobal(L, "onDraw"); e.draws = lua_isfunction(L, -1); lua_pop(L, 1);
    }
    // ---- async.httpGet, compared with the game: requests of all scripts go out one after the other, at most one answer comes back each tick,
    // one tick after it was sent or later. The game sends nothing, and answers nothing, for an empty address or one with control characters.
    void ask(int k, int port, const std::string& url) {
        auto say = [&](const std::string& t) { if (log.empty() || log.back().second != t) this->say(t); };
        for (unsigned char c : url) if (c < 32) { say("httpGet " + std::to_string(port) + ": not sent. The address has a line break or tab in it."); return; }
        if (url.empty()) { say("httpGet " + std::to_string(port) + ": not sent. The address is empty."); return; }
        if (asks.size() >= 2000) { say("httpGet: 2000 requests are waiting, this one is left out. The game answers one each tick."); return; }
        Port& p = ports[port]; ++p.sent; p.url = url; asks.push_back({k, port, url});
    }
    void exchange() {
        std::string a; if (flying && net && net->done(a)) {
            const Ask q = asks.front(); asks.erase(asks.begin()); flying = false; Port& p = ports[q.port]; ++p.answered; const bool bad = a == "connect(): Connection refused" || a == "timeout" || a == "Connection closed unexpectedly";
            if (bad && !p.failed) say("httpGet " + std::to_string(q.port) + " " + q.url.substr(0, 120) + ": " + a); p.failed = bad; p.reply = a.substr(0, 400);
            El& e = el[q.k]; if (e.L && !e.dead) { lua_getglobal(e.L, "httpReply"); if (lua_isfunction(e.L, -1)) { lua_pushinteger(e.L, q.port); lua_pushlstring(e.L, q.url.data(), q.url.size()); lua_pushlstring(e.L, a.data(), a.size()); call(e, "httpReply", 3); } else lua_pop(e.L, 1); }
        }
        if (!flying && net && !asks.empty()) { flying = true; net->send(asks[0].port, asks[0].url); }
    }
    void tickLua(int k) {
        El& e = el[k]; next[k] = now[k]; if (!e.L || e.dead) return;
        if (!e.ticks) return; lua_getglobal(e.L, "onTick"); if (!lua_isfunction(e.L, -1)) { lua_pop(e.L, 1); return; } ctx(e.L)->mode = 1; call(e, "onTick", 0); ctx(e.L)->mode = 0;
    }
    // ---- the picture on a video output: what is wired into a script comes first, its own drawing on top
    void draw(int k, int out, int deep = 0) {
        if (k < 0 || deep > 40) return; El& e = el[k]; if (e.bridge) { if (e.type & 1 && e.from[0].el >= 0) draw(e.from[0].el, e.from[0].out, deep + 1); return; }
        if (e.type == 57) { const Wire w = e.from[in(e, 2).on ? 0 : 1]; draw(w.el, w.out, deep + 1); return; } if (e.type != 56 || out != 1) return;
        draw(e.from[1].el, e.from[1].out, deep + 1); if (!e.L || e.dead || !e.draws) return; Ctx* c = ctx(e.L); lua_getglobal(e.L, "onDraw"); if (!lua_isfunction(e.L, -1)) { lua_pop(e.L, 1); return; } c->mode = 2; call(e, "onDraw", 0); c->mode = 0;
    }
