// Selecting and moving keys, what the Timeline, Dope Sheet and Graph Editor share, and the Graph Editor.
#include "each_key.h"
#include "ui.h"

namespace bb {
    using namespace ui;

    // ---------------------------------------------------------------- selection and edits
    void Editor::deselectKeys() {
        eachKey([](float&, bool& s, Key*) { s = false; });
    }

    bool Editor::anyKeySelected() {
        bool any = false;
        eachKey([&](float&, bool& s, Key*) { any |= s; });
        if (!any) {
            notify("Select some keys first: click one, or drag a box around them.");
        }

        return any;
    }

    void Editor::deleteSelectedKeys() {
        if (!anyKeySelected()) {
            return;
        }

        edit("Delete keys");
        auto selection = [](auto& x) { return x.selected; };
        for (auto& track : document.tracks) {
            for (auto& c : track.curves) {
                std::erase_if(c.keys, selection);
                c.updateHandles();
            }
        }

        std::erase_if(document.markers, selection);
        std::erase_if(document.vfx, selection);
        std::erase_if(document.sounds, selection);

        std::erase_if(
            document.camera,
            selection
        );

        document.removeEmptyTracks();
    }

    void Editor::setInterpolation(Interpolation interpolation) {
        if (!anyKeySelected()) {
            return;
        }

        edit("Set interpolation");
        for (auto& track : document.tracks) {
            for (auto& c : track.curves) {
                for (auto& key : c.keys) {
                    if (key.selected) {
                        key.interpolation = interpolation;
                    }
                }
            }
        }
    }

    void Editor::beginKeyModal(Modal::Kind kind, bool drag) {
        if (!hovered || !anyKeySelected()) {
            return;
        }

        modal = {};
        modal.kind = kind;
        modal.area = hovered;
        modal.start = ImGui::GetIO().MousePos;
        modal.onRelease = drag;
        modal.before = modal.base = document;
        modal.curves = false;

        for (auto& track : document.tracks) {
            for (auto& c : track.curves) {
                for (auto& key : c.keys) {
                    modal.curves |= key.selected;
                }
            }
        }

        playing = false;
    }

    void Editor::updateKeyModal(KeysState& keys, ImVec2 size, bool vertical) {
        modalSeen = true;
        ImGuiIO& io = ImGui::GetIO();
        float pixelsPerFrame = size.x / (keys.lastFrame - keys.firstFrame),
              pixelsPerValue = size.y / (keys.highValue - keys.lowValue);

        if (ImGui::IsKeyPressed(ImGuiKey_X, false)) {
            modal.axis = modal.axis == 0 ? -1 : 0;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Y, false)) {
            modal.axis = modal.axis == 1 ? -1 : 1;
        }

        float frames = (io.MousePos.x - modal.start.x) / pixelsPerFrame,
              values = vertical ? -(io.MousePos.y - modal.start.y) / pixelsPerValue : 0;
        if (modal.axis == 0) {
            values = 0;
        }
        if (modal.axis == 1) {
            frames = 0;
        }

        if (!io.KeyShift && !vertical) {
            frames = caughtBy(frames, scaled(7) / pixelsPerFrame);
        } else {
            modal.caught = -1e9f;
        }

        float side = modal.start.x;   // for Extend: which side of the playhead the mouse was on
        float playheadX = modal.area->position.x + modal.area->size.x - size.x + (current - keys.firstFrame)
            * pixelsPerFrame;

        // Near the playhead, a small move would scale by a lot.
        float reach = modal.start.x - playheadX;
        if (std::fabs(reach) < 8) {
            reach = std::copysign(8.f, reach);
        }

        float ratio = (io.MousePos.x - playheadX) / reach;

        // Straight up or down changes who says it, not when. A hand is never quite that steady.
        if (modal.gives && std::fabs(io.MousePos.x - modal.start.x) < scaled(12)) {
            frames = 0;
            modal.caught = -1e9f;
        }

        bool snap = !io.KeyShift;

        // A long clip is megabytes of keys: leave them alone when only notes or effects move.
        if (modal.curves) {
            document = modal.base;
        } else {
            document.markers = modal.base.markers;
            document.vfx = modal.base.vfx;
            document.sounds = modal.base.sounds;

            document.camera = modal.base.camera;
        }

        eachKey(
            [&](float& frame, bool& s, Key* key) {
                if (!s) {
                    return;
                }

                if (modal.kind == Modal::KeyMove
                    || (modal.kind == Modal::KeyExtend && (side >= playheadX ? frame >= current : frame <= current))) {
                    frame += snap ? std::round(frames) : frames;
                }

                if (modal.kind == Modal::KeyScale) {
                    frame = current + (frame - current) * ratio;
                    if (snap) {
                        frame = std::round(frame);
                    }
                }

                if (key && modal.kind == Modal::KeyMove) {
                    key->value += values;
                }
            }
        );

        if (modal.gives) {
            for (auto& cue : document.sounds) {
                if (cue.selected) {
                    cue.actor = modal.speaker;
                    cue.lips |= !modal.speaker.empty();   // a sound with a mouth is a voice
                }
            }
        }

        const float by = snap ? std::round(frames) : frames;
        if (modal.kind == Modal::TrimStart || modal.kind == Modal::TrimEnd) {
            const bool start = modal.kind == Modal::TrimStart;
            for (auto& effect : document.vfx) {
                if (effect.selected) {
                    const float x = start ? std::min(by, effect.duration - 1) : std::max(by, 1 - effect.duration);
                    if (start) {
                        effect.frame += x;
                        effect.duration -= x;
                    } else {
                        effect.duration += x;
                    }
                }
            }

            for (auto& cue : document.sounds) {
                if (cue.selected) {
                    // The sound itself stays where it is. Only how much of it is heard changes, so never more than there is.
                    const auto clip = cue.file.empty() ? nullptr : clipOf(cue.file);
                    const float is = cue.seconds(), least = std::min(is, .05f);

                    if (start) {
                        float x = std::min(by / document.fps, is - least);
                        if (!cue.file.empty()) {
                            x = std::max(x, -cue.skip);
                            cue.skip += x;
                        }

                        cue.frame += x * document.fps;
                        cue.length = is - x;
                    } else {
                        cue.length = std::clamp(
                            is + by / document.fps,
                            least,
                            clip ? std::max(least, clip->seconds() - cue.skip) : 7200.f
                        );
                    }
                }
            }
        }

        if (modal.curves) {
            for (auto& track : document.tracks) {
                for (auto& curve : track.curves) {
                    // Curves must stay sorted while dragging. The moved key wins when two land on one frame.
                    bool moved = false;
                    for (auto& key : curve.keys) {
                        moved |= key.selected;
                    }
                    if (!moved) {
                        continue;
                    }

                    std::vector<float> taken;
                    for (auto& key : curve.keys) {
                        if (key.selected) {
                            taken.push_back(key.frame);
                        }
                    }

                    std::erase_if(
                        curve.keys,
                        [&](Key& key) {
                            return !key.selected && std::any_of(
                                taken.begin(),
                                taken.end(),
                                [&](float f) {
                                    return std::fabs(f - key.frame) < 1e-3f;
                                }
                            );
                        }
                    );

                    curve.sortAndMerge();
                }
            }
        }

        ++revision;
        char status[96];

        if (modal.kind == Modal::KeyScale) {
            std::snprintf(status, sizeof status, "Scale %.2f", double(ratio));
        } else {
            std::snprintf(
                status,
                sizeof status,
                vertical ? "Frames %+.0f   Value %+.3f" : "Frames %+.0f",
                double(snap ? std::round(frames) : frames),
                double(values)
            );
        }

        modal.header = status;
        if (modal.gives) {
            modal.header = (modal.speaker.empty() ? "Nobody says it" : modal.speaker + " says it") + "   " + status;
        }

        bool yes = modal.onRelease ? !ImGui::IsMouseDown(0) : ImGui::IsMouseClicked(0)
            || ImGui::IsKeyPressed(
            ImGuiKey_Enter,
            false
            );

        if (ImGui::IsMouseClicked(1) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            cancelModal();
        } else if (yes) {
            document.sortMarkers();
            history.push(
                modal.before,
                modal.kind >= Modal::TrimStart ? "Shorten or lengthen" : modal.gives ? "Speaker"
                : "Move keys"
            );

            modal = {};
            changed();
        }
    }

    // ---------------------------------------------------------------- shared drawing
    bool Editor::navigate(KeysState& keys, ImVec2 size, bool hot, bool held, bool vertical) {
        ImGuiIO& io = ImGui::GetIO();
        float span = keys.lastFrame - keys.firstFrame;

        if (hot && io.MouseWheel != 0 && io.KeyAlt) {
            playing = false;
            setFrame(std::round(current) - std::round(io.MouseWheel));
        } else if (hot && io.MouseWheel != 0) {
            float along = clamp01((io.MousePos.x - ImGui::GetItemRectMin().x) / size.x), factor = std::pow(
                .87f,
                io.MouseWheel
            );

            if (io.KeyShift) {
                keys.scroll = std::max(0.f, keys.scroll - io.MouseWheel * scaled(40));
            } else if (io.KeyCtrl && vertical) {
                float c = (keys.lowValue + keys.highValue) / 2, h = (keys.highValue - keys.lowValue) / 2 * factor;
                keys.lowValue = c - h;
                keys.highValue = c + h;
            } else {
                float n = std::clamp(span * factor, 6.f, 20000.f), at = keys.firstFrame + span * along;
                keys.firstFrame = at - n * along;
                keys.lastFrame = keys.firstFrame + n;
            }
        }

        bool pan = held && (ImGui::IsMouseDragging(2, 0) || (io.KeyAlt && ImGui::IsMouseDragging(0, 0)));
        if (pan) {
            float d = -io.MouseDelta.x / size.x * span;
            keys.firstFrame += d;
            keys.lastFrame += d;

            if (vertical) {
                float v = io.MouseDelta.y / size.y * (keys.highValue - keys.lowValue);
                keys.lowValue += v;
                keys.highValue += v;
            } else {
                keys.scroll = std::max(0.f, keys.scroll - io.MouseDelta.y);
            }
        }

        return pan;
    }

    void Editor::drawTimeAxis(KeysState& keys, ImVec2 origin, ImVec2 size, float rulerHeight) {
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        float pixelsPerFrame = size.x / (keys.lastFrame - keys.firstFrame);
        auto toX = [&](float f) { return origin.x + (f - keys.firstFrame) * pixelsPerFrame; };

        int step = 1;
        for (int n : {1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000}) {
            if (step = n; float(n) * pixelsPerFrame > scaled(46)) {
                break;
            }
        }

        float a = std::clamp(toX(float(document.start)), origin.x, origin.x + size.x),
              last = std::clamp(toX(float(document.end)), origin.x, origin.x + size.x);
        drawList->AddRectFilled(
            {origin.x, origin.y + rulerHeight},
            {a, origin.y + size.y},
            IM_COL32(
                0,
                0,
                0,
                70
            )
        );

        drawList->AddRectFilled(
            {last, origin.y + rulerHeight},
            {origin.x + size.x, origin.y + size.y},
            IM_COL32(
                0,
                0,
                0,
                70
            )
        );

        drawList->AddRectFilled(origin, {origin.x + size.x, origin.y + rulerHeight}, kBack);
        for (int frame = int(std::floor(keys.firstFrame / float(step))) * step; float(frame) <= keys.lastFrame;
             frame += step) {
            float x = std::round(toX(float(frame)));
            drawList->AddLine({x, origin.y + rulerHeight}, {x, origin.y + size.y}, IM_COL32(255, 255, 255, 13));
            char t[16];
            std::snprintf(t, sizeof t, "%d", frame);

            drawList->AddText(
                {x - ImGui::CalcTextSize(t).x / 2, origin.y + (rulerHeight - ImGui::GetFontSize()) / 2},
                (frame < document.start) || (frame > document.end) ? alpha(kDim, .5f) : kDim,
                t
            );
        }
    }

    void ui::drawPlayhead(ImDrawList* drawList, float x, ImVec2 origin, ImVec2 size, float ruler, float frame) {
        if (x < origin.x - scaled(20) || x > origin.x + size.x + scaled(20)) {
            return;
        }

        x = std::round(x);
        drawList->AddLine({x, origin.y + ruler}, {x, origin.y + size.y}, kBlue, scaled(2));
        char text[16];
        std::snprintf(text, sizeof text, "%d", int(std::floor(frame + .001f)));
        ImVec2 textSize = ImGui::CalcTextSize(text);
        float w = std::max(textSize.x + scaled(10), scaled(26));

        drawList->AddRectFilled(
            {x - w / 2, origin.y + scaled(2)},
            {x + w / 2, origin.y + ruler - scaled(1)},
            kBlue,
            scaled(4)
        );

        drawList->AddText(
            {x - textSize.x / 2, origin.y + (ruler - textSize.y) / 2},
            IM_COL32_WHITE,
            text
        );
    }

    void Editor::transport() {
        if (iconButton(
            "autokey",
            Icon::Record,
            "Auto Key: every pose you make is keyed on this frame",
            settings.autoKey
            )) {
            settings.autoKey = !settings.autoKey;
        }

        auto key = [&](const char* operation) {
            return keymap.find(operation)->label + "  (" + Keymap::name(keymap.find(operation)->key) + ")";
        };

        const struct {
            const char* command;
            Icon symbol;
        } b[] = {{"frame_first", Icon::First}, {"key_prev", Icon::PrevKey}, {"play_reverse", Icon::PlayBack},
            {"play", Icon::Play}, {"key_next", Icon::NextKey}, {"frame_last", Icon::Last}};

        ImGui::SameLine(0, scaled(12));
        for (auto& x : b) {
            bool pause = playing && (x.symbol == Icon::Play || x.symbol == Icon::PlayBack)
                && reverse == (x.symbol == Icon::PlayBack);
            if (iconButton(x.command, pause ? Icon::Pause : x.symbol, key(x.command).c_str(), pause)) {
                deferred.push_back([this, op = std::string(x.command)] { run(op); });
            }

            ImGui::SameLine(0, scaled(2));
        }

        ImGui::SameLine(0, scaled(12));
        int f = int(std::floor(current + .001f));
        ImGui::SetNextItemWidth(scaled(58));

        if (ImGui::DragInt("##frame", &f, .3f)) {
            setFrame(float(f));
        }

        tip("Current frame");
        int start = document.start, end = document.end;

        for (auto [label, v] : {std::pair{"Start", &start}, std::pair{"End", &end}}) {
            ImGui::SameLine(0, scaled(10));
            ImGui::TextDisabled("%s", label);
            ImGui::SameLine();

            ImGui::SetNextItemWidth(scaled(48));
            ImGui::PushID(label);
            ImGui::DragInt("##v", v, .3f, -100000, 100000);

            if (ImGui::IsItemActivated()) {
                edit("Frame range");
            }

            ImGui::PopID();
        }

        if (start != document.start || end != document.end) {
            document.start = std::min(start, end);
            document.end = std::max(start, end);
            changed();
        }
    }

    void Editor::keysHeader(Area& area) {
        if (area.type == EditorType::Timeline) {
            transport();
            if (document.cast.size() > 1 && document.activeCast >= 0) {
                ImGui::SameLine(0, scaled(14));
                ImGui::Checkbox(("Only " + document.activeName() + "###onlyactor").c_str(), &area.keys.onlyActor);
                tip("Hides the effects, voices and sounds of everybody else in this timeline. They still play.");
            }

            return;
        }

        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(area.type == EditorType::Graph ? "Graph Editor" : "Dope Sheet");
        ImGui::SameLine(0, scaled(12));

        if (area.type == EditorType::DopeSheet) {
            ImGui::Checkbox("Only selected", &area.keys.onlySelected);
            ImGui::SameLine();
        }

        if (ImGui::Button("Interpolation")) {
            hovered = &area;
            openInterpolation = true;
        }

        ImGui::SameLine();
        if (ImGui::Button("Show all")) {
            area.keys.fit = true;
        }
    }

    // ---------------------------------------------------------------- Graph Editor
    void Editor::drawGraph(Area& area, ImVec2 origin, ImVec2 size) {
        KeysState& keys = area.keys;
        float side = scaled(124), rulerHeight = scaled(24);
        if (size.x < side + scaled(40) || size.y < scaled(60)) {
            return;
        }

        ImVec2 plot{origin.x + side, origin.y + rulerHeight}, plotSize{size.x - side, size.y - rulerHeight};
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        ImGuiIO& io = ImGui::GetIO();
        Track* track = activeShape.empty() ? document.track(active) : document.track(activeShape, true);

        static const ImU32 colors[ChannelCount] = {kAxisRed, kAxisGreen, kAxisBlue, kW, kAxisRed, kAxisGreen, kAxisBlue,
                                                   kAxisRed, kAxisGreen, kAxisBlue};

        static std::string shownFor;
        std::string id = active + "|" + activeShape;

        if (keys.fit || shownFor != id) {
            float low = 1e9f, high = -1e9f;
            if (track) {
                for (int c = 0; c < ChannelCount; ++c) {
                    if (!keys.open.count(kChannelNames[c])) {
                        for (auto& key : track->curves[c].keys) {
                            low = std::min(low, key.value);
                            high = std::max(high, key.value);
                        }
                    }
                }
            }

            if (low > high) {
                low = -1;
                high = 1;
            }

            float pad = std::max(.05f, (high - low) * .15f), span = float(std::max(
                4,
                document.end - document.start
            ));

            keys.lowValue = low - pad;
            keys.highValue = high + pad;
            if (keys.fit) {
                keys.firstFrame = float(document.start) - span * .04f;
                keys.lastFrame = float(document.end) + span * .06f;
            }

            keys.fit = false;
            shownFor = id;
        }

        drawList->AddRectFilled(
            origin,
            origin + size,
            IM_COL32(0x20, 0x21, 0x23, 255),
            scaled(6),
            ImDrawFlags_RoundCornersBottom
        );

        ImGui::SetCursorScreenPos({origin.x + side, origin.y});
        ImGui::InvisibleButton(
            "graph",
            {plotSize.x, size.y},
            ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_MouseButtonRight
        );

        bool hot = ImGui::IsItemHovered(), held = ImGui::IsItemActive(), click = ImGui::IsItemClicked(0);
        bool pan = navigate(keys, plotSize, hot, held, true);

        float pixelsPerFrame = plotSize.x / (keys.lastFrame - keys.firstFrame),
              pixelsPerValue = plotSize.y / (keys.highValue - keys.lowValue);
        auto toPoint = [&](float f, float v) {
            return ImVec2(
                plot.x + (f - keys.firstFrame) * pixelsPerFrame,
                plot.y + plotSize.y - (v - keys.lowValue) * pixelsPerValue
            );
        };

        drawTimeAxis(keys, {plot.x, origin.y}, {plotSize.x, size.y}, rulerHeight);
        drawList->PushClipRect(plot, plot + plotSize, true);

        float valueStep = 1e-3f;
        for (int i = 0; valueStep * pixelsPerValue < scaled(28); ++i) {
            valueStep *= i % 3 == 1 ? 2.5f : 2;
        }

        for (float value = std::floor(keys.lowValue / valueStep) * valueStep; value <= keys.highValue;
             value += valueStep) {
            float y = toPoint(0, value).y;
            drawList->AddLine(
                {plot.x, y},
                {plot.x + plotSize.x, y},
                IM_COL32(
                    255,
                    255,
                    255,
                    std::fabs(value) < valueStep * .1f ? 40 : 11
                )
            );

            char n[16];
            std::snprintf(n, sizeof n, "%g", double(std::round(value / valueStep) * valueStep));
            drawList->AddText({plot.x + scaled(4), y - ImGui::GetTextLineHeight()}, alpha(kDim, .7f), n);
        }

        struct Grab {
            ImVec2 at;
            Key* key;
            int part;
            FCurve* curve;
        };

        static struct {
            bool on = false;
            int channel = 0;
            size_t index = 0;
            int part = 0;
        } drag;

        std::vector<Grab> grabs;
        if (track) {
            for (int channel = 0; channel < ChannelCount; ++channel) {
                FCurve& curve = track->curves[channel];
                if (curve.keys.empty() || keys.open.count(kChannelNames[channel])) {
                    continue;
                }

                std::vector<ImVec2> line;
                for (float x = 0; x <= plotSize.x + 2; x += 2) {
                    float f = keys.firstFrame + x / pixelsPerFrame;
                    line.push_back(toPoint(f, curve.evaluate(f, 0)));
                }

                drawList->AddPolyline(line.data(), int(line.size()), colors[channel], 0, scaled(1.7f));
                for (size_t i = 0; i < curve.keys.size(); ++i) {
                    Key& key = curve.keys[i];
                    ImVec2 middle = toPoint(key.frame, key.value);

                    if (key.selected && key.interpolation == Interpolation::Bezier) {
                        ImVec2 leftHandle = toPoint(key.frame + key.leftX, key.value + key.leftY),
                               rightHandle = toPoint(key.frame + key.rightX, key.value + key.rightY);
                        ImU32 hc = key.handle == Handle::Auto ? IM_COL32(0xf0, 0xaf, 0x90, 200) : kGold;
                        drawList->AddLine(leftHandle, middle, hc, scaled(1.2f));
                        drawList->AddLine(middle, rightHandle, hc, scaled(1.2f));
                        drawList->AddCircleFilled(leftHandle, scaled(3), hc);

                        drawList->AddCircleFilled(rightHandle, scaled(3), hc);
                        grabs.push_back({leftHandle, &key, 1, &curve});
                        grabs.push_back({rightHandle, &key, 2, &curve});
                    }

                    drawList->AddCircleFilled(middle, scaled(4), key.selected ? kOrange : IM_COL32(20, 20, 20, 255));
                    drawList->AddCircle(
                        middle,
                        scaled(4),
                        key.selected ? IM_COL32_WHITE : colors[channel],
                        0,
                        scaled(1.4f)
                    );

                    grabs.push_back({middle, &key, 0, &curve});
                }
            }
        } else {
            const char* message = active.empty()
                && activeShape.empty() ? "Select a bone or shape to see its curves."
                : "Nothing keyed here yet.";
            drawList->AddText({plot.x + scaled(40), plot.y + scaled(20)}, kDim, message);
        }

        drawList->PopClipRect();
        drawList->PushClipRect({plot.x, origin.y}, plot + plotSize, true);
        drawPlayhead(drawList, toPoint(current, 0).x, {plot.x, origin.y}, {plotSize.x, size.y}, rulerHeight, current);
        drawList->PopClipRect();

        static Area* scrubbing = nullptr;
        if (click && !io.KeyAlt && modal.kind == Modal::None) {
            if (io.MousePos.y < plot.y) {
                scrubbing = &area;
            } else {
                Grab* grab = nullptr;
                float best = scaled(9);
                for (auto& grabbed : grabs) {
                    if (float dd =
                            std::hypot(grabbed.at.x - io.MousePos.x, grabbed.at.y - io.MousePos.y); dd < best) {
                        best = dd;
                        grab = &grabbed;
                    }
                }

                keys.grabbed = grab && grab->part == 0;
                if (!grab) {
                    keys.boxing = true;
                    keys.boxStart = io.MousePos;
                } else if (grab->part == 0) {
                    if (io.KeyShift) {
                        grab->key->selected = !grab->key->selected;
                    } else if (!grab->key->selected) {
                        deselectKeys();
                        grab->key->selected = true;
                    }
                } else {
                    int ch = int(grab->curve - &track->curves[0]);
                    size_t ix = size_t(grab->key - grab->curve->keys.data());
                    edit("Edit handle");
                    grab->key->handle = Handle::Free;
                    drag = {true, ch, ix, grab->part};
                }
            }
        }

        if (drag.on && track && drag.index < track->curves[size_t(drag.channel)].keys.size()) {
            Key& key = track->curves[size_t(drag.channel)].keys[drag.index];
            float frame = keys.firstFrame + (io.MousePos.x - plot.x) / pixelsPerFrame - key.frame,
                  value = keys.highValue - (io.MousePos.y - plot.y) / pixelsPerValue - key.value;
            if (drag.part == 1) {
                key.leftX = std::min(frame, -.01f);
                key.leftY = value;
            } else {
                key.rightX = std::max(frame, .01f);
                key.rightY = value;
            }

            // Keep both sides in line for a smooth curve. Alt breaks the pair.
            if (!io.KeyAlt) {
                if (drag.part == 1) {
                    key.rightY = key.leftY / key.leftX * key.rightX;
                } else {
                    key.leftY = key.rightY / key.rightX * key.leftX;
                }
            }

            changed();
        }

        if (!ImGui::IsMouseDown(0)) {
            drag.on = false;
        }

        if (scrubbing == &area) {
            playing = false;
            setFrame(std::round(keys.firstFrame + (io.MousePos.x - plot.x) / pixelsPerFrame));
            if (!ImGui::IsMouseDown(0)) {
                scrubbing = nullptr;
            }
        } else if (held && !pan && keys.grabbed && modal.kind == Modal::None && ImGui::IsMouseDragging(0, scaled(4))) {
            keys.grabbed = false;
            hovered = &area;
            beginKeyModal(Modal::KeyMove, true);
            modal.start = io.MouseClickedPos[0];
        }

        if (keys.boxing) {
            ImVec2 low{std::min(keys.boxStart.x, io.MousePos.x), std::min(keys.boxStart.y, io.MousePos.y)},
            high{std::max(
                keys.boxStart.x,
                io.MousePos.x
                 ), std::max(keys.boxStart.y, io.MousePos.y)};

            drawList->AddRectFilled(low, high, IM_COL32(255, 255, 255, 22));
            drawList->AddRect(low, high, IM_COL32(255, 255, 255, 150));

            if (!ImGui::IsMouseDown(0)) {
                keys.boxing = false;
                if (!io.KeyShift) {
                    deselectKeys();
                }

                for (auto& grab : grabs) {
                    if (!grab.part && grab.at.x >= low.x && grab.at.x <= high.x && grab.at.y >= low.y
                        && grab.at.y <= high.y) {
                        grab.key->selected = true;
                    }
                }
            }
        }

        if (hot && ImGui::IsMouseReleased(1) && ImGui::GetMouseDragDelta(1).x == 0 && modal.kind == Modal::None) {
            ImGui::OpenPopup("keysctx");
        }

        if (ImGui::BeginPopup("keysctx")) {
            keysMenu(area);
            ImGui::EndPopup();
        }

        // Channel list: click to hide or show a curve.
        drawList->AddRectFilled(
            origin,
            {origin.x + side, origin.y + size.y},
            IM_COL32(0x2a, 0x2b, 0x2e, 255),
            scaled(6),
            ImDrawFlags_RoundCornersBottomLeft
        );

        float y = origin.y + scaled(5);
        std::string who = activeShape.empty() ? friendlyBone(active) : activeShape;
        drawList->PushClipRect(origin, {origin.x + side, origin.y + size.y}, true);
        drawList->AddText({origin.x + scaled(9), y}, kGold, who.c_str());
        y += scaled(22);

        if (track) {
            for (int channel = 0; channel < ChannelCount; ++channel) {
                if (track->curves[channel].keys.empty()) {
                    continue;
                }

                bool off = keys.open.count(kChannelNames[channel]) > 0,
                     over = io.MousePos.x > origin.x && io.MousePos.x < origin.x + side && io.MousePos.y >= y
                    && io.MousePos.y < y + scaled(20) && ImGui::IsWindowHovered();
                if (over) {
                    drawList->AddRectFilled(
                        {origin.x, y},
                        {origin.x + side, y + scaled(20)},
                        IM_COL32(255, 255, 255, 16)
                    );
                }

                drawList->AddRectFilled(
                    {origin.x + scaled(9), y + scaled(5)},
                    {origin.x + scaled(19), y + scaled(15)},
                    off ? alpha(colors[channel], .25f) : colors[channel],
                    scaled(2)
                );

                drawList->AddText(
                    {origin.x + scaled(26), y + scaled(3)},
                    off ? alpha(
                        kDim,
                        .6f
                    ) : kText,
                    kChannelNames[channel]
                );

                if (over && ImGui::IsMouseClicked(0)) {
                    if (off) {
                        keys.open.erase(kChannelNames[channel]);
                    } else {
                        keys.open.insert(kChannelNames[channel]);
                    }
                }

                y += scaled(20);
            }
        }

        drawList->PopClipRect();
        if (modal.area == &area && modal.kind >= Modal::KeyMove) {
            drawList->AddText(
                {plot.x + scaled(40), plot.y + plotSize.y - ImGui::GetTextLineHeight() - scaled(6)},
                IM_COL32_WHITE,
                modal.header.c_str()
            );

            updateKeyModal(keys, plotSize, true);
        }
    }
}   // namespace bb
