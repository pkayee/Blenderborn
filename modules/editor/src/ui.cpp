#include "ui.h"

#include "blenderborn/editor/editor.h"

namespace bb {
    void applyTheme(float scale) {
        ImGuiStyle& guiStyle = ImGui::GetStyle();
        guiStyle = ImGuiStyle();
        guiStyle.WindowRounding = 0;
        guiStyle.ChildRounding = 0;
        guiStyle.FrameRounding = 3;
        guiStyle.PopupRounding = 5;
        guiStyle.GrabRounding = 3;

        guiStyle.TabRounding = 4;
        guiStyle.ScrollbarRounding = 6;
        guiStyle.WindowBorderSize = 0;
        guiStyle.ChildBorderSize = 0;
        guiStyle.PopupBorderSize = 1;
        guiStyle.FrameBorderSize = 0;
        guiStyle.WindowPadding = {8, 8};
        guiStyle.FramePadding = {7, 3.5f};
        guiStyle.ItemSpacing = {6, 5};
        guiStyle.ItemInnerSpacing = {5, 4};

        guiStyle.ScrollbarSize = 11;
        guiStyle.IndentSpacing = 14;
        guiStyle.ScaleAllSizes(scale);
        guiStyle.FontSizeBase = 14;
        guiStyle.FontScaleMain = scale;
        auto set = [&](int i, ImU32 c) { guiStyle.Colors[i] = ImGui::ColorConvertU32ToFloat4(c); };
        set(ImGuiCol_Text, ui::kText);
        set(ImGuiCol_TextDisabled, ui::kDim);
        set(ImGuiCol_WindowBg, ui::kPanel);

        set(
            ImGuiCol_ChildBg,
            0
        );

        set(ImGuiCol_PopupBg, IM_COL32(0x1c, 0x1d, 0x1f, 250));
        set(ImGuiCol_Border, IM_COL32(0x45, 0x47, 0x4b, 255));
        set(ImGuiCol_FrameBg, IM_COL32(0x1a, 0x1b, 0x1d, 255));

        set(
            ImGuiCol_FrameBgHovered,
            IM_COL32(
                0x33,
                0x35,
                0x39,
                255
            )
        );

        set(ImGuiCol_FrameBgActive, IM_COL32(0x12, 0x13, 0x14, 255));
        set(ImGuiCol_Button, ui::kField);
        set(ImGuiCol_ButtonHovered, IM_COL32(0x62, 0x65, 0x6a, 255));

        set(
            ImGuiCol_ButtonActive,
            ui::kBlue
        );

        set(ImGuiCol_Header, IM_COL32(0x3a, 0x3c, 0x40, 255));
        set(
            ImGuiCol_HeaderHovered,
            IM_COL32(
                0x47,
                0x72,
                0xb3,
                190
            )
        );

        set(ImGuiCol_HeaderActive, ui::kBlue);
        set(ImGuiCol_CheckMark, IM_COL32(0xff, 0xff, 0xff, 255));
        set(ImGuiCol_SliderGrab, ui::kBlue);

        set(
            ImGuiCol_SliderGrabActive,
            ui::kCyan
        );

        set(ImGuiCol_Separator, IM_COL32(0x3b, 0x3d, 0x41, 255));
        set(ImGuiCol_ScrollbarBg, 0);

        set(
            ImGuiCol_ScrollbarGrab,
            IM_COL32(0x55, 0x58, 0x5c, 255)
        );

        set(ImGuiCol_MenuBarBg, ui::kBack);
        set(ImGuiCol_TextSelectedBg, ui::kBlue);
        set(
            ImGuiCol_DragDropTarget,
            ui::kOrange
        );

        set(ImGuiCol_ModalWindowDimBg, IM_COL32(0, 0, 0, 130));
        set(ImGuiCol_TableRowBgAlt, IM_COL32(255, 255, 255, 7));

        set(ImGuiCol_TableHeaderBg, ui::kHeader);
        set(ImGuiCol_TitleBg, ui::kHeader);
        set(ImGuiCol_TitleBgActive, ui::kHeader);
        set(
            ImGuiCol_PlotHistogram,
            ui::kBlue
        );

        set(ImGuiCol_NavCursor, ui::kCyan);
    }

    std::string friendlyTarget(const std::string& target) {
        if (target.starts_with("face:")) {
            return "Face " + target.substr(5);
        }
        if (target.starts_with("look:")) {
            return target.substr(5) + " look";
        }
        if (target == "world:hour") {
            return "Time of day";
        }
        if (target == kArmedTrack) {
            return "Weapon drawn";
        }

        return friendlyBone(target);
    }

    const char* channelName(const Track& track, int channel) {
        static const char* const look[LookChannels] = {"Brightness", "Red", "Green", "Blue", "Visible"};
        return channel < LookChannels && track.target.starts_with("look:") ? look[channel] : kChannelNames[channel];
    }

    std::string friendlyBone(const std::string& bone) {
        if (bone == kPlaceBone) {
            return "Position on stage";
        }
        if (bone == "WEAPON") {
            return "Weapon";
        }
        if (bone == "SHIELD") {
            return "Shield";
        }

        std::string text = bone.substr(0, bone.find(" ["));
        if (text.starts_with("NPC ")) {
            text.erase(0, 4);
        }
        if (text.starts_with("L ")) {
            return text.substr(2) + ".L";
        }
        if (text.starts_with("R ")) {
            return text.substr(2) + ".R";
        }

        return text;
    }

    namespace ui {
        void diamond(ImDrawList* drawList, ImVec2 center, float radius, ImU32 fill, ImU32 line) {
            ImVec2 p[4] = {{center.x, center.y - radius}, {center.x + radius, center.y}, {center.x, center.y + radius},
                {center.x - radius, center.y}};
            drawList->AddConvexPolyFilled(p, 4, fill);
            drawList->AddPolyline(p, 4, line, ImDrawFlags_Closed, 1.f);
        }

        void icon(ImDrawList* drawList, Icon symbol, ImVec2 center, float radius, ImU32 color) {
            auto toPoint = [&](float x, float y) { return ImVec2(center.x + x * radius, center.y + y * radius); };
            float w = std::max(
                1.2f,
                radius * .2f
            );

            auto line = [&](float a, float b, float e, float f) {
                drawList->AddLine(toPoint(a, b), toPoint(e, f), color, w);
            };
            auto triangle = [&](float a, float b, float e, float f, float g, float h) {
                drawList->AddTriangleFilled(toPoint(a, b), toPoint(e, f), toPoint(g, h), color);
            };

            switch (symbol) {
                case Icon::Select:
                    triangle(-.55f, -.9f, -.55f, .6f, .6f, .25f);
                    line(-.1f, .3f, .3f, .95f);
                    break;
                case Icon::Move:
                    line(-.7f, 0, .7f, 0);
                    line(0, -.7f, 0, .7f);
                    triangle(-1, 0, -.6f, -.3f, -.6f, .3f);

                    triangle(1, 0, .6f, .3f, .6f, -.3f);
                    triangle(0, -1, .3f, -.6f, -.3f, -.6f);
                    triangle(0, 1, -.3f, .6f, .3f, .6f);
                    break;
                case Icon::Rotate:
                    drawList->PathArcTo(center, radius * .72f, -.3f, 4.4f);
                    drawList->PathStroke(color, w);
                    triangle(
                        .15f,
                        -1.1f,
                        .15f,
                        -.35f,
                        .62f,
                        -.68f
                    );

                    drawList->AddCircleFilled(center, radius * .2f, color);
                    break;
                case Icon::Scale:
                    drawList->AddRect(toPoint(-.8f, -.1f), toPoint(.1f, .8f), color, 0, w);
                    line(-.2f, .2f, .65f, -.65f);
                    triangle(
                        .9f,
                        -.9f,
                        .3f,
                        -.8f,
                        .8f,
                        -.3f
                    );

                    break;
                case Icon::Play:
                    triangle(-.55f, -.75f, -.55f, .75f, .75f, 0);
                    break;
                case Icon::PlayBack:
                    triangle(.55f, -.75f, -.75f, 0, .55f, .75f);
                    break;
                case Icon::Pause:
                    drawList->AddRectFilled(toPoint(-.6f, -.7f), toPoint(-.15f, .7f), color);
                    drawList->AddRectFilled(
                        toPoint(.15f, -.7f),
                        toPoint(.6f, .7f),
                        color
                    );

                    break;
                case Icon::First:
                    triangle(.7f, -.7f, -.2f, 0, .7f, .7f);
                    triangle(.05f, -.7f, -.6f, 0, .05f, .7f);
                    line(-.75f, -.7f, -.75f, .7f);
                    break;
                case Icon::Last:
                    triangle(-.7f, -.7f, -.7f, .7f, .2f, 0);
                    triangle(-.05f, -.7f, -.05f, .7f, .6f, 0);
                    line(.75f, -.7f, .75f, .7f);
                    break;
                case Icon::PrevKey:
                    triangle(.6f, -.7f, -.35f, 0, .6f, .7f);
                    diamond(drawList, toPoint(-.6f, 0), radius * .36f, color, color);
                    break;
                case Icon::NextKey:
                    triangle(-.6f, -.7f, -.6f, .7f, .35f, 0);
                    diamond(drawList, toPoint(.6f, 0), radius * .36f, color, color);
                    break;
                case Icon::Record:
                    drawList->AddCircleFilled(center, radius * .6f, color);
                    break;
                case Icon::View:
                    drawList->AddCircle(center, radius * .8f, color, 0, w);
                    drawList->AddEllipse(center, {radius* .8f, radius * .3f}, color, 0, 0, w);
                    line(
                        0,
                        -.8f,
                        0,
                        .8f
                    );

                    break;
                case Icon::Timeline:
                    line(-.9f, -.5f, .9f, -.5f);
                    line(0, -.9f, 0, .9f);
                    diamond(drawList, toPoint(-.5f, .3f), radius * .28f, color, color);

                    diamond(
                        drawList,
                        toPoint(.55f, .3f),
                        radius * .28f,
                        color,
                        color
                    );

                    break;
                case Icon::Dope:
                    for (float y : {-.55f, .1f, .7f}) {
                        diamond(drawList, toPoint(-.5f + y * .3f, y), radius * .25f, color, color);

                        diamond(drawList, toPoint(.45f, y), radius * .25f, color, color);
                    }
                    break;
                case Icon::Graph:
                    drawList->AddBezierCubic(
                        toPoint(-.9f, .7f),
                        toPoint(0, .7f),
                        toPoint(0, -.7f),
                        toPoint(.9f, -.7f),
                        color,
                        w
                    );

                    drawList->AddCircleFilled(
                        toPoint(
                            -.8f,
                            .7f
                        ),
                        radius * .2f,
                        color
                    );

                    drawList->AddCircleFilled(toPoint(.8f, -.7f), radius * .2f, color);
                    break;
                case Icon::Tree:
                    line(-.7f, -.8f, -.7f, .6f);
                    line(-.7f, -.1f, -.1f, -.1f);
                    line(-.7f, .6f, -.1f, .6f);

                    drawList->AddRectFilled(
                        toPoint(
                            -.9f,
                            -.9f
                        ),
                        toPoint(-.4f, -.5f),
                        color
                    );

                    drawList->AddRectFilled(toPoint(0, -.3f), toPoint(.8f, .1f), color);

                    drawList->AddRectFilled(
                        toPoint(
                            0,
                            .4f
                        ),
                        toPoint(.8f, .8f),
                        color
                    );

                    break;
                case Icon::Props:
                    for (float y : {-.6f, 0.f, .6f}) {
                        line(-.85f, y, .85f, y);
                        drawList->AddCircleFilled(toPoint(y * .8f, y), radius * .24f, color);
                    }
                    break;
                case Icon::Library:
                    drawList->AddRect(toPoint(-.85f, -.55f), toPoint(.85f, .75f), color, radius * .15f, w);

                    drawList->AddRectFilled(
                        toPoint(-.85f, -.8f),
                        toPoint(
                            -.05f,
                            -.45f
                        ),
                        color,
                        radius * .1f
                    );

                    break;
                case Icon::Bone:
                    line(-.4f, .4f, .4f, -.4f);
                    drawList->AddCircleFilled(toPoint(-.55f, .55f), radius * .3f, color);

                    drawList->AddCircleFilled(
                        toPoint(
                            .55f,
                            -.55f
                        ),
                        radius * .3f,
                        color
                    );

                    break;
                case Icon::Onion:
                    drawList->AddCircle(toPoint(-.35f, 0), radius * .55f, alpha(color, .5f), 0, w);
                    drawList->AddCircleFilled(
                        toPoint(.25f, 0),
                        radius * .55f,
                        color
                    );

                    break;
                case Icon::Camera:
                    drawList->AddRectFilled(toPoint(-.9f, -.45f), toPoint(.25f, .55f), color, radius * .15f);
                    triangle(.3f, .05f, .9f, -.45f, .9f, .55f);
                    break;
                case Icon::Sun:
                    drawList->AddCircleFilled(center, radius * .4f, color);
                    for (int k = 0; k < 8; ++k) {
                        float a = float(k) * kPi / 4;
                        line(std::cos(a) * .6f, std::sin(a) * .6f, std::cos(a) * .95f, std::sin(a) * .95f);
                    }
                    break;
                case Icon::Shape: {
                    ImVec2 q[4] = {toPoint(0, -.9f), toPoint(.8f, -.45f), toPoint(0, 0), toPoint(-.8f, -.45f)};
                    drawList->AddConvexPolyFilled(q, 4, color);
                    line(-.8f, -.4f, -.8f, .45f);
                    line(.8f, -.4f, .8f, .45f);
                    line(-.8f, .45f, 0, .9f);
                    line(.8f, .45f, 0, .9f);

                    line(
                        0,
                        0,
                        0,
                        .9f
                    );

                    break;
                }
                case Icon::Spark:
                    triangle(0, -1, .25f, 0, -.25f, 0);
                    triangle(0, 1, .25f, 0, -.25f, 0);
                    triangle(-1, 0, 0, .25f, 0, -.25f);

                    triangle(
                        1,
                        0,
                        0,
                        .25f,
                        0,
                        -.25f
                    );

                    break;
                case Icon::Note:
                    drawList->AddRectFilled(toPoint(-.8f, -.7f), toPoint(.8f, .35f), color, radius * .2f);
                    triangle(-.4f, .3f, .1f, .3f, -.4f, .85f);
                    break;
                case Icon::Event:
                    triangle(-.6f, -.8f, .7f, -.35f, -.6f, .1f);
                    line(-.6f, -.8f, -.6f, .9f);
                    break;
                case Icon::Close:
                    line(-.55f, -.55f, .55f, .55f);
                    line(.55f, -.55f, -.55f, .55f);
                    break;
            }
        }

        void tip(const char* text, const char* shortcut) {
            if (!ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
                return;
            }

            ImGui::BeginTooltip();
            ImGui::TextUnformatted(text);
            if (shortcut && *shortcut) {
                ImGui::TextDisabled("Shortcut: %s", shortcut);
            }

            ImGui::EndTooltip();
        }

        bool iconButton(const char* id, Icon symbol, const char* help, bool on) {
            float height = ImGui::GetFrameHeight();
            bool hit = ImGui::InvisibleButton(id, {height + scaled(3), height});
            ImVec2 corner = ImGui::GetItemRectMin(), farCorner = ImGui::GetItemRectMax();
            ImDrawList* drawList = ImGui::GetWindowDrawList();

            drawList->AddRectFilled(
                corner,
                farCorner,
                on ? kBlue : ImGui::IsItemHovered() ? IM_COL32(0x62, 0x65, 0x6a, 255)
                : kField,
                scaled(3)
            );

            icon(
                drawList,
                symbol,
                (corner + farCorner).x > 0 ? ImVec2(
                    (corner.x + farCorner.x) / 2,
                    (corner.y + farCorner.y) / 2
                ) : corner,
                height * .29f,
                on ? IM_COL32_WHITE : kText
            );

            if (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible) {
                drawList->AddRect(corner, farCorner, kCyan, scaled(3), 1.5f);
            }

            tip(help);
            return hit;
        }

        static int resize(ImGuiInputTextCallbackData* guiInputTextCallbackData) {
            if (guiInputTextCallbackData->EventFlag == ImGuiInputTextFlags_CallbackResize) {
                auto* v = static_cast<std::string*>(guiInputTextCallbackData->UserData);
                v->resize(size_t(guiInputTextCallbackData->BufTextLen));
                guiInputTextCallbackData->Buf = v->data();
            }

            return 0;
        }

        bool inputText(const char* label, std::string& value, const char* hint, int flags) {
            return ImGui::InputTextWithHint(
                label,
                hint ? hint : "",
                value.data(),
                value.capacity() + 1,
                flags | ImGuiInputTextFlags_CallbackResize,
                resize,
                &value
            );
        }

        bool dragVec3(const char* label, Vec3& value, float speed, const char* format) {
            bool changed = false;
            ImGui::PushID(label);
            const char* axes[3] = {"X", "Y", "Z"};

            for (int i = 0; i < 3; ++i) {
                ImGui::PushID(i);
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled("%s", i ? "" : label);
                ImGui::SameLine(scaled(74));
                ImGui::PushStyleColor(ImGuiCol_Text, kAxis[i]);
                ImGui::TextUnformatted(axes[i]);
                ImGui::PopStyleColor();
                ImGui::SameLine(scaled(90));
                ImGui::SetNextItemWidth(-1);
                changed |= ImGui::DragFloat("##v", &value[i], speed, 0, 0, format);
                ImGui::PopID();
            }

            ImGui::PopID();
            return changed;
        }

        void heading(const char* text) {
            // A thin rule ending in a diamond: the one nod to the game's own menus.
            ImGui::Dummy({0, scaled(3)});
            ImGui::PushStyleColor(ImGuiCol_Text, kGold);
            ImGui::TextUnformatted(text);
            ImGui::PopStyleColor();
            ImVec2 a = ImGui::GetItemRectMax();

            float x1 = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x - scaled(4),
                  y = a.y - ImGui::GetTextLineHeight() * .45f;
            if (x1 > a.x + scaled(12)) {
                ImDrawList* drawList = ImGui::GetWindowDrawList();
                drawList->AddLine({a.x + scaled(8), y}, {x1 - scaled(3), y}, alpha(kGold, .35f));
                diamond(drawList, {x1, y}, scaled(2.5f), alpha(kGold, .7f), 0);
            }
        }
    }   // namespace ui
}   // namespace bb
