// Class of a block by the type its definition has, to look up which values it saves (fieldmap.inc).
#pragma once
inline const char* TypeClass(int t) {
    static const std::pair<int, const char*> k[] = {{0, "block"}, {1, "seat"}, {2, "force_emitter"}, {4, "wheel"}, {5, "engine"}, {6, "transmission_line"}, {8, "button"}, {10, "light"}, {13, "door"}, {14, "gyro"}, {16, "logic_gate"}, {17, "connector"}, {18, "rudder"}, {19, "ladder"},
        {21, "indicator"}, {22, "handle"}, {24, "water"}, {25, "pump"}, {27, "magall"}, {28, "sign"}, {29, "door_dock"}, {30, "door_custom"}, {31, "electric"}, {32, "inventory"}, {33, "torque"}, {34, "jet_engine"}, {35, "parachute"}, {36, "train"}, {37, "microprocessor"}, {38, "composite"},
        {39, "heater"}, {40, "ski"}, {41, "wheel_advanced"}, {42, "camera"}, {43, "monitor"}, {44, "weapon"}, {45, "rx"}, {46, "metadata"}, {47, "solid_rocket"}, {48, "rope_hook"}, {49, "flare_launcher"}, {51, "door_manual_sliding"}, {52, "modular_engine"}, {53, "steam"}, {54, "nuclear"},
        {55, "friction_block"}, {56, "radar"}, {57, "sonar"}, {58, "tool"}, {59, "oil_rig"}, {60, "stabilizer"}, {61, "data_logger"}, {62, "fish_finder"}, {63, "lobster_pot"}, {64, "scope"}, {65, "flag"}, {66, "lua"}, {7, "multibody"}, {9, "basic"}, {11, "light_dynamic"}, {20, "winch"}, {50, "door_manual"}};
    for (auto& x : k) if (x.first == t) return x.second;
    return "";
}
