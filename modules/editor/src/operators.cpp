// Every command: its name, its default shortcut, and what it does.
#include "blenderborn/editor/editor.h"

#include <filesystem>
#include <utility>

#include "blenderborn/io/project.h"
#include "each_key.h"
#include "manual.h"
#include "ui.h"

namespace bb {
    using namespace ui;

    namespace {
        using Where = Context;
        constexpr int kShift = ImGuiMod_Shift, kCtrl = ImGuiMod_Ctrl, kAlt = ImGuiMod_Alt;
    }   // namespace

    void Editor::registerOperators() {
        registerPlaybackOperators();
        registerFileOperators();
        registerViewportOperators();
        registerKeyOperators();
    }

    void Editor::registerPlaybackOperators() {
        auto& shortcuts = keymap;

        shortcuts.add(
            "play",
            "Play / pause",
            Where::Global,
            ImGuiKey_Space,
            [this] {
                playing = !playing;
                reverse = false;
                if (!playing) {
                    setFrame(std::round(current));
                }
            }
        );

        shortcuts.add(
            "play_reverse",
            "Play backwards",
            Where::Global,
            kCtrl | kShift | ImGuiKey_Space,
            [this] {
                playing = !playing;
                reverse = true;
            }
        );

        shortcuts.add(
            "frame_prev",
            "Previous frame",
            Where::Global,
            ImGuiKey_LeftArrow,
            [this] {
                setFrame(std::round(current) - 1);
            },
            true
        );

        shortcuts.add(
            "frame_next",
            "Next frame",
            Where::Global,
            ImGuiKey_RightArrow,
            [this] { setFrame(std::round(current) + 1); },
            true
        );

        shortcuts.add(
            "key_next",
            "Jump to next keyframe",
            Where::Global,
            ImGuiKey_UpArrow,
            [this] { jumpKey(1); },
            true
        );

        shortcuts.add(
            "key_prev",
            "Jump to previous keyframe",
            Where::Global,
            ImGuiKey_DownArrow,
            [this] {
                jumpKey(-1);
            },
            true
        );

        shortcuts.add(
            "frame_first",
            "Jump to start",
            Where::Global,
            kShift | ImGuiKey_LeftArrow,
            [this] {
                setFrame(float(document.start));
            }
        );

        shortcuts.add(
            "frame_last",
            "Jump to end",
            Where::Global,
            kShift | ImGuiKey_RightArrow,
            [this] {
                setFrame(float(document.end));
            }
        );

        shortcuts.add(
            "range_start",
            "Set start frame here",
            Where::Global,
            kCtrl | ImGuiKey_Home,
            [this] {
                edit("Set start frame");
                document.start = std::min(int(current), document.end);
            }
        );

        shortcuts.add(
            "range_end",
            "Set end frame here",
            Where::Global,
            kCtrl | ImGuiKey_End,
            [this] {
                edit("Set end frame");
                document.end = std::max(int(current), document.start);
            }
        );
    }

    void Editor::registerFileOperators() {
        auto& shortcuts = keymap;

        shortcuts.add(
            "new",
            "New project",
            Where::Global,
            kCtrl | ImGuiKey_N,
            [this] {
                pendingOpen = "*new"; openConfirm = true;
            }
        );

        shortcuts.add(
            "open",
            "Open or import...",
            Where::Global,
            kCtrl | ImGuiKey_O,
            [this] {
                fileMode = FileMode::Open;
            }
        );

        shortcuts.add(
            "save",
            "Save project",
            Where::Global,
            kCtrl | ImGuiKey_S,
            [this] {
                if (path.empty()) {
                    fileMode = FileMode::Save;
                } else {
                    saveAs(path);
                }
            }
        );

        shortcuts.add(
            "save_as",
            "Save project as...",
            Where::Global,
            kCtrl | kShift | ImGuiKey_S,
            [this] {
                fileMode = FileMode::Save;
            }
        );

        shortcuts.add(
            "import_obj",
            "Import OBJ as a shape...",
            Where::Global,
            0,
            [this] {
                fileMode = FileMode::Obj;
            }
        );

        shortcuts.add(
            "load_skeleton",
            "Use another skeleton.hkx...",
            Where::Global,
            0,
            [this] {
                fileMode = FileMode::Skeleton;
            }
        );

        shortcuts.add("share", "Save a copy to share...", Where::Global, 0, [this] { fileMode = FileMode::Share; });
        shortcuts.add(
            "play_here",
            "Move the film to where I stand",
            Where::Global,
            0,
            [this] {
                edit("Move the film");
                playHere();
            }
        );

        shortcuts.add(
            "go_there",
            "Go to where the film was set up",
            Where::Global,
            0,
            [this] {
                if (!filmIsElsewhere()) {
                    return notify("You are there already.");
                }
                travelTo({document.stagePlace, document.stageName, document.stageOrigin, document.stageHeading});
            }
        );

        shortcuts.add(
            "go_back",
            "Go back to where I was",
            Where::Global,
            0,
            [this] {
                if (cameFrom.name.empty() && cameFrom.area.empty()) {
                    return notify("You have not gone anywhere from here.");
                }

                travelTo(Place(cameFrom));
                if (wantsQuit) {
                    cameFrom = {};
                }
            }
        );

        shortcuts.add(
            "add_sound",
            "Add a sound or voice file...",
            Where::Global,
            0,
            [this] {
                fileMode = FileMode::Sound;
                soundForSelected = false;
            }
        );

        shortcuts.add(
            "find_lines",
            "Find what an actor says in the game",
            Where::Global,
            0,
            [this] {
                deferred.push_back(
                    [this] {
                        openDialogue();
                    }
                );
            }
        );

        shortcuts.add("add_line", "Add a line to be said", Where::Global, 0, [this] { addLine(); });
        shortcuts.add(
            "export",
            "Export animation...",
            Where::Global,
            kCtrl | ImGuiKey_E,
            [this] {
                openExport = true;
            }
        );

        shortcuts.add("bake", "Render film...", Where::Global, kCtrl | ImGuiKey_F12, [this] { openBake = true; });
        shortcuts.add(
            "clear_camera",
            "Remove all camera keys",
            Where::Global,
            0,
            [this] {
                if (document.camera.empty()) {
                    return notify("There are no camera keys.");
                }

                edit("Remove all camera keys");
                document.camera.clear();
                notify("Camera keys removed. Turn a view and key the camera to it.");
            }
        );

        shortcuts.add(
            "record_replay",
            "Record a replay of the game",
            Where::Global,
            0,
            [this] {
                wantsReplay = true;
            }
        );

        shortcuts.add("close", "Back to the game", Where::Global, 0, [this] { wantsQuit = true; });
        shortcuts.add(
            "hide_ui",
            "Hide the interface",
            Where::Global,
            kCtrl | kAlt | ImGuiKey_Space,
            [this] {
                interfaceHidden = !interfaceHidden;
            }
        );

        shortcuts.add(
            "undo",
            "Undo",
            Where::Global,
            kCtrl | ImGuiKey_Z,
            [this] {
                const std::string what = history.undoLabel();
                if (history.undo(document)) {
                    pending.clear();
                    pendingShapes.clear();
                    changed();
                    std::erase_if(notes, [](const Note& note) { return note.text.starts_with("Undone: "); });
                    notify("Undone: " + what);
                }
            },
            true
        );

        shortcuts.add(
            "redo",
            "Redo",
            Where::Global,
            kCtrl | kShift | ImGuiKey_Z,
            [this] {
                if (history.redo(document)) {
                    pending.clear();
                    pendingShapes.clear();
                    changed();
                }
            },
            true
        );

        shortcuts.add(
            "world_living",
            "Let grass, wind and water move, or hold them",
            Where::Global,
            0,
            [this] {
                settings.world = settings.world == 1 ? 0 : 1;

                notify(settings.world ? "Grass, wind and water move. Characters wait." : "The world stands still.");
            }
        );

        shortcuts.add(
            "addon_prefs",
            "Add-ons...",
            Where::Global,
            0,
            [this] {
                openPreferences = true; preferencesTab = 2;
            }
        );

        shortcuts.add(
            "search",
            "Search commands",
            Where::Global,
            ImGuiKey_F3,
            [this] {
                openSearch = true; search.clear();
            }
        );

        shortcuts.add("manual", "Manual", Where::Global, ImGuiKey_F1, [this] { openManual(); });
        shortcuts.add("getting_started", "Getting started", Where::Global, 0, [this] { openSplash = true; });
        shortcuts.add(
            "prefs",
            "Preferences",
            Where::Global,
            kCtrl | ImGuiKey_Comma,
            [this] {
                openPreferences = true;
            }
        );

        shortcuts.add(
            "maximize",
            "Maximize area",
            Where::Global,
            kCtrl | ImGuiKey_Space,
            [this] {
                auto* area = hovered; deferred.push_back(
                    [this, area] {
                        maximized = maximized ? nullptr : area;
                    }
                );
            }
        );

        shortcuts.add(
            "frames_back",
            "Ten frames back",
            Where::Global,
            kShift | ImGuiKey_DownArrow,
            [this] {
                setFrame(std::round(current) - 10);
            },
            true
        );

        shortcuts.add(
            "frames_on",
            "Ten frames on",
            Where::Global,
            kShift | ImGuiKey_UpArrow,
            [this] {
                setFrame(std::round(current) + 10);
            },
            true
        );

        shortcuts.add(
            "second_back",
            "One second back",
            Where::Global,
            kCtrl | ImGuiKey_LeftArrow,
            [this] {
                setFrame(std::round(current - document.fps));
            },
            true
        );

        shortcuts.add(
            "second_on",
            "One second on",
            Where::Global,
            kCtrl | ImGuiKey_RightArrow,
            [this] {
                setFrame(std::round(current + document.fps));
            },
            true
        );

        shortcuts.add("rename", "Rename", Where::Global, ImGuiKey_F2, [this] { startRename(); });
    }

    void Editor::registerViewportOperators() {
        auto& shortcuts = keymap;

        shortcuts.add("add_menu", "Add...", Where::View3D, kShift | ImGuiKey_A, [this] { openAdd = true; });
        shortcuts.add("move", "Move", Where::View3D, ImGuiKey_G, [this] { beginTransform(Modal::Move); });
        shortcuts.add("rotate", "Rotate", Where::View3D, ImGuiKey_R, [this] { beginTransform(Modal::Rotate); });
        shortcuts.add("scale", "Scale", Where::View3D, ImGuiKey_S, [this] { beginTransform(Modal::Scale); });

        shortcuts.add(
            "clear_loc",
            "Clear location",
            Where::View3D,
            kAlt | ImGuiKey_G,
            [this] {
                clearTransform(KeyLoc);
            }
        );

        shortcuts.add(
            "clear_rot",
            "Clear rotation",
            Where::View3D,
            kAlt | ImGuiKey_R,
            [this] {
                clearTransform(KeyRot);
            }
        );

        shortcuts.add(
            "clear_scale",
            "Clear scale",
            Where::View3D,
            kAlt | ImGuiKey_S,
            [this] {
                clearTransform(KeyScl);
            }
        );

        shortcuts.add("insert_key", "Insert keyframe", Where::Global, ImGuiKey_I, [this] { insertKeys(KeyAll); });
        shortcuts.add(
            "delete_key",
            "Delete keyframe on this frame",
            Where::Global,
            kAlt | ImGuiKey_I,
            [this] {
                edit("Delete keyframe");
                for (auto& track : document.tracks) {
                    if (movesWithFace(track) || (track.isShape ? Document::belongs(
                        track,
                        activeShape
                                                 ) : selected.count(track.target) > 0)) {
                        for (auto& c : track.curves) {
                            std::erase_if(c.keys, [&](Key& key) { return std::fabs(key.frame - current) < .01f; });
                            c.updateHandles();
                        }
                    }
                }

                document.removeEmptyTracks();
            }
        );

        shortcuts.add(
            "select_all",
            "Select all bones",
            Where::View3D,
            ImGuiKey_A,
            [this] {
                for (auto& bone : document.skeleton.bones) {
                    if (!bone.extra) {
                        selected.insert(bone.name);
                    }
                }

                ++revision;
            }
        );

        shortcuts.add(
            "select_all2",
            "Select all bones (alternate)",
            Where::View3D,
            kCtrl | ImGuiKey_A,
            [this] {
                run("select_all");
            }
        );

        shortcuts.add(
            "select_invert",
            "Invert the selection",
            Where::View3D,
            kCtrl | ImGuiKey_I,
            [this] {
                std::set<std::string> was = std::exchange(selected, {});
                for (auto& bone : document.skeleton.bones) {
                    if (bone.name != kPlaceBone && !bone.extra && !was.count(bone.name)) {
                        selected.insert(bone.name);
                    }
                }

                active = selected.empty() ? "" : *selected.begin();
                activeShape.clear();
                ++revision;
            }
        );

        shortcuts.add(
            "select_none",
            "Deselect all",
            Where::View3D,
            kAlt | ImGuiKey_A,
            [this] {
                selectBone("", false);
            }
        );

        shortcuts.add(
            "select_parent",
            "Select parent bone",
            Where::View3D,
            kShift | ImGuiKey_P,
            [this] {
                int i = document.skeleton.find(active);
                if (i >= 0 && document.skeleton.bones[size_t(i)].parent >= 0) {
                    selectBone(document.skeleton.bones[size_t(document.skeleton.bones[size_t(i)].parent)].name, false);
                }
            }
        );

        shortcuts.add(
            "select_up",
            "Go to the parent bone",
            Where::View3D,
            ImGuiKey_LeftBracket,
            [this] { run("select_parent"); },
            true
        );

        shortcuts.add(
            "select_down",
            "Go to the child bone",
            Where::View3D,
            ImGuiKey_RightBracket,
            [this] {
                int i = document.skeleton.find(active);
                for (size_t c = 0; i >= 0 && c < document.skeleton.bones.size(); ++c) {
                    if (document.skeleton.bones[c].parent == i) {
                        return selectBone(document.skeleton.bones[c].name, false);
                    }
                }
            },
            true
        );

        shortcuts.add(
            "select_limb",
            "Select everything below",
            Where::View3D,
            kShift | ImGuiKey_RightBracket,
            [this] {
                std::vector<char> in(document.skeleton.bones.size());
                for (size_t i = 0; i < in.size(); ++i) {
                    auto& b = document.skeleton.bones[i];
                    in[i] = selected.count(b.name) || (b.parent >= 0 && in[size_t(b.parent)]);
                    if (in[i]) {
                        selected.insert(b.name);
                    }
                }

                ++revision;
            }
        );

        shortcuts.add(
            "breakdown",
            "Breakdown: a pose between the keys around it",
            Where::View3D,
            kShift | ImGuiKey_E,
            [this] {
                beginSlide(Modal::Breakdown);
            }
        );

        shortcuts.add(
            "push_pose",
            "Push the pose: exaggerate it",
            Where::View3D,
            kCtrl | ImGuiKey_E,
            [this] {
                beginSlide(Modal::Push);
            }
        );

        shortcuts.add(
            "relax_pose",
            "Relax the pose: ease it towards its neighbors",
            Where::View3D,
            kAlt | ImGuiKey_E,
            [this] {
                beginSlide(Modal::Relax);
            }
        );

        shortcuts.add(
            "blend_pose",
            "Blend the pose to the key before or after",
            Where::View3D,
            kShift | kAlt | ImGuiKey_E,
            [this] {
                beginSlide(Modal::Blend);
            }
        );

        shortcuts.add(
            "select_mirror",
            "Select mirrored bone",
            Where::View3D,
            kCtrl | kShift | ImGuiKey_M,
            [this] {
                std::set<std::string> members;
                for (auto& b : selected) {
                    if (int i = document.skeleton.find(b); i >= 0) {
                        members.insert(document.skeleton.bones[size_t(document.skeleton.mirrorOf(i))].name);
                    }
                }

                selected = members;
                active = members.empty() ? "" : *members.begin();
                ++revision;
            }
        );

        shortcuts.add(
            "copy_pose",
            "Copy pose",
            Where::View3D,
            kCtrl | ImGuiKey_C,
            [this] {
                clipboard.clear();
                Pose pose = currentPose();
                for (size_t i = 0; i < pose.size(); ++i) {
                    if (selected.empty() || selected.count(document.skeleton.bones[i].name)) {
                        clipboard[document.skeleton.bones[i].name] = pose[i];
                    }
                }

                notify("Copied " + std::to_string(clipboard.size()) + " bones");
            }
        );

        shortcuts.add(
            "paste_pose",
            "Paste pose",
            Where::View3D,
            kCtrl | ImGuiKey_V,
            [this] {
                if (clipboard.empty()) {
                    return;
                }
                pending = clipboard;
                commitPending(KeyLoc | KeyRot, "Paste pose");
            }
        );

        shortcuts.add(
            "paste_flipped",
            "Paste pose flipped",
            Where::View3D,
            kCtrl | kShift | ImGuiKey_V,
            [this] {
                if (clipboard.empty()) {
                    return;
                }

                Pose pose = currentPose();
                for (auto& [n, t] : clipboard) {
                    if (int i = document.skeleton.find(n); i >= 0) {
                        pose[size_t(i)] = t;
                    }
                }

                Pose wanted = mirrorPose(document.skeleton, pose);
                for (auto& [n, t] : clipboard) {
                    if (int i = document.skeleton.find(n); i >= 0) {
                        int o = document.skeleton.mirrorOf(i);
                        pending[document.skeleton.bones[size_t(o)].name] = wanted[size_t(o)];
                    }
                }

                commitPending(KeyLoc | KeyRot, "Paste flipped pose");
            }
        );

        shortcuts.add(
            "view_front",
            "Front view (character's face)",
            Where::View3D,
            ImGuiKey_Keypad1,
            [this] {
                setView("Front", 180, 0, true);
            }
        );

        shortcuts.add(
            "view_back",
            "Back view",
            Where::View3D,
            kCtrl | ImGuiKey_Keypad1,
            [this] {
                setView("Back", 0, 0, true);
            }
        );

        shortcuts.add(
            "view_right",
            "Right view",
            Where::View3D,
            ImGuiKey_Keypad3,
            [this] {
                setView("Right", 90, 0, true);
            }
        );

        shortcuts.add(
            "view_left",
            "Left view",
            Where::View3D,
            kCtrl | ImGuiKey_Keypad3,
            [this] {
                setView("Left", -90, 0, true);
            }
        );

        shortcuts.add(
            "view_top",
            "Top view",
            Where::View3D,
            ImGuiKey_Keypad7,
            [this] {
                setView("Top", 180, 90, true);
            }
        );

        shortcuts.add(
            "view_ortho",
            "Toggle perspective / orthographic",
            Where::View3D,
            ImGuiKey_Keypad5,
            [this] {
                if (!lastView) {
                    return;
                }

                leaveCamera(lastView->view);
                lastView->view.camera.ortho = !lastView->view.camera.ortho;
                lastView->view.label = lastView->view.camera.ortho ? "User Orthographic" : "User Perspective";
            }
        );

        shortcuts.add(
            "view_camera",
            "Look through the camera",
            Where::View3D,
            ImGuiKey_Keypad0,
            [this] {
                if (!lastView) {
                    return;
                }

                if (lastView->view.renderCamera) {
                    leaveCamera(lastView->view);
                } else {
                    lastView->view.renderCamera = true;
                }
            }
        );

        shortcuts.add(
            "camera_key",
            "Key the camera to this view",
            Where::View3D,
            kCtrl | kAlt | ImGuiKey_Keypad0,
            [this] {
                if (!lastView) {
                    return;
                }

                edit("Key camera");
                Camera view =
                    lastView->view.renderCamera ? document.evaluateCamera(current) : lastView->view.camera.physical();
                std::erase_if(document.camera, [&](auto& q) { return std::fabs(q.frame - current) < .01f; });
                document.camera.push_back({current, view});
                document.sortMarkers();
                notify("Camera keyed at frame " + std::to_string(int(current)));
            }
        );

        shortcuts.add(
            "fly",
            "Fly the view with W A S D",
            Where::View3D,
            ImGuiKey_F,
            [this] {
                if (!lastView || filming()) {
                    return;
                }

                fly = {};
                fly.area = lastView;
                fly.before = lastView->view;
            }
        );

        shortcuts.add(
            "face_handles",
            "Take hold of the face",
            Where::View3D,
            kCtrl | ImGuiKey_F,
            [this] {
                toggleFace();
            }
        );

        shortcuts.add(
            "bring_here",
            "Bring the actor into view",
            Where::View3D,
            kShift | ImGuiKey_F,
            [this] {
                bringIntoView();
            }
        );

        shortcuts.add(
            "frame_selected",
            "Frame selected",
            Where::View3D,
            ImGuiKey_KeypadDecimal,
            [this] {
                frameSelection(false);
            }
        );

        shortcuts.add("frame_all", "Frame all", Where::View3D, ImGuiKey_Home, [this] { frameSelection(true); });
        shortcuts.add(
            "onion",
            "Toggle onion skins",
            Where::View3D,
            kShift | ImGuiKey_O,
            [this] {
                if (lastView) {
                    lastView->view.onion = !lastView->view.onion;
                }
            }
        );

        shortcuts.add(
            "delete_shape",
            "Delete shape",
            Where::View3D,
            ImGuiKey_X,
            [this] {
                int i = document.shapeIndex(activeShape);
                if (i < 0) {
                    return notify("Select a shape to delete it. Bones belong to the skeleton.");
                }

                edit("Delete shape");
                std::erase_if(document.tracks, [&](Track& track) { return Document::belongs(track, activeShape); });
                document.shapes.erase(document.shapes.begin() + i);
                activeShape.clear();
            }
        );

        shortcuts.add(
            "delete_shape2",
            "Delete shape (alternate)",
            Where::View3D,
            ImGuiKey_Delete,
            [this] {
                run("delete_shape");
            }
        );

        shortcuts.add(
            "duplicate_shape",
            "Duplicate shape",
            Where::View3D,
            kShift | ImGuiKey_D,
            [this] {
                duplicateShape();
            }
        );

        shortcuts.add(
            "hide_shape",
            "Hide or show shape",
            Where::View3D,
            ImGuiKey_H,
            [this] {
                int i = document.shapeIndex(activeShape);
                if (i < 0) {
                    return notify("Select a prop or light to hide it.");
                }

                edit("Visibility");
                showShape(size_t(i), document.evaluateLook(size_t(i), current).shown < .5f);
            }
        );

        shortcuts.add(
            "show_shapes",
            "Show all shapes",
            Where::View3D,
            kAlt | ImGuiKey_H,
            [this] {
                edit("Show all"); for (auto& shape : document.shapes) {
                    shape.visible = true;
                }
            }
        );

        auto addShape = [this](ShapeKind kind, const char* base) {
            edit("Add shape");
            Shape shape;
            shape.kind = kind;
            shape.name = base;

            for (int n = 2; document.shapeIndex(shape.name) >= 0; ++n) {
                shape.name = std::string(base) + " " + std::to_string(n);
            }

            const Vec3 by = document.activeCast >= 0 ? currentPose()[0].translation : Vec3{};   // next to the active actor
            shape.base.translation = by + Vec3{50, 40, 16};
            shape.base.scale = {32, 32, 32};

            if (kind == ShapeKind::Light) {
                shape.base.translation = by + Vec3{60, 60, 130};
                shape.base.scale = {300, 300, 300};

                shape.color = {1, .85f, .68f};
            }

            if (kind == ShapeKind::Rope) {
                shape.base.translation = by + Vec3{0, 0, 320};
                shape.base.scale = {2.5f, 2.5f, 260};

                shape.color = {.38f, .29f, .19f};
                if (document.activeCast >= 0) {   // tied to the selected bone, or the right hand
                    shape.ropeActor = document.activeName();

                    shape.ropeBone = document.skeleton.find(active) > 0 ? active : "NPC R Hand [RHnd]";
                    const Pose pose = document.skeleton.toWorld(currentPose());

                    if (int b = document.skeleton.find(shape.ropeBone); b >= 0) {
                        shape.base.scale.z = std::max(
                            20.f,
                            length(pose[size_t(b)].translation - shape.base.translation)
                        );
                    } else {
                        shape.ropeActor.clear();
                        shape.ropeBone.clear();
                    }
                }
            }

            document.shapes.push_back(shape);
            activeShape = shape.name;
            selected.clear();
            active.clear();
        };

        shortcuts.add("add_rope", "Add rope", Where::Global, 0, [ = ] { addShape(ShapeKind::Rope, "Rope"); });
        shortcuts.add("add_box", "Add box", Where::Global, 0, [ = ] { addShape(ShapeKind::Box, "Box"); });
        shortcuts.add("add_plane", "Add plane", Where::Global, 0, [ = ] { addShape(ShapeKind::Plane, "Plane"); });
        shortcuts.add("add_sphere", "Add sphere", Where::Global, 0, [ = ] { addShape(ShapeKind::Sphere, "Sphere"); });
        shortcuts.add("add_light", "Add light", Where::Global, 0, [ = ] { addShape(ShapeKind::Light, "Light"); });

        shortcuts.add(
            "camera_cut",
            "Cut the camera to this view",
            Where::View3D,
            kCtrl | kShift | ImGuiKey_B,
            [this] {
                run("camera_key");
                for (auto& cameraKey : document.camera) {
                    if (std::fabs(cameraKey.frame - current) < .01f) {
                        cameraKey.cut = true;
                    }
                }
            }
        );

        shortcuts.add(
            "add_cylinder",
            "Add cylinder",
            Where::Global,
            0,
            [ = ] {
                addShape(ShapeKind::Cylinder, "Cylinder");
            }
        );
    }

    void Editor::registerKeyOperators() {
        auto& shortcuts = keymap;

        shortcuts.add("keys_move", "Move keys", Where::Keys, ImGuiKey_G, [this] { beginKeyModal(Modal::KeyMove); });
        shortcuts.add(
            "keys_scale",
            "Scale keys around the playhead",
            Where::Keys,
            ImGuiKey_S,
            [this] {
                beginKeyModal(Modal::KeyScale);
            }
        );

        shortcuts.add(
            "keys_extend",
            "Extend keys after the playhead",
            Where::Keys,
            ImGuiKey_E,
            [this] {
                beginKeyModal(Modal::KeyExtend);
            }
        );

        shortcuts.add(
            "keys_duplicate",
            "Duplicate keys",
            Where::Keys,
            kShift | ImGuiKey_D,
            [this] {
                if (!anyKeySelected()) {
                    return;
                }

                Document before = document;
                auto dup = [](auto& items) {
                    size_t n = items.size();
                    for (size_t i = 0; i < n; ++i) {
                        if (items[i].selected) {
                            auto c = items[i];
                            items[i].selected = false;
                            items.push_back(c);
                        }
                    }
                };

                for (auto& track : document.tracks) {
                    for (auto& c : track.curves) {
                        dup(c.keys);
                    }
                }

                dup(document.markers);
                dup(document.vfx);
                dup(document.sounds);
                dup(document.camera);
                beginKeyModal(Modal::KeyMove);
                modal.before = before;
            }
        );

        shortcuts.add("keys_delete", "Delete keys", Where::Keys, ImGuiKey_X, [this] { deleteSelectedKeys(); });
        shortcuts.add(
            "keys_delete2",
            "Delete keys (alternate)",
            Where::Keys,
            ImGuiKey_Delete,
            [this] {
                deleteSelectedKeys();
            }
        );

        shortcuts.add(
            "keys_all",
            "Select all keys",
            Where::Keys,
            ImGuiKey_A,
            [this] {
                eachKey(
                    [](float&, bool& s, Key*) {
                        s = true;
                    }
                );
            }
        );

        shortcuts.add(
            "keys_all2",
            "Select all keys (alternate)",
            Where::Keys,
            kCtrl | ImGuiKey_A,
            [this] {
                run("keys_all");
            }
        );

        shortcuts.add(
            "keys_invert",
            "Invert key selection",
            Where::Keys,
            kCtrl | ImGuiKey_I,
            [this] {
                selectKeys(
                    [](float, bool on) {
                        return !on;
                    }
                );
            }
        );

        shortcuts.add(
            "keys_before",
            "Select keys before the playhead",
            Where::Keys,
            ImGuiKey_LeftBracket,
            [this] {
                selectKeys(
                    [this](float f, bool) {
                        return f <= current + .01f;
                    }
                );
            }
        );

        shortcuts.add(
            "keys_after",
            "Select keys after the playhead",
            Where::Keys,
            ImGuiKey_RightBracket,
            [this] {
                selectKeys(
                    [this](float f, bool) {
                        return f >= current - .01f;
                    }
                );
            }
        );

        shortcuts.add(
            "keys_column",
            "Select every key on this frame",
            Where::Keys,
            ImGuiKey_K,
            [this] {
                selectKeys(
                    [this](float f, bool) {
                        return std::fabs(f - current) < .5f;
                    }
                );
            }
        );

        shortcuts.add("keys_copy", "Copy keys", Where::Keys, kCtrl | ImGuiKey_C, [this] { copyKeys(); });
        shortcuts.add(
            "keys_paste",
            "Paste keys at the playhead",
            Where::Keys,
            kCtrl | ImGuiKey_V,
            [this] {
                pasteKeys();
            }
        );

        shortcuts.add(
            "keys_snap",
            "Snap keys to whole frames",
            Where::Keys,
            kShift | ImGuiKey_S,
            [this] {
                retime(
                    "Snap keys",
                    [](float f) {
                        return std::round(f);
                    }
                );
            }
        );

        shortcuts.add(
            "keys_mirror",
            "Mirror keys around the playhead",
            Where::Keys,
            kCtrl | ImGuiKey_M,
            [this] {
                retime(
                    "Mirror keys",
                    [this](float f) {
                        return 2 * std::round(current) - f;
                    }
                );
            }
        );

        shortcuts.add(
            "keys_goto",
            "Jump to the selected keys",
            Where::Keys,
            kCtrl | ImGuiKey_G,
            [this] {
                double sum = 0;
                int count = 0;
                eachKey(
                    [&](float& f, bool& on, Key*) {
                        if (on) {
                            sum += double(f);
                            ++count;
                        }
                    }
                );

                if (count) {
                    setFrame(std::round(float(sum / count)));
                }
            }
        );

        shortcuts.add(
            "keys_view",
            "Zoom to the selected keys",
            Where::Keys,
            ImGuiKey_KeypadDecimal,
            [this] {
                float low = 1e9f, high = -1e9f;
                eachKey(
                    [&](float& f, bool& on, Key*) {
                        if (on) {
                            low = std::min(low, f);
                            high = std::max(high, f);
                        }
                    }
                );

                if (!hovered || low > high) {
                    return;
                }

                const float pad = std::max(4.f, (high - low) * .1f);
                hovered->keys.firstFrame = low - pad;
                hovered->keys.lastFrame = high + pad;
            }
        );

        shortcuts.add(
            "keys_center",
            "Center the playhead",
            Where::Keys,
            ImGuiKey_Keypad0,
            [this] {
                if (!hovered) {
                    return;
                }

                const float half = (hovered->keys.lastFrame - hovered->keys.firstFrame) / 2;
                hovered->keys.firstFrame = current - half;
                hovered->keys.lastFrame = current + half;
            }
        );

        shortcuts.add("keys_none", "Deselect all keys", Where::Keys, kAlt | ImGuiKey_A, [this] { deselectKeys(); });
        shortcuts.add(
            "keys_interp",
            "Set interpolation...",
            Where::Keys,
            ImGuiKey_T,
            [this] {
                openInterpolation = true;
            }
        );

        shortcuts.add(
            "keys_handles",
            "Toggle automatic / free handles",
            Where::Keys,
            ImGuiKey_V,
            [this] {
                edit("Handle type");
                for (auto& track : document.tracks) {
                    for (auto& curve : track.curves) {
                        for (auto& key : curve.keys) {
                            if (key.selected) {
                                key.handle = key.handle == Handle::Auto ? Handle::Free : Handle::Auto;
                            }
                        }

                        curve.updateHandles();
                    }
                }
            }
        );

        shortcuts.add(
            "strip_split",
            "Split effects and sounds at the playhead",
            Where::Keys,
            kCtrl | ImGuiKey_K,
            [this] {
                splitStrips();
            }
        );

        shortcuts.add(
            "speaker",
            "Who says it",
            Where::Keys,
            ImGuiKey_W,
            [this] {
                bool any = false;
                eachSound("*", [&](SoundCue&) { any = true; });
                if (!any) {
                    return notify("Click a line or a sound on the timeline first.");
                }

                openSpeaker = true;
            }
        );

        shortcuts.add(
            "strip_mute",
            "Mute or unmute effects and sounds",
            Where::Keys,
            ImGuiKey_H,
            [this] {
                bool any = false, all = true;
                auto each = [&](auto&& action) {
                    for (auto& effect : document.vfx) {
                        if (effect.selected) {
                            action(effect.muted);
                        }
                    }

                    for (auto& cue : document.sounds) {
                        if (cue.selected) {
                            action(cue.muted);
                        }
                    }
                };

                each([&](bool& m) { any = true; all &= m; });
                if (!any) {
                    return notify("Select an effect or a sound first.");
                }

                edit(all ? "Unmute" : "Mute");
                each([&](bool& m) { m = !all; });
            }
        );

        shortcuts.add(
            "range_selected",
            "Start and End around the selection",
            Where::Keys,
            ImGuiKey_P,
            [this] {
                float low = 1e9f, high = -1e9f;
                eachKey(
                    [&](float& f, bool& on, Key*) {
                        if (on) {
                            low = std::min(low, f);
                            high = std::max(high, f);
                        }
                    }
                );

                for (auto& effect : document.vfx) {
                    if (effect.selected) {
                        high = std::max(high, effect.frame + effect.duration);
                    }
                }

                for (auto& cue : document.sounds) {
                    if (cue.selected) {
                        high = std::max(high, cue.frame + cue.seconds() * document.fps);
                    }
                }

                if (low > high) {
                    return notify("Select what should be inside first.");
                }

                edit("Frame range");
                document.start = int(std::floor(low));

                document.end = std::max(document.start + 1, int(std::ceil(high)));
            }
        );

        shortcuts.add(
            "keys_fit",
            "Show all keys",
            Where::Keys,
            ImGuiKey_Home,
            [this] {
                if (hovered) {
                    hovered->keys.fit = true;
                }
            }
        );

        shortcuts.add(
            "marker_add",
            "Add note or event",
            Where::Keys,
            ImGuiKey_M,
            [this] {
                edit("Add marker");
                deselectKeys();
                document.markers.push_back({current, "Note", MarkerKind::Note, true});
                document.sortMarkers();
            }
        );

        shortcuts.add(
            "weather_change",
            "Change the weather here",
            Where::Global,
            0,
            [this] {
                const Marker* now = nullptr;
                for (auto& marker : document.markers) {
                    if (marker.kind == MarkerKind::Weather && (!now || marker.frame <= current)) {
                        now = &marker;
                    }
                }

                if (!now) {
                    return notify("Choose a weather first, in Properties under World.");
                }
                if (now->frame == current) {
                    return notify("The weather already changes on this frame. Choose which one in Properties.");
                }

                Marker next = *now;
                edit("Change weather");
                deselectKeys();
                next.frame = current;
                next.selected = true;
                document.markers.push_back(next);
                document.sortMarkers();
                ++revision;
                notify("Choose the new weather in Properties");
            }
        );
    }
}   // namespace bb
