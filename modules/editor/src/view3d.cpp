// The 3D Viewport: shows the game's picture, with navigation, picking, gizmos and the G/R/S operators.
#include "blenderborn/editor/editor.h"

#include <utility>
#include <cstring>
#include <map>

#include "ui.h"

namespace bb {
    using namespace ui;

    // The film workspace shows the camera's picture bare. Once you fly away from it, it is a viewport to work in.
    void Editor::leaveCamera(ViewState& view) {
        if (view.renderCamera && !view.overlays) {
            view.bones = view.gizmo = view.overlays = true;
        }
        view.renderCamera = false;
    }

    void Editor::setView(const char* label, float yaw, float pitch, bool ortho) {
        if (!lastView) {
            return;
        }

        auto& view = lastView->view;
        leaveCamera(view);
        view.label = label;
        view.camera.yaw = yaw;
        view.camera.pitch = pitch;
        view.camera.ortho = ortho;
    }

    void Editor::frameSelection(bool all) {
        if (!lastView) {
            return;
        }

        Pose pose = document.skeleton.toWorld(currentPose());
        Vec3 low{1e9f, 1e9f, 1e9f}, high = -low;

        for (size_t i = 0; i < pose.size(); ++i) {
            if (all ? !document.skeleton.bones[i].extra : selected.count(document.skeleton.bones[i].name) > 0) {
                for (int k = 0; k < 3; ++k) {
                    low[k] = std::min(low[k], pose[i].translation[k]);
                    high[k] = std::max(high[k], pose[i].translation[k]);
                }
            }
        }

        if (int i = document.shapeIndex(activeShape); i >= 0 && !all) {
            const Transform at = document.evaluateShape(size_t(i), current, &pose);
            low = high = at.translation;

            if (document.shapes[size_t(i)].kind != ShapeKind::Light
                && document.shapes[size_t(i)].kind != ShapeKind::Rope) {
                Vec3 from, to;
                document.shapes[size_t(i)].bounds(from, to);
                low = {1e9f, 1e9f, 1e9f};
                high = -low;

                for (int c = 0; c < 8; ++c) {
                    const Vec3 p = at.apply({c & 1 ? to.x : from.x, c & 2 ? to.y : from.y, c & 4 ? to.z : from.z});
                    for (int k = 0; k < 3; ++k) {
                        low[k] = std::min(low[k], p[k]);
                        high[k] = std::max(high[k], p[k]);
                    }
                }
            }
        }

        if (low.x > high.x) {
            return;
        }

        lastView->view.camera.target = (low + high) * .5f;
        leaveCamera(lastView->view);
        lastView->view.camera.distance = std::max(60.f, length(high - low) * (all ? 1.75f : 2.6f));
    }

    void Editor::viewHeader(Area& area) {
        auto& view = area.view;
        auto key = [&](const char* operation) { return Keymap::name(keymap.find(operation)->key); };
        ImGui::SetNextItemWidth(scaled(134));

        if (ImGui::BeginCombo(
            "##view",
            view.renderCamera ? "Camera" : view.label.c_str(),
            ImGuiComboFlags_HeightLarge
            )) {
            struct {
                const char* name, * command;
                float yaw, pitch;
                bool ortho;
            } p[] = {{"User Perspective", "view_ortho", 130, 8, false}, {"Front", "view_front", 180, 0, true},
                {"Back", "view_back", 0, 0, true}, {"Right", "view_right", 90, 0, true},
                {"Left", "view_left", -90, 0, true}, {"Top", "view_top", 180, 90, true}};

            for (auto& preset : p) {
                if (ImGui::MenuItem(preset.name, key(preset.command).c_str())) {
                    leaveCamera(view);
                    view.label = preset.name;
                    view.camera.yaw = preset.yaw;
                    view.camera.pitch = preset.pitch;
                    view.camera.ortho = preset.ortho;
                }
            }

            if (ImGui::MenuItem(
                "Camera",
                key("view_camera").c_str()
                )) {
                view.renderCamera = true;
            }

            ImGui::EndCombo();
        }

        ImGui::SameLine();
        if (const bool on = view.bones && view.overlays; iconButton("bones", Icon::Bone, "Show bones and tools", on)) {
            view.bones = view.gizmo = view.overlays = !on;
        }

        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, view.face ? kBlue : kField);
        if (ImGui::Button("Face")) {
            deferred.push_back([this, &area] { lastView = &area; toggleFace(); });
        }

        ImGui::PopStyleColor();
        tip("Handles on the face, to drag like bones", key("face_handles").c_str());
        ImGui::SameLine();

        if (iconButton(
            "onion",
            Icon::Onion,
            "Onion skins: earlier and later moments, drawn by the game. Right-click for options",
            view.onion
            )) {
            view.onion = !view.onion;
        }

        if (ImGui::BeginPopupContextItem("onionopt")) {
            ImGui::Checkbox("Show", &view.onion);
            ImGui::SliderInt("Ghosts each way", &view.onionRange, 1, 4);
            ImGui::SliderInt(
                "Frames apart",
                &view.onionStep,
                1,
                15
            );

            ImGui::EndPopup();
        }

        ImGui::SameLine();
        if (iconButton(
            "living",
            Icon::Spark,
            "Grass, wind and water move, while characters wait",
            settings.world == 1
            )) {
            run("world_living");
        }

        ImGui::SameLine();
        if (iconButton("full", Icon::Camera, "Hide the interface and see the full picture. Esc brings it back")) {
            interfaceHidden = true;
        }
    }

    // ---------------------------------------------------------------- transform operators
    void Editor::beginTransform(Modal::Kind kind, int axis, bool drag) {
        if (!lastView || (hovered && hovered->type != EditorType::View3D)) {
            return;
        }

        if (faceHandle() >= 0 && lastView->view.face) {
            return kind == Modal::Move ? grabFace(
                *lastView,
                true
            ) : notify("Handles on the face only move. Press G, or drag them.");
        }

        if (selected.empty() && activeShape.empty()) {
            return notify("Select a bone or shape first.");
        }

        modal = {};
        modal.pose = modal.basePose = currentPose();
        playing = false;

        Pose pose = document.skeleton.toWorld(modal.pose);
        if (int i = document.shapeIndex(activeShape); i >= 0) {
            auto q = pendingShapes.find(activeShape);
            auto* track = document.track(activeShape, true);
            modal.shape = activeShape;

            modal.baseShape = q != pendingShapes.end() ? q->second : track ? track->evaluate(
                current,
                document.shapes[size_t(i)].base
            )
                : document.shapes[size_t(i)].base;

            int b = document.skeleton.find(document.shapes[size_t(i)].attachBone);
            modal.pivot = b < 0 ? modal.baseShape.translation : pose[size_t(b)].apply(modal.baseShape.translation);
            if (document.shapes[size_t(i)].attachActor != document.activeName()) {
                modal.pivot = document.evaluateShape(size_t(i), current).translation;
            }
        } else {
            int count = 0;
            for (auto& b : selected) {
                if (int j = document.skeleton.find(b); j >= 0) {
                    modal.pivot += pose[size_t(j)].translation;
                    ++count;
                }
            }

            if (!count) {
                return;
            }

            modal.pivot = modal.pivot * (1.f / float(count));
        }

        modal.kind = kind;
        modal.area = lastView;
        modal.axis = axis;
        modal.onRelease = drag;

        modal.start = ImGui::GetIO().MousePos;
    }

    // What the kinds of transform have in common while one is dragged.
    struct Editor::TransformStep {
        const Projector& projector;
        ImVec2 mouse, mouseStart;
        float slow = 1;   // Shift, for small steps
        bool typed = false;
        float number = 0;   // what was typed

        Pose pose = {}, world = {};   // from where it began, so nothing accumulates
        int shape = -1;   // a prop is moved, and no bones
        Transform transform = {}, parent = {};   // of that prop

        Vec3 axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        std::string where = {};   // the axis, for people
        Vec3 pivot = {};
        float pivotX = 0, pivotY = 0;   // on screen

        unsigned mask = 0;   // the channels that change
        char head[128] = "";
    };

    // Selected, and no bone above it is. Those below follow by themselves.
    bool Editor::leadsSelection(size_t bone) const {
        const auto& bones = document.skeleton.bones;
        if (!selected.count(bones[bone].name)) {
            return false;
        }

        for (int above = bones[bone].parent; above >= 0; above = bones[size_t(above)].parent) {
            if (selected.count(bones[size_t(above)].name)) {
                return false;
            }
        }

        return true;
    }

    // X, X again for the bone's own axis, Shift+X for the other two axes. Numbers are typed in full.
    void Editor::readTransformKeys() {
        const ImGuiIO& io = ImGui::GetIO();

        for (int i = 0; i < 3; ++i) {
            if (ImGui::IsKeyPressed(ImGuiKey(ImGuiKey_X + i), false)) {
                bool plane = io.KeyShift;
                if (modal.axis == i && modal.plane == plane) {
                    if (modal.local) {
                        modal.axis = -1;
                        modal.local = false;
                    } else {
                        modal.local = true;
                    }
                } else {
                    modal.axis = i;
                    modal.plane = plane;
                    modal.local = false;
                }
            }
        }

        for (int i = 0; i < 10; ++i) {
            if (ImGui::IsKeyPressed(
                ImGuiKey(ImGuiKey_0 + i),
                false
                ) || ImGui::IsKeyPressed(ImGuiKey(ImGuiKey_Keypad0 + i), false)) {
                modal.typed += char('0' + i);
            }
        }

        if ((ImGui::IsKeyPressed(ImGuiKey_Period, false) || ImGui::IsKeyPressed(
            ImGuiKey_KeypadDecimal,
            false
             )) && modal.typed.find('.') == std::string::npos) {
            modal.typed += '.';
        }

        if (ImGui::IsKeyPressed(ImGuiKey_Minus, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract, false)) {
            modal.typed = !modal.typed.empty() && modal.typed[0] == '-' ? modal.typed.substr(1) : "-" + modal.typed;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Backspace) && !modal.typed.empty()) {
            modal.typed.pop_back();
        }
    }

    void Editor::moveSelection(TransformStep& step) {
        const ImGuiIO& io = ImGui::GetIO();
        float pixelsPerUnit = step.projector.pixelsPerUnit(step.pivot);
        Vec3 movement = rotate(
            step.projector.rotation,
            Vec3{(step.mouse.x - step.mouseStart.x) / pixelsPerUnit,
                 -(step.mouse.y - step.mouseStart.y) / pixelsPerUnit, 0}
            ) * step.slow;

        if (modal.axis >= 0) {
            Vec3 axisDirection = step.axes[modal.axis];
            if (modal.plane) {
                movement = movement - axisDirection * dot(movement, axisDirection);
            } else {
                // Slide along the axis as it appears on screen.
                float qx, qy;
                float distance = 0;

                if (step.projector.project(step.pivot + axisDirection, qx, qy)) {
                    float ux = qx - step.pivotX, uy = qy - step.pivotY, l2 = ux * ux + uy * uy;
                    if (l2 > 1e-6f) {
                        distance = std::clamp(
                            ((step.mouse.x - step.mouseStart.x) * ux + (step.mouse.y - step.mouseStart.y) * uy) / l2,
                            -2000.f,
                            2000.f
                            ) * step.slow;
                    }
                }

                movement = axisDirection * (step.typed ? step.number : distance);
            }
        } else if (step.typed) {
            movement = Vec3{step.number, 0, 0};
        }

        if (io.KeyCtrl) {
            for (int i = 0; i < 3; ++i) {
                movement[i] = std::round(movement[i]);
            }
        }

        step.mask = KeyLoc;
        if (step.shape >= 0) {
            step.transform.translation = step.parent.inverse().apply(
                step.parent.apply(step.transform.translation)
                + movement
            );
        } else {
            for (size_t i = 0; i < step.pose.size(); ++i) {
                if (!leadsSelection(i)) {
                    continue;
                }

                const auto& n = document.skeleton.bones[i].name;
                bool limb = n.find("Hand") != n.npos || n.find("Foot") != n.npos;

                if (settings.autoIK && limb) {
                    solveTwoBoneIK(document.skeleton, step.pose, int(i), step.world[i].translation + movement);
                    step.mask = KeyRot;
                } else {
                    const int above = document.skeleton.bones[i].parent;
                    if (above < 0) {
                        step.pose[i].translation += movement;
                    } else {
                        const Vec3 wanted = step.world[i].translation + movement;
                        step.pose[i].translation = step.world[size_t(above)].inverse().apply(wanted);
                    }
                }
            }
        }

        std::snprintf(
            step.head,
            sizeof step.head,
            "Move  X %.2f  Y %.2f  Z %.2f%s",
            double(movement.x),
            double(movement.y),
            double(movement.z),
            step.where.c_str()
        );
    }

    void Editor::rotateSelection(TransformStep& step) {
        const ImGuiIO& io = ImGui::GetIO();
        float a = std::atan2(step.mouseStart.x - step.pivotX, step.mouseStart.y - step.pivotY), b = std::atan2(
            step.mouse.x - step.pivotX,
            step.mouse.y - step.pivotY
            ), angle = std::remainder(
            b - a,
            2 * kPi
            );

        Vec3 view = rotate(step.projector.rotation, {0, 0, 1}), axis = modal.axis < 0 ? view : step.axes[modal.axis];
        if (modal.axis >= 0 && dot(axis, view) < 0) {
            angle = -angle;
        }

        angle *= step.slow;
        if (io.KeyCtrl) {
            angle = rad(std::round(deg(angle) / 5) * 5);
        }
        if (step.typed) {
            angle = rad(step.number);
        }

        Quat rotation = axisAngle(axis, angle);
        step.mask = KeyRot;

        if (step.shape >= 0) {
            step.transform.rotation = normalize(
                step.parent.rotation.conjugate() * rotation * step.parent.rotation
                * step.transform.rotation
            );
        } else {
            for (size_t i = 0; i < step.pose.size(); ++i) {
                if (!leadsSelection(i)) {
                    continue;
                }

                const int above = document.skeleton.bones[i].parent;
                const Quat from = above >= 0 ? step.world[size_t(above)].rotation : Quat{};
                step.pose[i].rotation = normalize(from.conjugate() * rotation * step.world[i].rotation);
            }
        }

        std::snprintf(step.head, sizeof step.head, "Rotate  %.1f degrees%s", double(deg(angle)), step.where.c_str());
    }

    // Breakdown, push, relax and blend: between the poses before and after.
    void Editor::slidePose(TransformStep& step) {
        const ImGuiIO& io = ImGui::GetIO();

        // Left and right, a third of the view for all of it. Breakdown starts in the middle.
        const bool signedRange = modal.between == Modal::Blend;
        float along = (step.mouse.x - step.mouseStart.x) / std::max(
            60.f,
            step.projector.width / 3
            ) * step.slow + (modal.between == Modal::Breakdown ? .5f : 0);

        if (step.typed) {
            along = step.number / 100;
        }

        along = std::clamp(along, signedRange ? -1.f : 0.f, 1.f);
        if (io.KeyCtrl) {
            along = std::round(along * 10) / 10;
        }

        auto blend = [](const Transform& a, const Transform& b, float t) {
            return Transform{mix(a.translation, b.translation, t), slerp(a.rotation, b.rotation, t),
                             mix(a.scale, b.scale, t)};
        };

        for (size_t i = 1; i < step.pose.size(); ++i) {
            const Transform& now = modal.basePose[i], & placed = modal.earlier[i],
            & later = modal.later[i], middle = blend(
                placed,
                later,
                modal.along
            );

            if (modal.between == Modal::Breakdown) {
                step.pose[i] = blend(placed, later, along);
            } else if (modal.between == Modal::Relax) {
                step.pose[i] = blend(now, middle, along);
            } else if (signedRange) {
                step.pose[i] = blend(now, along < 0 ? placed : later, std::fabs(along));
            } else {
                // Push: what sets this pose apart from the in-between, and more of it.
                Quat d = middle.rotation.conjugate() * now.rotation;
                if (d.w < 0) {
                    d = -d;
                }

                const Vec3 ax2{d.x, d.y, d.z};
                const float sine = length(ax2), angle = 2 * std::atan2(sine, d.w);

                if (sine > 1e-6f) {
                    step.pose[i].rotation = normalize(
                        middle.rotation * axisAngle(
                            ax2 * (1 / sine),
                            angle * (1 + along)
                        )
                    );
                }

                step.pose[i].translation = middle.translation + (now.translation - middle.translation) * (1 + along);
            }
        }

        step.mask = KeyRot;
        for (size_t i = 1; i < step.pose.size() && step.mask == KeyRot; ++i) {
            if (length(step.pose[i].translation - modal.basePose[i].translation) > 1e-3f) {
                step.mask |= KeyLoc;
            }
        }

        const char* names2[] = {"Breakdown", "Push", "Relax", "Blend"};
        std::snprintf(
            step.head,
            sizeof step.head,
            signedRange ? "%s  %+.0f%%" : "%s  %.0f%%",
            names2[modal.between],
            double(along * 100)
        );
    }

    void Editor::scaleSelection(TransformStep& step) {
        auto distance = [&](ImVec2 p) { return std::hypot(p.x - step.pivotX, p.y - step.pivotY); };
        float factor = step.typed ? step.number : distance(step.mouse) / std::max(
            8.f,
            float(distance(step.mouseStart))
        );

        Vec3 factors{1, 1, 1};
        for (int i = 0; i < 3; ++i) {
            if (modal.axis < 0 || (modal.axis == i) != modal.plane) {
                factors[i] = factor;
            }
        }

        step.mask = KeyScl;
        if (step.shape >= 0) {
            step.transform.scale = step.transform.scale * factors;
        } else {
            for (auto& b : selected) {
                if (int i = document.skeleton.find(b); i >= 0) {
                    step.pose[size_t(i)].scale = step.pose[size_t(i)].scale * factors;
                }
            }
        }

        std::snprintf(step.head, sizeof step.head, "Scale  %.3f%s", double(factor), step.where.c_str());
    }

    void Editor::confirmTransform(const TransformStep& step) {
        const char* label = "Scale";
        if (modal.kind == Modal::Move) {
            label = "Move";
        } else if (modal.kind == Modal::Rotate) {
            label = "Rotate";
        } else if (modal.kind == Modal::Slide) {
            label = "Adjust pose";
        }

        if (step.shape < 0) {
            for (size_t i = 0; i < step.pose.size(); ++i) {
                if (length(step.pose[i].translation - modal.basePose[i].translation) > 1e-5f || angleBetween(
                    step.pose[i].rotation,
                    modal.basePose[i].rotation
                    ) > 1e-5f || length(step.pose[i].scale - modal.basePose[i].scale) > 1e-6f) {
                    pending[document.skeleton.bones[i].name] = step.pose[i];
                }
            }
        }

        modal = {};
        commitPending(step.mask, label);
    }

    void Editor::updateTransform(const Projector& projector, ImVec2 origin) {
        modalSeen = true;
        readTransformKeys();

        const ImGuiIO& io = ImGui::GetIO();
        TransformStep step{projector, io.MousePos - origin, modal.start - origin};
        step.slow = io.KeyShift && modal.axis < 0 ? .1f : 1;
        step.typed = modal.typed.find_first_of("0123456789") != std::string::npos;
        step.number = step.typed ? std::strtof(modal.typed.c_str(), nullptr) : 0;
        step.pose = modal.basePose;
        step.world = document.skeleton.toWorld(step.pose);
        step.shape = document.shapeIndex(modal.shape);
        step.transform = modal.baseShape;
        step.pivot = modal.pivot;
        projector.project(step.pivot, step.pivotX, step.pivotY);

        if (step.shape >= 0) {
            const Shape& prop = document.shapes[size_t(step.shape)];
            const int holder = document.skeleton.find(prop.attachBone);
            if (holder >= 0 && prop.attachActor == document.activeName()) {
                step.parent = step.world[size_t(holder)];
            }
        }

        if (modal.local) {
            const int bone = document.skeleton.find(active);
            Quat own;
            if (step.shape >= 0) {
                own = normalize(step.parent.rotation * step.transform.rotation);
            } else if (bone >= 0) {
                own = step.world[size_t(bone)].rotation;
            }

            for (Vec3& axis : step.axes) {
                axis = rotate(own, axis);
            }
        }

        if (modal.axis >= 0) {
            static const char* const kAlong[] = {"X", "Y", "Z"};
            static const char* const kPlanes[] = {"YZ", "XZ", "XY"};
            step.where = modal.local ? " along local " : " along global ";
            step.where += (modal.plane ? kPlanes : kAlong)[modal.axis];
        }

        switch (modal.kind) {
            case Modal::Move:
                moveSelection(step);
                break;
            case Modal::Rotate:
                rotateSelection(step);
                break;
            case Modal::Slide:
                slidePose(step);
                break;
            default:
                scaleSelection(step);
        }

        modal.header = std::string(step.head) + (modal.typed.empty() ? "" : "   [" + modal.typed + "]");
        modal.pose = step.pose;
        if (step.shape >= 0) {
            pendingShapes[modal.shape] = step.transform;
        }

        ++revision;

        const bool isEnter =
            ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false);
        const bool isDone = modal.onRelease ? !ImGui::IsMouseDown(0) : ImGui::IsMouseClicked(0) || isEnter;

        if (ImGui::IsMouseClicked(1) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            cancelModal();
        } else if (isDone) {
            confirmTransform(step);
        }
    }

    // ---------------------------------------------------------------- flying
    void Editor::updateFly(Area& area) {
        ImGuiIO& io = ImGui::GetIO();
        fly.seen = true;

        ViewState& view = area.view;
        if (view.renderCamera) {
            view.camera = document.evaluateCamera(current);
            leaveCamera(view);
        }

        if (view.camera.ortho) {
            view.camera = view.camera.physical();
        }

        view.label = "Flying";
        io.MouseDrawCursor = false;
        const bool first = std::exchange(fly.fresh, false);   // the key that started it is still down
        auto hit = [&](ImGuiKey key) { return !first && ImGui::IsKeyPressed(key, false); };
        const Vec3 eye = view.camera.eye();

        const float dx = std::exchange(fly.movedX, 0.f) + io.MouseDelta.x,
                    dy = std::exchange(fly.movedY, 0.f) + io.MouseDelta.y;
        if (!first) {
            view.camera.yaw -= dx * .12f;
            view.camera.pitch = std::clamp(view.camera.pitch + dy * .12f, -89.f, 89.f);
        }

        if (io.MouseWheel != 0) {
            flySpeed = std::clamp(flySpeed * std::pow(1.2f, io.MouseWheel), 10.f, 10000.f);

            notify("Flying speed " + std::to_string(int(std::lround(flySpeed / 70))) + " m/s");
        }

        auto down = [](ImGuiKey key) { return ImGui::IsKeyDown(key) ? 1.f : 0.f; };
        const Vec3 want = rotate(
            view.camera.rotation(),
            Vec3{down(ImGuiKey_D) - down(ImGuiKey_A), 0, down(ImGuiKey_S) - down(ImGuiKey_W)}
            ) + Vec3{0, 0, down(ImGuiKey_E) - down(ImGuiKey_Q)};

        const float pushed = length(want), fast = flySpeed * (io.KeyShift ? 3.f : 1.f) * (io.KeyCtrl ? .25f : 1.f),
                    seconds = std::min(io.DeltaTime, .1f);

        // Starts and stops within a tenth of a second or so, instead of at once.
        const Vec3 wantedSpeed = want * (fast / std::max(pushed, 1e-6f));
        fly.speed += (wantedSpeed - fly.speed) * (1 - std::exp(-14 * seconds));
        if (length(fly.speed) < .5f) {
            fly.speed = {};
        }

        view.camera.target += eye + fly.speed * seconds - view.camera.eye();   // turn the head, do not orbit
        if (hit(ImGuiKey_I)) {
            run("camera_key");
        }
        if (hit(ImGuiKey_Space)) {
            run("play");
        }

        if (hit(ImGuiKey_Escape)) {
            view = fly.before;
            fly = {};
        } else if (hit(ImGuiKey_F) || hit(ImGuiKey_Enter) || hit(ImGuiKey_KeypadEnter)
                   || (!first && ImGui::IsMouseClicked(0))) {
            view.label = "User Perspective";
            fly = {};
        }
    }

    void Editor::bringIntoView() {
        if (document.activeCast < 0) {
            return notify("Select an actor first.");
        }
        if (!lastView) {
            return;
        }

        const Camera view =
            lastView->view.renderCamera ? document.evaluateCamera(current) : lastView->view.camera.physical();
        const Transform stage{document.stageOrigin, axisAngle({0, 0, 1}, document.stageHeading), {1, 1, 1}};
        auto hit = [&](Vec3 from, Vec3 to, Vec3& at) {
            Vec3 w;
            return host.hit(stage.apply(from), stage.apply(to), w) && (at = stage.inverse().apply(w), true);
        };

        // Where the middle of the picture meets something, or a few steps ahead if that is far away. Not inside a wall.
        const Vec3 eye = view.eye(), ahead = rotate(view.rotation(), {0, 0, -1});
        Vec3 to = eye + ahead * 260, met;
        if (hit(eye, eye + ahead * 1400, met)) {
            const float far1 = length(met - eye);
            to = eye + ahead * (ahead.z < -.35f ? far1 : std::min(260.f, std::max(60.f, far1 - 40)));
        }

        Vec3 floor;
        if (hit(to + Vec3{0, 0, 40}, to - Vec3{0, 0, 3000}, floor)) {
            to.z = floor.z;
        } else {
            to.z = document.evaluatePose(current)[0].translation.z;   // nothing below: stay at its own height
        }

        const Vec3 back = eye - to;
        const Transform now = currentPose()[0], there{to, std::hypot(back.x, back.y) > 5 ? axisAngle(
            {0, 0, 1},
            std::atan2(-back.x, back.y)
                                                      ) : now.rotation, now.scale};

        edit("Bring into view");
        pending.erase(kPlaceBone);
        const Transform move = there * now.inverse();

        const Transform rest = document.skeleton.bones[0].rest;
        if (auto* track = document.track(kPlaceBone)) {
            std::map<float, Transform> keys;
            for (auto& c : track->curves) {
                for (auto& key : c.keys) {
                    keys[key.frame] = {};
                }
            }

            for (auto& [f, x] : keys) {
                x = move * track->evaluate(f, rest);
            }

            document.skeleton.bones[0].rest = move * rest;
            for (auto& [f, x] : keys) {
                document.insertKey(kPlaceBone, false, f, x, KeyLoc | KeyRot);
            }
        } else {
            document.skeleton.bones[0].rest = there;
        }

        changed();
        notify(document.activeName() + " is in view");
    }

    // ---------------------------------------------------------------- the viewport itself
}   // namespace bb
