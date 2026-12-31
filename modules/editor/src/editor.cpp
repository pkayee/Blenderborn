// The shell: screen layout, menus, operators, playback, files, settings and dialogs.
#include "blenderborn/editor/editor.h"

#include <filesystem>
#include <utility>

#include "blenderborn/io/json.h"
#include "blenderborn/io/project.h"
#include "blenderborn/core/text.h"
#include "each_key.h"
#include "logo.h"
#include "manual.h"
#include "ui.h"

namespace fs = std::filesystem;
namespace bb {
    using namespace ui;
    Editor::Editor(Host& game, std::string folder)
        : host(game)
        , player(game.hasSpeakers())
        , configFolder(std::move(folder)) {
        logo = std::make_unique<Logo>(configFolder + "/logo.png");
        mark = std::make_unique<Logo>(configFolder + "/mark.png");
        manual = std::make_unique<Manual>(
            configFolder + "/manual",
            keymap,
            [this](const std::string& operation) {
                deferred.push_back(
                    [this, operation] {
                        run(operation);
                    }
                );
            }
        );

        registerOperators();
        loadSettings();
        openWorkspace("Stage");
        exportOption.modName = settings.modName;
        setFfmpegFolder(configFolder + "/ffmpeg");
        setVideoLog([this](const std::string& text) { host.writeLog(text); });
        addons = std::make_unique<Addons>(*this);
        addons->find(configFolder + "/addons");
        addons->start(std::vector<std::string>(settings.addons));
    }

    Editor::~Editor() {
        addons.reset();   // while everything they may still call is there
        setVideoLog(nullptr);
        stopScan();
        soundScan.stop = true;

        if (soundScanner.joinable()) {
            soundScanner.join();
        }
        if (saver.joinable()) {
            saver.join();
        }

        saveSettings();
    }

    std::string Editor::fullPath(const std::string& path) {
        std::error_code problem;
        const auto full = std::filesystem::absolute(toPath(path), problem).lexically_normal();
        return problem ? path : fromPath(full);
    }

    std::vector<std::string> Editor::messages() const {
        std::vector<std::string> texts;
        for (auto& note : notes) {
            texts.push_back(note.text);
        }
        return texts;
    }

    void Editor::notify(std::string text, bool error) {
        if (error) {
            host.writeLog(text);
        }

        // The same again starts over instead of piling up.
        std::erase_if(notes, [&](const Note& note) { return note.text == text; });
        notes.push_back({std::move(text), error, 0});

        constexpr size_t kMostNotes = 5;
        if (notes.size() > kMostNotes) {
            notes.erase(notes.begin());
        }
    }

    void Editor::setFrame(float frame) {
        frame = std::clamp(frame, -100000.f, 1000000.f);
        if (frame == current) {
            return;
        }

        // As in Blender, a pose you did not key is dropped when time changes.
        pending.clear();
        pendingShapes.clear();
        pendingMask = 0;
        current = frame;
        ++revision;
    }

    Pose Editor::currentPose() const {
        if (modal.kind != Modal::None && modal.kind < Modal::KeyMove) {
            if (modal.shape.empty()) {
                return modal.pose;
            }
        }

        Pose pose = document.evaluatePose(current);
        for (auto& [n, t] : pending) {
            if (int i = document.skeleton.find(n); i >= 0) {
                pose[size_t(i)] = t;
            }
        }

        return pose;
    }

    void Editor::selectBone(const std::string& bone, bool extend) {
        if (!extend) {
            selected.clear();
        }

        activeShape.clear();
        if (extend && selected.count(bone) && active == bone) {
            selected.erase(bone);
            active = selected.empty() ? "" : *selected.begin();
        } else if (!bone.empty()) {
            selected.insert(bone);
            active = bone;
        } else {
            active.clear();
        }

        ++revision;
    }

    void Editor::cancelModal() {
        if (modal.kind >= Modal::KeyMove) {
            document = modal.before;
        } else if (!modal.shape.empty()) {
            pendingShapes.erase(modal.shape);
        }

        modal = {};
        ++revision;
    }

    // ---------------------------------------------------------------- work beside the game
    void Editor::startScan(const std::string& folder, bool useIndex) {
        stopScan();
        settings.libraryRoot = libraryTried = folder;
        scan.stop = false;
        scan.found = 0;
        scanDone = false;
        scanFresh = true;

        scanner = std::thread(
            [this, folder, useIndex, index = configFolder + "/library.tsv"] {
                try {
                    if (useIndex && loadLibrary(index, folder, scanFound)) {
                        scanFresh = false;
                    } else if (scanFound = scanAnimations(folder, kMaxAnimations, &scan);
                               !scan.stop && !scanFound.empty()) {
                        saveLibrary(index, folder, scanFound);
                    }

                    scanText.clear();
                    scanText.reserve(scanFound.size());

                    for (auto& entry : scanFound) {
                        std::string t = lowered(
                            entry.framework + " " + entry.mod + " " + entry.submod + " " + entry.event
                            + " " + entry.label()
                        );

                        scanText.push_back(std::move(t));
                    }
                } catch (...) {
                    scanFound.clear();
                    scanText.clear();
                }   // an odd file name must not take the game down

                scanDone = true;
            }
        );
    }

    void Editor::stopScan() {
        scan.stop = true;
        if (scanner.joinable()) {
            scanner.join();
        }
    }

    void Editor::autosave() {
        autosaveClock = 0;
        if (!saveDone) {
            return;   // the last one is still being written
        }
        if (saver.joinable()) {
            saver.join();
        }

        saveDone = false;
        saver = std::thread(
            [this, copy = document, to = configFolder + "/autosave.bborn"] {
                std::string error;
                try {
                    writeFile(to, saveProject(copy), error);
                } catch (...) {}
                saveDone = true;
            }
        );
    }

    void Editor::finishWork() {
        if (!scanner.joinable() || !scanDone) {
            return;
        }

        scanner.join();
        if (scan.stop) {
            return;
        }

        library = std::move(scanFound);
        libraryText = std::move(scanText);
        scanFound.clear();
        scanText.clear();

        libraryStale = true;
        if (!scanFresh) {
            return;
        }

        if (library.empty()) {
            notify(
                "No loose animation files in " + settings.libraryRoot
                + ". Animations packed in .bsa archives are not listed.",
                true
            );
        } else {
            const bool isFull = library.size() >= kMaxAnimations;
            notify(
                "Found " + std::to_string(library.size()) + " animations"
                + (isFull ? ", and stopped there. Choose a smaller folder to see the rest." : "")
            );
        }
    }

    void Editor::insertKeys(unsigned channels) {
        if (faceHandle() >= 0 && FaceHandle(faceHandle()) != FaceHandle::Nose) {
            edit("Insert keyframe");
            for (auto* n : handleSliders(FaceHandle(faceHandle()))) {
                document.ensureTrack(std::string("face:") + n).curves[0].set(std::round(current), face(n));
            }

            changed();
            return notify("Keyed " + std::string(handleName(FaceHandle(faceHandle()))));
        }

        if (selected.empty() && activeShape.empty()) {
            return notify("Select a bone or shape first, then press I to key it.");
        }

        edit("Insert keyframe");
        Pose pose = currentPose();

        int count = 0;
        for (auto& bone : selected) {
            if (int i = document.skeleton.find(bone); i >= 0) {
                // Skip channels that never move, so the Dope Sheet stays readable: only the root and pelvis carry location by default.
                unsigned mask = channels;
                if (channels == KeyAll) {
                    auto& transform = document.skeleton.bones[size_t(i)].rest;
                    auto* track = document.track(bone);
                    bool location = length(pose[size_t(i)].translation - transform.translation) > 1e-3f
                        || (track && !track->curves[LocX].keys.empty()),
                         scale = length(pose[size_t(i)].scale - transform.scale) > 1e-4f
                        || (track && !track->curves[SclX].keys.empty());

                    mask = KeyRot | (location ? KeyLoc : 0u) | (scale ? KeyScl : 0u);
                }

                document.insertKey(
                    bone,
                    false,
                    current,
                    pose[size_t(i)],
                    mask
                );

                ++count;
            }
        }

        if (int i = document.shapeIndex(activeShape); i >= 0) {
            auto q = pendingShapes.find(activeShape);
            Transform transform = q != pendingShapes.end() ? q->second : document.track(
                activeShape,
                true
                ) ? document.track(
                activeShape,
                true
                )->evaluate(current, document.shapes[size_t(i)].base)
                : document.shapes[size_t(i)].base;

            document.insertKey(activeShape, true, current, transform, channels);
            ++count;
            if (document.shapes[size_t(i)].kind == ShapeKind::Light && channels == KeyAll) {
                for (int c = 0; c < LookShown; ++c) {
                    keyLook(size_t(i), c);
                }
            }
        }

        pending.clear();
        pendingShapes.clear();
        pendingMask = 0;

        notify(
            "Keyed " + std::to_string(count) + (count ==
                                                1 ? " item" : " items") + " at frame "
            + std::to_string(int(std::lround(current)))
        );
    }

    // Keys one setting of a prop or light as it is now, or as `value`.
    void Editor::keyLook(size_t shape, int channel, const float* value) {
        const Look look = document.evaluateLook(shape, current);
        const float now[LookChannels] = {look.brightness, look.color.x, look.color.y, look.color.z, look.shown};
        auto& curve = document.ensureTrack("look:" + document.shapes[shape].name, true).curves[size_t(channel)];

        curve.set(
            current,
            value ? *value : now[channel],
            channel == LookShown ? Interpolation::Constant : Interpolation::Bezier
        );

        curve.updateHandles();
    }

    void Editor::showShape(size_t shape, bool shown) {
        auto* track = document.track("look:" + document.shapes[shape].name, true);
        const float v = shown;
        if (track && !track->curves[LookShown].keys.empty()) {
            keyLook(shape, LookShown, &v);
        } else {
            document.shapes[shape].visible = shown;
        }
    }

    void Editor::commitPending(unsigned channels, const std::string& label) {
        pendingMask |= channels;
        ++revision;

        if (!settings.autoKey) {
            // Without auto-key an unkeyed shape still needs somewhere to live: its base transform.
            bool any = false;
            for (auto& [n, t] : pendingShapes) {
                if (!document.track(n, true)) {
                    any = true;
                }
            }

            if (any) {
                edit(label);
                for (auto it = pendingShapes.begin(); it != pendingShapes.end();) {
                    if (int i = document.shapeIndex(it->first); !document.track(it->first, true) && i >= 0) {
                        document.shapes[size_t(i)].base = it->second;
                        it = pendingShapes.erase(it);
                    } else {
                        ++it;
                    }
                }
            }

            return;
        }

        edit(label);
        for (auto& [n, t] : pending) {
            document.insertKey(n, false, current, t, pendingMask);
        }

        for (auto& [n, t] : pendingShapes) {
            if (document.track(n, true)) {
                document.insertKey(n, true, current, t, pendingMask);
            } else if (int i = document.shapeIndex(n); i >= 0) {
                document.shapes[size_t(i)].base = t;   // not animated yet: just place it
            }
        }

        pending.clear();
        pendingShapes.clear();
        pendingMask = 0;
    }

    void Editor::clearTransform(unsigned channels) {
        if (faceHandle() >= 0) {
            if (FaceHandle(faceHandle()) == FaceHandle::Nose) {
                Pose pose = currentPose();
                const int h = headBone(document.skeleton), n = h < 0 ? -1 : document.skeleton.bones[size_t(h)].parent;
                if (n < 0 || !turnHead(document.skeleton, pose, {})) {
                    return;
                }
                for (int b : {h, n}) {
                    pending[document.skeleton.bones[size_t(b)].name] = pose[size_t(b)];
                }

                return commitPending(KeyRot, "Straighten the head");
            }

            edit("Relax the face");
            for (auto handle : {FaceHandle(faceHandle()),
                                faceMirror ? otherSide(FaceHandle(faceHandle())) : FaceHandle(faceHandle())}) {
                for (auto* n : handleSliders(handle)) {
                    if (document.track(std::string("face:") + n)) {
                        keyFaceSlider(n, 0);
                    }
                }
            }

            return;
        }

        Pose pose = currentPose();
        for (auto& bone : selected) {
            if (int i = document.skeleton.find(bone); i >= 0) {
                Transform transform = pose[size_t(i)], placed = document.skeleton.bones[size_t(i)].rest;
                if (channels & KeyLoc) {
                    transform.translation = placed.translation;
                }
                if (channels & KeyRot) {
                    transform.rotation = placed.rotation;
                }
                if (channels & KeyScl) {
                    transform.scale = placed.scale;
                }

                pending[bone] = transform;
            }
        }

        if (!pending.empty()) {
            commitPending(channels, "Clear transform");
        }
    }

    // ---------------------------------------------------------------- top and status bars
    void Editor::topBar() {
        if (!ImGui::BeginMainMenuBar()) {
            return;
        }

        auto item = [&](const char* id) {
            auto* operation = keymap.find(id);
            if (ImGui::MenuItem(operation->label.c_str(), Keymap::name(operation->key).c_str())) {
                run(id);
            }
        };

        if (*mark) {
            const float bar = ImGui::GetWindowHeight(), high = bar - scaled(4);
            mark->paint(
                ImGui::GetWindowDrawList(),
                {ImGui::GetCursorScreenPos().x, ImGui::GetWindowPos().y + (bar - high) / 2},
                high
            );

            if (ImGui::InvisibleButton("mark", {mark->width(high), ImGui::GetTextLineHeight()})) {
                openSplash = true;
            }

            tip("Getting started");
        } else {
            ImGui::TextColored(ImColor(kGold), "Blenderborn");
        }

        if (ImGui::BeginMenu("File")) {
            for (auto* o : {"new", "open"}) {
                item(o);
            }

            if (ImGui::BeginMenu("Open recent", !settings.recent.empty())) {
                for (auto& r : std::vector<std::string>(settings.recent)) {
                    if (ImGui::MenuItem(r.c_str())) {
                        pendingOpen = r;
                        openConfirm = true;
                    }
                }

                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Scenes folder")) {
                if (ImGui::IsWindowAppearing()) {
                    folderScenes = sharedScenes();
                }

                for (auto& r : folderScenes) {
                    if (ImGui::MenuItem(fromPath(toPath(r).stem()).c_str())) {
                        pendingOpen = r;
                        openConfirm = true;
                    }
                }

                if (folderScenes.empty()) {
                    ImGui::TextDisabled("Put .bborn files in Data/SKSE/Plugins/Blenderborn/scenes");
                }

                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Replays")) {
                if (ImGui::IsWindowAppearing()) {
                    folderReplays = projectsIn(replayFolder());

                    std::reverse(folderReplays.begin(), folderReplays.end());
                }

                if (ImGui::MenuItem("Record one now", replayKey.name().c_str())) {
                    run("record_replay");
                }

                ImGui::SetItemTooltip(
                    "Goes back to the game and records what happens, until you press %s again",
                    replayKey.name().c_str()
                );

                ImGui::Separator();
                for (size_t i = 0; i < folderReplays.size() && i < 30; ++i) {
                    if (ImGui::MenuItem(fromPath(toPath(folderReplays[i]).stem()).c_str())) {
                        pendingOpen = folderReplays[i];
                        openConfirm = true;
                    }
                }

                if (folderReplays.empty()) {
                    ImGui::TextDisabled("None yet");
                }

                ImGui::EndMenu();
            }

            ImGui::Separator();
            for (auto* o : {"save", "save_as", "share"}) {
                item(o);
            }

            ImGui::Separator();
            for (auto* o : {"go_there", "go_back", "play_here", "import_obj", "load_skeleton"}) {
                item(o);
            }

            ImGui::Separator();
            for (auto* o : {"export", "bake"}) {
                item(o);
            }

            ImGui::Separator();
            if (ImGui::MenuItem("Back to the game", openKey.name().c_str())) {
                wantsQuit = true;
            }

            addons->menu("File");
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Edit")) {
            for (auto* o : {"undo", "redo"}) {
                item(o);
            }

            ImGui::Separator();
            for (auto* o : {"copy_pose", "paste_pose", "paste_flipped"}) {
                item(o);
            }

            ImGui::Separator();
            if (ImGui::MenuItem("Reduce keys", nullptr)) {
                edit("Reduce keys");
                notify("Removed " + std::to_string(document.simplify(2e-3f)) + " keys that made no visible difference");
            }

            item("clear_camera");
            for (auto* o : {"search", "prefs", "addon_prefs"}) {
                item(o);
            }

            addons->menu("Edit");
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Add")) {
            addMenu();
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Window")) {
            for (auto* o : {"maximize", "hide_ui"}) {
                item(o);
            }

            bool first = true;
            for (auto& addon : addons->all) {
                for (auto& view : addon->windows) {
                    if (std::exchange(first, false)) {
                        ImGui::Separator();
                    }
                    if (ImGui::MenuItem((view.label + "##" + view.id).c_str(), nullptr, &view.shown)) {
                        view.front = view.shown;
                    }
                }
            }

            addons->menu("Window");
            ImGui::EndMenu();
        }

        for (auto& m : addons->ownMenus()) {
            if (ImGui::BeginMenu(m.c_str())) {
                addons->menu(m);
                ImGui::EndMenu();
            }
        }

        if (ImGui::BeginMenu("Help")) {
            item("manual");
            for (auto [name, page] : {std::pair{"Your first scene", "first-scene.md"}, {"Recipes", "recipes.md"},
                                      {"Troubleshooting", "troubleshooting.md"}, {"All shortcuts", "SHORTCUTS.md"}}) {
                if (ImGui::MenuItem(name)) {
                    openManual(page);
                }
            }

            ImGui::Separator();
            item("getting_started");
            ImGui::MenuItem("Show hints in the status bar", nullptr, &settings.hints);
            addons->menu("Help");
            ImGui::EndMenu();
        }

        ImGui::Dummy({scaled(14), 0});
        std::vector<std::string> tabs{"Stage", "Posing", "Animation", "Film"};
        for (auto& addon : addons->all) {
            for (auto& tab : addon->tabs) {
                tabs.push_back(tab.name);
            }
        }

        for (auto& name : tabs) {
            const char* label = name.c_str();
            bool on = workspace == name;

            ImVec2 tz = ImGui::CalcTextSize(label), cursor = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton(label, {tz.x + scaled(20), ImGui::GetFrameHeight()})) {
                deferred.push_back([this, name] { openWorkspace(name); });
            }

            ImDrawList* drawList = ImGui::GetWindowDrawList();
            if (on || ImGui::IsItemHovered()) {
                drawList->AddRectFilled(
                    {cursor.x, cursor.y + scaled(2)},
                    ImGui::GetItemRectMax(),
                    on ? kHeader : IM_COL32(
                        0x33,
                        0x35,
                        0x39,
                        160
                    ),
                    scaled(4),
                    ImDrawFlags_RoundCornersTop
                );
            }

            drawList->AddText(
                {cursor.x + scaled(10), cursor.y + ImGui::GetStyle().FramePadding.y},
                on ? IM_COL32_WHITE : kDim,
                label
            );
        }

        std::string t = (path.empty() ? document.name : fromPath(toPath(path).filename()))
            + (dirty ? " (unsaved)" : "");
        ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::CalcTextSize(t.c_str()).x - scaled(16));
        ImGui::TextDisabled("%s", t.c_str());
        ImGui::EndMainMenuBar();
    }

    void Editor::statusBar(ImVec2 origin, ImVec2 size) {
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        float x = origin.x + scaled(10), y = origin.y + (size.y - ImGui::GetFontSize()) / 2;

        auto pill = [&](const char* key, const char* what) {
            ImVec2 keySize = ImGui::CalcTextSize(key);
            drawList->AddRectFilled(
                {x, y - scaled(2)},
                {x + keySize.x + scaled(10), y + keySize.y + scaled(2)},
                kField,
                scaled(3)
            );

            drawList->AddText({x + scaled(5), y}, kText, key);
            x += keySize.x + scaled(15);
            drawList->AddText({x, y}, kDim, what);
            x += ImGui::CalcTextSize(what).x + scaled(18);
        };

        auto shortcut = [&](const char* id, const char* what) {
            pill(Keymap::name(keymap.find(id)->key).c_str(), what);
        };

        std::string right = host.status() + "   Frame " + std::to_string(int(std::floor(current + .001f)));
        float rightEdge = origin.x + size.x - ImGui::CalcTextSize(right.c_str()).x - scaled(12);
        drawList->PushClipRect(origin, {rightEdge - scaled(10), origin.y + size.y}, true);

        if (settings.hints) {
            if (modal.lines) {
                pill("Up or down", "someone else says it");
                pill("Left or right", "another time");
                pill("Shift", "no snapping");
                pill("Esc", "cancel");
            } else if (modal.kind != Modal::None) {
                pill("Click", "confirm");
                pill("Esc", "cancel");
                pill("X Y Z", "lock to an axis");
                pill(
                    "0-9",
                    "type an exact value"
                );
            } else if (isFlying()) {
                pill("W A S D", "fly");
                pill("E Q", "up, down");
                pill("Mouse", "look");
                pill("Wheel", "speed");

                pill(
                    "Shift",
                    "faster"
                );

                pill("Ctrl", "slower");
                pill("I", "key the camera here");
                shortcut("play", "play");
                pill(
                    "Click",
                    "done"
                );

                pill("Esc", "back to where you were");
            } else if (hovered && hovered->type == EditorType::View3D) {
                pill("Click", "select");
                shortcut("rotate", "rotate");
                shortcut("move", "move");
                shortcut("insert_key", "key");

                pill(
                    "Middle drag",
                    "orbit"
                );

                pill("Shift middle", "pan");
                pill("Wheel", "zoom");
                shortcut("fly", "fly");
                shortcut("add_menu", "add");

                shortcut("play", "play");
                shortcut("search", "find any command");
            } else if (hovered && hovered->type <= EditorType::Graph) {
                pill("Drag", "box select");
                shortcut("keys_move", "move keys");
                shortcut("keys_scale", "scale");

                shortcut(
                    "keys_duplicate",
                    "duplicate"
                );

                shortcut("keys_delete", "delete");
                shortcut("keys_interp", "interpolation");
                shortcut(
                    "marker_add",
                    "add note"
                );

                pill("Right click", "menu");
                pill("Middle drag", "pan");
            } else {
                shortcut("play", "play");
                shortcut("key_next", "next key");
                shortcut("insert_key", "insert key");
                shortcut("undo", "undo");

                shortcut(
                    "search",
                    "find any command"
                );
            }
        }

        drawList->PopClipRect();
        drawList->AddText({rightEdge, y}, kDim, right.c_str());
    }

    Editor::GameAction Editor::gameKey(ImGuiKey key, int mods, bool open, bool typing) {
        const auto keys = gameKeys();
        for (size_t i = 0; i < keys.size(); ++i) {
            // Recording is for the game itself. In the interface these keys do nothing, except while one is being chosen.
            const bool asking = std::any_of(keys.begin(), keys.end(), [](auto& g) { return g.key->listening(); });
            if (asking ? !keys[i].key->listening() : i > 0 && open) {
                continue;
            }

            std::vector<ImGuiKeyChord> others;
            for (auto& gameKey : keys) {
                if (gameKey.key != keys[i].key) {
                    others.push_back(gameKey.key->chord);
                }
            }

            const auto result = keys[i].key->press(key, mods, keymap, typing, others);
            if (result == OpenKey::Result::Captured) {
                saveSettings();
            }

            if (result == OpenKey::Result::Toggle) {
                return i == 0 ? GameAction::Toggle : i == 1 ? GameAction::Replay
                       : GameAction::Mark;
            }

            if (result != OpenKey::Result::None) {
                return GameAction::Taken;
            }
        }

        return GameAction::None;
    }

    // ---------------------------------------------------------------- time
    void Editor::advance(float seconds) {
        if (!playing || modal.kind != Modal::None) {
            return;
        }

        float previous = current, next = current + seconds * document.fps * (reverse ? -1.f : 1.f),
              span = float(std::max(
            1,
            document.end - document.start
              ));

        bool wrapped = false;
        if (next > float(document.end)) {
            next = float(document.start) + std::fmod(next - float(document.start), span);
            wrapped = true;
        }

        if (next < float(document.start)) {
            next = float(document.end) - std::fmod(float(document.start) - next, span);
            wrapped = true;
        }

        if (!reverse) {
            moments(previous, next, wrapped);
        }

        setFrame(next);
    }

    void Editor::jumpKey(int direction) {
        float best = direction > 0 ? 1e9f : -1e9f;
        auto test = [&](float f) {
            if (direction > 0 ? f > current + .01f : f < current - .01f) {
                best = direction > 0 ? std::min(best, f) : std::max(best, f);
            }
        };

        for (auto& track : document.tracks) {
            if ((selected.empty() && activeShape.empty() && faceHandle() < 0) || movesWithFace(track)
                || (track.isShape ? Document::belongs(track, activeShape) : selected.count(track.target) > 0)) {
                for (float f : track.keyFrames()) {
                    test(f);
                }
            }
        }

        if (std::fabs(best) < 1e8f) {
            setFrame(best);
        }
    }

    // ---------------------------------------------------------------- frame
    Context Editor::contextUnderMouse() const {
        if (!hovered) {
            return Context::Global;
        }

        switch (hovered->type) {
            case EditorType::View3D:
            case EditorType::Outliner:
                return Context::View3D;
            case EditorType::Timeline:
            case EditorType::DopeSheet:
            case EditorType::Graph:
                return overMarkers ? Context::Markers : Context::Keys;
            default:
                return Context::Global;
        }
    }

    void Editor::frame(float seconds) {
        if (filming()) {
            playing = false;
        }

        advance(seconds);
        finishWork();
        updateSounds();
        addons->emit(BB_ON_UPDATE);
        updateCopies();

        if (current != toldFrame) {
            toldFrame = current;
            addons->emit(BB_ON_FRAME_CHANGE);
        }

        if (playing != toldPlaying) {
            toldPlaying = playing;
            addons->emit(playing ? BB_ON_PLAY : BB_ON_PAUSE);
        }

        frameTime = seconds;
        if (dirty && !filming() && (autosaveClock += seconds) > 120) {
            autosave();
        }

        const bool busy = modal.kind != Modal::None;
        modalSeen = false;
        fly.seen = false;
        faceGrab.seen = false;
        scheduler.begin();

        if (std::exchange(restyle, false)) {
            applyTheme(settings.uiScale);
            saveSettings();
        }

        if (interfaceHidden && !filming()) {
            // Nothing but the game's picture, through the film camera.
            if (!ImGui::GetIO().WantTextInput) {
                keymap.dispatch(Context::Global, false);
            }

            ImGui::GetIO().MouseDrawCursor = false;
            if (busy) {
                cancelModal();
            }

            fly = {};
            endFaceGrab(false);
            if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
                interfaceHidden = false;
            }

            drawSubtitle(ImGui::GetForegroundDrawList(), {0, 0}, ImGui::GetIO().DisplaySize);
            return requestStage();
        }

        topBar();
        ImVec2 display = ImGui::GetIO().DisplaySize;
        float top = ImGui::GetFrameHeight(), bar = scaled(24);
        ImGui::SetNextWindowPos({0, top});
        ImGui::SetNextWindowSize({display.x, display.y - top});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, kLine);

        ImGui::Begin(
            "##root",
            nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus
            | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav
        );

        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
        hovered = nullptr;
        overMarkers = false;
        float g = scaled(4);

        ImVec2 areaOrigin{g, top + g}, areaSize{display.x - 2 * g, display.y - top - bar - 2 * g};
        if (maximized) {
            maximized->position = areaOrigin;
            maximized->size = areaSize;
            drawArea(*maximized);
        } else {
            layout(*root, areaOrigin, areaSize);
        }

        // Its area is gone, or shows something else now. Left running, it would swallow every click and shortcut.
        if (busy && !modalSeen && modal.kind != Modal::None) {
            cancelModal();
        }

        const bool flew = fly.area != nullptr || faceGrab.area != nullptr;
        if (faceGrab.area && !faceGrab.seen) {
            endFaceGrab(true);
        }
        if (fly.area && !fly.seen) {
            fly = {};
        }

        statusBar({0, display.y - bar}, {display.x, bar});
        ImGui::End();

        // Keys, unless someone is typing or a dialog is open
        if (modal.kind == Modal::None && !flew && !ImGui::GetIO().WantTextInput && !ImGui::IsPopupOpen(
            "",
            ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel
            )) {
            keymap.dispatch(contextUnderMouse(), settings.digitsAsNumpad);
        }

        popups();
        contextPopups();
        addons->windows();
        manual->draw();

        if (std::string p = host.takeProblem(); !p.empty()) {
            notify(p, true);
        }

        // Notifications
        // Over the picture, and below what stands in its corner. The timeline is where people work.
        float y = bar + ImGui::GetFrameHeight() + scaled(22);
        for (size_t i = notes.size(); i-- > 0;) {
            auto& note = notes[i];
            note.age += seconds;

            float life = note.error ? 9.f : 3.5f;
            if (note.age > life) {
                notes.erase(notes.begin() + long(i));
                continue;
            }

            float opacity = std::min(1.f, (life - note.age) * 3), w = std::min(display.x * .6f, scaled(560));
            ImVec2 z = ImGui::CalcTextSize(note.text.c_str(), nullptr, false, w);
            ImDrawList* drawList = ImGui::GetForegroundDrawList();
            ImVec2 corner{(display.x - z.x) / 2 - scaled(12), y};

            drawList->AddRectFilled(
                corner,
                {corner.x + z.x + scaled(24), corner.y + z.y + scaled(12)},
                alpha(
                    note.error ? IM_COL32(0x7c, 0x26, 0x26, 245) : IM_COL32(0x16, 0x17, 0x19, 240),
                    opacity
                ),
                scaled(5)
            );

            drawList->AddText(
                nullptr,
                0,
                {corner.x + scaled(12), corner.y + scaled(6)},
                alpha(kText, opacity),
                note.text.c_str(),
                nullptr,
                w
            );

            y = corner.y + z.y + scaled(18);
        }

        for (auto& f : std::exchange(deferred, {})) {
            f();
        }

        requestStage();
    }
}   // namespace bb
