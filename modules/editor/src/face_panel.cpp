// Head, eyes, brows, mouth and mood of the active actor.
#include "blenderborn/core/head.h"
#include "blenderborn/editor/editor.h"
#include "blenderborn/stage/face.h"
#include "ui.h"

namespace bb {
    using namespace ui;
    namespace {
        using Face = std::vector<std::pair<const char*, float>>;
        const struct {
            const char* name;
            Face is;
        } kFaces[] = {
            {"Calm", {}},
            {"Happy", {{"Expression: Happy", 1}, {"SquintLeft", .25f}, {"SquintRight", .25f}}},
            {"Laughing",
             {{"Expression: Happy", 1}, {"BigAah", .6f}, {"SquintLeft", .6f}, {"SquintRight", .6f}, {"BrowUpLeft", .4f},
                 {"BrowUpRight", .4f}}},
            {"Smirk", {{"Expression: Happy", .45f}, {"BrowUpLeft", .7f}, {"SquintRight", .3f}}},
            {"Sad", {{"Expression: Sad", 1}, {"BrowInLeft", .5f}, {"BrowInRight", .5f}, {"LookDown", .4f}}},
            {"Crying",
             {{"Expression: Sad", 1}, {"BrowInLeft", .9f}, {"BrowInRight", .9f}, {"SquintLeft", .7f},
                 {"SquintRight", .7f}, {"Eh", .4f}}},
            {"Angry", {{"Expression: Anger", 1}, {"BrowDownLeft", .8f}, {"BrowDownRight", .8f}}},
            {"Shouting",
             {{"Combat: Shout", 1}, {"BigAah", .8f}, {"BrowDownLeft", .8f}, {"BrowDownRight", .8f}, {"SquintLeft", .3f},
                 {"SquintRight", .3f}}},
            {"Afraid", {{"Expression: Fear", 1}, {"BrowUpLeft", .8f}, {"BrowUpRight", .8f}, {"Eh", .3f}}},
            {"Surprised", {{"Expression: Surprise", 1}, {"BrowUpLeft", 1}, {"BrowUpRight", 1}, {"Oh", .7f}}},
            {"Suspicious",
             {{"Expression: Puzzled", .5f}, {"SquintLeft", .7f}, {"SquintRight", .7f}, {"BrowDownLeft", .5f},
                 {"BrowUpRight", .4f}}},
            {"Disgusted",
             {{"Expression: Disgust", 1}, {"SquintLeft", .4f}, {"SquintRight", .4f}, {"BrowDownLeft", .4f},
                 {"BrowDownRight", .4f}}},
            {"In pain",
             {{"Combat: Anger", .8f}, {"Eee", .8f}, {"SquintLeft", .9f}, {"SquintRight", .9f}, {"BrowInLeft", .8f},
                 {"BrowInRight", .8f}}},
            {"Kiss", {{"OohQ", 1}, {"BlinkLeft", 1}, {"BlinkRight", 1}}},
            {"Wink", {{"Expression: Happy", .6f}, {"BlinkLeft", 1}}},
            {"Asleep", {{"BlinkLeft", 1}, {"BlinkRight", 1}, {"Aah", .1f}}},
        };
        const struct {
            const char* name, * label;
        } kMouth[] = {
            {"Aah", "Open: ah"},
            {"BigAah", "Wide open: AAH"},
            {"Oh", "Round: oh"},
            {"OohQ", "Pout: oo"},
            {"W", "Small and round: w"},
            {"Eee", "Stretched: ee"},
            {"Eh", "Relaxed: eh"},
            {"I", "Narrow: i"},
            {"BMP", "Lips pressed: b m p"},
            {"FV", "Lip bitten: f v"},
            {"Th", "Tongue between teeth: th"},
            {"ChJSh", "Teeth, lips forward: ch sh"},
            {"DST", "Teeth together: d s t"},
            {"K", "Back of the tongue: k g"},
            {"N", "Tongue up: n l"},
            {"R", "Lips forward: r"},
        };
    }   // namespace

    void Editor::setFace(const std::string& slider, float value) {
        // Nothing to say about a slider that was never touched.
        if (value == 0 && !document.track("face:" + slider)) {
            return;
        }

        document.ensureTrack("face:" + slider).curves[0].set(std::round(current), clamp01(value));
        changed();
    }

    void Editor::drawHead() {
        HeadTurn wantedTurn;
        const Pose now = currentPose();
        if (!headTurn(document.skeleton, now, wantedTurn)) {
            return;
        }

        heading("Head");
        bool moved = false, done = false;
        auto turn = [&](const char* label, float& v, float most) {
            moved |= ImGui::SliderFloat(label, &v, -most, most, "%.0f\xC2\xB0");

            done |= ImGui::IsItemDeactivatedAfterEdit();
        };

        turn("Nod", wantedTurn.nod, 60);
        tip("Down and up. The neck takes part of it");
        turn("Turn", wantedTurn.turn, 90);
        tip("To its left and right");
        turn("Tilt", wantedTurn.tilt, 45);
        tip("Ear towards the shoulder");

        if (ImGui::Button("Straight ahead")) {
            wantedTurn = {};
            moved = done = true;
        }

        ImGui::SameLine();
        if (ImGui::Button("Look at the view") && lastView) {
            const Camera view = lastView->view.renderCamera ? document.evaluateCamera(current) : lastView->view.camera;
            if (headTurnTo(document.skeleton, now, view.eye(), wantedTurn)) {
                moved = done = true;
            }
        }

        tip("Turns the head to face the viewport you used last, as far as a neck goes");
        if (moved) {
            Pose pose = now;
            turnHead(document.skeleton, pose, wantedTurn);

            const int h = headBone(document.skeleton), n = document.skeleton.bones[size_t(h)].parent;
            for (int b : {h, n}) {
                pending[document.skeleton.bones[size_t(b)].name] = pose[size_t(b)];
            }

            pendingMask |= KeyRot;
            ++revision;
        }

        if (done) {
            commitPending(KeyRot, "Turn the head");
        }
    }

    void Editor::drawFace() {
        if (!ImGui::CollapsingHeader("Head and face")) {
            return;
        }

        ImGui::PushID("face");
        if (ImGui::Button("Take hold of the face", {-1, 0})) {
            deferred.push_back([this] { toggleFace(); });
        }

        tip(
            "Puts handles on the face in the viewport, to drag like bones",
            Keymap::name(keymap.find("face_handles")->key).c_str()
        );

        if (ImGui::TreeNode("Fit the handles")) {
            ImGui::DragFloat("Up", &settings.faceShift.z, .02f, -10, 10, "%.2f");
            ImGui::DragFloat(
                "Forward",
                &settings.faceShift.y,
                .02f,
                -10,
                10,
                "%.2f"
            );

            ImGui::SliderFloat("Size", &settings.faceSize, .5f, 2, "%.2f");
            if (ImGui::Button("Reset")) {
                settings.faceShift = {};
                settings.faceSize = 1;
            }

            ImGui::TreePop();
        }

        drawHead();
        bool& both = faceMirror;   // the same as for the handles
        static float strength = 1;

        // One control for one or more of the game's sliders. Moving it keys them on this frame.
        auto slide = [&](const char* label, std::initializer_list<const char*> names) {
            float value = 0;
            for (auto* n : names) {
                value = std::max(value, face(n));
            }

            ImGui::PushID(*names.begin());
            const bool c = ImGui::SliderFloat(label, &value, 0, 1, "%.2f");
            if (ImGui::IsItemActivated()) {
                edit("Face");
            }

            if (c) {
                for (auto* n : names) {
                    setFace(n, value);
                }
            }

            ImGui::PopID();
        };

        auto pair = [&](const char* label, const char* left, const char* right) {
            if (both) {
                return slide(label, {left, right});
            }

            slide((std::string(label) + ", left").c_str(), {left});

            slide(
                (std::string(label) + ", right").c_str(),
                {right}
            );
        };

        // Between two opposites, with nothing in the middle.
        auto between = [&](const char* label, const char* less, const char* more, const char* what) {
            float value = face(more) - face(less);
            ImGui::PushID(label);
            const bool c = ImGui::SliderFloat(label, &value, -1, 1, "%.2f");

            if (ImGui::IsItemActivated()) {
                edit("Face");
            }

            if (c) {
                setFace(less, -value);
                setFace(more, value);
            }

            ImGui::PopID();
            tip(what);
        };

        heading("Whole face");
        ImGui::SliderFloat("Strength", &strength, .1f, 1, "%.2f");

        if (ImGui::BeginCombo("Set to", "Choose a face")) {
            for (auto& f : kFaces) {
                if (ImGui::Selectable(f.name)) {
                    edit(std::string("Face: ") + f.name);
                    for (auto& slider : faceSliders()) {
                        float value = 0;
                        for (auto& [n, x] : f.is) {
                            if (slider.name == std::string_view(n)) {
                                value = x * strength;
                            }
                        }

                        setFace(slider.name, value);
                    }
                }
            }

            ImGui::EndCombo();
        }

        tip("Keys the whole face on this frame. Key another one later and it changes from one to the other");
        if (ImGui::Button("Key this face")) {
            edit("Key face");
            for (auto& slider : faceSliders()) {
                setFace(slider.name, face(slider.name));
            }
        }

        tip("Holds the face as it is now, so a change after this frame starts here");
        ImGui::SameLine();

        if (ImGui::Button("Remove face keys")) {
            edit("Remove face keys");
            std::erase_if(
                document.tracks,
                [](auto& t) {
                    return !t.isShape && t.target.starts_with("face:");
                }
            );

            changed();
        }

        heading("Eyes");
        {
            // A pad to point the eyes with, drawn as you see someone who faces you.
            const float z = scaled(96);
            const ImVec2 corner = ImGui::GetCursorScreenPos();
            ImGui::InvisibleButton("gaze", {z* 1.45f, z});

            if (ImGui::IsItemActivated()) {
                edit("Look");
            }

            if (ImGui::IsItemActive()) {
                const ImVec2 m = ImGui::GetIO().MousePos;
                const float x = std::clamp((m.x - corner.x) / (z * 1.45f) * 2 - 1, -1.f, 1.f),
                            y = std::clamp(
                    1 - (m.y - corner.y) / z * 2,
                    -1.f,
                    1.f
                            );

                setFace("LookLeft", x);
                setFace("LookRight", -x);
                setFace("LookUp", y);
                setFace("LookDown", -y);
            }

            tip("Drag to point the eyes, as if the actor faces you");
            auto* drawList = ImGui::GetWindowDrawList();
            const ImVec2 farCorner{corner.x + z * 1.45f, corner.y + z},
            middle{(corner.x + farCorner.x) / 2, (corner.y + farCorner.y) / 2};

            drawList->AddRectFilled(corner, farCorner, kBack, scaled(4));
            drawList->AddLine(
                {middle.x, corner.y},
                {middle.x, farCorner.y},
                alpha(
                    kDim,
                    .3f
                )
            );

            drawList->AddLine({corner.x, middle.y}, {farCorner.x, middle.y}, alpha(kDim, .3f));
            drawList->AddCircleFilled(
                {middle.x + (face("LookLeft") - face("LookRight")) * z * .725f,
                 middle.y - (face("LookUp") - face("LookDown")) * z / 2},
                scaled(5),
                kGold
            );

            ImGui::SameLine();
            ImGui::BeginGroup();
            if (ImGui::Button("Ahead")) {
                edit("Look");
                for (auto* n : {"LookLeft", "LookRight", "LookUp", "LookDown"}) {
                    setFace(n, 0);
                }
            }

            ImGui::Checkbox("Both sides", &both);

            tip("Off: left and right on their own, for winks and raised eyebrows");
            ImGui::EndGroup();
        }

        pair("Close", "BlinkLeft", "BlinkRight");
        pair("Squint", "SquintLeft", "SquintRight");
        heading("Brows");
        pair("Up", "BrowUpLeft", "BrowUpRight");
        pair("Down", "BrowDownLeft", "BrowDownRight");

        pair(
            "Together",
            "BrowInLeft",
            "BrowInRight"
        );

        heading("Mouth");
        {
            // Halfway is the ordinary "ah". From there the jaw drops into the wide one.
            float value = face("Aah") / 2 + face("BigAah");
            const bool c = ImGui::SliderFloat("Jaw", &value, 0, 1, "%.2f");
            if (ImGui::IsItemActivated()) {
                edit("Face");
            }

            if (c) {
                setFace("BigAah", value * 2 - 1);
                setFace("Aah", value < .5f ? value * 2 : 2 - value * 2);
            }

            tip("Closed to wide open");
        }

        between("Width", "OohQ", "Eee", "Lips together and forward, or stretched wide");
        between(
            "Smile",
            "Expression: Sad",
            "Expression: Happy",
            "Corners down or up. The game moves the cheeks along with them"
        );

        slide("Press lips", {"BMP"});
        slide("Bite lip", {"FV"});
        slide("Tongue", {"Th"});

        if (ImGui::TreeNode("All mouth shapes")) {
            for (auto& m : kMouth) {
                ImGui::PushID("all");
                slide(m.label, {m.name});
                ImGui::PopID();
            }

            ImGui::TreePop();
        }

        if (ImGui::TreeNode("Moods")) {
            ImGui::PushID("moods");
            for (auto& slider : faceSliders()) {
                if (slider.group == FaceSlider::Expression) {
                    slide(slider.name, {slider.name});
                }
            }

            ImGui::PopID();
            ImGui::TreePop();
        }

        ImGui::PopID();
    }
}   // namespace bb
