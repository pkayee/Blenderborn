#include "blenderborn/stage/face.h"
#include "blenderborn/stage/host.h"
#include "blenderborn/stage/sound.h"

namespace bb {
    // Whoever has a line in the film gets a mouth that says it. Keys on the same slider win where they are stronger.
    static void addSpeech(const Document& document, float frame, StageState::Actor& actor) {
        float mouth[kMouthShapes] = {};
        bool any = false;

        for (auto& cue : document.sounds) {
            if (cue.muted || !cue.lips || cue.actor != actor.name || actor.name.empty()) {
                continue;
            }

            any = true;
            auto file = document.soundFiles.find(cue.file);
            speak(
                cue,
                file == document.soundFiles.end() ? nullptr : file->second.loudness.get(),
                (frame - cue.frame) / document.fps,
                mouth
            );
        }

        if (!any) {
            return;
        }

        for (auto& slider : faceSliders()) {
            if (slider.group != FaceSlider::Mouth || slider.index >= kMouthShapes) {
                continue;
            }

            auto it = std::find_if(
                actor.face.begin(),
                actor.face.end(),
                [&](auto& x) {
                    return x.first == slider.name;
                }
            );

            // Zeros too, or the mouth would stay as the last word left it.
            if (it == actor.face.end()) {
                actor.face.emplace_back(slider.name, mouth[slider.index]);
            } else {
                it->second = std::max(it->second, mouth[slider.index]);
            }
        }
    }

    StageState evaluateStage(
        const Document& film,
        float frame,
        const Camera& camera,
        const Pose* activePose,
        const std::vector<std::pair<std::string, Transform>>* moved
    ) {
        StageState stage;
        stage.document = &film;
        stage.frame = frame;
        stage.camera = camera.shaken(frame).physical();

        Pose activeWorld;
        if (film.activeCast >= 0) {
            activeWorld = film.skeleton.toWorld(activePose ? *activePose : film.evaluatePose(frame));
        }

        for (size_t i = 0; i < film.cast.size(); ++i) {
            StageState::Actor actor;
            actor.name = film.cast[i].name;
            actor.ref = film.cast[i].ref;
            bool on = int(i) == film.activeCast;
            actor.skeleton = on ? &film.skeleton : &film.cast[i].skeleton;
            actor.pose = on ? (activePose ? *activePose : film.evaluatePose(frame)) : film.actorPose(actor.name, frame);

            for (auto& track : film.actorTracks(i)) {
                if (!track.isShape && track.target.starts_with("face:")) {
                    actor.face.emplace_back(track.target.substr(5), track.curves[0].evaluate(frame, 0));
                }
            }

            for (auto& track : film.actorTracks(i)) {
                if (!track.isShape && track.target == kArmedTrack) {
                    actor.armed = track.curves[0].evaluate(frame, 0) > 0;
                }
            }

            addSpeech(film, frame, actor);
            stage.actors.push_back(std::move(actor));
        }

        for (size_t i = 0; i < film.shapes.size(); ++i) {
            const Look look = film.evaluateLook(i, frame);
            if (look.shown < .5f) {
                continue;
            }

            const Transform* at = nullptr;
            if (moved) {
                for (auto& m : *moved) {
                    if (m.first == film.shapes[i].name) {
                        at = &m.second;
                    }
                }
            }

            Transform transform;
            if (!at) {
                transform = film.evaluateShape(i, frame, film.activeCast >= 0 ? &activeWorld : nullptr);
            } else {
                // A prop being dragged: its new local transform, still riding on its bone.
                transform = *at;
                const Shape& shape = film.shapes[i];

                const Skeleton* skeleton = film.actorSkeleton(shape.attachActor);
                if (int bone = skeleton && !shape.attachBone.empty() ? skeleton->find(shape.attachBone) : -1;
                    bone >= 0) {
                    transform = (shape.attachActor == film.activeName() ? activeWorld : skeleton->toWorld(
                        film.actorPose(
                            shape.attachActor,
                            frame
                        )
                                 ))[size_t(bone)] * transform;
                }
            }

            if (film.shapes[i].kind != ShapeKind::Rope) {
                stage.props.push_back({&film.shapes[i], transform, -1, look});
                continue;
            }

            const Shape& rope = film.shapes[i];
            const Skeleton* skeleton = film.actorSkeleton(rope.ropeActor);
            Vec3 end;

            const int bone = skeleton && !rope.ropeBone.empty() ? skeleton->find(rope.ropeBone) : -1;
            if (bone >= 0) {
                end = (rope.ropeActor == film.activeName() ? activeWorld : skeleton->toWorld(
                    film.actorPose(
                        rope.ropeActor,
                        frame
                    )
                       ))[size_t(bone)].translation;
            }

            const auto parts = ropeParts(rope, transform, bone >= 0 ? &end : nullptr);
            for (size_t k = 0; k < parts.size(); ++k) {
                stage.props.push_back({&film.shapes[i], parts[k], int(k), look});
            }
        }

        for (auto& track : film.tracks) {
            if (track.isShape && track.target == "world:hour" && !track.curves[0].keys.empty()) {
                stage.hour = track.curves[0].evaluate(frame, -1);
            }
        }

        // The last change before this frame. The first one also counts for what comes before it.
        const Marker* sky = nullptr;
        for (auto& marker : film.markers) {
            if (marker.kind == MarkerKind::Weather && !marker.source.empty()
                && (!sky || (marker.frame <= frame && marker.frame >= sky->frame)
                    || (sky->frame > frame
                        && marker.frame < sky->frame))) {
                sky = &marker;
            }
        }

        if (sky) {
            stage.weather = sky->source;
        }

        return stage;
    }
}   // namespace bb
