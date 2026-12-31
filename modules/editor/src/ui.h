// Internal helpers shared by the editor's source files.
#pragma once
#include <string>

#include "blenderborn/core/math.h"
#include "imgui.h"

namespace bb::ui {
    // Blender's dark values, warmed and cooled slightly toward stone and steel.
    constexpr ImU32 kBack = IM_COL32(0x1b, 0x1c, 0x1e, 255), kPanel = IM_COL32(0x26, 0x27, 0x29, 255),
                    kHeader = IM_COL32(0x2e, 0x2f, 0x32, 255);
    constexpr ImU32 kLine = IM_COL32(0x12, 0x13, 0x14, 255), kField = IM_COL32(0x50, 0x52, 0x56, 255),
                    kText = IM_COL32(
        0xe4,
        0xe4,
        0xe2,
        255
        ), kDim = IM_COL32(0xa2, 0xa5, 0xa9, 255);
    constexpr ImU32 kBlue = IM_COL32(0x47, 0x72, 0xb3, 255), kOrange = IM_COL32(0xff, 0x8a, 0x1f, 255),
                    kCyan = IM_COL32(0x6c, 0xc6, 0xf2, 255), kGold = IM_COL32(0xd8, 0xb8, 0x74, 255);
    constexpr ImU32 kAxisRed = IM_COL32(0xf0, 0x4a, 0x5c, 255), kAxisGreen = IM_COL32(0x8a, 0xc9, 0x2e, 255),
                    kAxisBlue = IM_COL32(
        0x4a,
        0x90,
        0xf0,
        255
        ),
                    kW = IM_COL32(
        0xe0,
        0xc0,
        0x50,
        255
                    );
    constexpr ImU32 kAxis[3] = {kAxisRed, kAxisGreen, kAxisBlue};
    inline ImU32 alpha(ImU32 color, float opacity) {
        return (color & 0x00ffffff) | (ImU32(float(color >> 24) * opacity) << 24);
    }

    inline float scaled(float size) {
        return size * ImGui::GetStyle().FontScaleMain;
    }   // scale by UI size

    inline ImVec2 operator+(ImVec2 a, ImVec2 b) {
        return {a.x + b.x, a.y + b.y};
    }

    inline ImVec2 operator-(ImVec2 a, ImVec2 b) {
        return {a.x - b.x, a.y - b.y};
    }

    enum class Icon { Select,
                      Move,
                      Rotate,
                      Scale,
                      Play,
                      PlayBack,
                      Pause,
                      First,
                      Last,
                      PrevKey,
                      NextKey,
                      Record,
                      View,
                      Timeline,
                      Dope,
                      Graph,
                      Tree,
                      Props,
                      Library,
                      Bone,
                      Onion,
                      Camera,
                      Sun,
                      Shape,
                      Spark,
                      Note,
                      Event,
                      Close };
    void icon(ImDrawList* drawList, Icon symbol, ImVec2 center, float radius, ImU32 color);
    bool iconButton(const char* id, Icon symbol, const char* tip, bool on = false);
    void tip(const char* text, const char* shortcut = nullptr);
    // Diamond keyframe marker.
    void drawPlayhead(ImDrawList* drawList, float x, ImVec2 origin, ImVec2 size, float ruler, float frame);
    void diamond(ImDrawList* drawList, ImVec2 center, float radius, ImU32 fill, ImU32 line);
    bool inputText(const char* label, std::string& value, const char* hint = nullptr, int flags = 0);
    bool dragVec3(const char* label, Vec3& value, float speed, const char* format);
    void heading(const char* text);
}   // namespace bb::ui
