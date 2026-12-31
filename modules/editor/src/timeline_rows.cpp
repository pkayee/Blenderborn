// What the rows of the Timeline and the Dope Sheet show.
#include "timeline_frame.h"

namespace bb {
    // The start of a row: its name, and an arrow if it has something inside.
    void Editor::drawRowName(
        TimelineFrame& frame,
        const std::string& id,
        const std::string& label,
        const RowLook& look
    ) {
        KeysState& keys = frame.keys;
        const ImGuiIO& io = ImGui::GetIO();
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        keys.rows.emplace_back(id, frame.y + frame.row / 2);
        if (!frame.inSight()) {
            return;
        }

        const bool under = io.MousePos.y >= frame.y && io.MousePos.y < frame.y + frame.row,
                   here = frame.onNames && under;
        if (under && (frame.onNames || frame.hot)) {
            frame.overRow = id;
        }

        drawList->PushClipRect({frame.origin.x, frame.origin.y + frame.rulerHeight}, frame.origin + frame.size, true);
        const ImU32 back = look.on ? alpha(kBlue, .30f) : look.indent == 0 ? IM_COL32(
            0x30,
            0x31,
            0x35,
            255
        )
            : IM_COL32(0x29, 0x2a, 0x2d, 255);

        drawList->AddRectFilled({frame.origin.x, frame.y}, {frame.plot.x, frame.y + frame.row}, back);
        if (look.on) {
            drawList->AddRectFilled(
                {frame.plot.x, frame.y},
                {frame.plot.x + frame.plotSize.x, frame.y + frame.row},
                alpha(kBlue, .18f)
            );
        } else if (look.indent == 0) {
            drawList->AddRectFilled(
                {frame.plot.x, frame.y},
                {frame.plot.x + frame.plotSize.x, frame.y + frame.row},
                IM_COL32(
                    255,
                    255,
                    255,
                    7
                )
            );
        }

        if (here) {
            drawList->AddRectFilled(
                {frame.origin.x, frame.y},
                {frame.plot.x, frame.y + frame.row},
                IM_COL32(
                    255,
                    255,
                    255,
                    12
                )
            );
        }

        drawList->AddLine(
            {frame.origin.x, frame.y + frame.row},
            {frame.plot.x + frame.plotSize.x, frame.y + frame.row},
            IM_COL32(0, 0, 0, 60)
        );

        const float x = frame.origin.x + scaled(float(8 + look.indent * 11)), centerY = frame.y + frame.row / 2;

        if (look.folds) {
            if (look.open) {
                drawList->AddTriangleFilled(
                    {x, centerY - scaled(2)},
                    {x + scaled(8), centerY - scaled(2)},
                    {x + scaled(4), centerY + scaled(3)},
                    kDim
                );
            } else {
                drawList->AddTriangleFilled(
                    {x + scaled(2), centerY - scaled(4)},
                    {x + scaled(7), centerY},
                    {x + scaled(2), centerY + scaled(4)},
                    kDim
                );
            }
        }

        float right = frame.plot.x - scaled(6);

        // How loud, always in sight. Drag it.
        if (look.loud) {
            bool mixed = false;
            const float volume = rowVolume(id, mixed);
            char text[16];
            std::snprintf(text, sizeof text, "%s%.0f%%", mixed ? "~" : "", double(volume * 100));
            const float boxWidth = scaled(46), left = frame.plot.x - scaled(6) - boxWidth, high = scaled(17);
            right = left - scaled(6);
            const bool mine = keys.volumeRow == id;
            frame.overVolume = here && io.MousePos.x >= left && keys.volumeRow.empty();
            const ImVec2 boxLow{left, centerY - high / 2}, up{left + boxWidth, centerY + high / 2};
            drawList->AddRectFilled(boxLow, up, IM_COL32(0x17, 0x18, 0x1a, 255), scaled(3));

            drawList->AddRectFilled(
                boxLow,
                {left + boxWidth * std::min(1.f, volume / 2), up.y},
                alpha(
                    look.muted == 1 ? kDim : kSoundColor,
                    .45f
                ),
                scaled(3)
            );

            if (frame.overVolume || mine) {
                drawList->AddRect(boxLow, up, IM_COL32_WHITE, scaled(3));

                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            }

            drawList->AddText(
                {left + (boxWidth - ImGui::CalcTextSize(text).x) / 2,
                 centerY - ImGui::GetFontSize() / 2},
                kText,
                text
            );
        }

        if (look.count) {
            std::string n = std::to_string(look.count);
            if (look.of > look.count) {
                n += " of " + std::to_string(look.of);
            }

            right -= ImGui::CalcTextSize(n.c_str()).x;
            drawList->AddText({right, centerY - ImGui::GetFontSize() / 2}, alpha(kDim, .8f), n.c_str());
            right -= scaled(6);
        }

        // An eye, as in the Outliner of other programs. Only where the mouse is, or where something is switched off.
        if (look.muted >= 0 && (here || look.muted == 1)) {
            right -= scaled(14);
            frame.overMute = here && io.MousePos.x > right - scaled(2) && io.MousePos.x < right + scaled(15);
            icon(
                drawList,
                Icon::View,
                {right + scaled(6), centerY},
                scaled(5),
                frame.overMute ? IM_COL32_WHITE : look.muted ? alpha(kDim, .45f)
                : kDim
            );

            if (look.muted == 1) {
                drawList->AddLine(
                    {right + scaled(1), centerY + scaled(5)},
                    {right + scaled(11), centerY - scaled(5)},
                    frame.overMute ? IM_COL32_WHITE : kDim,
                    scaled(1.5f)
                );
            }

            right -= scaled(4);
        }

        const float from = x + scaled(13), space = right - from,
                    w = ImGui::CalcTextSize(label.c_str()).x;
        drawList->PushClipRect({from, frame.y}, {std::max(from, right), frame.y + frame.row}, true);
        drawList->AddText(
            {from, centerY - ImGui::GetFontSize() / 2},
            look.muted == 1 ? alpha(kDim, .6f) : look.color,
            label.c_str()
        );

        drawList->PopClipRect();
        drawList->PopClipRect();

        if (here) {
            frame.overName = true;
            frame.overFolds = look.folds;
            frame.overArrow = look.folds && io.MousePos.x < from;

            if (frame.overVolume) {
                frame.tooltip = "How loud these are. Drag left or right, double-click for 100%.";
            } else if (frame.overMute) {
                frame.tooltip = look.muted ==
                    1 ? "Switch these on again"
                    : "Switch all of these off. They stay on the timeline.";
            } else if (w > space) {
                frame.tooltip = label;
            }
        }
    }

    // Keys on one row, drawn as large as they fit.
    void Editor::drawMarks(TimelineFrame& frame, const std::vector<RowMark>& list, ImU32 color, size_t rowIndex) {
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        const float centerY = frame.y + frame.row / 2, full = scaled(5.2f);
        drawList->PushClipRect(
            {frame.plot.x, frame.origin.y + frame.rulerHeight},
            {frame.plot.x + frame.plotSize.x, frame.origin.y + frame.size.y},
            true
        );

        std::vector<size_t> top;   // selected ones go last, so nothing covers them
        for (size_t i = 0; i < list.size(); ++i) {
            const float before = i ? list[i].x - list[i - 1].x : 1e9f,
                        after = i + 1 < list.size() ? list[i + 1].x - list[i].x : 1e9f, gap = std::min(
                before,
                after
                        );

            const bool inRun = list[i].on && i && i + 1 < list.size() && list[i - 1].on
                && list[i + 1].on;
            const ImU32 markColor = list[i].on ? kOrange : color;

            if (gap >= scaled(10) || (list[i].on && !inRun)) {
                if (list[i].on) {
                    top.push_back(i);
                } else {
                    diamond(drawList, {list[i].x, centerY}, full, markColor, kOutline);
                }
            } else if (gap >= scaled(6)) {
                diamond(
                    drawList,
                    {list[i].x, centerY},
                    scaled(3.4f),
                    markColor,
                    kOutline
                );
            } else {
                if (after < scaled(3)) {
                    drawList->AddRectFilled(
                        {list[i].x, centerY - scaled(4)},
                        {list[i + 1].x, centerY + scaled(4)},
                        alpha(
                            list[i].on && list[i + 1].on ? kOrange : color,
                            .42f
                        )
                    );
                }

                if (gap >= scaled(2)) {
                    drawList->AddRectFilled(
                        {std::floor(list[i].x), centerY - scaled(5)},
                        {std::floor(list[i].x) + 1, centerY + scaled(5)},
                        alpha(markColor, gap >= scaled(3) ? .9f : .6f)
                    );
                }
            }

            frame.hits.push_back(
                {{list[i].x - scaled(6), frame.y}, {list[i].x + scaled(6), frame.y + frame.row}, {list[i].x, centerY},
                    list[i].on,
                    list[i].one, rowIndex, list[i].slot, 0, gap}
            );
        }

        for (size_t i : top) {
            diamond(drawList, {list[i].x, centerY}, full, kOrange, kOutline);
        }

        drawList->PopClipRect();
    }

    void Editor::drawKeysRow(TimelineFrame& frame, std::vector<FCurve*> curves) {
        KeysState& keys = frame.keys;
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        if (frame.inSight()) {
            float first = 1e9f, last = -1e9f;
            frame.slots.assign(size_t((keys.lastFrame - keys.firstFrame) * 100) + 2000, 0);

            for (auto* curve : curves) {
                if (curve->keys.empty()) {
                    continue;
                }

                first = std::min(first, curve->keys.front().frame);
                last = std::max(
                    last,
                    curve->keys.back().frame
                );

                auto it = std::lower_bound(
                    curve->keys.begin(),
                    curve->keys.end(),
                    float(frame.slot0) / 100,
                    [](const Key& key, float f) { return key.frame < f; });

                for (; it != curve->keys.end(); ++it) {
                    const int at = slotOf(*it) - frame.slot0;
                    if (at < 0) {
                        continue;
                    }
                    if (size_t(at) >= frame.slots.size()) {
                        break;
                    }

                    frame.slots[size_t(at)] |= it->selected ? 3 : 1;
                }
            }

            const float cy = frame.y + frame.row / 2;
            if (last > first) {
                drawList->AddLine(
                    {std::max(frame.toX(first), frame.plot.x), cy},
                    {std::min(frame.toX(last), frame.plot.x + frame.plotSize.x), cy},
                    IM_COL32(0xb0, 0xb4, 0xba, 46),
                    scaled(1)
                );
            }

            std::vector<RowMark> list;
            for (size_t i = 0; i < frame.slots.size(); ++i) {
                if (!frame.slots[i]) {
                    continue;
                }
                const RowMark mark{frame.toX(float(frame.slot0 + int(i)) / 100), (frame.slots[i] & 2) != 0, nullptr,
                                   frame.slot0 + int(i)};
                if (mark.x < frame.plot.x - scaled(12) || mark.x > frame.plot.x + frame.plotSize.x + scaled(12)) {
                    continue;
                }

                if (!list.empty() && mark.x - list.back().x < .8f) {
                    if (mark.on && !list.back().on) {
                        list.back() = mark;
                    }
                    continue;
                }   // no pixel of its own

                list.push_back(mark);
            }

            drawMarks(frame, list, kKeyColor, frame.rows.size());
        }

        frame.rows.push_back(std::move(curves));
        frame.y += frame.row;
    }

    // The keys, from the whole body down to single channels.
    void Editor::drawAllKeys(TimelineFrame& frame) {
        KeysState& keys = frame.keys;
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        auto shown = [&](const Track& track) {
            return track.target.starts_with("face:") ? selected.empty()
                   && activeShape.empty() : track.isShape ? Document::belongs(
                track,
                activeShape
                   )
                   : selected.count(track.target) > 0;
        };

        const bool someSelected = !selected.empty() || !activeShape.empty(),
                   filter = frame.dope && keys.onlySelected && someSelected;
        auto gather = [&](std::vector<FCurve*>& m, Track& track) {
            for (auto& c : track.curves) {
                if (!c.keys.empty()) {
                    m.push_back(&c);
                }
            }
        };

        size_t listed = 0;

        std::vector<FCurve*> all;
        for (auto& track : document.tracks) {
            if (filter && !shown(track)) {
                continue;
            }

            frame.parts[size_t(partOf(track))].push_back(&track);
            ++listed;
            if (frame.dope || !someSelected || shown(track)) {
                gather(all, track);
            }
        }

        std::string what = document.activeCast >= 0 ? document.activeName() : "Keys";
        if (someSelected) {
            what = !activeShape.empty() ? activeShape : friendlyBone(active.empty() ? *selected.begin() : active)
                + (selected.size() > 1 ? " +" + std::to_string(selected.size() - 1) : "");
        }

        const bool wholeOpen = keys.isOpen("keys", frame.dope);
        drawRowName(
            frame,
            "keys",
            frame.dope ? "Summary" : what == "Keys" ? what : "Keys: " + what,
            {0, kGold, listed > 0, wholeOpen && listed > 0}
        );

        if (frame.overName && frame.overRow == "keys" && !frame.dope && someSelected) {
            frame.tooltip = "The keys of what is selected. Click empty space in a viewport to see everything.";
        }

        drawKeysRow(frame, std::move(all));
        if (wholeOpen) {
            for (size_t part = 0; part < size_t(BodyPart::Count); ++part) {
                if (frame.parts[part].empty()) {
                    continue;
                }

                const std::string id = "part:" + std::to_string(part);
                const bool heads = !filter || listed > 8, open = !heads || keys.isOpen(id, frame.dope && listed <= 14);

                if (heads) {
                    std::vector<FCurve*> curves;
                    bool on = false;
                    for (auto* track : frame.parts[part]) {
                        if (frame.inSight()) {
                            gather(curves, *track);
                        }
                        on |= someSelected && shown(*track);
                    }

                    drawRowName(
                        frame,
                        id,
                        partName(BodyPart(part)),
                        {1, kText, true, open, on, frame.parts[part].size()}
                    );

                    drawKeysRow(frame, std::move(curves));
                }

                if (open) {
                    for (auto* track : frame.parts[part]) {
                        const std::string tid = (track->isShape ? "s:" : "b:") + track->target;
                        const bool channels = keys.isOpen(tid, false);
                        drawRowName(
                            frame,
                            tid,
                            friendlyTarget(track->target),
                            {heads ? 2 : 1, kText, true, channels, someSelected && shown(*track)}
                        );

                        std::vector<FCurve*> m;
                        if (frame.inSight()) {
                            gather(m, *track);
                        }

                        drawKeysRow(frame, std::move(m));
                        if (channels) {
                            for (int channel = 0; channel < ChannelCount; ++channel) {
                                if (!track->curves[size_t(channel)].keys.empty()) {
                                    drawRowName(
                                        frame,
                                        tid + "#" + std::to_string(channel),
                                        channelName(
                                            *track,
                                            channel
                                        ),
                                        {heads ? 3 : 2, kDim}
                                    );

                                    drawKeysRow(frame, {&track->curves[size_t(channel)]});
                                }
                            }
                        }
                    }
                }
            }
        }

        if (document.tracks.empty()) {
            drawList->AddText(
                {frame.plot.x + scaled(10), frame.y - (frame.row + ImGui::GetFontSize()) / 2},   // in the row for keys
                alpha(kDim, .7f),
                "No keyframes yet. Pose something in the viewport, or press I to key it."
            );
        }
    }

    void Editor::drawCameraRow(TimelineFrame& frame) {
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        drawRowName(frame, "camera", "Camera", {0, kText, false, false, false, document.camera.size()});
        if (frame.inSight()) {
            std::vector<RowMark> list;
            drawList->PushClipRect(
                {frame.plot.x, frame.origin.y + frame.rulerHeight},
                {frame.plot.x + frame.plotSize.x, frame.origin.y + frame.size.y},
                true
            );

            for (auto& cameraKey : document.camera) {
                const float x = frame.toX(cameraKey.frame);
                if (cameraKey.cut) {
                    drawList->AddRectFilled(
                        {x - scaled(1), frame.y + scaled(1)},
                        {x + scaled(1), frame.y + frame.row - scaled(1)},
                        kCyan
                    );   // a new shot
                }

                list.push_back({x, cameraKey.selected, &cameraKey.selected, 0});
            }

            drawList->PopClipRect();
            std::stable_sort(list.begin(), list.end(), [](auto& u, auto& v) { return u.x < v.x; });
            drawMarks(frame, list, kCyan, 0);
        }

        frame.y += frame.row;
    }

    void Editor::drawMarkerRows(TimelineFrame& frame) {
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        for (auto kind : {MarkerKind::Weather, MarkerKind::Event, MarkerKind::Note}) {
            const bool event = kind == MarkerKind::Event, sky = kind == MarkerKind::Weather;
            size_t count = 0;
            for (auto& marker : document.markers) {
                count += marker.kind == kind;
            }
            if (!count) {
                continue;
            }

            drawRowName(
                frame,
                event ? "event" : sky ? "weather" : "note",
                event ? "Events" : sky ? "Weather" : "Notes",
                {0, kText, false, false, false, count}
            );

            if (frame.inSight()) {
                drawList->PushClipRect(
                    {frame.plot.x, frame.origin.y + frame.rulerHeight},
                    {frame.plot.x + frame.plotSize.x, frame.origin.y + frame.size.y},
                    true
                );

                for (auto& marker : document.markers) {
                    if (marker.kind != kind) {
                        continue;
                    }

                    float next = 1e9f;
                    for (auto& candidate : document.markers) {
                        if (candidate.kind == kind && candidate.frame > marker.frame) {
                            next = std::min(next, frame.toX(candidate.frame));
                        }
                    }

                    const float x = frame.toX(marker.frame), centerY = frame.y + frame.row / 2,
                                room = next - x - scaled(3),
                                text = ImGui::CalcTextSize(marker.text.c_str()).x + scaled(22);
                    const float w = room >= scaled(44) ? std::min(text, room) : std::max(
                        scaled(7),
                        std::min(scaled(18), room)
                    );   // a stub that cannot be read shows its icon, or only its color

                    if (x + w < frame.plot.x || x > frame.plot.x + frame.plotSize.x) {
                        continue;
                    }

                    const ImU32 color = event ? kGold : sky ? kSkyColor : kNoteColor,
                                ink = marker.selected ? IM_COL32(25, 18, 8, 255) : kText;
                    drawList->AddRectFilled(
                        {x, frame.y + scaled(3)},
                        {x + w, frame.y + frame.row - scaled(3)},
                        marker.selected ? alpha(kOrange, .9f) : alpha(color, .30f),
                        scaled(3)
                    );

                    drawList->AddLine(
                        {x, frame.y + scaled(2)},
                        {x, frame.y + frame.row - scaled(2)},
                        marker.selected ? kOrange : color,
                        scaled(2)
                    );

                    if (w >= scaled(18)) {
                        icon(
                            drawList,
                            event ? Icon::Event : sky ? Icon::Sun : Icon::Note,
                            {x + scaled(10), centerY},
                            scaled(4.5f),
                            marker.selected ? ink : color
                        );
                    }

                    if (w >= scaled(44)) {
                        drawList->PushClipRect({x, frame.y}, {x + w - scaled(2), frame.y + frame.row}, true);

                        drawList->AddText(
                            {x + scaled(18), centerY - ImGui::GetFontSize() / 2},
                            ink,
                            marker.text.c_str()
                        );

                        drawList->PopClipRect();
                    }

                    frame.hits.push_back(
                        {{x, frame.y}, {x + w, frame.y + frame.row}, {x + scaled(4), centerY}, marker.selected,
                            &marker.selected, 0, 0, w}
                    );
                }

                drawList->PopClipRect();
            }

            frame.y += frame.row;
        }
    }

    // People stay in the order of the cast. While a line is dragged, everybody has a row to drop it on. Rows that
    // were not there go last, so that nothing moves away from under the mouse.
    void Editor::sortSpeakers(std::vector<RowFamily>& kinds, std::set<std::string>& silent, bool everybody) {
        std::set<std::string> had;
        auto add = [&](const std::string& who) {
            const bool there =
                std::any_of(kinds.begin(), kinds.end(), [&](auto& family) { return family.name == who; });
            if (!there) {
                kinds.push_back({who, {}});
            }
        };

        if (everybody) {
            for (auto& cue : modal.base.sounds) {
                if (isVoice(cue)) {
                    had.insert(cue.actor.empty() ? kNobody : cue.actor);
                }
            }

            for (auto& who : had) {
                add(who);
            }
            for (auto& member : document.cast) {
                add(member.name);
            }

            add(kNobody);
            for (auto& family : kinds) {
                if (!had.count(family.name)) {
                    silent.insert(family.name);
                }
            }
        }

        auto place = [&](const RowFamily& family) {
            size_t at = 0;
            while (at < document.cast.size() && document.cast[at].name != family.name) {
                ++at;
            }
            return at + (family.name == kNobody) + (silent.count(family.name) ? 100000 : 0);
        };

        std::stable_sort(
            kinds.begin(),
            kinds.end(),
            [&](auto& a, auto& b) {
                return place(a) < place(b);
            }
        );
    }

    // Sorts what lasts by kind. Returns whether some of it happens at the same time.
    static bool groupStrips(RowSection& section, const std::function<std::string(const RowStrip&)>& kindOf) {
        std::stable_sort(
            section.strips.begin(),
            section.strips.end(),
            [](auto& u, auto& v) {
                return u.from < v.from;
            }
        );

        bool overlap = false;
        float until = -1e9f;

        size_t longest = 0;
        for (size_t i = 0; i < section.strips.size(); ++i) {
            if (section.strips[i].from < until - .5f) {
                overlap = true;
                section.strips[i].alone = section.strips[longest].alone = false;
            }

            if (section.strips[i].to > until) {
                until = section.strips[i].to;
                longest = i;
            }
        }

        std::map<std::string, size_t> byName;
        for (size_t i = 0; i < section.strips.size(); ++i) {
            const auto [it, fresh] = byName.emplace(kindOf(section.strips[i]), section.kinds.size());
            if (fresh) {
                section.kinds.push_back({it->first, {}});
            }
            section.kinds[it->second].strips.push_back(i);
        }

        return overlap;
    }

    void Editor::drawStrips(
        TimelineFrame& frame,
        const RowSection& section,
        const std::vector<size_t>& list,
        int lines,
        bool inside
    ) {
        const ImGuiIO& io = ImGui::GetIO();
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        if (!frame.inSight()) {
            return;
        }

        drawList->PushClipRect(
            {frame.plot.x, frame.origin.y + frame.rulerHeight},
            {frame.plot.x + frame.plotSize.x, frame.origin.y + frame.size.y},
            true
        );

        std::vector<size_t> order = list;
        std::stable_sort(
            order.begin(),
            order.end(),
            [&](size_t u, size_t v) {
                const RowStrip& one = section.strips[u];
                const RowStrip& other = section.strips[v];
                return other.to - other.from < one.to - one.from;
            }
        );   // short ones on top

        const float high = (frame.row - scaled(4)) / float(lines);
        for (size_t i : order) {
            const RowStrip& strip = section.strips[i];
            const float leftX = frame.toX(strip.from),
                        rightX = std::max(
                frame.toX(strip.to),
                leftX + scaled(4)
                ),
                        top = frame.y + scaled(2) + float((lines > 1) ? strip.line : 0) * high;

            if (rightX < frame.plot.x || leftX > frame.plot.x + frame.plotSize.x) {
                continue;
            }
            const ImVec2 low{leftX, top},
            corner{rightX, top + high - (lines > 1 ? 1.f : 0.f)};

            const bool room = lines == 1 && (inside || (strip.alone && !section.open));   // over an open section there is only a shadow of it
            const ImU32 color = *strip.on ? kOrange : strip.muted ? IM_COL32(
                0x70,
                0x74,
                0x7a,
                255
            )
                : strip.color;

            // Closed, with lines that overlap: each can be read up to where the next one starts.
            const bool closed = strip.cue && !section.open && !strip.alone;
            const float readable =
                closed && i + 1 < section.strips.size() ? std::min(
                    rightX,
                    frame.toX(section.strips[i + 1].from)
                ) : rightX;

            if (strip.cue && room && !strip.muted) {
                drawSoundStrip(
                    drawList,
                    *strip.cue,
                    low,
                    corner,
                    frame.pixelsPerFrame,
                    frame.plot.x,
                    frame.plot.x + frame.plotSize.x
                );
            } else {
                float strength = room ? .45f : .38f;
                if (*strip.on) {
                    strength = .85f;
                } else if (strip.muted) {
                    strength = .2f;
                } else if (section.open && !inside) {
                    strength = .22f;
                }

                drawList->AddRectFilled(
                    low,
                    corner,
                    alpha(color, strength),
                    scaled(2)
                );

                if (*strip.on || !section.open || inside) {
                    drawList->AddRect(
                        low,
                        corner,
                        alpha(
                            color,
                            *strip.on ? 1.f : .8f
                        ),
                        scaled(2)
                    );
                }
            }

            // Its row already says what it is. Words are only repeated where they differ, or there is no such row.
            const float left = std::max(leftX, frame.plot.x) + scaled(5),
                        space = readable - left - scaled(3);
            if (room && !section.open && !strip.cue
                && ImGui::CalcTextSize(strip.text.c_str()).x <= space) {
                drawList->AddText(
                    {left, top + (high - ImGui::GetFontSize()) / 2},
                    IM_COL32_WHITE,
                    strip.text.c_str()
                );
            }

            // What is said, and in a row for everything what it is. Above the line for the volume, and only if some of it can be read.
            if ((room || closed) && strip.cue && (section.words || !section.open) && space > scaled(44)) {
                const bool tellsWho = section.people && !section.open && section.kinds.size() > 1 && !strip.who.empty();
                const std::string text = tellsWho ? strip.who + ": " + strip.text : strip.text;
                drawList->PushClipRect(
                    low,
                    {readable - scaled(2), corner.y},
                    true
                );

                drawList->AddText(
                    {left, low.y},
                    strip.muted ? kDim : IM_COL32_WHITE,
                    text.c_str()
                );

                drawList->PopClipRect();
            }

            // The line is its volume: the middle is 100%, the top 200%. On a selected sound it can be dragged.
            if (strip.cue && lines == 1 && room && rightX - leftX > scaled(6)) {
                const float at = corner.y - std::clamp(
                    strip.cue->volume / 2,
                    0.f,
                    1.f
                    ) * (corner.y - low.y - scaled(2))
                    - scaled(1);

                const float visibleLeft = std::max(leftX, frame.plot.x),
                            visibleRight = std::min(
                    rightX,
                    frame.plot.x + frame.plotSize.x
                            );

                drawList->AddLine(
                    {visibleLeft, at},
                    {visibleRight, at},
                    *strip.on ? IM_COL32_WHITE : IM_COL32(255, 255, 255, 120),
                    scaled(*strip.on ? 1.8f : 1.f)
                );

                if (*strip.on && frame.hot && io.MousePos.x > visibleLeft + scaled(7)
                    && io.MousePos.x < visibleRight - scaled(7)
                    && std::fabs(io.MousePos.y - at) < scaled(4)) {
                    frame.overLine = true;
                }
            }

            if (!section.open || inside) {
                frame.hits.push_back(
                    {{leftX, top}, {rightX, top + high},
                        {(leftX + rightX) / 2, top + high / 2}, *strip.on,
                        strip.on, 0, 0,
                        rightX - leftX, 1e9f, true}
                );
            }
        }

        drawList->PopClipRect();
    }

    void Editor::drawNoSounds(TimelineFrame& frame) {
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        // Always there, so that everyone knows where sounds go.
        drawRowName(frame, "sound", "Sounds", {});
        if (frame.inSight()) {
            drawList->AddText(
                {frame.plot.x + scaled(10), frame.y + (frame.row - ImGui::GetFontSize()) / 2},
                alpha(kDim, .7f),
                "None yet. Add > Add a sound or voice file, or the Library's Sounds tab."
            );
        }

        frame.y += frame.row;
    }

    void Editor::drawSection(
        TimelineFrame& frame,
        RowSection section,
        const char* title,
        size_t total,
        const std::function<std::string(const RowStrip&)>& kindOf
    ) {
        KeysState& keys = frame.keys;

        if (section.strips.empty() && !total) {
            if (section.id != "sound") {
                return;
            }

            return drawNoSounds(frame);
        }

        const bool overlap = groupStrips(section, kindOf);

        // What happens rarely matters most, and forty puffs of breath least.
        std::stable_sort(
            section.kinds.begin(),
            section.kinds.end(),
            [](auto& u, auto& v) {
                return u.strips.size() < v.strips.size();
            }
        );

        std::set<std::string> silent;
        if (section.people) {
            sortSpeakers(section.kinds, silent, frame.casting);
        }

        const bool forced = section.people && frame.casting;
        const bool sound = section.id != "fx", folds = section.kinds.size() > 1 || overlap,
                   eager = folds && overlap && section.kinds.size() <= (sound ? 12 : 7);
        const bool usual = folds && keys.isOpen(section.id, eager && frame.roomy);
        section.open = usual || forced;
        frame.wanted += frame.thin + (eager ? float(section.kinds.size()) * (sound ? frame.tall : frame.thin) : 0.f);
        frame.row = sound && !usual ? frame.tall : frame.thin;

        std::vector<size_t> every(section.strips.size());
        for (size_t i = 0; i < every.size(); ++i) {
            every[i] = i;
        }

        auto off = [&](const std::vector<size_t>& list) {
            return int(!list.empty() && std::all_of(
                list.begin(),
                list.end(),
                [&](size_t i) {
                    return section.strips[i].muted;
                }
            ));
        };

        drawRowName(
            frame,
            section.id,
            title,
            {0, kText, folds, section.open, false, section.strips.size(), total, off(every),
             sound && !section.strips.empty()}
        );

        drawStrips(frame, section, every, 1, false);
        frame.y += frame.row;

        if (section.open) {
            for (auto& family : section.kinds) {
                frame.row = sound && !silent.count(family.name) ? frame.tall : frame.thin;
                float ends[3] = {-1e9f, -1e9f, -1e9f};

                for (size_t i : family.strips) {
                    int line = 0;
                    while (line < 2 && ends[line] > section.strips[i].from + .5f) {
                        ++line;
                    }

                    section.strips[i].line = line;
                    ends[line] = std::max(ends[line], section.strips[i].to);

                    family.lines = std::max(
                        family.lines,
                        line + 1
                    );
                }

                drawRowName(
                    frame,
                    section.id + ":" + family.name,
                    family.name,
                    {1, section.people ? speakerColor(family.name) : kText, false, false,
                     forced && modal.gives
                     && family.name == (modal.speaker.empty() ? kNobody : modal.speaker),
                     family.strips.size(), 0, family.strips.empty() ? -1 : off(family.strips),
                     sound && !family.strips.empty()}
                );

                drawStrips(
                    frame,
                    section,
                    family.strips,
                    family.lines,
                    true
                );

                frame.y += frame.row;
            }
        }

        frame.row = frame.thin;
    }

    // Things that last. One row for each kind, as soon as they would cover each other in a single one. Everything opens
    // by itself if it fits. If not, all sections are at least there to be seen, one line each.
    void Editor::drawLastingRows(TimelineFrame& frame) {
        frame.roomy = frame.keys.wanted <= frame.size.y - frame.rulerHeight;
        frame.wanted = frame.y + frame.keys.scroll - frame.origin.y - frame.rulerHeight;

        KeysState& keys = frame.keys;

        const std::string me = !frame.casting && keys.onlyActor
            && document.cast.size() > 1 ? document.activeName() : "";
        std::vector<RowStrip> effects, voices, sounds;
        size_t saidInAll = 0;

        for (auto& effect : document.vfx) {
            static const ImU32 colors[] = {kEffectColor, IM_COL32(0x6f, 0xb8, 0xe8, 255), IM_COL32(
                0x9d,
                0x86,
                0xe8,
                255
                                           ), IM_COL32(0xe0, 0xb8, 0x58, 255), IM_COL32(0x58, 0x92, 0xe0, 255),
                                           IM_COL32(0xa8, 0xc4, 0xd8, 255), IM_COL32(0x88, 0xa8, 0xe0, 255)};

            if (me.empty() || effect.actor == me) {
                effects.push_back(
                    {effect.frame, effect.frame + effect.duration, &effect.selected, effect.label(), effect.actor,
                     colors[int(effect.kind)],
                     effect.muted}
                );
            }
        }

        for (auto& cue : document.sounds) {
            const bool voice = isVoice(cue);
            saidInAll += voice;
            if (me.empty() || cue.actor == me) {
                (voice ? voices : sounds).push_back(
                    {cue.frame, cue.frame + cue.seconds() * document.fps, &cue.selected,
                     voice && !cue.text.empty() ? cue.text : familyName(cue.file),
                     cue.actor, voice ? speakerColor(cue.actor) : kSoundColor, cue.muted, &cue}
                );
            }
        }

        // Sounds before effects: there is always just one line of them until they are opened.
        drawSection(
            frame,
            {"voice", std::move(voices), true},
            "Voices",
            saidInAll,
            [](const RowStrip& strip) {
                return strip.who.empty() ? std::string(kNobody) : strip.who;
            }
        );

        drawSection(
            frame,
            {"sound", std::move(sounds), false},
            "Sounds",
            document.sounds.size() - saidInAll,
            [](const RowStrip& strip) {
                return strip.text;
            }
        );

        drawSection(
            frame,
            {"fx", std::move(effects), false},
            "Effects",
            document.vfx.size(),
            [](const RowStrip& strip) { return familyName(strip.text); }
        );

        frame.keys.wanted = frame.wanted;
    }
}   // namespace bb
