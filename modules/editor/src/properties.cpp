// The Properties panel: the settings of whatever is selected.
#include "blenderborn/editor/editor.h"

#include <utility>

#include "blenderborn/stage/face.h"
#include "each_key.h"
#include "ui.h"

namespace bb {
    using namespace ui;

    // Undo for a control that writes straight into the document (drags, text): one step per interaction, taken
    // when the control is first touched.
#define BB_LIVE(label, widget) \
    do { \
        bool c_ = (widget); \
        if (ImGui::IsItemActivated()) \
            edit(label); \
        if (c_) \
            changed(); \
    } while (0)
    // Undo for a control that picks a value into a local copy, which `apply` then stores.
#define BB_PICK(label, widget, apply) \
    do { \
        if (widget) { \
            edit(label); \
            apply; \
        } \
    } while (0)

    static float firstScale(const Shape& shape) {
        return shape.base.scale.x;
    }

    // A searchable list of every weather in the load order, for one change or, without one, for the current moment.
    void Editor::weatherPicker(const char* label, Marker* marker) {
        if (!marker) {
            for (auto& candidate : document.markers) {
                if (candidate.kind == MarkerKind::Weather
                    && (!marker || (candidate.frame <= current && candidate.frame >= marker->frame))) {
                    marker = &candidate;
                }
            }
        }

        if (!ImGui::BeginCombo(label, marker ? marker->text.c_str() : "As in the game", ImGuiComboFlags_HeightLarge)) {
            return;
        }

        const bool fresh = ImGui::IsWindowAppearing();
        if (fresh) {
            weatherFilter.clear();
            ImGui::SetKeyboardFocusHere();
        }

        ImGui::SetNextItemWidth(-1);
        if (inputText("##weather", weatherFilter, "Name, plugin, or rain, snow, cloudy, clear") || fresh) {
            weathers = host.findAssets(AssetKind::Weather, weatherFilter, 500);
        }

        if (weatherFilter.empty() && ImGui::Selectable("As in the game", !marker)) {
            edit("Weather");
            std::erase_if(document.markers, [](auto& o) { return o.kind == MarkerKind::Weather; });
            changed();
            ImGui::EndCombo();
            return;
        }

        for (size_t i = 0; i < weathers.size(); ++i) {
            const auto& weather = weathers[i];
            ImGui::PushID(int(i));

            if (ImGui::Selectable(weather.label.c_str(), marker && marker->source == weather.id)) {
                edit("Weather");
                if (marker) {
                    marker->text = weather.label;
                    marker->source = weather.id;
                } else {
                    document.markers.push_back(
                        {float(document.start), weather.label, MarkerKind::Weather, false,
                         weather.id}
                    );
                    document.sortMarkers();
                }

                changed();
                ImGui::PopID();
                break;
            }

            tip(weather.id.c_str());
            ImGui::PopID();
        }

        if (weathers.empty()) {
            ImGui::TextDisabled("Nothing in your load order matches.");
        }

        ImGui::EndCombo();
    }

    void Editor::drawSky() {
        weatherPicker("Weather", nullptr);
        tip("For the whole film. To change it later on, go to that frame and press the button below.");
        const bool any = std::any_of(
            document.markers.begin(),
            document.markers.end(),
            [](auto& o) {
                return o.kind == MarkerKind::Weather;
            }
        );

        ImGui::BeginDisabled(!any);
        if (ImGui::Button("Change the weather here")) {
            run("weather_change");
        }

        ImGui::EndDisabled();
        Track* track = document.track("world:hour", true);

        bool own = track != nullptr;
        if (ImGui::Checkbox("Control the time of day", &own)) {
            edit("Time of day");
            if (own) {
                document.ensureTrack("world:hour", true).curves[0].set(float(document.start), host.hour());
            } else {
                std::erase_if(document.tracks, [](auto& t) { return t.target == "world:hour"; });
            }

            changed();
            return;
        }

        if (!track) {
            return;
        }

        auto& keys = track->curves[0].keys;
        float low = 1e9f, high = -1e9f;
        for (auto& key : keys) {
            low = std::min(low, key.value);
            high = std::max(high, key.value);
        }

        // One hour for the whole film, until there are keys that really differ. A replay from before 0.7.2 has two that
        // are seconds apart.
        const bool moves = keys.size() > 1 && (high - low > .25f || track->curves[0].find(current) >= 0);
        float hour = std::fmod(track->curves[0].evaluate(current, 12), 24.f);
        char clock[16];
        const int minutes = int(std::lround(hour * 60)) % 1440;
        std::snprintf(clock, sizeof clock, "%02d:%02d", minutes / 60, minutes % 60);
        ImGui::SetNextItemWidth(ImGui::CalcItemWidth() - scaled(4));
        const bool slid = ImGui::SliderFloat("Hour", &hour, 0, 23.98f, clock, ImGuiSliderFlags_AlwaysClamp);

        if (ImGui::IsItemActivated()) {
            edit("Time of day");
        }

        if (slid) {
            if (moves) {
                track->curves[0].set(current, hour);
            } else {
                keys.clear();
                track->curves[0].set(float(document.start), hour);
            }

            changed();
        }

        tip(
            moves ? "This film has keys for the hour, so this sets the one on the current frame."
            : "For the whole film. Key it on two frames to let the sun move."
        );

        const bool here = track->curves[0].find(current) >= 0 && keys.size() > 1;
        if (ImGui::Button(here ? "Remove this hour's key" : "Key the hour here")) {
            edit("Time of day");
            if (here) {
                keys.erase(keys.begin() + track->curves[0].find(current));
                track->curves[0].updateHandles();
            } else {
                track->curves[0].set(current, hour);
            }

            changed();
        }
    }

    void Editor::drawRecordButton() {
        if (ImGui::Button(
            recording ? ("Stop recording (" + std::to_string(host.recordedFrames())
                         + " frames)").c_str() : "Record from the game",
            {-1, 0}
            )) {
            if (recording) {
                stopCapture(true);
            } else {
                startCapture({document.activeCast});
            }
        }

        tip(
            "Unpauses the game and captures whatever the actor does: walking, fighting, any mod's animation. Then edit it here."
        );
    }

    void Editor::drawTransform(int bone, int shape) {
        heading(bone >= 0 ? friendlyBone(active).c_str() : activeShape.c_str());
        Transform transform;

        if (bone >= 0) {
            transform = currentPose()[size_t(bone)];
        } else if (auto it = pendingShapes.find(activeShape); it != pendingShapes.end()) {
            transform = it->second;
        } else {
            transform = document.track(activeShape, true) ? document.track(activeShape, true)->evaluate(
                current,
                document.shapes[size_t(shape)].base
                ) : document.shapes[size_t(shape)].base;
        }

        // Euler angles are for reading and typing. While dragging they are kept here, because converting
        // back from the quaternion every frame would make them jump near 90 degrees.
        static Vec3 euler;
        static bool held = false;

        Transform rest = bone >= 0 ? document.skeleton.bones[size_t(bone)].rest : Transform{};
        if (!held) {
            Vec3 e = toEuler(rest.rotation.conjugate() * transform.rotation);
            euler = {deg(e.x), deg(e.y), deg(e.z)};
            for (int i = 0; i < 3; ++i) {
                if (std::fabs(euler[i]) < .005f) {
                    euler[i] = 0;
                }
            }
        }

        unsigned mask = 0;
        bool act = false;

        Vec3 location = transform.translation - rest.translation;
        if (dragVec3("Location", location, .1f, "%.2f")) {
            transform.translation = rest.translation + location;
            mask |= KeyLoc;
        }

        act |= ImGui::IsAnyItemActive();
        ImGui::Spacing();
        if (dragVec3("Rotation", euler, .5f, "%.1f\xC2\xB0")) {
            transform.rotation = normalize(rest.rotation * fromEuler({rad(euler.x), rad(euler.y), rad(euler.z)}));
            mask |= KeyRot;
        }

        ImGui::Spacing();
        if (dragVec3("Scale", transform.scale, .005f, "%.3f")) {
            mask |= KeyScl;
        }

        held = act;
        static unsigned gather = 0;

        if (mask) {
            gather |= mask;
            if (bone >= 0) {
                pending[active] = transform;
            } else {
                pendingShapes[activeShape] = transform;
            }

            ++revision;
        }

        if (gather && !ImGui::IsAnyItemActive()) {
            commitPending(gather, "Edit transform");
            gather = 0;
        }

        ImGui::Spacing();
        const bool still = bone < 0 && !document.track(activeShape, true);
        if (ImGui::Button(still ? "Animate" : "Insert key")) {
            insertKeys(KeyAll);
        }

        tip(
            still ? "Keys it here. From then on, moving it on another frame makes it travel there"
            : "Key this item on the current frame",
            "I"
        );

        if (bone >= 0) {
            ImGui::SameLine();
            ImGui::Checkbox("Auto IK", &settings.autoIK);
            tip("Moving a hand or foot bends the whole limb");
        }
    }

    void Editor::drawShapeProperties(size_t shape) {
        Shape& prop = document.shapes[shape];
        heading(prop.kind == ShapeKind::Light ? "Light" : "Prop");
        int kind = int(prop.kind);
        const Look look = document.evaluateLook(shape, current);

        auto keyed = [&](int c) {
            auto* track = document.track("look:" + prop.name, true);
            return track && !track->curves[size_t(c)].keys.empty();
        };

        // The diamond after a setting, as in Blender: keys it here, or takes that key away again.
        auto keyButton = [&](const char* id, std::vector<int> channels) {
            const float height = ImGui::GetFrameHeight();
            ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - scaled(14));
            const bool hit = ImGui::InvisibleButton(id, {scaled(14), height}),
                       over = ImGui::IsItemHovered();
            auto* track = document.track("look:" + prop.name, true);
            const bool here = track && track->curves[size_t(channels[0])].find(current) >= 0;
            const ImVec2 a = ImGui::GetItemRectMin();

            diamond(
                ImGui::GetWindowDrawList(),
                {a.x + scaled(7), a.y + height / 2},
                scaled(4.5f),
                here ? kGold : keyed(channels[0]) ? alpha(kGold, .45f)
                : over                 ? kText
                : alpha(kDim, .5f),
                0
            );

            tip(
                here ? "Remove this key"
                : "Key this on the current frame, so it can change over time"
            );

            if (!hit) {
                return;
            }

            edit(here ? "Remove key" : "Key setting");
            for (int c : channels) {
                if (!here) {
                    keyLook(shape, c);
                    continue;
                }

                auto& curve = track->curves[size_t(c)];
                std::erase_if(
                    curve.keys,
                    [&](auto& k) {
                        return std::fabs(k.frame - current) < .01f;
                    }
                );

                curve.updateHandles();
            }

            document.removeEmptyTracks();
            changed();
        };

        bool shownNow = look.shown > .5f;
        if (ImGui::Checkbox("Visible", &shownNow)) {
            edit("Visibility");
            showShape(shape, shownNow);
            changed();
        }

        keyButton(
            "shown",
            {LookShown}
        );

        if (prop.kind == ShapeKind::Light) {
            float bright = look.brightness;
            const bool moved = ImGui::DragFloat("Brightness", &bright, .02f, 0, 50, "%.2f");
            if (ImGui::IsItemActivated()) {
                edit("Light brightness");
            }

            if (moved) {
                if (keyed(LookBrightness)) {
                    keyLook(shape, LookBrightness, &bright);
                } else {
                    prop.intensity = bright;
                }

                changed();
            }

            keyButton("bright", {LookBrightness});
            auto* path = document.track(prop.name, true);
            const bool reaches = path && !path->curves[SclX].keys.empty();
            float reach = reaches ? path->evaluate(current, prop.base).scale.x : firstScale(prop);
            bool c = ImGui::DragFloat("Reach", &reach, 1, 10, 5000, "%.0f");

            if (ImGui::IsItemActivated()) {
                edit("Light reach");
            }

            if (c) {
                if (reaches) {
                    document.insertKey(prop.name, true, current, {{}, {}, {reach, reach, reach}}, KeyScl);
                } else {
                    prop.base.scale = {reach, reach, reach};
                }

                changed();
            }
        } else if (prop.kind == ShapeKind::Rope) {
            const Skeleton* skeleton = document.actorSkeleton(prop.ropeActor);
            if (ImGui::BeginCombo(
                "Ends at",
                !skeleton
                || prop.ropeBone.empty() ? "Hangs free" : (prop.ropeActor + ", "
                                                           + friendlyBone(prop.ropeBone)).c_str()
                )) {
                if (ImGui::Selectable("Hangs free", prop.ropeBone.empty())) {
                    edit("Rope end");
                    prop.ropeBone.clear();
                    prop.ropeActor.clear();
                }

                for (auto& candidate : document.skeleton.bones) {
                    if (document.activeCast >= 0 && candidate.name.find("Finger") == candidate.name.npos
                        && ImGui::Selectable(
                            friendlyBone(candidate.name).c_str(),
                            prop.ropeActor == document.activeName() && prop.ropeBone == candidate.name
                        )) {
                        edit("Rope end");
                        prop.ropeBone = candidate.name;
                        prop.ropeActor = document.activeName();
                    }
                }

                ImGui::EndCombo();
            }

            tip("The bone it is tied to, on the active actor. A rope longer than the distance sags.");
            BB_LIVE(
                "Rope length",
                ImGui::DragFloat(
                    "Length",
                    &prop.base.scale.z,
                    1,
                    10,
                    20000,
                    "%.0f",
                    ImGuiSliderFlags_AlwaysClamp
                )
            );

            float thick = prop.base.scale.x;
            const bool dragged = ImGui::DragFloat(
                "Thickness",
                &thick,
                .02f,
                .2f,
                50,
                "%.1f",
                ImGuiSliderFlags_AlwaysClamp
            );

            if (ImGui::IsItemActivated()) {
                edit("Rope thickness");
            }

            if (dragged) {
                prop.base.scale.x = prop.base.scale.y = thick;
                changed();
            }
        } else if (prop.kind == ShapeKind::Model) {
            ImGui::TextDisabled("%s", prop.model.c_str());
        } else if (prop.kind != ShapeKind::Mesh) {
            BB_PICK(
                "Shape type",
                ImGui::Combo("Type", &kind, "Box\0Plane\0Sphere\0Cylinder\0"),
                prop.kind = ShapeKind(kind)
            );
        }

        Vec3 tint = prop.kind == ShapeKind::Light ? look.color : prop.color;
        const bool tinted = ImGui::ColorEdit3("Color", &tint.x, ImGuiColorEditFlags_NoInputs);
        if (ImGui::IsItemActivated()) {
            edit("Color");
        }

        if (tinted) {
            if (prop.kind == ShapeKind::Light && keyed(LookRed)) {
                for (int c = 0; c < 3; ++c) {
                    keyLook(shape, LookRed + c, &tint[c]);
                }
            } else {
                prop.color = tint;
            }

            changed();
        }

        if (prop.kind == ShapeKind::Light) {
            keyButton("color", {LookRed, LookGreen, LookBlue});
        }

        if (ImGui::BeginCombo(
            "Attach to",
            prop.attachBone.empty() ? "The stage" : friendlyBone(prop.attachBone).c_str()
            )) {
            if (ImGui::Selectable("The stage", prop.attachBone.empty())) {
                edit("Attach prop");
                prop.attachBone.clear();
                prop.attachActor.clear();
            }

            for (auto& candidate : document.skeleton.bones) {
                if (candidate.name.find("Finger") == candidate.name.npos && ImGui::Selectable(
                    friendlyBone(candidate.name).c_str(),
                    candidate.name == prop.attachBone
                    )) {
                    edit("Attach prop");
                    prop.attachBone = candidate.name;
                    prop.attachActor = document.activeName();
                    prop.base.translation = {};

                    prop.base.rotation = {};
                }
            }

            ImGui::EndCombo();
        }
    }

    void Editor::drawCameraKeyProperties() {
        for (auto& cameraKey : document.camera) {
            if (!cameraKey.selected) {
                continue;
            }

            heading("Camera key");
            bool cutTo = cameraKey.cut;
            BB_PICK("Camera cut", ImGui::Checkbox("Cut to this shot", &cutTo), cameraKey.cut = cutTo);
            BB_LIVE(
                "Camera lens",
                ImGui::DragFloat("Field of view", &cameraKey.camera.fov, .2f, 5, 120, "%.0f\xC2\xB0")
            );

            BB_LIVE("Camera roll", ImGui::DragFloat("Roll", &cameraKey.camera.roll, .3f, -1080, 1080, "%.0f\xC2\xB0"));
            tip("Tilts the picture sideways. Key different amounts to spin the camera.");
            BB_LIVE("Camera shake", ImGui::DragFloat("Handheld", &cameraKey.camera.shake, .02f, 0, 10, "%.2f"));
            break;
        }
    }

    void Editor::drawMarkerProperties() {
        for (auto& marker : document.markers) {
            if (!marker.selected) {
                continue;
            }

            if (marker.kind == MarkerKind::Weather) {
                heading("Weather from here on");
                weatherPicker("Weather", &marker);
                BB_LIVE("Move marker", ImGui::DragFloat("Frame", &marker.frame, .2f, 0, 0, "%.0f"));
                break;
            }

            heading(marker.kind == MarkerKind::Event ? "Event" : "Note");
            BB_LIVE("Edit text", inputText("Text", marker.text));
            int kind = int(marker.kind);

            BB_PICK(
                "Marker type",
                ImGui::Combo("Type", &kind, "Note, for people\0Event, for the game\0"),
                marker.kind = MarkerKind(kind)
            );

            BB_LIVE("Move marker", ImGui::DragFloat("Frame", &marker.frame, .2f, 0, 0, "%.0f"));
            if (marker.kind == MarkerKind::Event && ImGui::BeginCombo("Preset", "Choose...")) {
                for (const char* e : {"preHitFrame", "weaponSwing", "HitFrame", "MCO_WinOpen", "MCO_WinClose",
                                      "MCO_PowerWinOpen", "MCO_PowerWinClose", "MCO_TransitionOpen",
                                      "MCO_TransitionClose", "MCO_Recovery", "FootLeft", "FootRight", "SoundPlay."}) {
                    if (ImGui::Selectable(e)) {
                        edit("Edit text");
                        marker.text = e;
                    }
                }

                ImGui::EndCombo();
            }
            break;
        }
    }

    void Editor::drawEffectProperties() {
        for (auto& effect : document.vfx) {
            if (!effect.selected) {
                continue;
            }

            heading("Visual effect");
            int kind = int(effect.kind);
            ImGui::TextWrapped("%s", effect.label().c_str());

            if (effect.source.empty()) {
                BB_PICK("Effect look", ImGui::Combo("Preview", &kind, kVfxNames, 7), effect.kind = VfxKind(kind));
            }

            if (ImGui::BeginCombo("Bone", friendlyBone(effect.bone).c_str())) {
                for (auto& candidate : document.skeleton.bones) {
                    if (candidate.name.find("Finger") == candidate.name.npos && ImGui::Selectable(
                        friendlyBone(candidate.name).c_str(),
                        candidate.name == effect.bone
                        )) {
                        edit("Effect bone");
                        effect.bone = candidate.name;
                        effect.actor = document.activeName();
                    }
                }

                ImGui::EndCombo();
            }

            const std::string was = effect.source;
            BB_LIVE("Effect source", inputText("In game", effect.source, "Skyrim.esm|0x12FCD"));
            if (effect.source != was) {
                effect.name.clear();   // that was another effect's
            }

            tip(
                "What plays in Skyrim: a spell or art object as Plugin.esp|0xFormID, an editor ID, or an animation event such as an MCO payload"
            );
            BB_LIVE("Effect timing", ImGui::DragFloat("Start", &effect.frame, .2f, 0, 0, "%.0f"));
            BB_LIVE("Effect timing", ImGui::DragFloat("Frames", &effect.duration, .2f, 1, 2000, "%.0f"));
            BB_LIVE("Effect size", ImGui::DragFloat("Size", &effect.scale, .01f, .05f, 20, "%.2f"));
            break;
        }
    }

    void Editor::drawKeyProperties() {
        int keyCount = 0;
        Key* one = nullptr;

        eachKey(
            [&](float&, bool& selection, Key* key) {
                if (selection && key) {
                    ++keyCount;
                    one = key;
                }
            }
        );

        if (keyCount) {
            heading(keyCount == 1 ? "Keyframe" : (std::to_string(keyCount) + " keys").c_str());
            int in = int(one->interpolation);
            if (ImGui::Combo("Curve", &in, "Constant\0Linear\0Bezier\0")) {
                setInterpolation(Interpolation(in));
            }

            if (keyCount == 1) {
                BB_LIVE("Key value", ImGui::DragFloat("Value", &one->value, .01f));
                for (auto& track : document.tracks) {
                    for (auto& c : track.curves) {
                        if (!c.keys.empty() && one >= &c.keys.front() && one <= &c.keys.back()) {
                            c.updateHandles();
                        }
                    }
                }
            }
        }
    }

    void Editor::drawClipProperties() {
        heading("Animation");
        BB_LIVE("Rename", inputText("Name", document.name));
        BB_LIVE("Author", inputText("Author", document.author));

        BB_LIVE(
            "Frame rate",
            ImGui::DragFloat(
                "Frame rate",
                &document.fps,
                .5f,
                1,
                240,
                "%.0f fps",
                ImGuiSliderFlags_AlwaysClamp
            )
        );

        bool loop = document.loop;
        BB_PICK("Looping", ImGui::Checkbox("Looping clip", &loop), document.loop = loop);

        if (!document.cast.empty()) {
            heading("World");
            ImGui::Combo(
                "Moves",
                &settings.world,
                "Nothing by itself\0Grass, wind and water\0Everything, people too\0"
            );

            tip(
                "What goes on by itself while you work and play. With grass, wind and water, characters wait with their AI switched off. Renders always show the world moving, and people only move if you choose everything."
            );
            drawSky();
        }

        ImGui::TextDisabled(
            "%.2f seconds, %d bones",
            double(float(document.end - document.start) / document.fps),
            int(document.skeleton.bones.size())
        );

        auto warn = checkEvents(document);
        if (!warn.empty()) {
            heading("Check before exporting");
            ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0xf0, 0xb0, 0x5a, 255));
            for (auto& w : warn) {
                ImGui::TextWrapped("%s", w.c_str());
            }

            ImGui::PopStyleColor();
        }

        ImGui::Spacing();
        float w = (ImGui::GetContentRegionAvail().x - scaled(6)) / 2;
        if (ImGui::Button("Export...", {w, 0})) {
            openExport = true;
        }

        tip("Save this actor's motion as an animation other mods can play: OAR, MCO, FNIS, Nemesis or Pandora");
        ImGui::SameLine();
        if (ImGui::Button("Render film...", {w, 0})) {
            openBake = true;
        }
    }

    void Editor::drawProperties() {
        const int bone = document.skeleton.find(active), shape = document.shapeIndex(activeShape);
        ImGui::PushItemWidth(-scaled(82));

        if (document.activeCast >= 0) {
            drawRecordButton();
        }
        if (bone >= 0 || shape >= 0) {
            drawTransform(bone, shape);
        }

        if (shape >= 0) {
            drawShapeProperties(size_t(shape));
        } else if (document.activeCast >= 0) {
            drawFace();
        }

        drawCameraKeyProperties();
        drawMarkerProperties();
        drawEffectProperties();
        drawSoundProperties();
        drawKeyProperties();
        addons->panels(BB_SPACE_PROPERTIES);
        drawClipProperties();

        ImGui::PopItemWidth();
    }
}   // namespace bb
