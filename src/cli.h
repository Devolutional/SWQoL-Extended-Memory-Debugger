// Headless mode: "SWQoL + Memory Live Editor.exe" --dump out.json [--pid N]
#pragma once
#include "model.h"
#include <cstdio>
inline int RunDump(const std::wstring& path, DWORD pid) {
    FILE* f = _wfopen(path.c_str(), L"wb");
    if (!f) return 2;
    auto fail = [&](const std::string& e) { fprintf(f, "{\"error\":%s}\n", J(e).c_str()); fclose(f); return 1; };
    auto ps = FindStormworks();
    if (pid) ps.erase(std::remove_if(ps.begin(), ps.end(), [&](const ProcInfo& p) { return p.pid != pid; }), ps.end());
    if (ps.empty()) return fail("Stormworks is not running");
    auto P = std::make_shared<Proc>();
    std::string err;
    if (!P->open(ps[0], err)) return fail(err);
    Builder B(P);
    auto s = B.scan(nullptr);
    fprintf(f, "{\"exe\":%s,\"timestamp\":\"0x%08X\",\"classes\":%d,\"scanned_mb\":%llu,\"scan_ms\":%.0f,\"build_ms\":%.0f,\"stale_objects\":%d,\"layout\":{\"samples\":%d,\"body_ok\":%d,\"vehicle_ok\":%d,\"shifted\":%s,\"direct\":%s},\"world_list\":{\"vehicles\":%d,\"despawning\":%d,\"without_bodies\":%d,\"other_objects\":%d},\"vehicles\":[\n",
            J(P->exe).c_str(), P->stamp, P->rttiClasses, (unsigned long long)(s->scanned >> 20), s->scanMs, s->buildMs, s->stale, s->layout.samples, s->layout.okBody, s->layout.okVehicle, s->layout.shifted ? "true" : "false", s->layout.direct ? "true" : "false", s->listed, s->removed, s->empty, s->others);
    for (size_t i = 0; i < s->vehicles.size(); ++i) fprintf(f, "%s%s\n", i ? "," : "", VehicleJson(B, *s->vehicles[i]).c_str());
    fprintf(f, "]}\n");
    fclose(f);
    return 0;
}
