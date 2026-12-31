// Taking hold of a face in the viewport: showing its handles, dragging them, and keying what that does.
#include <utility>
#include "blenderborn/editor/editor.h"
#include "ui.h"

namespace bb {
    using namespace ui;

    const FaceMarks* Editor::marksOf(bool again) {
        if (document.activeCast < 0 || headBone(document.skeleton) < 0) {
            return nullptr;
        }

        const std::string& ref = document.cast[size_t(document.activeCast)].ref;
        auto it = faceMarks.find(ref);

        if (again || it == faceMarks.end()) {
            FaceMarks marks;
            const size_t h = size_t(headBone(document.skeleton));

            if (host.faceMarks(ref, marks)) {
                // The game answers along the head bone's own axes, which every skeleton chooses for itself.
                Pose rest = document.skeleton.restPose();
                rest[0] = {};

                const Quat q = document.skeleton.toWorld(rest)[h].rotation;
                for (Vec3* v : {&marks.eyes, &marks.mouth, &marks.brows}) {
                    *v = rotate(q, *v);
                }

                marks.eyes.x = marks.mouth.x = marks.brows.x = 0;
                marks.gap = std::clamp(marks.gap, .5f, 12.f);

                // Some mouths are modeled down to the throat, and some brows are part of the head.
                const float unit = marks.gap / 2.2f, drop = marks.eyes.z - marks.mouth.z,
                            rise = marks.brows.z - marks.eyes.z;
                if (drop < 3 * unit || drop > 7 * unit) {
                    marks.mouth.z = marks.eyes.z - 4.6f * unit;
                }
                if (rise < .8f * unit || rise > 3 * unit) {
                    marks.brows.z = marks.eyes.z + 1.8f * unit;
                }

                marks.found = true;
            }

            it = faceMarks.insert_or_assign(ref, marks).first;
        }

        if (!it->second.found) {
            return nullptr;
        }

        static FaceMarks fitted;
        fitted = it->second;

        const Vec3 by = settings.faceShift;
        for (Vec3* v : {&fitted.eyes, &fitted.mouth, &fitted.brows}) {
            *v = *v * settings.faceSize + by;
        }

        fitted.gap *= settings.faceSize;
        return &fitted;
    }

    Transform Editor::faceFrame(const Pose& world) const {
        const size_t h = size_t(headBone(document.skeleton));
        Pose rest = document.skeleton.restPose();
        rest[0] = {};
        return {world[h].translation,
                normalize(world[h].rotation * document.skeleton.toWorld(rest)[h].rotation.conjugate()), world[h].scale};
    }

    bool Editor::movesWithFace(const Track& track) const {
        if (faceHandle() < 0 || track.isShape) {
            return false;
        }

        if (FaceHandle(faceHandle()) == FaceHandle::Nose) {
            const int h = headBone(document.skeleton);
            return h >= 0
                   && (track.target == document.skeleton.bones[size_t(h)].name
                       || (document.skeleton.bones[size_t(h)].parent >= 0
                           && track.target ==
                           document.skeleton.bones[size_t(document.skeleton.bones[size_t(h)].parent)].name));
        }

        for (auto* n : handleSliders(FaceHandle(faceHandle()))) {
            if (track.target == std::string("face:") + n) {
                return true;
            }
        }

        return false;
    }

    void Editor::keyFaceSlider(const std::string& slider, float value) {
        auto* track = document.track("face:" + slider);
        const float now = std::round(current);

        if (!track) {
            if (value == 0) {
                return;
            }

            // Like a bone, it starts from rest, and gets here over time.
            track = &document.ensureTrack("face:" + slider);
            if (now > float(document.start)) {
                track->curves[0].set(float(document.start), 0);
            }
        }

        track->curves[0].set(now, clamp01(value));
        track->curves[0].updateHandles();
        changed();
    }

    void Editor::toggleFace() {
        if (!lastView) {
            return;
        }

        auto& view = lastView->view;
        if (view.face) {
            view.face = false;
            return;
        }

        const FaceMarks* marks = marksOf(true);
        if (!marks) {
            const bool nobody = document.activeCast < 0;
            return notify(
                nobody ? "Select an actor first." : document.activeName() + " has no face the game can move.",
                true
            );
        }

        leaveCamera(view);
        view.face = view.overlays = true;
        view.label = "Face";

        // Right in front of it, however the actor stands.
        const Transform transform = faceFrame(document.skeleton.toWorld(currentPose()));
        const Vec3 nose = rotate(transform.rotation, {0, 1, 0});
        view.camera = Camera{};
        view.camera.fov = 30;
        view.camera.target = transform.apply({0, marks->eyes.y, (marks->eyes.z + marks->mouth.z) / 2});
        view.camera.yaw = deg(std::atan2(nose.x, -nose.y)) + 12;
        view.camera.pitch = 2;
        view.camera.distance = 24 * marks->gap / 2.2f * transform.scale.x;
        selected.clear();
        active.clear();
        activeShape.clear();
        activeFace = -1;
        ++revision;
    }

    void Editor::grabFace(Area& area, bool byKey) {
        if (faceHandle() < 0 || !marksOf()) {
            return;
        }

        playing = false;
        faceGrab = {};
        faceGrab.area = &area;
        faceGrab.byKey = byKey;

        faceGrab.start = byKey ? ImGui::GetIO().MousePos : ImGui::GetIO().MouseClickedPos[0];
        faceGrab.before = document;
        faceGrab.seen = true;
        faceGrab.fresh = true;
        faceGrab.pull = handlePull(FaceHandle(faceHandle()), *marksOf(), [this](auto* n) { return face(n); });
        headTurn(document.skeleton, currentPose(), faceGrab.turn);
    }

    void Editor::endFaceGrab(bool keep) {
        if (!faceGrab.area) {
            return;
        }

        const Document before = std::move(faceGrab.before);
        const bool moved = faceGrab.moved, nose = FaceHandle(faceHandle()) == FaceHandle::Nose;
        faceGrab = {};

        if (!keep) {
            document = before;
            pending.clear();
            pendingMask = 0;
            changed();
            return;
        }

        if (!moved) {
            return;
        }

        if (nose) {
            commitPending(KeyRot, "Turn the head");
        } else {
            history.push(before, "Move the face");
            changed();
        }
    }

    bool Editor::faceInView(
        Area& area,
        ImVec2 origin,
        const Projector& projector,
        const Pose& world,
        bool hot,
        bool pressed
    ) {
        const FaceMarks* marks = marksOf();
        if (!marks) {
            return area.view.face = false;
        }

        ImGuiIO& io = ImGui::GetIO();
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        const Transform transform = faceFrame(world);
        auto get = [this](const char* n) { return face(n); };

        const bool mine = faceGrab.area == &area;
        if (mine) {
            faceGrab.seen = true;
            const bool first = std::exchange(faceGrab.fresh, false);
            const FaceHandle handle = FaceHandle(faceHandle());

            // How the face's own right and up look on screen, in pixels per unit, and what of them the mouse has covered.
            const Vec3 at = transform.apply(handleAt(handle, *marks, get));
            float startX, startY, firstX, firstY, secondX, secondY;

            if (projector.project(at, startX, startY) && projector.project(
                at + rotate(transform.rotation, {transform.scale.x, 0, 0}),
                firstX,
                firstY
                ) && projector.project(
                    at + rotate(
                        transform.rotation,
                        {0, 0, transform.scale.x}
                    ),
                    secondX,
                    secondY
                )) {
                const float fine = io.KeyShift && faceGrab.byKey ? .2f : 1.f;
                const float movedX = (io.MousePos.x - faceGrab.start.x) * fine,
                            my = (io.MousePos.y - faceGrab.start.y) * fine;
                const float firstAxisX = firstX - startX, firstAxisY = firstY - startY, secondAxisX = secondX - startX,
                            by = secondY - startY,
                            size = std::max(
                    projector.pixelsPerUnit(at) * transform.scale.x,
                    1e-3f
                    ), determinant = firstAxisX * by - firstAxisY * secondAxisX;

                Pull by2;

                // From the side, left and right point at the viewer. Then only up and down mean anything.
                if (std::fabs(determinant) > .3f * size * size) {
                    by2 = {(movedX * by - my * secondAxisX) / determinant,
                           (firstAxisX * my - firstAxisY * movedX) / determinant};
                } else {
                    by2.z = (movedX * secondAxisX + my * by) / std::max(secondAxisX * secondAxisX + by * by, 1e-3f);
                }

                if (std::hypot(movedX, my) > scaled(2)) {
                    faceGrab.moved = true;
                }

                if (faceGrab.moved && handle == FaceHandle::Nose) {
                    const float arm = std::max(2.f, handleAt(handle, *marks, get).y);
                    HeadTurn turn = faceGrab.turn;
                    turn.turn = std::clamp(turn.turn + deg(by2.x / arm), -90.f, 90.f);

                    turn.nod = std::clamp(turn.nod + deg(by2.z / arm), -60.f, 60.f);
                    pending.clear();
                    Pose pose = document.evaluatePose(current);
                    turnHead(document.skeleton, pose, turn);

                    const int hb = headBone(document.skeleton), nb = document.skeleton.bones[size_t(hb)].parent;
                    for (int b : {hb, nb}) {
                        pending[document.skeleton.bones[size_t(b)].name] = pose[size_t(b)];
                    }

                    pendingMask |= KeyRot;
                    ++revision;
                } else if (faceGrab.moved) {
                    // Always from where it began, so that nothing adds up.
                    document.tracks = faceGrab.before.tracks;
                    auto set = [this](const char* n, float v) { keyFaceSlider(n, v); };
                    const Pull to{faceGrab.pull.x + by2.x, faceGrab.pull.z + by2.z};
                    pullHandle(handle, *marks, to, set);

                    const FaceHandle mirrored = otherSide(handle);
                    if (faceMirror && mirrored != handle && handle != FaceHandle::EyeL
                        && handle != FaceHandle::EyeR) {
                        pullHandle(mirrored, *marks, {-to.x, to.z}, set);
                    }
                }
            }

            if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsMouseClicked(1)) {
                endFaceGrab(false);
            } else if (faceGrab.byKey ? !first && (ImGui::IsMouseClicked(0) || ImGui::IsKeyPressed(
                ImGuiKey_Enter,
                false
                                                   )) : !ImGui::IsMouseDown(0)) {
                endFaceGrab(true);
            }
        }

        // Drawn as it is now, so the handles follow the skin.
        ImVec2 at[kHandles];
        bool there[kHandles];
        for (int i = 0; i < kHandles; ++i) {
            float x, y;
            there[i] = projector.project(transform.apply(handleAt(FaceHandle(i), *marks, get)), x, y);
            at[i] = {origin.x + x, origin.y + y};
        }

        // Through the back of a head there is nothing to take hold of.
        const Vec3 seenFrom = projector.eye - transform.apply(marks->eyes);
        if (dot(rotate(transform.rotation, {0, 1, 0}), seenFrom) < -.2f * length(seenFrom)) {
            return mine;
        }

        auto line = [&](std::initializer_list<FaceHandle> l) {
            const FaceHandle* last = nullptr;
            for (auto& handle : l) {
                if (last && there[int(*last)] && there[int(handle)]) {
                    drawList->AddLine(at[int(*last)], at[int(handle)], alpha(kGold, .45f), scaled(1.3f));
                }
                last = &handle;
            }
        };

        using FacePart = FaceHandle;
        line({FacePart::CornerL, FacePart::UpperLip, FacePart::CornerR, FacePart::LowerLip, FacePart::CornerL});
        line({FacePart::LowerLip, FacePart::Jaw});

        line({FacePart::LidL, FacePart::EyeL, FacePart::UnderEyeL});
        line({FacePart::LidR, FacePart::EyeR, FacePart::UnderEyeR});
        int over = -1;

        float best = scaled(12);
        for (int i = 0; i < kHandles; ++i) {
            if (const float l =
                    std::hypot(io.MousePos.x - at[i].x, io.MousePos.y - at[i].y);
                there[i] && hot && !mine && l < best) {
                best = l;
                over = i;
            }
        }

        for (int i = 0; i < kHandles; ++i) {
            if (!there[i]) {
                continue;
            }

            const bool on = i == faceHandle(),
                       pair = faceMirror && faceHandle() >= 0 && int(otherSide(FaceHandle(faceHandle()))) == i;
            ImU32 color = (i == over) ? kCyan : kGold;
            if (on) {
                color = kOrange;
            } else if (pair) {
                color = alpha(kOrange, .6f);
            }

            drawList->AddCircleFilled(
                at[i],
                scaled(on ? 5.5f : 4.5f),
                color
            );

            drawList->AddCircle(at[i], scaled(on ? 5.5f : 4.5f), IM_COL32(0, 0, 0, 190), 0, scaled(1.2f));
        }

        if (over >= 0 && !ImGui::IsMouseDown(0)) {
            ImGui::SetTooltip("%s\nDrag it. Esc while dragging takes it back", handleName(FaceHandle(over)));
        }

        if (over >= 0 && pressed) {
            lastView = &area;
            selected.clear();
            active.clear();
            activeShape.clear();
            pending.clear();
            activeFace = over;

            ++revision;
            grabFace(area, false);
            return true;
        }

        return mine || over >= 0;
    }
}   // namespace bb
