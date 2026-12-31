// One viewport: the game's picture, and what is drawn over it and clicked in it.
#include "blenderborn/editor/editor.h"

#include <algorithm>
#include <cstring>

#include "ui.h"

namespace bb {
    using namespace ui;

    // What the steps of drawing one viewport tell each other.
    struct Editor::ViewFrame {
        Area& area;
        ImVec2 origin, size;   // of the picture, once there is one
        bool hot = false, held = false, pressed = false, navigating = false;
        Camera shown;
        std::vector<int> ghosts;   // slots with onion skins
        bool have = false;   // a picture
        Projector projector;   // the camera it was taken with
        bool acting = false;   // somebody can be posed
        Pose world;
        std::vector<std::pair<int, ImVec2>> joints;   // on screen, for box selection
        int over = -1, overActor = -1;   // what is under the mouse
        std::string overShape;
        bool mine = false;   // something is being moved in this viewport
        int gizmoAxis = -1;
        bool hasPivot = false;
        Vec3 pivot;

        ViewFrame(Area& area, ImVec2 origin, ImVec2 size)
            : area(area)
            , origin(origin)
            , size(size) {}

        bool at(Vec3 point, ImVec2& out) const {
            float x = 0, y = 0;
            if (!projector.project(point, x, y)) {
                return false;
            }

            out = {origin.x + x, origin.y + y};
            return true;
        }
    };

    static const Vec3 kDirections[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};

    void Editor::navigateView(ViewFrame& frame) {
        ViewState& view = frame.area.view;
        const ImGuiIO& io = ImGui::GetIO();

        // Middle drag orbits, Shift pans, Ctrl zooms. Alt + left drag works like a middle button.
        frame.navigating = frame.held && (ImGui::IsMouseDragging(2, 0) || (io.KeyAlt && ImGui::IsMouseDragging(0, 0)));
        if (frame.hot && io.MouseWheel != 0 && io.KeyAlt) {
            playing = false;
            setFrame(std::round(current) - std::round(io.MouseWheel));
        }

        if (frame.navigating || (frame.hot && io.MouseWheel != 0 && !io.KeyAlt)) {
            if (view.renderCamera) {
                view.camera = document.evaluateCamera(current);
                leaveCamera(view);
                view.label = "User Perspective";
            }

            if (frame.hot && io.MouseWheel != 0) {
                view.camera.distance = std::clamp(view.camera.distance * std::pow(.88f, io.MouseWheel), 6.f, 5000.f);
            }

            if (frame.navigating && io.KeyShift) {
                float k = view.camera.distance * 2 * std::tan(rad(view.camera.fov) / 2) / frame.size.y;
                view.camera.target += rotate(
                    view.camera.rotation(),
                    Vec3{-io.MouseDelta.x * k, io.MouseDelta.y * k, 0}
                );
            } else if (frame.navigating && io.KeyCtrl) {
                view.camera.distance = std::clamp(
                    view.camera.distance * std::exp(io.MouseDelta.y * .006f),
                    6.f,
                    5000.f
                );
            } else if (frame.navigating && (io.MouseDelta.x || io.MouseDelta.y)) {
                view.camera.yaw -= io.MouseDelta.x * .4f;
                view.camera.pitch = std::clamp(
                    view.camera.pitch + io.MouseDelta.y * .4f,
                    -90.f,
                    90.f
                );

                if (!view.label.starts_with("User")) {
                    view.camera.ortho = false;
                }

                view.label = view.camera.ortho ? "User Orthographic" : "User Perspective";
            }
        }
    }

    void Editor::wantPictures(ViewFrame& frame) {
        ViewState& view = frame.area.view;

        // Ask the game for a picture. It arrives a frame or so later, with the camera it was taken with.
        if (!view.id) {
            view.id = nextView++;
        }

        ViewScheduler::Shot shot;
        shot.slot = view.id * 32;
        shot.camera = frame.shown;
        shot.frame = current;
        shot.active = lastView == &frame.area || (!lastView && frame.area.view.renderCamera);
        auto mix = [](uint64_t h, float f) { uint32_t u; std::memcpy(&u, &f, 4); return (h ^ u) * 1099511628211ull; };

        uint64_t look = 1469598103934665603ull;
        for (float f : {frame.shown.target.x, frame.shown.target.y, frame.shown.target.z, frame.shown.yaw,
                        frame.shown.pitch, frame.shown.distance, frame.shown.fov, frame.shown.roll,
                        float(frame.shown.ortho)}) {
            look = mix(look, f);
        }

        shot.key = mix(look ^ revision * 0x9E3779B97F4A7C15ull, current);
        scheduler.want(shot);

        if (view.onion && !playing && modal.kind == Modal::None) {
            for (int ghost = -view.onionRange; ghost <= view.onionRange; ++ghost) {
                float ghostFrame = std::round(current) + float(ghost * view.onionStep);
                if (!ghost || ghostFrame < float(document.start) || ghostFrame > float(document.end)) {
                    continue;
                }

                ViewScheduler::Shot wanted = shot;
                wanted.slot = view.id * 32 + 16 + ghost;
                wanted.frame = ghostFrame;
                wanted.key = mix(shot.key, ghostFrame);
                wanted.ghost = true;

                wanted.active = false;
                scheduler.want(wanted);
                frame.ghosts.push_back(wanted.slot);
            }
        }
    }

    void Editor::drawPicture(ViewFrame& frame) {
        ViewState& view = frame.area.view;
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        drawList->AddRectFilled(
            frame.origin,
            frame.origin + frame.size,
            IM_COL32(0x10, 0x11, 0x12, 255),
            scaled(6),
            ImDrawFlags_RoundCornersBottom
        );

        Host::Picture picture;
        frame.have = host.picture(view.id * 32, picture);
        if (!frame.have) {
            scheduler.lost(view.id * 32);
        }

        if (frame.have) {
            // The whole game frame, fitted into the area.
            float k = std::min(frame.size.x / picture.view.width, frame.size.y / picture.view.height);
            frame.projector = picture.view.scaled(k);
            frame.origin = {std::round(frame.origin.x + (frame.size.x - frame.projector.width) / 2),
                            std::round(frame.origin.y + (frame.size.y - frame.projector.height) / 2)};

            frame.size = {frame.projector.width, frame.projector.height};
            drawList->AddImage(ImTextureRef(ImTextureID(picture.texture)), frame.origin, frame.origin + frame.size);
            if (view.renderCamera) {
                drawSubtitle(
                    drawList,
                    frame.origin,
                    frame.size
                );
            }

            // Onion skins: the world is the same in every still, so only what moves shows through.
            for (int g : frame.ghosts) {
                if (Host::Picture picture; host.picture(g, picture)) {
                    drawList->AddImage(
                        ImTextureRef(ImTextureID(picture.texture)),
                        frame.origin,
                        frame.origin + frame.size,
                        {0, 0},
                        {1, 1},
                        IM_COL32(
                            255,
                            255,
                            255,
                            46
                        )
                    );
                }
            }
        } else {
            frame.projector = Projector(frame.shown, frame.size.x, frame.size.y);
            const char* t = "Waiting for the game to draw this view";
            drawList->AddText(
                {frame.origin.x + (frame.size.x - ImGui::CalcTextSize(t).x) / 2,
                 frame.origin.y + frame.size.y / 2},
                kDim,
                t
            );
        }
    }

    void Editor::drawBones(ViewFrame& frame) {
        const ImGuiIO& io = ImGui::GetIO();
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        float best = scaled(11);

        // Where each bone points: at its first real child. One pass, because skeleton mods have hundreds of bones.
        const auto& bones = document.skeleton.bones;
        std::vector<char> fingers(bones.size());
        std::vector<int> toward(bones.size(), -1);

        // Bones that animations leave alone would bury the others. They show once picked in the Outliner, or keyed.
        std::vector<char> away(bones.size());
        for (size_t k = 0; k < bones.size(); ++k) {
            away[k] = bones[k].extra && !selected.count(bones[k].name) && !pending.count(bones[k].name)
                && !document.track(bones[k].name);
        }

        for (size_t k = 0; k < bones.size(); ++k) {
            fingers[k] = bones[k].name.find("Finger") != std::string::npos;
            int up = bones[k].parent;
            if (up < 0 || toward[size_t(up)] >= 0 || bones[k].extra) {
                continue;
            }

            if (fingers[size_t(up)]
                || (!fingers[k] && length(bones[k].rest.translation) > 1 && bones[k].name != "WEAPON"
                    && bones[k].name != "SHIELD")) {
                toward[size_t(up)] = int(k);
            }
        }

        for (size_t i = 0; i < frame.world.size(); ++i) {
            if (away[i]) {
                continue;
            }

            const Bone& bone = bones[i];
            bool finger = fingers[i] != 0, selection = selected.count(bone.name) > 0;

            float pixelsPerUnit = frame.projector.pixelsPerUnit(frame.world[i].translation);
            if (finger && pixelsPerUnit < 3.2f * scaled(1) && !selection) {
                continue;   // fingers appear when you zoom in
            }

            ImVec2 start, end;
            if (!frame.at(frame.world[i].translation, start)) {
                continue;
            }

            Vec3 tip = frame.world[i].apply({0, 0, bone.name == "WEAPON" ? 10.f : 0.f});
            if (int k = toward[i]; k >= 0) {
                tip =
                    finger ? frame.world[size_t(k)].translation
                    : frame.world[i].apply(bones[size_t(k)].rest.translation);
            }

            bool line = i > 1 && frame.at(tip, end) && std::hypot(end.x - start.x, end.y - start.y) > 3;
            ImU32 color = bone.name == active ? IM_COL32(0xff, 0xff, 0xff, 255) : selection ? kOrange
                : IM_COL32(0xc8, 0xd2, 0xdc, 120);

            if (line) {
                float dx = end.x - start.x, dy = end.y - start.y, l = std::hypot(dx, dy),
                      t = std::min(l * .12f, scaled(finger ? 2.f : 5.f));
                ImVec2 middle{start.x + dx * .16f, start.y + dy * .16f}, n{-dy / l * t, dx / l * t},
                shape[4] = {start, middle + n, end, middle - n};

                drawList->AddConvexPolyFilled(
                    shape,
                    4,
                    alpha(
                        selection ? kOrange : IM_COL32(0x9a, 0xa8, 0xb8, 255),
                        selection ? .35f : .14f
                    )
                );

                drawList->AddPolyline(shape, 4, color, ImDrawFlags_Closed, selection ? scaled(1.6f) : scaled(1));
            }

            if (i == 0) {   // the actor's place on stage: a ring at its feet
                ImVec2 last{}, now;
                for (int k = 0; k <= 32; ++k) {
                    float t = 2 * kPi * float(k) / 32;
                    if (!frame.at(frame.world[0].apply({std::cos(t) * 26, std::sin(t) * 26, 0}), now)) {
                        continue;
                    }

                    if (k) {
                        drawList->AddLine(
                            last,
                            now,
                            selection ? kOrange : alpha(kGold, .7f),
                            scaled(selection ? 2.4f : 1.4f)
                        );
                    }

                    if (frame.hot && !frame.navigating && modal.kind == Modal::None && std::hypot(
                        io.MousePos.x - now.x,
                        io.MousePos.y - now.y
                        ) < best) {
                        best = std::hypot(io.MousePos.x - now.x, io.MousePos.y - now.y);
                        frame.over = 0;
                    }

                    last = now;
                }
                continue;
            }

            frame.joints.emplace_back(int(i), start);
            float r = scaled(
                finger ? 2 : selection ? 4
                : 2.6f
            );

            drawList->AddCircleFilled(start, r, color);
            drawList->AddCircle(start, r, IM_COL32(0, 0, 0, 130), 0, 1);

            if (frame.hot && !frame.navigating && modal.kind == Modal::None) {
                float distance = std::hypot(io.MousePos.x - start.x, io.MousePos.y - start.y);
                if (line) {
                    float deltaX = end.x - start.x, deltaY = end.y - start.y,
                          along = clamp01(
                        ((io.MousePos.x - start.x) * deltaX + (io.MousePos.y - start.y) * deltaY)
                        / (deltaX * deltaX + deltaY * deltaY)
                          );

                    distance = std::min(
                        distance,
                        std::hypot(
                            io.MousePos.x - start.x - along * deltaX,
                            io.MousePos.y - start.y - along * deltaY
                        ) + scaled(2)
                    );
                }

                if (distance < best) {
                    best = distance;
                    frame.over = int(i);
                }
            }
        }
    }

    // A name above everyone else in the cast. A click switches to them.
    void Editor::drawNameTags(ViewFrame& frame) {
        const ImGuiIO& io = ImGui::GetIO();
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        for (size_t i = 0; i < document.cast.size(); ++i) {
            if (int(i) == document.activeCast) {
                continue;
            }

            Pose pose = document.cast[i].skeleton.toWorld(document.actorPose(document.cast[i].name, current));
            Vec3 top = pose[0].translation;
            for (auto& transform : pose) {
                if (transform.translation.z > top.z) {
                    top = transform.translation;
                }
            }

            ImVec2 center;
            if (!frame.at(top + Vec3{0, 0, 24}, center)) {
                continue;
            }
            ImVec2 textSize = ImGui::CalcTextSize(document.cast[i].name.c_str()),
                   labelLow{center.x - textSize.x / 2 - scaled(7), center.y - scaled(3)},
            labelHigh{center.x + textSize.x / 2 + scaled(7), center.y + textSize.y + scaled(3)};

            bool in = frame.hot && io.MousePos.x > labelLow.x && (io.MousePos.x < labelHigh.x)
                && io.MousePos.y > labelLow.y
                && io.MousePos.y < labelHigh.y;
            if (in) {
                frame.overActor = int(i);
                frame.over = -1;
            }

            drawList->AddRectFilled(labelLow, labelHigh, in ? kBlue : IM_COL32(0x16, 0x17, 0x19, 200), scaled(4));

            drawList->AddText({center.x - textSize.x / 2, center.y}, kText, document.cast[i].name.c_str());
        }
    }

    // Lights have no body, and a rope is held by its upper end, so they get an icon.
    void Editor::drawShapeIcons(ViewFrame& frame) {
        const ImGuiIO& io = ImGui::GetIO();
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        for (size_t i = 0; i < document.shapes.size(); ++i) {
            if ((document.shapes[i].kind != ShapeKind::Light && document.shapes[i].kind != ShapeKind::Rope)
                || document.evaluateLook(
                    i,
                    current
                ).shown < .5f) {
                continue;
            }

            Vec3 t = document.evaluateShape(i, current, frame.acting ? &frame.world : nullptr).translation;
            if (auto it = pendingShapes.find(document.shapes[i].name); it != pendingShapes.end()) {
                t = it->second.translation;
            }

            ImVec2 center;
            if (!frame.at(t, center)) {
                continue;
            }

            bool on = activeShape == document.shapes[i].name;
            Vec3 color = document.evaluateLook(i, current).color;
            drawList->AddCircleFilled(center, scaled(11), IM_COL32(0x16, 0x17, 0x19, 190));

            icon(
                drawList,
                document.shapes[i].kind == ShapeKind::Rope ? Icon::Shape : Icon::Sun,
                center,
                scaled(8),
                on ? kOrange : IM_COL32(
                    int(clamp01(color.x) * 255),
                    int(clamp01(color.y) * 255),
                    int(clamp01(color.z) * 255),
                    255
                )
            );

            if (frame.hot && modal.kind == Modal::None && std::hypot(
                io.MousePos.x - center.x,
                io.MousePos.y - center.y
                ) < scaled(12)) {
                frame.overShape = document.shapes[i].name;
                frame.over = -1;
            }
        }
    }

    // Props are picked by their oriented box.
    void Editor::pickShape(ViewFrame& frame) {
        const ImGuiIO& io = ImGui::GetIO();

        Vec3 rayOrigin, rayDirection;
        frame.projector.ray(io.MousePos.x - frame.origin.x, io.MousePos.y - frame.origin.y, rayOrigin, rayDirection);

        float near = 1e9f;
        for (size_t i = 0; i < document.shapes.size(); ++i) {
            if (document.evaluateLook(
                i,
                current
            ).shown < .5f || document.shapes[i].kind == ShapeKind::Light
                || document.shapes[i].kind == ShapeKind::Rope) {
                continue;
            }

            Transform transform = document.evaluateShape(i, current, frame.acting ? &frame.world : nullptr).inverse();
            Vec3 low, high, o2 = transform.apply(rayOrigin), e2 = transform.apply(rayOrigin + rayDirection) - o2;
            document.shapes[i].bounds(low, high);

            float enter = 0, leave = 1e9f;
            for (int k = 0; k < 3; ++k) {
                float inverse1 = 1 / (std::fabs(e2[k]) < 1e-9f ? 1e-9f : e2[k]), x = (low[k] - o2[k]) * inverse1,
                      y = (high[k] - o2[k]) * inverse1;
                enter = std::max(enter, std::min(x, y));
                leave = std::min(leave, std::max(x, y));
            }

            if (enter <= leave && enter < near) {
                near = enter;
                frame.overShape = document.shapes[i].name;
            }
        }
    }

    void Editor::findPivot(ViewFrame& frame) {
        if (int i = document.skeleton.find(active); i >= 0 && !selected.empty()) {
            frame.pivot = frame.world[size_t(i)].translation;
            frame.hasPivot = true;
        } else if (int k = document.shapeIndex(activeShape); k >= 0) {
            frame.pivot = document.evaluateShape(size_t(k), current, frame.acting ? &frame.world : nullptr).translation;
            frame.hasPivot = true;
            if (auto it = pendingShapes.find(activeShape);
                it != pendingShapes.end() && document.shapes[size_t(k)].attachBone.empty()) {
                frame.pivot = it->second.translation;
            }
        }
    }

    // The game draws the model, so this is the only sign of one that is hidden behind or inside something.
    void Editor::drawModelBounds(ViewFrame& frame) {
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        if (int k = document.shapeIndex(activeShape);
            k >= 0 && document.shapes[size_t(k)].kind == ShapeKind::Model) {
            Transform where = document.evaluateShape(size_t(k), current, frame.acting ? &frame.world : nullptr);
            if (auto it = pendingShapes.find(activeShape);
                it != pendingShapes.end() && document.shapes[size_t(k)].attachBone.empty()) {
                where = it->second;
            }

            Vec3 from, to;
            document.shapes[size_t(k)].bounds(from, to);
            auto corner = [&](int c) {
                return where.apply({c & 1 ? to.x : from.x, c & 2 ? to.y : from.y, c & 4 ? to.z : from.z});
            };

            for (int c = 0; c < 8; ++c) {
                for (int side : {1, 2, 4}) {
                    ImVec2 a1, b1;
                    if (!(c & side) && frame.at(corner(c), a1) && frame.at(corner(c | side), b1)) {
                        drawList->AddLine(a1, b1, alpha(kOrange, .55f), scaled(1));
                    }
                }
            }
        }
    }

    void Editor::drawGizmo(ViewFrame& frame) {
        const ImGuiIO& io = ImGui::GetIO();
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        float length = scaled(62) / frame.projector.pixelsPerUnit(frame.pivot), near = scaled(7);
        ImVec2 center;

        if (frame.at(frame.pivot, center)) {
            for (int i = 0; i < 3; ++i) {
                auto touch = [&](ImVec2 u, ImVec2 w2) {
                    float dx = w2.x - u.x, dy = w2.y - u.y, l2 = dx * dx + dy * dy,
                     t = l2 > 0 ? clamp01(((io.MousePos.x - u.x) * dx + (io.MousePos.y - u.y) * dy) / l2) : 0;
                    float q2 = std::hypot(io.MousePos.x - u.x - t * dx, io.MousePos.y - u.y - t * dy);
                    if (frame.hot && q2 < near) {
                        near = q2;
                        frame.gizmoAxis = i;
                    }
                };

                if (tool == 2) {
                    ImVec2 last{}, now;
                    for (int k = 0; k <= 48; ++k) {
                        float t = 2 * kPi * float(k) / 48;
                        if (!frame.at(
                            frame.pivot + kDirections[(i + 1) % 3] * (std::cos(t) * length) + kDirections[(i + 2) % 3]
                            * (std::sin(t) * length),
                            now
                            )) {
                            continue;
                        }

                        if (k) {
                            drawList->AddLine(last, now, kAxis[i], scaled(2.2f));
                            touch(
                                last,
                                now
                            );
                        }

                        last = now;
                    }
                } else {
                    ImVec2 end;
                    if (!frame.at(frame.pivot + kDirections[i] * length, end)) {
                        continue;
                    }

                    drawList->AddLine(center, end, kAxis[i], scaled(2.4f));
                    touch(center, end);

                    if (tool == 3) {
                        drawList->AddRectFilled(
                            {end.x - scaled(4), end.y - scaled(4)},
                            {end.x + scaled(4), end.y + scaled(4)},
                            kAxis[i]
                        );
                    } else {
                        float deltaX = end.x - center.x, deltaY = end.y - center.y,
                              length = std::max(
                            1.f,
                            std::hypot(
                                deltaX,
                                deltaY
                            )
                              );

                        deltaX /= length;
                        deltaY /= length;

                        if (length > scaled(6)) {
                            drawList->AddTriangleFilled(
                                {end.x + deltaX * scaled(9), end.y + deltaY * scaled(9)},
                                {end.x - deltaY * scaled(4.5f), end.y + deltaX * scaled(4.5f)},
                                {end.x + deltaY * scaled(4.5f), end.y - deltaX * scaled(4.5f)},
                                kAxis[i]
                            );
                        }
                    }
                }
            }
        }
    }

    void Editor::drawTransformGuides(ViewFrame& frame) {
        const ImGuiIO& io = ImGui::GetIO();
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        if (modal.axis >= 0 && !modal.plane) {
            Vec3 folder = kDirections[modal.axis];
            ImVec2 u, w2;
            if (frame.at(modal.pivot - folder * 400, u) && frame.at(modal.pivot + folder * 400, w2)) {
                drawList->AddLine(u, w2, alpha(kAxis[modal.axis], .8f), scaled(1.5f));
            }
        }

        if (ImVec2 c; (modal.kind == Modal::Rotate || modal.kind == Modal::Scale) && frame.at(modal.pivot, c)) {
            drawList->AddLine(c, io.MousePos, alpha(kText, .5f), 1);
        }
    }

    void Editor::clickInView(ViewFrame& frame) {
        const ImGuiIO& io = ImGui::GetIO();

        if (frame.gizmoAxis >= 0) {
            lastView = &frame.area;
            beginTransform(
                tool == 1 ? Modal::Move : tool == 2 ? Modal::Rotate
                : Modal::Scale,
                frame.gizmoAxis,
                true
            );
        } else if (frame.overActor >= 0) {
            deferred.push_back([this, overActor = frame.overActor] { activateActor(overActor); });
        } else if (frame.over >= 0) {
            const std::string& n = document.skeleton.bones[size_t(frame.over)].name;

            // One of several selected bones: they may be about to be dragged together. Decide on release.
            if (tool > 0 && !io.KeyShift && selected.count(n)) {
                active = n;
                grab = {&frame.area, n, false};
            } else if (selectBone(n, io.KeyShift); !io.KeyShift) {
                grab = {&frame.area, "", false};
            }
        } else if (!frame.overShape.empty()) {
            selected.clear();
            active.clear();
            activeShape = frame.overShape;
            ++revision;
            grab = {&frame.area, "", false};
        } else if (!io.KeyShift && tool > 0 && frame.hasPivot) {
            grab = {&frame.area, "", true};
        } else {
            grab = {&frame.area, "", !io.KeyShift, true};
        }
    }

    // With a tool active, dragging anywhere uses it on the selection, as in Blender.
    void Editor::dragInView(ViewFrame& frame) {
        const ImGuiIO& io = ImGui::GetIO();
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        if (grab.box && ImGui::IsMouseDragging(0, scaled(4))) {
            const ImVec2 u = io.MouseClickedPos[0], w2 = io.MousePos, low{std::min(u.x, w2.x), std::min(u.y, w2.y)},
            high{std::max(u.x, w2.x), std::max(u.y, w2.y)};
            drawList->AddRectFilled(low, high, IM_COL32(255, 255, 255, 22));
            drawList->AddRect(low, high, IM_COL32(255, 255, 255, 150));
        }

        if (!ImGui::IsMouseDown(0) && grab.box && ImGui::GetMouseDragDelta(0, scaled(4)).x != 0) {
            const ImVec2 boxStart = io.MouseClickedPos[0], boxEnd = io.MousePos;
            if (!io.KeyShift) {
                selected.clear();
                active.clear();
            }

            activeShape.clear();
            for (auto& [i, c] : frame.joints) {
                if (c.x >= std::min(boxStart.x, boxEnd.x) && c.x <= std::max(
                    boxStart.x,
                    boxEnd.x
                    ) && c.y >= std::min(
                        boxStart.y,
                        boxEnd.y
                    ) && c.y <= std::max(boxStart.y, boxEnd.y)) {
                    selected.insert(document.skeleton.bones[size_t(i)].name);

                    active = document.skeleton.bones[size_t(i)].name;
                }
            }

            grab = {};
            ++revision;
        } else if (!ImGui::IsMouseDown(0)) {
            if (grab.empty || !grab.bone.empty()) {
                selectBone(grab.bone, false);
            }
            grab = {};
        } else if (tool > 0 && ImGui::IsMouseDragging(0, scaled(4))) {
            grab = {};
            lastView = &frame.area;
            beginTransform(
                tool == 1 ? Modal::Move : tool == 2 ? Modal::Rotate
                : Modal::Scale,
                -1,
                true
            );

            modal.start = io.MouseClickedPos[0];
        }
    }

    void Editor::drawPointedBone(ViewFrame& frame) {
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        const std::string& n = document.skeleton.bones[size_t(frame.over)].name;
        ImVec2 c;
        if (frame.at(frame.world[size_t(frame.over)].translation, c)) {
            drawList->AddCircle(c, scaled(7), kCyan, 0, scaled(1.6f));
        }

        ImGui::SetTooltip("%s\n%s", friendlyBone(n).c_str(), n.c_str());
    }

    void Editor::viewMenu(ViewFrame& frame) {
        if (frame.hot && ImGui::IsMouseReleased(1) && ImGui::GetMouseDragDelta(1).x == 0 && modal.kind == Modal::None) {
            // The menu is about what is under the mouse, unless that is part of the selection already.
            if (frame.over >= 0 && !selected.count(document.skeleton.bones[size_t(frame.over)].name)) {
                selectBone(document.skeleton.bones[size_t(frame.over)].name, false);
            } else if (!frame.overShape.empty()) {
                selected.clear();
                active.clear();
                activeShape = frame.overShape;
                ++revision;
            }

            ImGui::OpenPopup("ctx");
        }

        if (ImGui::BeginPopup("ctx")) {
            lastView = &frame.area;
            if (ImGui::BeginMenu("Add")) {
                addMenu();
                ImGui::EndMenu();
            }

            ImGui::Separator();
            if (document.shapeIndex(activeShape) >= 0) {
                shapeMenu(activeShape);
            } else {
                poseMenu(&frame.area);
            }

            ImGui::Separator();
            for (auto* o : {"face_handles", "bring_here", "fly", "frame_selected", "camera_key"}) {
                menuItem(o, &frame.area);
            }

            ImGui::EndPopup();
        }
    }

    void Editor::drawViewText(ViewFrame& frame) {
        ViewState& view = frame.area.view;
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        float textY = frame.origin.y + scaled(8), tx = frame.origin.x + scaled(view.overlays ? 46 : 12);
        auto text = [&](const std::string& t, ImU32 c) {
            drawList->AddText({tx + 1, textY + 1}, IM_COL32(0, 0, 0, 170), t.c_str());
            drawList->AddText(
                {tx, textY},
                c,
                t.c_str()
            );

            textY += ImGui::GetTextLineHeight() + scaled(1);
        };

        text(view.renderCamera ? "Camera" : view.label, kText);
        if (view.overlays && frame.size.y > scaled(200)) {
            text(
                "(" + std::to_string(int(std::floor(current + .001f))) + ") " + document.activeName()
                + (active.empty() ? activeShape.empty() ? "" : " : " + activeShape : " : " + friendlyBone(active)),
                kDim
            );

            if (!pending.empty()) {
                text(
                    "Pose not keyed. Press " + Keymap::name(keymap.find("insert_key")->key) + " to keep it.",
                    kOrange
                );
            }
        }

        if (frame.mine) {
            text(modal.header, IM_COL32_WHITE);
        }
    }

    // Click a ball to look down that axis.
    void Editor::drawCompass(ViewFrame& frame) {
        const ImGuiIO& io = ImGui::GetIO();
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        ImVec2 compass{frame.origin.x + frame.size.x - scaled(38), frame.origin.y + scaled(38)};
        struct Ball {
            float depth;
            ImVec2 at;
            int axis;
            bool position;
        } balls[6];

        for (int i = 0; i < 6; ++i) {
            Vec3 q3 = rotate(frame.shown.rotation().conjugate(), kDirections[i / 2] * (i % 2 ? -1.f : 1.f));
            balls[i] = {q3.z, {compass.x + q3.x * scaled(25), compass.y - q3.y * scaled(25)}, i / 2, i % 2 == 0};
        }

        std::sort(balls, balls + 6, [](auto& x, auto& y) { return x.depth < y.depth; });
        for (auto& ball : balls) {
            bool isOver = frame.hot && std::hypot(io.MousePos.x - ball.at.x, io.MousePos.y - ball.at.y) < scaled(8);
            if (ball.position) {
                drawList->AddLine(compass, ball.at, kAxis[ball.axis], scaled(2));
            }

            drawList->AddCircleFilled(
                ball.at,
                scaled(7.5f),
                ball.position ? kAxis[ball.axis] : alpha(kAxis[ball.axis], .32f)
            );

            if (isOver) {
                drawList->AddCircle(ball.at, scaled(8.5f), IM_COL32_WHITE, 0, scaled(1.5f));
            }

            if (ball.position) {
                const char* n = ball.axis == 0 ? "X" : ball.axis == 1 ? "Y"
                    : "Z";
                ImVec2 t = ImGui::CalcTextSize(n);
                drawList->AddText({ball.at.x - t.x / 2, ball.at.y - t.y / 2}, IM_COL32(20, 20, 20, 255), n);
            }

            if (isOver && frame.pressed) {
                static const struct {
                    const char* command[2];
                } m[3] = {{{"view_left", "view_right"}}, {{"view_back", "view_front"}}, {{"view_top", "view_top"}}};
                lastView = &frame.area;
                run(m[ball.axis].command[ball.position]);
            }
        }
    }

    void Editor::drawToolShelf(ViewFrame& frame) {
        const struct {
            Icon symbol;
            const char* help;
        } tools[] = {{Icon::Select, "Select"}, {Icon::Move, "Move"}, {Icon::Rotate, "Rotate"},
            {Icon::Scale, "Scale"}};

        for (int i = 0; i < 4; ++i) {
            ImGui::SetCursorScreenPos(
                {frame.origin.x + scaled(8),
                 frame.origin.y + scaled(8) + float(i) * (ImGui::GetFrameHeight() + scaled(5))}
            );

            if (iconButton(tools[i].help, tools[i].symbol, tools[i].help, tool == i)) {
                tool = i;
            }
        }
    }

    void Editor::drawView3D(Area& area, ImVec2 origin, ImVec2 size) {
        if (size.x < 16 || size.y < 16) {
            return;
        }

        ImGui::SetNextItemAllowOverlap();
        ImGui::InvisibleButton(
            "view",
            size,
            ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_MouseButtonRight
        );

        ViewFrame frame(area, origin, size);
        frame.hot = ImGui::IsItemHovered();
        frame.held = ImGui::IsItemActive();
        frame.pressed = ImGui::IsItemClicked(0);

        if (fly.area == &area) {
            updateFly(area);
            frame.hot = frame.held = frame.pressed = false;
        }

        ViewState& view = area.view;
        navigateView(frame);
        frame.shown = view.renderCamera ? document.evaluateCamera(current) : view.camera;
        wantPictures(frame);
        drawPicture(frame);

        const ImGuiIO& io = ImGui::GetIO();
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        const bool idle = modal.kind == Modal::None;
        frame.acting = document.activeCast >= 0;
        frame.world = document.skeleton.toWorld(currentPose());
        frame.mine = !idle && modal.kind < Modal::KeyMove && modal.area == &area;
        drawList->PushClipRect(frame.origin, frame.origin + frame.size, true);

        const bool showsMore = view.overlays && frame.have;
        if (showsMore && view.bones && !view.face && frame.acting) {
            drawBones(frame);
        }
        if (showsMore && idle) {
            drawNameTags(frame);
        }
        if (showsMore) {
            drawShapeIcons(frame);
        }

        const bool isOverSomething = frame.over >= 0 || frame.overActor >= 0 || !frame.overShape.empty();
        if (showsMore && idle && frame.hot && !isOverSomething) {
            pickShape(frame);
        }

        findPivot(frame);
        if (view.overlays) {
            drawModelBounds(frame);
        }
        if (frame.hasPivot && view.gizmo && view.overlays && tool > 0 && !frame.mine) {
            drawGizmo(frame);
        }

        if (frame.mine) {
            drawTransformGuides(frame);
            updateTransform(frame.projector, frame.origin);
        }

        const bool isOnFace = showsMore && view.face && frame.acting && modal.kind == Modal::None && faceInView(
            area,
            frame.origin,
            frame.projector,
            frame.world,
            frame.hot && !frame.navigating,
            frame.pressed && !io.KeyAlt
        );

        if (isOnFace) {
            frame.pressed = false;
            frame.over = frame.overActor = -1;
            frame.overShape.clear();
        }

        if (frame.pressed && !io.KeyAlt && !frame.mine && modal.kind == Modal::None) {   // not the click that just confirmed a move
            clickInView(frame);
        }
        if (grab.area == &area) {
            dragInView(frame);
        }
        if (frame.over >= 0 && !frame.held) {
            drawPointedBone(frame);
        }

        viewMenu(frame);
        drawList->PopClipRect();

        // What follows belongs to the area, not to the picture in it.
        frame.origin = origin;
        frame.size = size;
        drawList->PushClipRect(origin, origin + size, true);

        if (view.overlays || view.renderCamera) {
            drawViewText(frame);
        }
        if (view.overlays && size.x > scaled(180) && size.y > scaled(150)) {
            drawCompass(frame);
        }

        drawList->PopClipRect();
        if (view.overlays && size.y > scaled(170)) {
            drawToolShelf(frame);
        }
    }
}   // namespace bb
