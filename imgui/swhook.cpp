// Lets the program know the label of every button, checkbox and field ImGui draws, for the hover hints (src/hints.h).
#include "imgui.h"
#include "imgui_internal.h"
#ifdef IMGUI_ENABLE_TEST_ENGINE
void (*GSwItemHook)(ImGuiID id, const char* label) = nullptr;
void (*GSwTextHook)(ImDrawList* list, ImVec2 at, const char* text, const char* end) = nullptr;
int GSwTextKeys = 0;
void ImGuiTestEngineHook_ItemAdd(ImGuiContext*, ImGuiID, const ImRect&, const ImGuiLastItemData*) {}
void ImGuiTestEngineHook_ItemInfo(ImGuiContext*, ImGuiID id, const char* label, ImGuiItemStatusFlags) { if (GSwItemHook) GSwItemHook(id, label); }
void ImGuiTestEngineHook_Log(ImGuiContext*, const char*, ...) {}
const char* ImGuiTestEngine_FindItemDebugLabel(ImGuiContext*, ImGuiID) { return nullptr; }
#endif
