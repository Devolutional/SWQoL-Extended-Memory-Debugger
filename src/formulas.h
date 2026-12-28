// Two pages of Game data: the formulas of the game with a calculator for most of them, and what every electric block uses.
// Read out of the game's code (v1.15.33). The electric amounts were measured on all electric blocks of the game as well.
#pragma once
#include "filesui.h"
#include "formulawords.h"

struct FVar { const char* name; float normal, lo, hi; const char* fmt; };
struct Formula { const char *group, *name, *text, *how; std::vector<FVar> in; std::string (*out)(const float* v); };
static double F01(double v) { return std::max(0.0, std::min(1.0, v)); }
static std::string TimeOf(double seconds) { return seconds < 0 || !std::isfinite(seconds) ? "never" : seconds < 90 ? Fmt("%.1f seconds", seconds) : seconds < 5400 ? Fmt("%.1f minutes", seconds / 60) : seconds < 172800 ? Fmt("%.1f hours", seconds / 3600) : Fmt("%.0f days", seconds / 86400); }

static const std::vector<Formula>& Formulas() {
    static const std::vector<Formula> f = {
        {"Electric", "What a block takes", "taken = amount x charge x (1 - ticks without power / 300)", "Every tick, 60 times a second. A battery at 50% gives a block half of what it asks for, so everything gets weaker as it drains, and lasts longer. Without power a block fades out over 5 seconds. The amount of each block is on the Electric use page.",
            {{"Amount per tick", .0001f, 0, 10, "%.4f"}, {"Battery charge, %", 100, 0, 100, "%.0f"}, {"Ticks without power", 0, 0, 300, "%.0f"}}, [](const float* v) { const double t = v[0] * v[1] / 100 * std::max(0.0, 1 - v[2] / 300.0); return Fmt("%.6f per tick, %.4f per second", t, t * 60); }},
        {"Electric", "How long a battery lasts", "ticks = capacity / amount x ln(charge at start / charge at end)", "Because blocks take less from an emptier battery, it never gets quite empty. Capacity: small 1,600, medium 12,800, large 256,000. Two batteries on one wire add up.",
            {{"Capacity", 1600, 1, 1000000, "%.0f"}, {"Use per tick at 100%", .01f, .000001f, 100, "%.4f"}, {"From, %", 100, 1, 100, "%.0f"}, {"Down to, %", 10, .1f, 99, "%.1f"}}, [](const float* v) { return v[2] <= v[3] ? std::string("nothing to drain") : TimeOf(v[0] / v[1] * log(v[2] / v[3]) / 60); }},
        {"Electric", "How batteries share", "each lends min(capacity, 10) x charge, every tick", "At the start of a tick every battery of a circuit puts this into one pool. Blocks take from it, generators add to it, and what is left goes back in equal shares. So one battery can't give more than 10 per tick (600 a second), and batteries on one wire level out. Closed relays and breakers join circuits into one.",
            {{"Batteries", 1, 1, 50, "%.0f"}, {"Charge, %", 100, 0, 100, "%.0f"}}, [](const float* v) { return Fmt("up to %.1f per tick, %.0f a second", v[0] * 10 * v[1] / 100, v[0] * 600 * v[1] / 100); }},
        {"Electric", "Electric motor", "use = gain x size x rate x 0.1,   gain = throttle x min(2, 20 - RPS)", "The motor loses 0.5% of its speed every tick, so without a load it uses 0.1 x size x rate x 0.1. It never gets past 20 RPS.",
            {{"Size", 60, 1, 1000, "%.0f"}, {"Rate", 1.1f, .1f, 5, "%.2f"}, {"Throttle", 1, 0, 1, "%.2f"}, {"RPS", 10, 0, 20, "%.1f"}}, [](const float* v) { const double g = v[2] * std::max(0.0, std::min(2.0, 20.0 - v[3])), a = g * v[0] * v[1] * .1; return Fmt("pushes %.1f (size x RPS per tick), uses %.3f per tick, %.0f a second", g * v[0], a, a * 60); }},
        {"Electric", "Generator", "gives = 0.1 x size x rate x RPS x brake,   brake = min(0.25, RPS / 560)", "Below 140 RPS the power grows with the square of the speed: twice the RPS, four times the power.",
            {{"Size", 30, 1, 1000, "%.0f"}, {"Rate", .75f, .1f, 5, "%.2f"}, {"RPS", 40, 0, 300, "%.1f"}}, [](const float* v) { const double k = std::min(.25, v[2] / 560.0), p = .1 * v[0] * v[1] * v[2] * k; return Fmt("%.3f per tick, %.1f a second. Brakes its shaft by %.1f%% of its own speed per tick", p, p * 60, k * 100); }},
        {"Electric", "Modular engine alternator", "gives = 0.05 x RPS x brake,   brake = min(0.25, RPS / 560)", "", {{"Alternators", 1, 1, 50, "%.0f"}, {"RPS", 50, 0, 100, "%.1f"}}, [](const float* v) { const double p = v[0] * .05 * v[1] * std::min(.25, v[1] / 560.0); return Fmt("%.3f per tick, %.1f a second", p, p * 60); }},
        {"Electric", "Jet turbine", "gives = 0.025 x RPS x brake,   brake = min(0.02, RPS / 10000)", "The turbine block makes power by itself, both sizes the same.", {{"RPS", 200, 0, 1000, "%.0f"}}, [](const float* v) { const double p = .025 * v[0] * std::min(.02, v[0] / 10000.0); return Fmt("%.4f per tick, %.2f a second", p, p * 60); }},
        {"Electric", "Engine starter", "use = 0.01 x (5 - RPS)", "The modular starter turns the crankshaft up to 5 RPS and uses nothing above that. An engine burns fuel from 2 RPS on.", {{"RPS", 0, 0, 5, "%.1f"}}, [](const float* v) { return Fmt("%.3f per tick", .01 * std::max(0.f, 5 - v[0])); }},
        {"Electric", "Solar panel", "gives = 0.00005 x blocks x facing x light x (1 - rain) x (1 - fog)", "A one-block panel in full sun just covers half of a button's light.",
            {{"Blocks", 1, 1, 1000, "%.0f"}, {"Degrees off the sun", 0, 0, 90, "%.0f"}, {"Rain", 0, 0, 1, "%.2f"}, {"Fog", 0, 0, 1, "%.2f"}}, [](const float* v) { const double p = .00005 * v[0] * cos(v[1] * .0174533) * (1 - v[2]) * (1 - v[3]); return Fmt("%.6f per tick, %.4f a second", p, p * 60); }},
        {"Electric", "Diode", "moves up to 0.01 per tick x charge", "Only from the circuit on its input to the one on its output, and not past a full battery there. That is 0.6 a second at most, so it can't feed a motor.", {}, nullptr},
        {"Electric", "Radar, sonar and radio", "radar = range / 10,000,000,   sonar = range / 100,000,   radio = range / 100,000,000 (x4 while a v2 or directional one sends)", "Per tick while they are on, with the block's own maximum range in metres. The first radars use 0.1 no matter what, even switched off.", {{"Range, m", 60000, 100, 10000000, "%.0f"}}, [](const float* v) { return Fmt("radar %.5f, sonar %.4f, radio %.6f (sending %.6f) per tick", v[0] * 1e-7, v[0] * 1e-5, v[0] * 1e-8, v[0] * 4e-8); }},
        {"Electric", "Pivots, hinges and fins", "pivot = 0.01 x speed input x top speed,   fin = 0.1 x movement", "Robotic parts and fins only use power while they move. movement is how far the fin's setting changes in that tick, from -1 to 1.", {}, nullptr},

        {"Modular engine", "Push", "push = 0.32 x size x RPS x curve x fuel throttle x mixture x exhaust,   curve = 4 x (part + 0.5) / (part + 1)² - 1,   part = RPS / 50", "Fuel is cut above 60 RPS.",
            {{"Size", 1, 1, 125, "%.0f"}, {"How many", 8, 1, 100, "%.0f"}, {"RPS", 50, 0, 60, "%.1f"}, {"Fuel throttle", 1, 0, 1, "%.2f"}, {"Mixture, 0 to 1", 1, 0, 1, "%.2f"}}, [](const float* v) { const double p = .32 * v[0] * v[1] * v[2] * EngineCurve(v[2]) * v[3] * v[4]; return v[2] < 2 ? std::string("nothing burns below 2 RPS") : Fmt("%.1f", p); }},
        {"Modular engine", "Air-fuel ratio", "AFR = 7 x air throttle / fuel throttle x boost,   boost = 1 + intake pressure / 100, from 1 to 2", "The boost is what a turbo does: the average pressure in the engine's air manifolds, in atm. At 60 atm the cylinders draw 1.6 times the air, so the fuel throttle can go up by the same factor for the same mixture. If a manifold runs dry the cylinders only get what is there. With infinite fuel the ratio is always 14.",
            {{"Air throttle", 1, 0, 1, "%.2f"}, {"Fuel throttle", .5f, .01f, 1, "%.3f"}, {"Intake pressure, atm", 0, 0, 100, "%.1f"}}, [](const float* v) { const double b = std::max(1.0, std::min(2.0, 1 + v[2] / 100.0)), a = 7 * v[0] / v[1] * b; return Fmt("AFR %.2f with a boost of %.2f. For 14: fuel throttle %.3f%s", a, b, 7 * v[0] * b / 14, 7 * v[0] * b / 14 > 1 ? " (more than full)" : ""); }},
        {"Modular engine", "Mixture", "mixture = 1 - 2 x (position - 0.6)²,   position = (leanest - AFR) / (leanest - richest),   leanest = 16 + 4 x warmth,   richest = 12 - 2 x warmth", "Best at 13.6 when cold and 14 when hot.", {{"AFR", 14, 8, 22, "%.2f"}, {"Temperature, °C", 90, 0, 150, "%.0f"}}, [](const float* v) { const double t = F01(v[1] / 100), h = 16 + 4 * t, l = 12 - 2 * t, m = (h - v[0]) / (h - l); return m <= 0 || m >= 1 ? Fmt("does not burn. It has to be between %.1f and %.1f", l, h) : Fmt("%.3f. Best at %.2f", 1 - 2 * (m - .6) * (m - .6), EngineBest(v[1])); }},
        {"Modular engine", "Fuel burnt", "litres per second = 0.0024 x size x RPS x fuel throttle", "", {{"Size of all cylinders", 8, 1, 2000, "%.0f"}, {"RPS", 40, 2, 60, "%.1f"}, {"Fuel throttle", .5f, 0, 1, "%.2f"}, {"Tank, litres", 500, 0, 100000, "%.0f"}}, [](const float* v) { const double u = .0024 * v[0] * v[1] * v[2]; return Fmt("%.3f l a second, %.1f l a minute. The tank lasts %s", u, u * 60, TimeOf(u > 0 ? v[3] / u : -1).c_str()); }},
        {"Modular engine", "Speed lost", "RPS lost per tick = 0.01 x RPS x (1 - flywheel inertia / all inertia)", "The \"1%\" people blame on the clutch. A flywheel's own inertia is free of it.", {{"RPS", 40, 0, 100, "%.1f"}, {"Flywheel inertia", 150, 0, 10000, "%.0f"}, {"Other inertia", 20, 1, 10000, "%.0f"}}, [](const float* v) { return Fmt("%.3f RPS per tick", .01 * v[0] * (1 - v[1] / (v[1] + v[2]))); }},

        {"Torque", "Two shafts through a clutch or gearbox", "both move toward (inertia1 x RPS1 + inertia2 x RPS2) / (inertia1 + inertia2)", "Nothing is lost on the way: what one side loses, the other gets. grip is how much of the way they go in one tick: 0.95 for a gearbox or a closed transmission clutch, 1 for the modular engine clutch.", {{"Inertia 1", 100, .1f, 10000, "%.1f"}, {"RPS 1", 40, 0, 100, "%.1f"}, {"Inertia 2", 50, .1f, 10000, "%.1f"}, {"RPS 2", 0, 0, 100, "%.1f"}, {"Grip", .95f, 0, 1, "%.2f"}}, [](const float* v) { const double m = (v[0] * v[1] + v[2] * v[3]) / (v[0] + v[2]); return Fmt("after one tick %.2f and %.2f RPS, in the end %.2f", v[1] + (m - v[1]) * v[4], v[3] + (m - v[3]) * v[4], m); }},
        {"Torque", "Clutch grip", "engine clutch = pressure³,   transmission clutch = pressure⁶", "The transmission clutch is fully open below about 0.32. For a smooth clutch give it the third or sixth root of the grip you want.", {{"Pressure", .8f, 0, 1, "%.2f"}, {"Grip you want", .5f, 0, 1, "%.2f"}}, [](const float* v) { return Fmt("%.1f%% engine clutch, %.1f%% transmission clutch. For %.0f%% grip send %.3f or %.3f", pow(v[0], 3) * 100, pow(v[0], 6) * 100, v[1] * 100, cbrt(v[1]), pow(v[1], 1 / 6.0)); }},
        {"Torque", "Gears", "RPS out = RPS in x ratio,   push stays the same", "Unlike a real gearbox: gearing down gives less speed but no more push. What it changes is the RPS the engine runs at.", {}, nullptr},

        {"Fluids", "Pressure in pipes and small spaces", "atm = 60 x litres / volume", "Up to 80 litres of volume. A run of pipes is always 40 l, no matter how long.", {{"Litres in it", 20, 0, 80, "%.1f"}, {"Volume, litres", 40, 1, 80, "%.0f"}}, [](const float* v) { return Fmt("%.1f atm", 60 * std::min(v[0], v[1]) / v[1]); }},
        {"Fluids", "Pressure in tanks and rooms", "atm = 0.75 x (gas x min(1, 80 / free) + max(liquid / 15 / volume x 10, liquid - volume + 80))", "For more than 80 l of volume. Liquid builds almost no pressure until the last 80 litres.", {{"Volume, litres", 1000, 80, 100000, "%.0f"}, {"Liquid, litres", 500, 0, 100000, "%.0f"}, {"Gas, litres", 10, 0, 100000, "%.0f"}}, [](const float* v) { FluidBox b; b.cap = v[0]; b.amount[0] = std::min(v[1], v[0]); for (int i = 0; i < 13; ++i) if (IsGas(i)) { b.amount[i] = v[2]; break; } b.total = b.amount[0] + v[2]; return Fmt("%.2f atm", b.pressure()); }},
        {"Fluids", "Flow through a port or valve", "per tick = half of what would level the pressure x opening", "The levelled pressure counts at most 80 l of each side and moves at most 20 atm at once. So a connection between two pipes evens out in a few ticks, and a large tank can't push more than a share of 80 l per tick.",
            {{"Litres A", 40, 0, 80, "%.1f"}, {"Volume A", 40, 1, 80, "%.0f"}, {"Litres B", 0, 0, 80, "%.1f"}, {"Volume B", 40, 1, 80, "%.0f"}, {"Opening", 1, 0, 1, "%.2f"}, {"Pump, atm", 0, 0, 60, "%.1f"}}, [](const float* v) {
                const double pa = 60 * std::min(v[0], v[1]) / v[1], pb = 60 * std::min(v[2], v[3]) / v[3]; if (pa - pb + v[5] <= 0) return std::string("nothing flows from A to B"); const double e = std::max(0.0, std::min(60.0, std::max(pa - 20, std::min(pa + 20, (pa * v[1] + pb * v[3]) / (v[1] + v[3]) - v[5]))));
                const double l = std::max(0.0, std::min(std::min(v[0], v[1]) * (1 - (pa > 0 ? e / pa : 1)), (double)v[3] - v[2])) * .5 * v[4]; return Fmt("%.2f l in this tick (%.0f l a second), %.1f and %.1f atm before", l, l * 60, pa, pb); }},
        {"Fluids", "Electric pump", "adds pump pressure x throttle x charge,   uses 0.001 x throttle", "The pressure comes on top of the difference between its two sides. The pump pressure is in the block's definition.", {}, nullptr},
        {"Fluids", "Weight", "prefab tank: 1 per 10 l,   custom tank: 2 / (1 + heavy) per 10 l", "Fluid in pipes weighs nothing.", {{"Litres", 1000, 0, 1000000, "%.0f"}, {"Mass of the body", 2000, 1, 200000, "%.0f"}}, [](const float* v) { return Fmt("%.1f in a prefab tank, %.1f in a custom one", v[0] / 10, v[0] / 10 * 2 / (1 + F01((v[1] - 2000) / 23000))); }},

        {"Water", "What a hull carries", "mass per block under water = 1.5625 / (1 + heavy)", "A body of 25,000 or more gets half the lift per block of a small boat, which is why big ships sit so deep.", {{"Mass", 5000, 1, 1000000, "%.0f"}}, [](const float* v) { const double c = 1.5625 / (1 + F01((v[0] - 2000) / 23000)); return Fmt("%.4f per block, so %.0f blocks of volume have to be under water", c, ceil(v[0] / c)); }},

        {"Air", "Air density", "air density = (1 - height x 0.0000224138) ^ 5.3595", "Scales lift, drag, wind and rotors.", {{"Height, m", 1000, 0, 45000, "%.0f"}}, [](const float* v) { return Fmt("%.4f", AirFactor(v[0])); }},
        {"Air", "Push on a hull face", "in front: facing ^ 0.6 x (0.1 x airflow² + 0.05 x airflow),   behind: facing ^ 0.4 x (0.05 x airflow² + 0.025 x airflow)", "In newtons for each square metre.", {{"Speed, m/s", 60, 0, 300, "%.0f"}, {"Area, m²", 1, .01f, 1000, "%.2f"}, {"Degrees off", 0, 0, 90, "%.0f"}}, [](const float* v) { const double s = std::max(0.f, v[0] - 15), k = cos(v[2] * .0174533); return Fmt("%.0f N in front, %.0f N of suction behind", v[1] * pow(std::max(0.0, k), .6) * (.1 * s * s + .05 * s), v[1] * pow(std::max(0.0, k), .4) * (.05 * s * s + .025 * s)); }},
        {"Air", "Lift of a hull face", "0.25 x (1 - facing) x up x min(airflow², 2500)", "In newtons for each square metre that looks up while the air passes along it.", {{"Speed, m/s", 60, 0, 300, "%.0f"}, {"Area, m²", 10, .01f, 10000, "%.1f"}}, [](const float* v) { const double s = std::max(0.f, v[0] - 15); return Fmt("%.0f N, carries a mass of %.1f", .25 * v[1] * std::min(s * s, 2500.0), .025 * v[1] * std::min(s * s, 2500.0)); }},
        {"Air", "Wings and fins", "strength = min(body mass x 0.00003, 0.2) x area x 24,   push = (air against it + 3 x ahead⁵ x min(1, airflow / 25)) x airflow x strength", "The second part is the lift of wings that point into the wind. The strength grows with the mass of the body up to 6,667, so the same wing lifts a heavy plane better.", {{"Body mass", 3000, 1, 100000, "%.0f"}, {"Area of the wing", 10, .1f, 200, "%.1f"}, {"Speed, m/s", 60, 0, 300, "%.0f"}, {"Nose up, degrees", 3, -20, 20, "%.1f"}}, [](const float* v) { const double s = std::max(0.f, v[2] - 15), a = v[3] * .0174533, n = (v[2] * sin(a) + 3 * pow(cos(a), 5) * F01(s / 25)) * s * std::min(v[0] * 3e-5, .2) * v[1] * 24; return Fmt("%.0f N, carries a mass of %.0f", n, n / 10); }},
        {"Air", "Rotors and propellers", "thrust = (1 - 1 / (bite² + 1)) x RPS x weight x 1500 x efficiency x air density", "For rotors with single blades the weight counts times blades / 8. Ten times as strong in water. The Flight view on the Block map page shows it for each of yours.", {}, nullptr},
        {"Air", "Jet engine", "thrust = (gas - 1000) x 32 x efficiency x (1 - height x 1.5 / 40000)", "Gone at 26.7 km.", {{"Height, m", 1000, 0, 27000, "%.0f"}}, [](const float* v) { return Fmt("%.0f%% of the thrust at sea level", F01(1 - v[0] * 1.5 / 40000) * 100); }},

        {"Weapons", "A shell, every tick", "position += speed / 60;  speed += wind / 60 x share;  speed.y -= 0.5 x (138750 / (138750 + height))²;  speed x kept", "kept is on the Weapons page for each gun. The Ballistics page calculates whole shots.", {{"Muzzle speed, m/s", 800, 50, 2000, "%.0f"}, {"Kept per tick", .998f, .9f, 1, "%.4f"}, {"Seconds", 3, 0, 60, "%.1f"}}, [](const float* v) { const double n = v[2] * 60, k = v[1], s = k < 1 ? (1 - pow(k, n)) / (1 - k) : n; return Fmt("%.0f m far without wind and drop, %.0f m/s left", v[0] / 60 * s, v[0] * pow(k, n)); }},

        {"Radar", "Effective range", "effective range = range x 0.0004 / (FOV x · FOV y)", "At most the block's own range.", {{"Range, m", 60000, 100, 300000, "%.0f"}, {"FOV x, turns", .05f, .001f, .25f, "%.3f"}, {"FOV y, turns", .05f, .001f, .25f, "%.3f"}}, [](const float* v) { return Fmt("%.0f m", std::min((double)v[0], v[0] * .0004 / (v[1] * v[2]))); }},
        {"Radar", "What a radar can see", "strength = effective range / 10000 x mass / distance,   seen above 0.025", "Both have to be true: strong enough, and within the effective range.", {{"Effective range, m", 9600, 10, 300000, "%.0f"}, {"Mass of the target", 500, 1, 100000, "%.0f"}, {"Distance, m", 3000, 1, 100000, "%.0f"}}, [](const float* v) { const double s = v[0] / 10000.0 * v[1] / v[2], most = std::min((double)v[0], v[0] / 10000.0 * v[1] / .025); return Fmt("strength %.3f, %s. Seen up to %.0f m", s, s > .025 && v[2] <= v[0] ? "seen" : "not seen", most); }},
        {"Radar", "ID slots of its composite", "target n: on/off channel n, numbers 4n - 3 to 4n", "Distance in metres, azimuth and elevation in turns, ticks since it was seen. 8 targets.", {{"Target", 1, 1, 8, "%.0f"}}, [](const float* v) { const int n = (int)(v[0] + .5f); return Fmt("on/off %d, distance %d, azimuth %d, elevation %d, age %d", n, n * 4 - 3, n * 4 - 2, n * 4 - 1, n * 4); }},

        {"Radio", "Signal", "signal = 1 - distance / reach,   reach = (range A + range B + thin air) x power A x power B", "Water takes off up to three quarters. A dish also has to point within about 3 degrees.", {{"Range A, m", 4000, 0, 10000000, "%.0f"}, {"Range B, m", 4000, 0, 10000000, "%.0f"}, {"Distance, m", 5000, 0, 1000000, "%.0f"}, {"Height of both, m", 10, -200, 40000, "%.0f"}}, [](const float* v) { WRadio a, b; a.range = v[0]; b.range = v[1]; a.power = b.power = 1; a.pos = {0, v[3], 0}; b.pos = {v[2], v[3], 0}; auto l = LinkOf(a, b); return l.signal > 0 ? Fmt("%.1f%%. Reaches %.0f m", l.signal * 100, l.reach) : Fmt("no link. Reaches %.0f m", l.reach); }},

        {"World", "Loading", "in at 1900 m, out at 2100 m from the nearest player", "Out at once beyond 2500 m. The overlay's \"Vehicles stay loaded\" setting raises all of it in your own world.", {}, nullptr},
        {"World", "Wind", "(wind x 0.3999 + 0.0001) x 100 x air density", "m/s, with the wind value from 0 to 1.", {{"Wind", .5f, 0, 1, "%.2f"}, {"Height, m", 0, 0, 40000, "%.0f"}}, [](const float* v) { return Fmt("%.1f m/s", (v[0] * .3999 + .0001) * 100 * AirFactor(v[1])); }},
        {"World", "Joined bodies", "the lighter one counts at least 1/40 of the heavier one", "Gravity is corrected so that both still weigh the same. This is why a tiny turret on a huge ship feels heavier than it is.", {{"Heavy body", 20000, 1, 1000000, "%.0f"}, {"Light body", 50, 1, 1000000, "%.0f"}}, [](const float* v) { return Fmt("the light one moves as if it had %.0f", std::max((double)v[1], v[0] / 40.0)); }},
    };
    return f;
}
// One formula: what it says in words, the formula with every name in its own color, and what each name stands for.
static void FormulaText(const Formula& x) {
    static const FWords none{}; const FWords* w = &none; for (auto& q : FormulaWords()) if (!strcmp(q.name, x.name)) w = &q;
    static const ImVec4 colors[] = {{.98f, .72f, .35f, 1}, {.48f, .80f, .98f, 1}, {.62f, .90f, .52f, 1}, {.95f, .60f, .82f, 1}, {.80f, .70f, 1, 1}, {.98f, .90f, .45f, 1}, {.45f, .90f, .82f, 1}, {.98f, .58f, .52f, 1}};
    ImGui::PushTextWrapPos(0); if (w->plain) ImGui::TextUnformatted(w->plain); ImGui::PopTextWrapPos(); ImGui::Spacing();
    struct Part { std::string text; int sym; }; std::vector<Part> parts; std::vector<bool> used(w->syms.size()), math(MathWords().size()); const std::string t = x.text; auto letter = [](char c) { return isalnum((u8)c) != 0; };
    for (size_t i = 0; i < t.size();) {   // the longest name that fits here
        int hit = -1; size_t len = 0; const bool start = !i || !letter(t[i - 1]);
        if (start) for (size_t k = 0; k < w->syms.size(); ++k) { const size_t n = strlen(w->syms[k].sym); if (n > len && t.compare(i, n, w->syms[k].sym) == 0 && (i + n >= t.size() || !letter(t[i + n]))) { hit = (int)k; len = n; } }
        if (hit < 0) for (size_t k = 0; k < MathWords().size(); ++k) { const char* s = MathWords()[k].sym; const size_t n = strlen(s); if (n > len && t.compare(i, n, s) == 0 && (!letter(s[0]) || (start && i + n < t.size() && t[i + n] == '('))) { hit = 1000 + (int)k; len = n; } }
        if (hit >= 0) { parts.push_back({t.substr(i, len), hit}); (hit < 1000 ? used : math)[hit % 1000] = true; i += len; continue; }
        const bool gap = t[i] == ' '; if (parts.empty() || parts.back().sym != -1 || (!parts.back().text.empty() && parts.back().text.back() == ' ' && !gap)) parts.push_back({"", -1}); if (t.compare(i, 4, ",   ") == 0) { parts.push_back({"\n", -2}); i += 4; continue; } parts.back().text += t[i++];
    }
    const float right = ImGui::GetContentRegionMax().x; ImGui::Indent(ImGui::GetFontSize()); bool first = true;
    for (auto& p : parts) {
        if (p.sym == -2) { first = true; continue; } if (!first) { ImGui::SameLine(0, 0); if (ImGui::GetCursorPosX() + ImGui::CalcTextSize(p.text.c_str()).x > right) ImGui::NewLine(); } first = false;
        if (p.sym < 0) { ImGui::TextUnformatted(p.text.c_str()); continue; } const FSym& s = p.sym >= 1000 ? MathWords()[p.sym - 1000] : w->syms[p.sym]; ImGui::TextColored(p.sym >= 1000 ? cAccent : colors[p.sym % 8], "%s", p.text.c_str());
        Tip("%s", s.means);
    }
    ImGui::Unindent(ImGui::GetFontSize()); ImGui::Spacing();
    if ((!w->syms.empty() || std::count(math.begin(), math.end(), true)) && ImGui::BeginTable("sym", 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn("s", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 11); ImGui::TableSetupColumn("m", ImGuiTableColumnFlags_WidthStretch);
        for (size_t k = 0; k < w->syms.size(); ++k) if (used[k]) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextColored(colors[k % 8], "%s", w->syms[k].sym); ImGui::TableNextColumn(); ImGui::TextWrapped("%s", w->syms[k].means); }
        for (size_t k = 0; k < math.size(); ++k) if (math[k]) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextColored(cAccent, "%s", MathWords()[k].sym); ImGui::TableNextColumn(); ImGui::TextWrapped("%s", MathWords()[k].means); }
        ImGui::EndTable();
    }
    if (*x.how) { ImGui::PushTextWrapPos(0); ImGui::TextColored(cDim, "%s", x.how); ImGui::PopTextWrapPos(); } if (!x.in.empty()) { ImGui::Spacing(); ImGui::TextColored(cDim, "Try it"); }
}
static void DataFormulas() {
    static std::string find; static int sel = 0; static std::vector<std::vector<float>> val; auto& f = Formulas(); if (val.size() != f.size()) { val.clear(); for (auto& x : f) { val.emplace_back(); for (auto& i : x.in) val.back().push_back(i.normal); } }
    const float fs = ImGui::GetFontSize(); ImGui::BeginChild("fl", ImVec2(fs * 16, 0), ImGuiChildFlags_ResizeX); ImGui::SetNextItemWidth(-1); InputStr("##ff", find, 0, "Find a formula"); Tip("Looks in names, formulas and explanations."); ImGui::BeginChild("fn"); const char* g = "";
    for (int i = 0; i < (int)f.size(); ++i) {
        auto& x = f[i]; if (!find.empty() && !Match(std::string(x.group) + " " + x.name + " " + x.text + " " + x.how, find.c_str())) continue;
        if (strcmp(g, x.group)) { g = x.group; ImGui::Spacing(); ImGui::TextColored(cDim, "%s", g); } ImGui::PushID(i); if (ImGui::Selectable(x.name, i == sel)) sel = i; ImGui::PopID();
    }
    ImGui::EndChild(); ImGui::EndChild(); ImGui::SameLine(0, fs); ImGui::BeginChild("fd"); auto& x = f[sel]; ImGui::PushID(sel); Heading(x.name); FormulaText(x);
    for (size_t k = 0; k < x.in.size(); ++k) {
        auto& v = x.in[k]; ImGui::PushID((int)k); ImGui::SetNextItemWidth(fs * 13); const bool wide = v.hi - v.lo > 1000 || (v.lo > 0 && v.hi / v.lo > 1000); ImGui::SliderFloat("##v", &val[sel][k], v.lo, v.hi, v.fmt, wide ? ImGuiSliderFlags_Logarithmic : 0); Tip("Drag, or Ctrl-click to type a number.");
        ImGui::SameLine(); ImGui::TextUnformatted(v.name); ImGui::PopID();
    }
    if (x.out) { ImGui::Spacing(); ImGui::PushTextWrapPos(0); ImGui::PushStyleColor(ImGuiCol_Text, cGood); ImGui::Text("= %s", x.out(val[sel].data()).c_str()); ImGui::PopStyleColor(); ImGui::PopTextWrapPos(); }
    ImGui::PopID(); ImGui::EndChild();
}

// ---- what every electric block takes or gives in one tick, with a full battery
struct PowerUse { double on = 0, idle = 0, gives = 0; const char* how = ""; bool once = false; };   // once: not per tick, but for each move
static PowerUse PowerOf(const BlockShape& s) {
    auto a = [&](const char* n) { auto i = s.attr.find(n); return i == s.attr.end() ? 0.0 : atof(i->second.c_str()); }; const double range = a("radar_range"), size = a("force_emitter_max_force"), rate = a("electric_magnitude"), cells = (double)s.cells.size(); const int kind = (int)a("electric_type"), logic = (int)a("logic_gate_type");
    const bool hasSwitch = std::any_of(s.nodes.begin(), s.nodes.end(), [](const BlockShape::Node& n) { return n.type == 0 && n.mode == 1; }); auto named = [&](const char* p) { return s.key.find(p) != std::string::npos; };
    switch (s.type) {
        case 5: return {0, 0, 0, "only while the starter is held, less the faster it turns"};
        case 7: return {.01 * a("max_motor_speed"), 0, 0, "at full speed input, nothing while it stands still"};
        case 8: return {.0001, 0, 0, "while it is lit"};
        case 10: case 11: case 21: case 28: case 38: return {.0001, 0, 0, "while it is on"};
        case 13: case 29: return {.001, 0, 0, "while it moves"};
        case 14: case 60: return {.001, .001, 0, "always"};
        case 16: if (logic == 50) return {a("logic_gate_subtype") == 3 ? .2 : .1, .1, 0, "always, even switched off"}; if (!hasSwitch) return {.0001, .0001, 0, "always"}; return {.0001, 0, 0, "while it is on"};
        case 17: return {.1, 0, 0, "while its magnet pulls (from the code, not measured)"};
        case 18: return {.1, 0, 0, "in all for a full swing, nothing while it stands still", true};
        case 20: return {.01, 0, 0, "while it reels in or out"};
        case 24: { const int w = (int)a("water_component_type"); if (w == 4) return {.1, 0, 0, "for each time it switches", true}; if (w == 5) return {.01, 0, 0, "while it turns"}; if (w == 9) return {.001, 0, 0, "while the fan is on"}; return {.001, 0, 0, "while it works or turns"}; }
        case 25: return {.001, 0, 0, "at full throttle"};
        case 27: return {.0001, 0, 0, "while it is on"};
        case 31:
            if (kind == 0 && size > 0 && rate > 0) return {2 * size * rate * .1, 0, 0, "at full throttle below 18 RPS. Without a load a twentieth of it, at its top speed of 20 RPS"};
            if (kind == 1) return {0, 0, .1 * size * rate * 50 * std::min(.25, 50 / 560.0), "at 50 RPS, and it grows with the square of the speed"};
            if (kind == 2) return {0, 0, 0, "stores it"}; if (kind == 5) return {0, 0, .00005 * std::max(1.0, cells), "in full sun"}; if (kind == 6) return {0, 0, 0, "moves up to 0.01 per tick"}; return {0, 0, 0, "nothing by itself"};
        case 33: return {.001, 0, 0, "for each shift, or for a clutch from open to closed", true};
        case 34: if (rate > 0) return {0, 0, rate * 200 * .02, "at 200 RPS"}; return {.1, 0, 0, named("exhaust") ? "while it turns" : "while it starts"};
        case 39: return {.001, 0, 0, "while it is on"};
        case 42: { const bool laser = s.key.find("laser") != std::string::npos, gimbal = s.key.find("gimbal") != std::string::npos; return {laser || gimbal ? .0011 : .0001, .0001, 0, laser ? "with the laser on or while it turns" : gimbal ? "while it turns" : "always"}; }
        case 43: return {.0001 * cells, 0, 0, "while it is on, 0.0001 for each block of its size"};
        case 44: return {.05, 0, 0, "while it fires or feeds"};
        case 45: if (named("v2") || named("directional")) return {a("rx_range") * 4e-8, a("rx_range") * 1e-8, 0, "sending. Listening needs a quarter of it"}; return {a("rx_range") * 1e-8, a("rx_range") * 1e-8, 0, "always"};
        case 48: return {0, 0, 0, "nothing measured"};
        case 52: if (s.key.find("starter") != std::string::npos) return {.01 * 5, 0, 0, "from a standstill, less the faster it turns"}; if (rate > 0) return {0, 0, .05 * 50 * 50 / 560, "at 50 RPS"}; return {};
        case 56: return {range * 1e-7 + (named("laser") ? .0001 : 0), 0, 0, "while it is on"};
        case 57: return {range * 1e-5, 0, 0, "while it is on"};
        case 58: return {.5, 0, 0, "while it is on"};
        case 62: return {range * 1e-5, 0, 0, "while it is on"};
        case 66: return {0, 0, 0, "whatever its Lua script takes"};
    }
    return {};
}
static void DataPower() {
    if (!LibraryLine()) return; auto ix = gLib.index(); struct Row { int def; PowerUse p; }; static std::vector<Row> rows; static std::shared_ptr<const BlockIndex> of; static size_t at = 0; if (of != ix) { of = ix; rows.clear(); at = 0; }
    const ImGuiTableSortSpecs* sort = nullptr; for (const double t = ImGui::GetTime(); at < ix->defs.size(); ++at) { auto s = gLib.shape(ix->defs[at].key); if (s && std::any_of(s->nodes.begin(), s->nodes.end(), [](const BlockShape::Node& n) { return n.type == 4; })) rows.push_back({(int)at, PowerOf(*s)}); if (at % 8 == 0) { LARGE_INTEGER f, c; static LARGE_INTEGER c0; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); static double last = -1; if (last != t) { last = t; c0 = c; } if (double(c.QuadPart - c0.QuadPart) / f.QuadPart > .008) { ++at; break; } } }
    static std::string find; static int cap = 0; static const float caps[] = {1600, 12800, 256000}; static bool zero = false; const float fs = ImGui::GetFontSize();
    ImGui::SetNextItemWidth(fs * 13); InputStr("##pf", find, 0, "Find a block"); ImGui::SameLine(); ImGui::SetNextItemWidth(fs * 11); ImGui::Combo("##cap", &cap, "Small battery\0Medium battery\0Large battery\0"); ImGui::SameLine(); ImGui::Checkbox("Also those that use nothing", &zero); if (at < ix->defs.size()) { ImGui::SameLine(); ImGui::TextColored(cDim, "Reading..."); }
    if (!ImGui::BeginTable("pw", 7, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable | ImGuiTableFlags_Sortable)) return;
    ImGui::TableSetupColumn("Block", ImGuiTableColumnFlags_WidthStretch, 2.4f); ImGui::TableSetupColumn("Uses", ImGuiTableColumnFlags_WidthStretch | ImGuiTableColumnFlags_DefaultSort | ImGuiTableColumnFlags_PreferSortDescending, .9f); ImGui::TableSetupColumn("Idle", ImGuiTableColumnFlags_WidthStretch, .9f); ImGui::TableSetupColumn("Makes", ImGuiTableColumnFlags_WidthStretch, .9f); ImGui::TableSetupColumn("Per second", ImGuiTableColumnFlags_WidthStretch, .9f); ImGui::TableSetupColumn("Lasts", ImGuiTableColumnFlags_WidthStretch, 1.1f); ImGui::TableSetupColumn("When", ImGuiTableColumnFlags_WidthStretch | ImGuiTableColumnFlags_NoSort, 3);
    ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow(); static std::vector<int> show; show.clear(); for (int i = 0; i < (int)rows.size(); ++i) { auto& r = rows[i]; auto& d = ix->defs[r.def]; if (!zero && find.empty() && !r.p.on && !r.p.idle && !r.p.gives) continue; if (Match(d.name + " " + d.key + " " + ix->from(d), find.c_str())) show.push_back(i); }
    sort = ImGui::TableGetSortSpecs(); const int col = sort && sort->SpecsCount ? sort->Specs[0].ColumnIndex : 1; const bool down = sort && sort->SpecsCount && sort->Specs[0].SortDirection == ImGuiSortDirection_Descending;
    auto num = [&](int i) { auto& p = rows[i].p; return col == 2 ? p.idle : col == 3 ? p.gives : p.on; };
    std::stable_sort(show.begin(), show.end(), [&](int x, int y) { if (col == 0) { const int c = _stricmp(ix->defs[rows[x].def].name.c_str(), ix->defs[rows[y].def].name.c_str()); return down ? c > 0 : c < 0; } const double p = num(x), q = num(y); return (down != (col == 5)) ? p > q : p < q; });
    auto cell = [](double v) { ImGui::TableNextColumn(); if (v) ImGui::Text("%.7g", v); else ImGui::TextColored(cDim, "-"); };
    ImGuiListClipper cl; cl.Begin((int)show.size()); while (cl.Step()) for (int i = cl.DisplayStart; i < cl.DisplayEnd; ++i) {
        auto& r = rows[show[i]]; auto& d = ix->defs[r.def]; ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextUnformatted(d.name.c_str()); if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s, %s", d.key.c_str(), ix->from(d).c_str());
        cell(r.p.on); cell(r.p.idle); cell(r.p.gives); const double u = r.p.gives ? r.p.gives : r.p.on; cell(r.p.once ? 0 : u * 60); ImGui::TableNextColumn(); if (r.p.on > 0 && !r.p.once) { ImGui::TextUnformatted(TimeOf(caps[cap] / std::min(10.0, r.p.on) * log(10.0) / 60).c_str()); if (r.p.on > 10) Tip("One battery gives at most 10 per tick, so this needs %d of them for full power.", (int)ceil(r.p.on / 10)); } else ImGui::TextColored(cDim, "-"); ImGui::TableNextColumn(); ImGui::TextColored(cDim, "%s", r.p.how); if (ImGui::IsItemHovered() && *r.p.how) ImGui::SetTooltip("%s", r.p.how);
    }
    ImGui::EndTable();
}
