// Right-click menus, and the key and pose tools behind them. What they offer, and the default keys, follow
// Blender's Dope Sheet, Pose Mode and Outliner.
#include <cstring>
#include <utility>

#include <imgui_internal.h>

#include "each_key.h"
#include "ui.h"

namespace bb {
    using namespace ui;

    // ---------------------------------------------------------------- menus
    // `over`: the editor the operator works in. By the time it runs, the mouse is on the menu instead.
    void Editor::menuItem(const char* id, Area* over) {
        auto* operation = keymap.find(id);
        if (ImGui::MenuItem(operation->label.c_str(), Keymap::name(operation->key).c_str())) {
            deferred.push_back(
                [this, over, run = operation->run] {
                    if (over) {
                        hovered = over;
                    }
                    run();
                }
            );
        }
    }

    // Anyone in the load order, for menus that choose an actor.
    void Editor::personPicker(const std::string& role) {
        heading("Anyone in the game");
        const bool fresh = ImGui::IsWindowAppearing();
        ImGui::SetNextItemWidth(scaled(280));

        if (inputText("##people", peopleFilter, "Search names or plugins") || fresh) {
            people = host.findAssets(AssetKind::Person, peopleFilter, 300);
        }

        ImGui::BeginChild("people", {scaled(280), scaled(220)});
        for (size_t i = 0; i < people.size(); ++i) {
            const GameAsset& asset = people[i];
            ImGui::PushID(int(i));
            const ImVec2 at = ImGui::GetCursorScreenPos();

            if (ImGui::Selectable("##person")) {
                deferred.push_back([this, asset, role] { addCopy(asset.id, asset.label, role); });
            }

            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
                ImGui::SetTooltip(
                    "%s\nBrings in a copy. The real one stays where they are.\nThe copy leaves when you close Blenderborn, and returns with the film.",
                    asset.id.c_str()
                );
            }

            auto* drawList = ImGui::GetWindowDrawList();
            const float right = ImGui::GetItemRectMax().x - scaled(4), w = ImGui::CalcTextSize(asset.plugin.c_str()).x;
            const float room = std::max(scaled(90), right - at.x - w - scaled(10));
            drawList->PushClipRect(at, {at.x + room, ImGui::GetItemRectMax().y}, true);
            drawList->AddText(at, kText, asset.label.c_str());

            drawList->PopClipRect();
            drawList->PushClipRect({at.x + room + scaled(6), at.y}, {right, ImGui::GetItemRectMax().y}, true);

            drawList->AddText(
                {std::max(
                    at.x + room + scaled(6),
                    right - w
                 ), at.y},
                kDim,
                asset.plugin.c_str()
            );

            drawList->PopClipRect();
            ImGui::PopID();
        }

        if (people.empty()) {
            ImGui::TextDisabled("Nobody by that name.");
        }

        ImGui::EndChild();
    }

    void Editor::addMenu() {
        if (ImGui::BeginMenu("Actor")) {
            if (ImGui::IsWindowAppearing()) {
                nearby = host.nearbyActors();
            }

            for (auto& person : nearby) {
                bool in = std::any_of(
                    document.cast.begin(),
                    document.cast.end(),
                    [&](auto& c) {
                        return c.ref == person.ref;
                    }
                );

                char distance[24];
                std::snprintf(distance, sizeof distance, "%.0f m", double(person.distance / 70));
                if (ImGui::MenuItem(person.name.c_str(), in ? "in the film" : distance, false, !in)) {
                    deferred.push_back([this, person] { addActor(person.ref, person.name); });
                }
            }

            if (nearby.empty()) {
                ImGui::TextDisabled("No loaded actors nearby.");
            }

            personPicker("");
            ImGui::EndMenu();
        }

        if (ImGui::MenuItem("Prop from your load order...")) {
            deferred.push_back([this] { openWorkspace("Film"); libraryTab = 2; });
        }
        for (auto* o : {"add_light", "add_rope", "add_box", "add_plane", "add_sphere", "add_cylinder"}) {
            menuItem(o);
        }

        ImGui::Separator();
        if (ImGui::BeginMenu("Visual effect")) {
            for (int i = 0; i < 5; ++i) {   // the rest have no one spell that shows them
                if (ImGui::MenuItem(kVfxNames[i])) {
                    deferred.push_back(
                        [this, i] {
                            edit("Add effect");
                            deselectKeys();
                            VfxEvent effect;
                            effect.frame = std::round(current);
                            effect.duration = document.fps;
                            effect.kind = VfxKind(i);

                            effect.name = kVfxNames[i];
                            effect.selected = true;
                            if (document.skeleton.find(active) > 0) {
                                effect.bone = active;
                            }
                            static const char* source[] = {"Skyrim.esm|0x012FCD", "Skyrim.esm|0x02B96B",
                                                           "Skyrim.esm|0x02DD2A", "Skyrim.esm|0x012FCC",
                                                           "Skyrim.esm|0x013018"};

                            effect.source = source[i];
                            effect.actor = document.activeName();
                            document.vfx.push_back(effect);
                        }
                    );
                }
            }

            ImGui::Separator();
            if (ImGui::MenuItem("From your load order...")) {
                deferred.push_back([this] { openWorkspace("Film"); libraryTab = 1; });
            }

            ImGui::EndMenu();
        }

        for (auto* o : {"add_line", "find_lines", "add_sound"}) {
            menuItem(o);
        }

        ImGui::Separator();
        for (auto* o : {"marker_add", "camera_key", "camera_cut", "weather_change"}) {
            menuItem(o);
        }

        addons->menu("Add");
    }

    void Editor::poseMenu(Area* over) {
        for (auto* o : {"insert_key", "delete_key"}) {
            menuItem(o, over);
        }

        ImGui::Separator();
        for (auto* o : {"copy_pose", "paste_pose", "paste_flipped"}) {
            menuItem(o, over);
        }

        ImGui::Separator();
        for (auto* o : {"breakdown", "push_pose", "relax_pose", "blend_pose"}) {
            menuItem(o, over);
        }

        ImGui::Separator();
        if (ImGui::BeginMenu("Clear")) {
            for (auto* o : {"clear_loc", "clear_rot", "clear_scale"}) {
                menuItem(o, over);
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Select")) {
            for (auto* o : {"select_all", "select_none", "select_invert", "select_limb", "select_parent", "select_down",
                            "select_mirror"}) {
                menuItem(o, over);
            }
            ImGui::EndMenu();
        }
    }

    void Editor::shapeMenu(const std::string& name) {
        auto with = [&](const char* id) {
            auto* operation = keymap.find(id);
            if (ImGui::MenuItem(operation->label.c_str(), Keymap::name(operation->key).c_str())) {
                deferred.push_back(
                    [this, name, run = operation->run] {
                        selected.clear();
                        active.clear();
                        activeShape = name;
                        ++revision;
                        run();
                    }
                );
            }
        };

        for (auto* o : {"insert_key", "rename", "duplicate_shape", "hide_shape"}) {
            with(o);
        }

        ImGui::Separator();
        with("delete_shape");
    }

    void Editor::keysMenu(Area& area) {
        auto items = [&](std::initializer_list<const char*> ids) {
            for (auto* o : ids) {
                menuItem(o, &area);
            }
        };

        const auto line = std::find_if(
            document.sounds.begin(),
            document.sounds.end(),
            [](const SoundCue& cue) {
                return cue.selected;
            }
        );

        if (line != document.sounds.end()) {
            if (ImGui::BeginMenu("Speaker")) {
                speakerItems("*");
                ImGui::EndMenu();
            }

            const bool listening = player.listening();
            if (!line->file.empty() && ImGui::MenuItem(listening ? "Stop listening" : "Listen")) {
                player.listen(listening ? nullptr : clipOf(line->file), line->skip);
            }

            ImGui::Separator();
        }

        items({"keys_copy", "keys_paste", "keys_duplicate"});
        ImGui::Separator();
        if (ImGui::BeginMenu("Transform")) {
            items({"keys_move", "keys_scale", "keys_extend"});
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Interpolation")) {
            const struct {
                const char* name, * what;
                Interpolation kind;
            } kinds[] = {{"Constant", "holds, then snaps", Interpolation::Constant},
                {"Linear", "steady speed", Interpolation::Linear},
                {"Bezier", "eases in and out", Interpolation::Bezier}};

            for (auto& k : kinds) {
                if (ImGui::MenuItem(k.name, k.what)) {
                    deferred.push_back([this, i = k.kind] { setInterpolation(i); });
                }
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Snap and mirror")) {
            items({"keys_snap"});
            if (ImGui::MenuItem("Snap keys to the playhead")) {
                deferred.push_back([this] { retime("Snap keys", [this](float) { return std::round(current); }); });
            }

            if (ImGui::MenuItem("Snap keys to whole seconds")) {
                deferred.push_back(
                    [this] {
                        retime(
                            "Snap keys",
                            [this](float f) {
                                return std::round(f / document.fps) * document.fps;
                            }
                        );
                    }
                );
            }

            items({"keys_mirror"});
            ImGui::EndMenu();
        }

        items({"keys_handles"});
        ImGui::Separator();
        items({"strip_split", "strip_mute", "range_selected"});
        ImGui::Separator();

        if (ImGui::BeginMenu("Select")) {
            items({"keys_all", "keys_none", "keys_invert", "keys_before", "keys_after", "keys_column"});
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Add")) {
            addMenu();
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("View")) {
            items({"keys_fit", "keys_view", "keys_center", "keys_goto"});
            ImGui::EndMenu();
        }

        if (ImGui::MenuItem("Edit the text of a note, event or line", "F2")) {
            deferred.push_back([this] { startRename(); });
        }

        ImGui::Separator();
        items({"keys_delete"});
    }

    void Editor::rowMenu() {
        if (menuRow.size() < 3) {
            return;
        }

        if (menuRow[1] != ':') {
            size_t count = 0;
            bool off = true;
            eachInRow(menuRow, [&](bool&, bool& muted) { ++count; off &= muted; });

            if (!count) {
                return ImGui::CloseCurrentPopup();
            }

            ImGui::TextDisabled("%zu in this row", count);
            ImGui::Separator();
            if (ImGui::MenuItem("Select all of them", "Click")) {
                deferred.push_back([this, row = menuRow] { selectInRow(row, false); });
            }

            if (menuRow.starts_with("voice") && ImGui::BeginMenu("Give them all to")) {
                speakerItems(menuRow);
                ImGui::EndMenu();
            }

            if (menuRow != "camera" && menuRow != "event" && menuRow != "note"
                && ImGui::MenuItem(off ? "Unmute" : "Mute")) {
                deferred.push_back([this, row = menuRow] { muteRow(row); });
            }

            if (ImGui::MenuItem("Delete all of them")) {
                deferred.push_back([this, row = menuRow] { selectInRow(row, false); deleteSelectedKeys(); });
            }

            return;
        }

        const std::string target = menuRow.substr(2);
        const bool shape = menuRow[0] == 's';
        ImGui::TextDisabled("%s", friendlyTarget(target).c_str());
        ImGui::Separator();

        if (ImGui::MenuItem("Select its keys", "Double click")) {
            deferred.push_back([this, row = menuRow] { selectRow(row, false); });
        }

        if (ImGui::MenuItem("Reduce its keys")) {
            deferred.push_back(
                [this, target, shape] {
                    auto* track = document.track(target, shape);
                    if (!track) {
                        return;
                    }

                    edit("Reduce keys");
                    Document only;
                    only.tracks = {*document.track(target, shape)};
                    const int n = only.simplify(2e-3f);
                    *document.track(target, shape) = only.tracks[0];
                    notify("Removed " + std::to_string(n) + " keys that made no visible difference");
                }
            );
        }

        if (ImGui::MenuItem("Delete all its keys")) {
            deferred.push_back(
                [this, target, shape] {
                    edit("Delete channel");
                    std::erase_if(
                        document.tracks,
                        [&](Track& track) {
                            return track.isShape == shape && track.target == target;
                        }
                    );
                }
            );
        }
    }

    void Editor::contextPopups() {
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::GetIO().WantTextInput) {
            ImGui::ClosePopupsExceptModals();
        }
        if (std::exchange(openAdd, false)) {
            ImGui::OpenPopup("add");
        }

        if (ImGui::BeginPopup("add")) {
            ImGui::TextDisabled("Add");
            ImGui::Separator();
            addMenu();
            ImGui::EndPopup();
        }

        if (std::exchange(openRow, false)) {
            ImGui::OpenPopup("row");
        }

        if (ImGui::BeginPopup("row")) {
            rowMenu();
            ImGui::EndPopup();
        }

        if (std::exchange(openSpeaker, false)) {
            ImGui::OpenPopup("speaker");
        }

        if (ImGui::BeginPopup("speaker")) {
            ImGui::TextDisabled("Who says it?");
            ImGui::Separator();
            speakerItems("*");

            for (int digit = 0; digit <= 9; ++digit) {
                const bool pressed = ImGui::IsKeyPressed(ImGuiKey(ImGuiKey_0 + digit), false)
                    || ImGui::IsKeyPressed(ImGuiKey(ImGuiKey_Keypad0 + digit), false);
                if (pressed && size_t(digit) <= document.cast.size()) {
                    giveLines("*", digit ? document.cast[size_t(digit - 1)].name : "");
                    ImGui::CloseCurrentPopup();
                }
            }

            ImGui::EndPopup();
        }

        if (std::exchange(openRename, false)) {
            ImGui::OpenPopup("rename");
        }

        if (ImGui::BeginPopup("rename")) {
            if (ImGui::IsWindowAppearing()) {
                ImGui::SetKeyboardFocusHere();
            }

            ImGui::TextDisabled(renameSound >= 0 ? "What is said" : "New name");
            ImGui::SetNextItemWidth(scaled(renameSound >= 0 ? 380.f : 240.f));

            if (inputText(
                "##name",
                renameText,
                renameSound >= 0 ? "Type the line, then press Enter" : "Name",
                ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll
                )) {
                renameTo(renameText);
                ImGui::CloseCurrentPopup();
            }

            if (renameSound >= 0 && renameSound < int(document.sounds.size())) {
                SoundCue& said = document.sounds[size_t(renameSound)];
                ImGui::SetNextItemWidth(scaled(380));

                if (ImGui::BeginCombo("##speaker", said.actor.empty() ? "Nobody says it" : said.actor.c_str())) {
                    for (auto& member : document.cast) {
                        if (ImGui::Selectable(member.name.c_str(), member.name == said.actor)
                            && member.name != said.actor) {
                            edit("Speaker");
                            said.actor = member.name;
                            changed();
                        }
                    }

                    ImGui::EndCombo();
                }
            }

            ImGui::EndPopup();
        }
    }

    // ---------------------------------------------------------------- names
    void Editor::startRename() {
        renameMarker = renameSound = renameCast = -1;
        for (size_t i = 0; i < document.sounds.size() && renameSound < 0; ++i) {
            if (document.sounds[i].selected) {
                renameSound = int(i);
            }
        }

        if (renameSound >= 0) {
            renameText = document.sounds[size_t(renameSound)].text;
            return void(openRename = true);
        }

        for (size_t i = 0; i < document.markers.size() && renameMarker < 0; ++i) {
            if (document.markers[i].selected) {
                renameMarker = int(i);
            }
        }

        if (renameMarker >= 0) {
            renameText = document.markers[size_t(renameMarker)].text;
        } else if (document.shapeIndex(activeShape) >= 0) {
            renameText = activeShape;
        } else {
            return notify("Select a prop, light, note, event or line to rename it.");
        }

        openRename = true;
    }

    void Editor::renameTo(const std::string& name) {
        if (renameSound >= 0) {
            if (renameSound < int(document.sounds.size())) {
                edit("Edit line");
                document.sounds[size_t(renameSound)].text = name;
            }
            return;
        }

        if (name.empty()) {
            return;
        }
        if (renameCast >= 0) {
            return renameCast < int(document.cast.size()) ? renameActor(size_t(renameCast), name) : void();
        }

        if (renameMarker >= 0) {
            if (renameMarker < int(document.markers.size())) {
                edit("Rename");
                document.markers[size_t(renameMarker)].text = name;
            }
            return;
        }

        const int i = document.shapeIndex(activeShape);
        if (i < 0 || name == activeShape) {
            return;
        }
        if (document.shapeIndex(name) >= 0) {
            return notify("There already is a \"" + name + "\".", true);
        }

        edit("Rename");
        if (auto* track = document.track(activeShape, true)) {
            track->target = name;
        }
        if (auto* track = document.track("look:" + activeShape, true)) {
            track->target = "look:" + name;
        }

        document.shapes[size_t(i)].name = activeShape = name;
    }

    void Editor::duplicateShape() {
        const int i = document.shapeIndex(activeShape);
        if (i < 0) {
            return notify("Select a prop or light to duplicate it.");
        }

        edit("Duplicate shape");
        Shape copy = document.shapes[size_t(i)];

        std::string base = copy.name;
        while (!base.empty() && (std::isdigit((unsigned char)base.back()) || base.back() == ' ')) {
            base.pop_back();
        }
        if (base.empty()) {
            base = copy.name;
        }
        for (int n = 2; document.shapeIndex(copy.name) >= 0; ++n) {
            copy.name = base + " " + std::to_string(n);
        }

        if (auto* track = document.track(activeShape, true)) {
            Track moved = *track;
            moved.target = copy.name;
            document.tracks.push_back(moved);
        }

        if (auto* track = document.track("look:" + activeShape, true)) {
            Track look = *track;
            look.target = "look:" + copy.name;
            document.tracks.push_back(look);
        }

        document.shapes.push_back(copy);
        activeShape = copy.name;
        if (hovered && hovered->type == EditorType::View3D) {
            beginTransform(Modal::Move);   // as in Blender, it comes with the mouse
        }
    }

    // ---------------------------------------------------------------- keys
    void Editor::selectKeys(const std::function<bool(float, bool)>& wanted) {
        eachKey([&](float& at, bool& on, Key*) { on = wanted(at, on); });
    }

    void Editor::selectRow(const std::string& row, bool extend) {
        if (!extend) {
            deselectKeys();
        }

        if (auto* track = row.size() > 2 ? document.track(row.substr(2), row[0] == 's') : nullptr) {
            for (auto& c : track->curves) {
                for (auto& key : c.keys) {
                    key.selected = true;
                }
            }
        }
    }

    void Editor::retime(const std::string& label, const std::function<float(float)>& change) {
        if (!anyKeySelected()) {
            return;
        }

        edit(label);
        eachKey(
            [&](float& at, bool& on, Key*) {
                if (on) {
                    at = change(at);
                }
            }
        );

        for (auto& track : document.tracks) {
            for (auto& c : track.curves) {
                if (std::any_of(c.keys.begin(), c.keys.end(), [](auto& k) { return k.selected; })) {
                    c.sortAndMerge();
                }
            }
        }

        document.sortMarkers();
    }

    void Editor::copyKeys() {
        if (!anyKeySelected()) {
            return;
        }

        keyClip = {};
        keyClip.from = 1e9f;
        eachKey(
            [&](float& f, bool& on, Key*) {
                if (on) {
                    keyClip.from = std::min(keyClip.from, f);
                }
            }
        );

        for (auto& track : document.tracks) {
            for (int c = 0; c < ChannelCount; ++c) {
                for (auto& key : track.curves[c].keys) {
                    if (key.selected) {
                        keyClip.keys.push_back({track.target, track.isShape, c, key});
                    }
                }
            }
        }

        auto take = [](auto& from, auto& to) {
            for (auto& x : from) {
                if (x.selected) {
                    to.push_back(x);
                }
            }
        };

        take(document.markers, keyClip.markers);
        take(document.vfx, keyClip.vfx);
        take(document.sounds, keyClip.sounds);

        take(
            document.camera,
            keyClip.camera
        );

        notify(
            "Copied "
            + std::to_string(
                keyClip.keys.size() + keyClip.markers.size() + keyClip.vfx.size() + keyClip.sounds.size()
                + keyClip.camera.size()
            ) + " keys"
        );
    }

    void Editor::pasteKeys() {
        if (keyClip.empty()) {
            return notify("Copy some keys first.");
        }

        edit("Paste keys");
        deselectKeys();
        const float by = std::round(current) - keyClip.from;
        std::set<FCurve*> touched;

        // Tracks first: making one can move the others in memory.
        for (auto& item : keyClip.keys) {
            document.ensureTrack(item.target, item.shape);
        }

        for (auto& item : keyClip.keys) {
            FCurve& curve = document.track(item.target, item.shape)->curves[item.channel];
            Key key = item.key;
            key.frame += by;
            key.selected = true;

            std::erase_if(
                curve.keys,
                [&](Key& candidate) {
                    return !candidate.selected && std::fabs(candidate.frame - key.frame) < 1e-3f;
                }
            );

            curve.keys.push_back(key);
            touched.insert(&curve);
        }

        for (auto* curve : touched) {
            curve->sortAndMerge();
        }

        auto put = [&](auto& from, auto& to) {
            for (auto x : from) {
                x.frame += by;
                x.selected = true;
                to.push_back(x);
            }
        };

        put(keyClip.markers, document.markers);
        put(keyClip.vfx, document.vfx);
        put(keyClip.sounds, document.sounds);

        put(
            keyClip.camera,
            document.camera
        );

        document.sortMarkers();
    }

    // ---------------------------------------------------------------- poses between keys
    void Editor::beginSlide(Modal::Between between) {
        if (document.activeCast < 0 || !lastView) {
            return;
        }

        // Nothing selected means the whole body.
        std::set<std::string> which = selected;
        if (which.empty()) {
            for (auto& track : document.tracks) {
                if (!track.isShape && document.skeleton.find(track.target) >= 0) {
                    which.insert(track.target);
                }
            }
        }

        Modal started;
        started.pose = started.basePose = started.earlier = started.later = currentPose();

        float before = -1e9f, after = 1e9f;
        for (auto& n : which) {
            if (auto* track = document.track(n)) {
                for (float f : track->keyFrames()) {
                    if (f < current - .01f) {
                        before = std::max(before, f);
                    }
                    if (f > current + .01f) {
                        after = std::min(after, f);
                    }
                }
            }
        }

        if (before < -1e8f && after > 1e8f) {
            return notify("This needs keys before or after this frame.");
        }
        if (before < -1e8f) {
            before = after;
        }
        if (after > 1e8f) {
            after = before;
        }

        const Pose pose = document.evaluatePose(before), wanted = document.evaluatePose(after);
        for (auto& n : which) {
            if (int i = document.skeleton.find(n); i >= 0) {
                started.earlier[size_t(i)] = pose[size_t(i)];
                started.later[size_t(i)] = wanted[size_t(i)];
            }
        }

        started.along = after > before ? (current - before) / (after - before) : .5f;
        modal = started;
        modal.kind = Modal::Slide;
        modal.between = between;
        modal.area = lastView;
        modal.start = ImGui::GetIO().MousePos;
        playing = false;
    }
}   // namespace bb
