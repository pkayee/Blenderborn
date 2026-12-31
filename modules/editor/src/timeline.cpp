// The Timeline and the Dope Sheet: what is on the time axis, in rows.
//
// A replay has thousands of keys and hundreds of effects, a film made by hand a few dozen. What keeps both readable:
//   - Rows fold. A closed row sums up what is inside it, an open one shows the parts: body, body part, bone, channel.
//   - Keys are drawn as large as there is room for: diamonds, then small ones, then lines, then a band. Whatever the
//     size, the one a click would take lights up.
//   - Effects and sounds of one kind share one row, and their name stands once at its start.
//   - Rows without anything in them are not there.
#include "timeline_frame.h"

#include "each_key.h"

namespace bb {
    using namespace ui;

    namespace {
        Area* scrubbedArea = nullptr;   // whose ruler is being dragged

        // Whether a row is listed under another one.
        bool inside(const std::string& outer, const std::string& next) {
            if (outer == "keys") {
                return next.starts_with("part:") || next[1] == ':';
            }
            if (outer.starts_with("part:")) {
                return next.size() > 1 && next[1] == ':';
            }

            return next.starts_with(outer + (outer[1] == ':' ? "#" : ":"));
        }
    }   // namespace

    bool KeysState::isOpen(const std::string& row, bool usually) const {
        const auto i = folds.find(row);
        return i == folds.end() ? usually : i->second;
    }

    void Editor::eachSound(const std::string& row, const std::function<void(SoundCue&)>& action) {
        const size_t colon = row.find(':');
        const std::string kind = row.substr(0, colon), name = colon == row.npos ? "" : row.substr(colon + 1);
        for (auto& cue : document.sounds) {
            if (row == "*" ? cue.selected : isVoice(cue) == (kind == "voice")
                && (name.empty()
                    || (kind == "voice" ? (cue.actor.empty() ? kNobody : cue.actor) : familyName(cue.file)) == name)) {
                action(cue);
            }
        }
    }

    float Editor::rowVolume(const std::string& row, bool& mixed) {
        float sum = 0, low = 1e9f, high = -1e9f;
        int count = 0;
        eachSound(
            row,
            [&](SoundCue& cue) {
                sum += cue.volume;
                low = std::min(low, cue.volume);
                high = std::max(high, cue.volume);
                ++count;
            }
        );

        mixed = high - low > .005f;
        return count ? sum / float(count) : 1;
    }

    void Editor::scaleVolume(const std::string& row, float by) {
        // The loud ones stay louder than the quiet ones. From silence there is nothing to scale, so all start alike.
        eachSound(
            row,
            [&](SoundCue& cue) {
                cue.volume = std::clamp(
                    cue.volume > .001f ? cue.volume * by : by > 1 ? .05f
                    : 0.f,
                    0.f,
                    3.f
                );
            }
        );

        changed();
    }

    // All effects or sounds that a row stands for: "fx" for all effects, "fx:dirt" for one kind.
    void Editor::eachInRow(const std::string& row, const std::function<void(bool&, bool&)>& action) {
        bool none = false;
        const size_t colon = row.find(':');

        const std::string kind = row.substr(0, colon), name = colon == row.npos ? "" : row.substr(colon + 1);
        if (kind == "fx") {
            for (auto& effect : document.vfx) {
                if (name.empty() || familyName(effect.label()) == name) {
                    action(effect.selected, effect.muted);
                }
            }
        }

        if (kind == "voice" || kind == "sound") {
            eachSound(row, [&](SoundCue& cue) { action(cue.selected, cue.muted); });
        }

        if (kind == "camera") {
            for (auto& cameraKey : document.camera) {
                action(cameraKey.selected, none);
            }
        }

        if (kind == "event" || kind == "note" || kind == "weather") {
            const auto type = kind == "event" ? MarkerKind::Event : kind == "note" ? MarkerKind::Note
                : MarkerKind::Weather;
            for (auto& marker : document.markers) {
                if (marker.kind == type) {
                    action(marker.selected, none);
                }
            }
        }
    }

    void Editor::selectInRow(const std::string& row, bool extend) {
        if (!extend) {
            deselectKeys();
        }
        eachInRow(row, [](bool& on, bool&) { on = true; });
    }

    void Editor::muteRow(const std::string& row) {
        bool all = true;
        eachInRow(row, [&](bool&, bool& muted) { all &= muted; });
        edit(all ? "Unmute" : "Mute");
        eachInRow(row, [&](bool&, bool& muted) { muted = !all; });
    }

    // Cuts the selected effects and sounds in two where the playhead is. Without a selection, all that are there.
    void Editor::splitStrips() {
        const float at = std::round(current);
        auto here = [&](float from, float to) { return at > from + .5f && at < to - .5f; };

        bool some = false, any = false;
        for (auto& effect : document.vfx) {
            some |= effect.selected;
        }
        for (auto& cue : document.sounds) {
            some |= cue.selected;
        }
        for (auto& effect : document.vfx) {
            any |= (!some || effect.selected) && here(effect.frame, effect.frame + effect.duration);
        }
        for (auto& cue : document.sounds) {
            any |= (!some || cue.selected) && here(cue.frame, cue.frame + cue.seconds() * document.fps);
        }
        if (!any) {
            return notify("Put the playhead inside an effect or a sound first.");
        }

        edit("Split");
        for (size_t i = 0, n = document.vfx.size(); i < n; ++i) {
            VfxEvent& effect = document.vfx[i];
            if ((some && !effect.selected) || !here(effect.frame, effect.frame + effect.duration)) {
                continue;
            }

            VfxEvent rest = effect;
            rest.frame = at;
            rest.duration = effect.frame + effect.duration - at;
            rest.selected = true;
            effect.duration = at - effect.frame;

            effect.selected = false;
            document.vfx.push_back(rest);
        }

        for (size_t i = 0, n = document.sounds.size(); i < n; ++i) {
            SoundCue& cue = document.sounds[i];
            if ((some && !cue.selected) || !here(cue.frame, cue.frame + cue.seconds() * document.fps)) {
                continue;
            }

            SoundCue rest = cue;
            const float first = (at - cue.frame) / document.fps;
            rest.frame = at;
            rest.length = cue.seconds() - first;
            rest.skip = cue.file.empty() ? 0 : cue.skip + first;

            rest.fadeIn = 0;
            rest.selected = true;
            cue.length = first;
            cue.fadeOut = 0;
            cue.selected = false;
            document.sounds.push_back(rest);
        }

        document.sortMarkers();
    }

    float Editor::caughtBy(float moved, float reach) {
        modal.caught = -1e9f;
        if (modal.anchors.empty() || std::fabs(moved) < .01f) {
            return moved;
        }

        float best = reach, by = moved;
        auto look = [&](float at) {
            for (float a : modal.anchors) {
                if (const float off = std::fabs(a + moved - at); off < best) {
                    best = off;
                    by = at - a;
                    modal.caught = at;
                }
            }
        };

        look(std::round(current));
        look(float(document.start));
        look(float(document.end));

        const Document& document = modal.base;
        for (auto& marker : document.markers) {
            if (!marker.selected) {
                look(marker.frame);
            }
        }

        for (auto& cameraKey : document.camera) {
            if (!cameraKey.selected) {
                look(cameraKey.frame);
            }
        }

        for (auto& effect : document.vfx) {
            if (!effect.selected) {
                look(effect.frame);
                look(effect.frame + effect.duration);
            }
        }

        for (auto& cue : document.sounds) {
            if (!cue.selected) {
                look(cue.frame);
                look(cue.frame + cue.seconds() * document.fps);
            }
        }

        return by;
    }

    TimelineFrame::TimelineFrame(Area& area, ImVec2 origin, ImVec2 size)
        : area(area)
        , keys(area.keys)
        , dope(area.type == EditorType::DopeSheet)
        , origin(origin)
        , size(size) {
        if (keys.side <= 0) {
            keys.side = dope ? 176.f : 172.f;
        }

        side = std::min(scaled(keys.side), size.x * .4f);
        this->size.y -= bar;
        scrollWidth = keys.content > this->size.y - rulerHeight ? scaled(9) : 0;
        plot = {origin.x + side, origin.y};
        plotSize = {size.x - side - scrollWidth, this->size.y};
    }

    bool TimelineFrame::fits() const {
        return size.x >= side + scaled(40) && size.y >= rulerHeight + row;
    }

    void TimelineFrame::beginRows() {
        pixelsPerFrame = plotSize.x / (keys.lastFrame - keys.firstFrame);
        y = origin.y + rulerHeight - keys.scroll;
        slot0 = int(std::floor(keys.firstFrame * 100)) - 1000;
    }

    // What a click would take.
    TimelineHit* TimelineFrame::under() {
        const ImGuiIO& io = ImGui::GetIO();
        TimelineHit* nearest = nullptr;
        float best = 1e9f;

        for (auto& hit : hits) {
            if (io.MousePos.x >= hit.low.x && io.MousePos.x <= hit.high.x && io.MousePos.y >= hit.low.y
                && io.MousePos.y <= hit.high.y) {
                if (const float away =
                        hit.weight > 0 ? hit.weight : std::fabs(io.MousePos.x - hit.point.x);
                    away < best) {
                    best = away;
                    nearest = &hit;
                }
            }
        }

        return nearest;
    }

    void Editor::readTimelineMouse(TimelineFrame& frame) {
        KeysState& keys = frame.keys;
        const ImGuiIO& io = ImGui::GetIO();

        // The line between names and keys can be dragged.
        ImGui::SetCursorScreenPos({frame.plot.x - scaled(4), frame.origin.y + frame.rulerHeight});
        ImGui::InvisibleButton("side", {scaled(6), frame.size.y - frame.rulerHeight});
        if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        }
        if (ImGui::IsItemActive()) {
            keys.side = std::clamp((io.MousePos.x - frame.origin.x) / scaled(1), 70.f, 420.f);
        }

        frame.onEdge = ImGui::IsItemHovered() || ImGui::IsItemActive();
        if (frame.scrollWidth > 0) {
            const float high = frame.size.y - frame.rulerHeight, part = high / keys.content;
            ImGui::SetCursorScreenPos({frame.plot.x + frame.plotSize.x, frame.origin.y + frame.rulerHeight});
            ImGui::InvisibleButton("scroll", {frame.scrollWidth, high});

            if (ImGui::IsItemActive()) {
                keys.scroll += io.MouseDelta.y / part;
            }

            keys.scroll = std::clamp(keys.scroll, 0.f, keys.content - high);
        }

        ImGui::SetCursorScreenPos(frame.plot);
        ImGui::InvisibleButton(
            "keys",
            frame.plotSize,
            ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_MouseButtonRight
        );

        frame.hot = ImGui::IsItemHovered();
        frame.held = ImGui::IsItemActive();
        frame.click = ImGui::IsItemClicked(0);
        frame.pan = navigate(keys, frame.plotSize, frame.hot, frame.held, false);

        frame.onNames = ImGui::IsWindowHovered() && !frame.onEdge && io.MousePos.x > frame.origin.x
            && (io.MousePos.x < frame.plot.x - scaled(4)) && io.MousePos.y > frame.origin.y + frame.rulerHeight
            && io.MousePos.y < frame.origin.y + frame.size.y;
        if (frame.onNames && io.MouseWheel != 0) {
            keys.scroll = std::max(0.f, keys.scroll - io.MouseWheel * scaled(40));
        }
    }

    void Editor::turnPage(TimelineFrame& frame) {
        KeysState& keys = frame.keys;

        // While it plays, the view turns the page when the playhead leaves it. Not if someone is looking elsewhere.
        const bool sees = current >= keys.firstFrame && current <= keys.lastFrame;
        if (playing && !sees && keys.sawHead && !frame.pan && !keys.barHeld) {
            const float span = keys.lastFrame - keys.firstFrame;
            keys.firstFrame = current - span * (reverse ? .95f : .05f);
            keys.lastFrame = keys.firstFrame + span;
            keys.sawHead = true;
        } else {
            keys.sawHead = sees;
        }
    }

    // What stays while the rows scroll: the bar at the side, the line beside the names, and the playhead.
    void Editor::drawTimelineFrame(TimelineFrame& frame) {
        KeysState& keys = frame.keys;
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        keys.content = frame.y + keys.scroll - frame.origin.y - frame.rulerHeight + scaled(4);
        keys.scroll = std::clamp(keys.scroll, 0.f, std::max(0.f, keys.content - (frame.size.y - frame.rulerHeight)));

        if (frame.scrollWidth > 0) {
            const float high = frame.size.y - frame.rulerHeight, length = std::max(
                scaled(18),
                high * high / keys.content
                ),
                        at = frame.origin.y + frame.rulerHeight + (high - length) * (keys.scroll / std::max(
                1.f,
                keys.content - high
                        ));

            drawList->AddRectFilled(
                {frame.plot.x + frame.plotSize.x, frame.origin.y},
                {frame.origin.x + frame.size.x, frame.origin.y + frame.size.y},
                kBack
            );

            drawList->AddRectFilled(
                {frame.plot.x + frame.plotSize.x + scaled(2), at},
                {frame.origin.x + frame.size.x - scaled(2), at + length},
                IM_COL32(0x55, 0x58, 0x5c, 255),
                scaled(3)
            );
        }

        drawList->AddLine(
            {frame.plot.x, frame.origin.y},
            {frame.plot.x, frame.origin.y + frame.size.y},
            frame.onEdge ? kBlue : kLine,
            scaled(1.5f)
        );

        drawList->AddRectFilled(frame.origin, {frame.origin.x + frame.side, frame.origin.y + frame.rulerHeight}, kBack);
        drawList->PushClipRect(frame.plot, frame.plot + frame.plotSize, true);
        drawPlayhead(drawList, frame.toX(current), frame.plot, frame.plotSize, frame.rulerHeight, current);
        drawList->PopClipRect();
    }

    void Editor::dragVolume(TimelineFrame& frame) {
        KeysState& keys = frame.keys;
        const ImGuiIO& io = ImGui::GetIO();

        const float by = keys.volumeRow ==
            "*" ? io.MouseClickedPos[0].y - io.MousePos.y : io.MousePos.x - io.MouseClickedPos[0].x;
        if (!keys.volumeHeld && std::fabs(by) > scaled(3)) {
            keys.volumeHeld = true;
            edit("Volume");
        }

        if (keys.volumeHeld) {
            size_t i = 0;
            eachSound(
                keys.volumeRow,
                [&](SoundCue& cue) {
                    if (i < keys.volumes.size()) {
                        cue.volume = keys.volumes[i];
                    }
                    ++i;
                }
            );

            // Even steps for the ear, and gently at first. For silent ones, up is from nothing.
            scaleVolume(keys.volumeRow, std::exp(by / scaled(keys.volumeRow == "*" ? 22.f : 70.f)));
            bool mixed;
            ImGui::SetTooltip("%.0f%%", double(rowVolume(keys.volumeRow, mixed) * 100));
        }

        ImGui::SetMouseCursor(keys.volumeRow == "*" ? ImGuiMouseCursor_ResizeNS : ImGuiMouseCursor_ResizeEW);
        if (!ImGui::IsMouseDown(0)) {
            keys.volumeRow.clear();
            keys.volumeHeld = false;
        }
    }

    void Editor::grabVolume(KeysState& keys, const std::string& of) {
        keys.volumeRow = of;
        keys.volumeHeld = false;
        keys.volumes.clear();
        eachSound(of, [&](SoundCue& cue) { keys.volumes.push_back(cue.volume); });
    }

    // The arrow folds, the name selects.
    void Editor::clickRowName(TimelineFrame& frame) {
        KeysState& keys = frame.keys;
        const ImGuiIO& io = ImGui::GetIO();

        const std::string id = frame.overRow;
        const bool item = id.starts_with("fx:") || id.starts_with("voice:") || id.starts_with("sound:")
            || id == "camera" || id == "event" || id == "note";

        if (ImGui::IsMouseClicked(0)) {
            if (frame.overVolume) {
                if (ImGui::IsMouseDoubleClicked(0)) {
                    edit("Volume");
                    eachSound(id, [](SoundCue& cue) { cue.volume = 1; });
                    changed();
                } else {
                    grabVolume(keys, id);
                }
            } else if (frame.overMute) {
                muteRow(id);
            } else if (frame.overArrow
                       || (frame.overFolds && (id == "keys" || id == "fx" || id == "voice" || id == "sound"))) {
                bool open = false;
                for (size_t i = 0; i < keys.rows.size(); ++i) {
                    if (keys.rows[i].first == id) {
                        open = i + 1 < keys.rows.size() && inside(id, keys.rows[i + 1].first);
                    }
                }

                keys.folds[id] = !open;
            } else if (item) {
                selectInRow(id, io.KeyShift);
            } else if (id.starts_with("part:")) {
                if (!io.KeyShift) {
                    selected.clear();
                    active.clear();
                    activeShape.clear();
                }

                for (auto* track : frame.parts[size_t(std::atoi(id.c_str() + 5))]) {
                    if (!track->isShape && document.skeleton.find(track->target) >= 0) {
                        selected.insert(track->target);
                        active = track->target;
                    }
                }

                ++revision;
            } else if (id.find('#') == id.npos && (id[0] == 'b' || id[0] == 's') && id[1] == ':') {
                if (ImGui::IsMouseDoubleClicked(0)) {
                    selectRow(id, io.KeyShift);
                } else if (id[0] == 'b' && document.skeleton.find(id.substr(2)) >= 0) {
                    selectBone(id.substr(2), io.KeyShift);
                } else if (id[0] == 's') {
                    selected.clear();
                    active.clear();

                    activeShape = id.substr(2, 5) == "look:" ? id.substr(7) : id.substr(2);

                    ++revision;
                }
            }
        }

        if (ImGui::IsMouseReleased(1) && id != "keys" && id.find('#') == id.npos) {
            menuRow = id;
            openRow = true;
        }
    }

    void Editor::chooseHit(TimelineFrame& frame, TimelineHit& hit, bool on) {
        if (hit.one) {
            *hit.one = on;
        } else {
            for (auto* curve : frame.rows[hit.row]) {
                for (auto& key : curve->keys) {
                    if (slotOf(key) == hit.slot) {
                        key.selected = on;
                    }
                }
            }
        }
    }

    // Near an end of a strip, the end is taken and not the whole. Very short ones have to be zoomed into first.
    void Editor::findEnd(TimelineFrame& frame) {
        const ImGuiIO& io = ImGui::GetIO();

        if (frame.overLine && modal.kind == Modal::None) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
        }

        if (frame.pointedAt && !frame.overLine && frame.pointedAt->trims && frame.pointedAt->weight >= scaled(14)) {
            const float grip = std::min(scaled(7), frame.pointedAt->weight / 4);
            if (io.MousePos.x < frame.pointedAt->low.x + grip) {
                frame.end = -1;
            } else if (io.MousePos.x > frame.pointedAt->high.x - grip) {
                frame.end = 1;
            }

            if (frame.end) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            }
        }
    }

    // What a click would take, however close the others are.
    void Editor::outlineHit(TimelineFrame& frame) {
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        if (frame.pointedAt->weight > 0) {
            drawList->AddRect(frame.pointedAt->low, frame.pointedAt->high, IM_COL32_WHITE, scaled(2));
            if (frame.end) {
                const float x = frame.end < 0 ? frame.pointedAt->low.x : frame.pointedAt->high.x - scaled(4);
                drawList->AddRectFilled(
                    {x, frame.pointedAt->low.y},
                    {x + scaled(4), frame.pointedAt->high.y},
                    IM_COL32_WHITE,
                    scaled(2)
                );
            }
        } else {
            diamond(
                drawList,
                frame.pointedAt->point,
                scaled(6),
                frame.pointedAt->on ? kOrange : frame.pointedAt->one ? kCyan
                : kKeyColor,
                IM_COL32_WHITE
            );
        }
    }

    void Editor::describeHit(TimelineFrame& frame) {
        char frameText[48];
        if (frame.pointedAt->one) {
            for (auto& effect : document.vfx) {
                if (&effect.selected == frame.pointedAt->one) {
                    std::snprintf(
                        frameText,
                        sizeof frameText,
                        "\nFrame %.0f to %.0f",
                        double(effect.frame),
                        double(effect.frame + effect.duration)
                    );

                    frame.tooltip = effect.label() + (effect.actor.empty() ? "" : " on " + effect.actor) + frameText;
                }
            }

            for (auto& cue : document.sounds) {
                if (&cue.selected == frame.pointedAt->one) {
                    std::snprintf(
                        frameText,
                        sizeof frameText,
                        "\nFrame %.0f, %.1f seconds, %.0f%% loud",
                        double(cue.frame),
                        double(cue.seconds()),
                        double(cue.volume * 100)
                    );

                    frame.tooltip = (cue.actor.empty() ? "" : cue.actor + ": ")
                        + (cue.text.empty() ? cue.file : cue.text) + frameText;
                }
            }

            for (auto& cameraKey : document.camera) {
                if (&cameraKey.selected == frame.pointedAt->one) {
                    std::snprintf(frameText, sizeof frameText, "Camera, frame %.0f", double(cameraKey.frame));
                    frame.tooltip = frameText;
                }
            }

            for (auto& marker : document.markers) {
                if (&marker.selected == frame.pointedAt->one) {
                    std::snprintf(frameText, sizeof frameText, "\nFrame %.0f", double(marker.frame));
                    frame.tooltip = marker.text + frameText;
                }
            }
        } else {
            size_t count = 0;
            for (auto* curve : frame.rows[frame.pointedAt->row]) {
                auto i = std::lower_bound(
                    curve->keys.begin(),
                    curve->keys.end(),
                    float(frame.pointedAt->slot) / 100 - .004f,
                    [](const Key& key, float at) { return key.frame < at; });

                count += i != curve->keys.end() && slotOf(*i) == frame.pointedAt->slot;
            }

            std::snprintf(
                frameText,
                sizeof frameText,
                "Frame %g, %zu %s",
                double(frame.pointedAt->slot) / 100,
                count,
                count == 1 ? "key" : "keys"
            );

            frame.tooltip = frameText;
            if (frame.pointedAt->gap < scaled(6)) {
                frame.tooltip += "\nDouble-click to zoom in";
            }
        }
    }

    void Editor::showTimelineTip(TimelineFrame& frame) {
        KeysState& keys = frame.keys;
        const ImGuiIO& io = ImGui::GetIO();

        if (!frame.tooltip.empty() && (frame.overName || frame.pointedAt) && modal.kind == Modal::None
            && !ImGui::IsMouseDown(0)
            && ImGui::GetIO().MouseDelta.x == 0) {
            if (keys.still += io.DeltaTime; keys.still > .35f) {
                ImGui::SetTooltip("%s", frame.tooltip.c_str());
            }
        } else {
            keys.still = 0;
        }
    }

    void Editor::timelineMenu(TimelineFrame& frame) {
        if (frame.hot && ImGui::IsMouseReleased(1) && ImGui::GetMouseDragDelta(1).x == 0 && modal.kind == Modal::None) {
            if (frame.pointedAt && !frame.pointedAt->on) {
                deselectKeys();
                chooseHit(frame, *frame.pointedAt, true);
            }
            ImGui::OpenPopup("keysctx");
        }

        if (ImGui::BeginPopup("keysctx")) {
            keysMenu(frame.area);
            ImGui::EndPopup();
        }
    }

    void Editor::doubleClickHit(TimelineFrame& frame) {
        KeysState& keys = frame.keys;
        const ImGuiIO& io = ImGui::GetIO();

        if (!frame.pointedAt->one && frame.pointedAt->gap < scaled(6)) {
            // Far enough in that keys on neighboring frames are apart.
            const float at = float(frame.pointedAt->slot) / 100, span = std::max(8.f, frame.plotSize.x / scaled(13)),
                        u = clamp01((io.MousePos.x - frame.plot.x) / frame.plotSize.x);
            keys.firstFrame = at - span * u;
            keys.lastFrame = keys.firstFrame + span;
        }

        for (auto& marker : document.markers) {
            if (frame.pointedAt->one == &marker.selected) {
                deselectKeys();
                marker.selected = true;
                startRename();
                break;
            }
        }

        for (auto& cue : document.sounds) {
            if (frame.pointedAt->one == &cue.selected) {
                deselectKeys();
                cue.selected = true;
                startRename();
                break;
            }
        }
    }

    // The ruler scrubs, keys select and drag, empty space draws a selection box.
    void Editor::pressInTimeline(TimelineFrame& frame) {
        KeysState& keys = frame.keys;
        const ImGuiIO& io = ImGui::GetIO();

        if (io.MousePos.y < frame.origin.y + frame.rulerHeight) {
            scrubbedArea = &frame.area;
        } else if (frame.overLine) {
            keys.grabbed = false;
            grabVolume(keys, "*");
        } else {
            keys.grabbed = frame.pointedAt != nullptr;
            keys.row = frame.pointedAt ? frame.overRow : "";
            keys.end = frame.end;
            keys.anchors.clear();

            if (frame.pointedAt && !frame.pointedAt->one) {
                keys.anchors = {float(frame.pointedAt->slot) / 100};
            }

            if (frame.pointedAt && frame.pointedAt->one) {
                if (frame.end <= 0) {
                    const float half = (frame.pointedAt->weight > 0) ? 0 : scaled(6);   // a diamond stands on its frame
                    const float startX = frame.pointedAt->low.x + half - frame.plot.x;
                    keys.anchors.push_back(keys.firstFrame + startX / frame.pixelsPerFrame);
                }

                if (frame.end >= 0 && frame.pointedAt->trims) {
                    keys.anchors.push_back(
                        keys.firstFrame + (frame.pointedAt->high.x - frame.plot.x)
                        / frame.pixelsPerFrame
                    );
                }
            }

            if (frame.pointedAt) {
                if (!io.KeyShift && !frame.pointedAt->on) {
                    deselectKeys();
                }
                if (io.KeyShift || !frame.pointedAt->on) {
                    chooseHit(frame, *frame.pointedAt, io.KeyShift ? !frame.pointedAt->on : true);
                }
            } else {
                keys.boxing = true;
                keys.boxStart = io.MousePos;
            }
        }
    }

    void Editor::dragInTimeline(TimelineFrame& frame) {
        KeysState& keys = frame.keys;
        const ImGuiIO& io = ImGui::GetIO();

        if (scrubbedArea == &frame.area) {
            playing = false;
            setFrame(std::round(keys.firstFrame + (io.MousePos.x - frame.plot.x) / frame.pixelsPerFrame));
            if (!ImGui::IsMouseDown(0)) {
                scrubbedArea = nullptr;
            }
        } else if (frame.held && !frame.pan && keys.grabbed && modal.kind == Modal::None && ImGui::IsMouseDragging(
            0,
            scaled(4)
                   )) {
            keys.grabbed = false;
            hovered = &frame.area;
            beginKeyModal(
                keys.end < 0 ? Modal::TrimStart : keys.end > 0 ? Modal::TrimEnd
                : Modal::KeyMove,
                true
            );

            modal.start = io.MouseClickedPos[0];
            modal.anchors = keys.anchors;
            modal.lines = !keys.end && keys.row.starts_with("voice");

            // A sound can become a voice where there are people to drop it on.
            modal.lines |= !keys.end && keys.row.starts_with("sound") && std::any_of(
                keys.rows.begin(),
                keys.rows.end(),
                [](auto& shown) {
                    return shown.first.starts_with("voice:");
                }
            );

            if (keys.end) {
                modal.curves = false;
            }
        }
    }

    void Editor::boxInTimeline(TimelineFrame& frame) {
        KeysState& keys = frame.keys;
        const ImGuiIO& io = ImGui::GetIO();
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        const ImVec2 low{std::min(keys.boxStart.x, io.MousePos.x), std::min(keys.boxStart.y, io.MousePos.y)},
        high{std::max(
            keys.boxStart.x,
            io.MousePos.x
             ), std::max(keys.boxStart.y, io.MousePos.y)};

        drawList->AddRectFilled(low, high, IM_COL32(255, 255, 255, 22));
        drawList->AddRect(low, high, IM_COL32(255, 255, 255, 150));

        if (!ImGui::IsMouseDown(0)) {
            keys.boxing = false;
            if (!io.KeyShift && !io.KeyCtrl) {
                deselectKeys();
            }

            const float from = keys.firstFrame + (low.x - frame.plot.x) / frame.pixelsPerFrame,
                        to = keys.firstFrame + (high.x - frame.plot.x) / frame.pixelsPerFrame;
            std::set<size_t> touched;

            if (high.x - low.x > 2) {
                for (auto& hit : frame.hits) {
                    if (hit.point.y < low.y || hit.point.y > high.y) {
                        continue;
                    }

                    if (!hit.one) {
                        touched.insert(hit.row);
                    } else if (hit.point.x >= low.x && hit.point.x <= high.x) {
                        *hit.one = !io.KeyCtrl;
                    }
                }
            }

            // By frame and not by what is drawn, because at this size several keys can share a pixel.
            for (size_t r : touched) {
                for (auto* curve : frame.rows[r]) {
                    for (auto& key : curve->keys) {
                        if (key.frame >= from && key.frame <= to) {
                            key.selected = !io.KeyCtrl;
                        }
                    }
                }
            }
        }
    }

    void Editor::showKeyModal(TimelineFrame& frame) {
        KeysState& keys = frame.keys;
        const ImGuiIO& io = ImGui::GetIO();
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        drawList->AddText(
            {frame.plot.x + scaled(10), frame.origin.y + frame.size.y - ImGui::GetTextLineHeight() - scaled(6)},
            IM_COL32_WHITE,
            modal.header.c_str()
        );

        if (modal.caught > -1e8f) {
            drawList->AddLine(
                {frame.toX(modal.caught), frame.origin.y + frame.rulerHeight},
                {frame.toX(modal.caught), frame.origin.y + frame.size.y},
                kGold,
                scaled(1.5f)
            );
        }

        if (modal.lines) {
            // Which row it is over. Scrolls when there are more people than fit.
            const bool away = std::fabs(io.MousePos.y - modal.start.y) > scaled(10);
            modal.gives = away && frame.overRow.starts_with("voice:");
            modal.speaker = modal.gives ? frame.overRow.substr(6) : "";

            if (modal.speaker == kNobody) {
                modal.speaker.clear();
            }

            const float edge = scaled(26), step = scaled(360) * io.DeltaTime;
            if (io.MousePos.y > frame.origin.y + frame.size.y - edge) {
                keys.scroll += step;
            } else if (away && io.MousePos.y < frame.origin.y + frame.rulerHeight + edge) {
                keys.scroll -= step;
            }

            keys.scroll = std::clamp(
                keys.scroll,
                0.f,
                std::max(0.f, keys.content - (frame.size.y - frame.rulerHeight))
            );

            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }

        updateKeyModal(keys, frame.plotSize, false);
    }

    void Editor::drawKeysEditor(Area& area, ImVec2 origin, ImVec2 size) {
        TimelineFrame frame(area, origin, size);
        if (!frame.fits()) {
            return;
        }

        KeysState& keys = area.keys;
        if (keys.fit) {
            const float span = float(std::max(4, document.end - document.start));
            keys.firstFrame = float(document.start) - span * .04f;
            keys.lastFrame = float(document.end) + span * .06f;
            keys.fit = false;
        }

        readTimelineMouse(frame);
        turnPage(frame);
        frame.beginRows();
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        frame.casting = modal.lines && modal.area == &area;

        drawList->AddRectFilled(
            frame.origin,
            {frame.origin.x + frame.size.x, frame.origin.y + frame.size.y + frame.bar},
            IM_COL32(0x20, 0x21, 0x23, 255),
            scaled(6),
            ImDrawFlags_RoundCornersBottom
        );

        drawList->PushClipRect(frame.origin, frame.origin + frame.size, true);
        drawTimeAxis(keys, frame.plot, frame.plotSize, frame.rulerHeight);

        keys.rows.clear();
        drawAllKeys(frame);

        if (!frame.dope) {
            if (!document.camera.empty()) {
                drawCameraRow(frame);
            }

            drawMarkerRows(frame);
            drawLastingRows(frame);

            for (const char* lane : {"camera", "event", "note", "fx", "voice", "sound"}) {
                overMarkers |= frame.hot && frame.overRow.starts_with(lane);
            }
        }

        drawTimelineFrame(frame);
        if (!keys.volumeRow.empty()) {
            dragVolume(frame);
        }

        const bool idle = modal.kind == Modal::None;
        if (frame.overName && idle) {
            clickRowName(frame);
        }

        const ImGuiIO& io = ImGui::GetIO();
        frame.pointedAt = frame.hot && io.MousePos.y > frame.origin.y + frame.rulerHeight ? frame.under() : nullptr;
        findEnd(frame);

        if (frame.pointedAt && idle && !keys.boxing && !ImGui::IsMouseDown(0)) {
            outlineHit(frame);
            describeHit(frame);
        }

        showTimelineTip(frame);
        timelineMenu(frame);
        if (frame.pointedAt && ImGui::IsMouseDoubleClicked(0)) {
            doubleClickHit(frame);
        }
        if (frame.click && !io.KeyAlt && modal.kind == Modal::None) {
            pressInTimeline(frame);
        }

        dragInTimeline(frame);
        if (keys.boxing) {
            boxInTimeline(frame);
        }
        if (modal.area == &area && modal.kind >= Modal::KeyMove) {
            showKeyModal(frame);
        }

        drawList->PopClipRect();
        zoomBar(
            keys,
            {frame.plot.x, frame.origin.y + frame.size.y + scaled(1)},
            {frame.plotSize.x, frame.bar - scaled(2)}
        );
    }

    // The whole film as a bar, with the part in view as a handle on it. Drag the middle to move, the ends to zoom.
    void Editor::zoomBar(KeysState& keys, ImVec2 origin, ImVec2 size) {
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        ImGuiIO& io = ImGui::GetIO();
        const float margin = float(std::max(4, document.end - document.start)) * .06f;

        float low = std::min(float(document.start) - margin, keys.firstFrame),
              high = std::max(
            float(document.end) + margin,
            keys.lastFrame
              );

        if (keys.barHeld) {
            low = keys.barLow;
            high = keys.barHigh;   // stays put while it is dragged
        }

        ImGui::SetCursorScreenPos(origin);
        ImGui::InvisibleButton("zoom", size);
        const bool over = ImGui::IsItemHovered(), held = ImGui::IsItemActive();
        auto toX = [&](float f) { return origin.x + (f - low) / (high - low) * size.x; };

        float leftX = toX(keys.firstFrame), rightX = toX(keys.lastFrame);
        if (ImGui::IsItemActivated()) {
            const float grip = std::min(scaled(8), (rightX - leftX) / 3);
            keys.barLow = low;
            keys.barHigh = high;
            const float mouse = io.MousePos.x;

            const bool outside = (mouse < leftX - scaled(4)) || (mouse > rightX + scaled(4));
            if (outside) {
                keys.barHeld = 4;
            } else if (mouse < leftX + grip) {
                keys.barHeld = 1;
            } else {
                keys.barHeld = mouse > rightX - grip ? 2 : 3;
            }

            if (keys.barHeld == 4) {
                const float at = low + (io.MousePos.x - origin.x) / size.x * (high - low),
                            half = (keys.lastFrame - keys.firstFrame) / 2;
                keys.firstFrame = at - half;
                keys.lastFrame = at + half;
                keys.barHeld = 3;
            }   // jump there

            keys.barFirst = keys.firstFrame;
            keys.barLast = keys.lastFrame;
        }

        if (held && keys.barHeld) {
            const float by = (io.MousePos.x - io.MouseClickedPos[0].x) / size.x * (high - low);
            if (keys.barHeld != 2) {
                keys.firstFrame = keys.barFirst + by;
            }
            if (keys.barHeld != 1) {
                keys.lastFrame = keys.barLast + by;
            }

            if (keys.lastFrame - keys.firstFrame < 6) {
                if (keys.barHeld == 1) {
                    keys.firstFrame = keys.lastFrame - 6;
                } else {
                    keys.lastFrame = keys.firstFrame + 6;
                }
            }
        } else {
            keys.barHeld = 0;
        }

        leftX = std::max(toX(keys.firstFrame), origin.x);
        rightX = std::min(toX(keys.lastFrame), origin.x + size.x);
        if (over || held) {
            ImGui::SetMouseCursor(
                (io.MousePos.x < leftX + scaled(8)) || io.MousePos.x > rightX
                - scaled(8) ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_Hand
            );
        }

        drawList->PushClipRect(origin, origin + size, true);
        drawList->AddRectFilled(origin, origin + size, IM_COL32(0x17, 0x18, 0x1a, 255), scaled(3));
        drawList->AddRectFilled(
            {toX(float(document.start)), origin.y},
            {toX(float(document.end)), origin.y + size.y},
            IM_COL32(255, 255, 255, 12)
        );

        drawList->AddRectFilled(
            {leftX, origin.y + scaled(1)},
            {rightX, origin.y + size.y - scaled(1)},
            over || held ? IM_COL32(0x74, 0x78, 0x7e, 255) : IM_COL32(0x55, 0x58, 0x5c, 255),
            scaled(3)
        );

        for (float x : {leftX + scaled(4), rightX - scaled(4)}) {
            drawList->AddLine(
                {x, origin.y + scaled(3)},
                {x, origin.y + size.y - scaled(3)},
                IM_COL32(255, 255, 255, 120)
            );
        }

        for (auto& marker : document.markers) {
            drawList->AddRectFilled(
                {toX(marker.frame), origin.y},
                {toX(marker.frame) + 1, origin.y + size.y},
                alpha(
                    marker.kind == MarkerKind::Event ? kGold : marker.kind ==
                    MarkerKind::Weather ? kSkyColor : kNoteColor,
                    .7f
                )
            );
        }

        drawList->AddRectFilled(
            {toX(current) - scaled(1), origin.y},
            {toX(current) + scaled(1), origin.y + size.y},
            kBlue
        );

        drawList->PopClipRect();
    }
}   // namespace bb
