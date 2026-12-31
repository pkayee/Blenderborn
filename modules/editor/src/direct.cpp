// Directing the game: who is on stage, which picture it draws next, and filming the result.
#include <filesystem>
#include <utility>

#include "blenderborn/editor/editor.h"
#include "blenderborn/io/project.h"

namespace bb {
    // ---------------------------------------------------------------- the cast
    bool Editor::addActor(const std::string& ref, const std::string& name0) {
        Skeleton skeleton;
        Pose now;
        if (!host.readActor(ref, skeleton, now)) {
            notify(name0 + " is not loaded right now.", true);
            return false;
        }

        std::string name = name0;
        auto taken = [&] {
            return std::any_of(
                document.cast.begin(),
                document.cast.end(),
                [&](auto& c) {
                    return c.name == name;
                }
            );
        };

        for (int n = 2; taken(); ++n) {
            name = name0 + " " + std::to_string(n);
        }

        edit("Add " + name);
        if (document.cast.empty()) {
            // The first actor's feet become the origin, facing along its nose, so numbers stay small and readable.
            Vec3 nose = rotate(now[0].rotation, {0, 1, 0});
            const Place place = host.place();
            document.stageOrigin = now[0].translation;
            document.stageHeading = std::atan2(-nose.x, nose.y);
            document.stageName = place.name;
            document.stagePlace = place.area;
        }

        Transform stage{document.stageOrigin, axisAngle({0, 0, 1}, document.stageHeading), {1, 1, 1}};
        now[0] = stage.inverse() * now[0];
        document.cast.push_back({name, ref, withPlacement(skeleton, now[0]), {}});
        document.activate(int(document.cast.size()) - 1);

        // Hold the pose it has now, so nobody snaps to a T-pose.
        for (size_t i = 1; i < now.size(); ++i) {
            if (document.skeleton.bones[i].extra) {
                continue;   // left to physics
            }

            const Transform& transform = document.skeleton.bones[i].rest;
            const bool isTurned = angleBetween(now[i].rotation, transform.rotation) > 1e-3f;
            const bool isMoved = length(now[i].translation - transform.translation) > .05f;
            const unsigned channels = (isTurned ? KeyRot : 0u) | (isMoved ? KeyLoc : 0u);

            if (channels) {
                document.insertKey(document.skeleton.bones[i].name, false, float(document.start), now[i], channels);
            }
        }

        selected.clear();
        active.clear();
        activeShape.clear();
        pending.clear();
        changed();
        notify(name + " is in the film");

        return true;
    }

    void Editor::addCopy(const std::string& person, const std::string& name, const std::string& role) {
        auto used = [&](const std::string& ref) {
            return std::any_of(
                document.cast.begin(),
                document.cast.end(),
                [&](auto& c) {
                    return c.ref == ref;
                }
            ) || std::any_of(arriving.begin(), arriving.end(), [&](auto& a) { return a.ref == ref; });
        };

        int n = 1;
        while (used(copyRef(person, n))) {
            ++n;
        }

        arriving.push_back({copyRef(person, n), name, role});
        notify("Bringing in " + name + "...");
    }

    void Editor::updateCopies() {
        // The film decides who has to exist, so undo, opening a project and removing an actor need nothing special.
        std::vector<std::string> refs;
        for (auto& member : document.cast) {
            if (isCopy(member.ref)) {
                refs.push_back(member.ref);
            }
        }

        for (auto& arrival : arriving) {
            refs.push_back(arrival.ref);
        }
        if (!host.keepCopies(refs) || arriving.empty() || modal.kind != Modal::None || filming() || recording) {
            return;
        }

        for (auto& arrival : std::exchange(
            arriving,
            {}
             )) {
            if (arrival.role.empty()) {
                if (addActor(arrival.ref, arrival.name) && lastView) {
                    bringIntoView();
                }
                continue;
            }

            for (size_t i = 0; i < document.cast.size(); ++i) {
                if (document.cast[i].name == arrival.role) {
                    changeRole(i, {arrival.ref, arrival.name, 0});
                    break;
                }
            }
        }
    }

    void Editor::activateActor(int castIndex) {
        if (castIndex == document.activeCast) {
            return;
        }

        pending.clear();
        selected.clear();
        active.clear();
        activeShape.clear();
        document.activate(castIndex);
        ++revision;
    }

    int Editor::worldLife() const {
        const BB_World world = addons ? addons->world() : BB_WORLD_AS_SET;
        return world == BB_WORLD_AS_SET ? settings.world : int(world) - 1;
    }

    StageState Editor::stageAt(
        float frame,
        const Camera& camera,
        const Pose* active,
        const std::vector<std::pair<std::string, Transform>>* moved
    ) const {
        StageState stage = evaluateStage(document, frame, camera, active, moved);
        std::erase_if(stage.actors, [&](auto& a) { return addons->released(a.name); });   // somebody else is animating them
        return stage;
    }

    bool Editor::startCapture(const std::vector<int>& castIndices) {
        if (recording || filming()) {
            return false;
        }

        std::vector<Host::RecordOf> list;
        for (int i : castIndices) {
            if (i < 0 || i >= int(document.cast.size()) || document.cast[size_t(i)].ref.empty()) {
                return false;
            }

            list.push_back(
                {document.cast[size_t(i)].ref,
                 i == document.activeCast ? document.skeleton : document.cast[size_t(i)].skeleton}
            );
        }

        if (list.empty()) {
            return false;
        }

        playing = false;
        capturing = castIndices;
        recording = true;
        host.startRecording(list);

        return true;
    }

    int Editor::stopCapture(bool keep) {
        if (!std::exchange(recording, false)) {
            return 0;
        }

        float fps = 30;
        const auto takes = host.stopRecording(fps);

        size_t frames = 0;
        for (auto& t : takes) {
            frames = std::max(frames, t.size());
        }
        if (!keep || !frames) {
            return 0;
        }

        edit("Record from the game");
        const int was = document.activeCast;

        const std::string name = document.name;
        for (size_t i = 0; i < takes.size() && i < capturing.size(); ++i) {
            if (takes[i].empty() || capturing[i] >= int(document.cast.size())) {
                continue;
            }

            document.activate(capturing[i]);
            SampledClip clip;
            clip.name = name;
            clip.skeleton = document.skeleton;
            clip.frames = takes[i];
            clip.fps = fps;
            applyClip(clip, document);
        }

        document.activate(was);
        std::string done = "Recorded " + std::to_string(frames) + " frames";
        if (takes.size() > 1) {
            done += " of " + std::to_string(takes.size()) + " actors";
        }

        applyLoaded(done);

        return int(frames);
    }

    void Editor::openStage() {
        addons->emit(BB_ON_STAGE_OPENED);
        interfaceHidden = false;
        scheduler.reset();

        if (!freshReplay.empty()) {
            const std::string file = std::exchange(freshReplay, {});
            if (dirty && !document.cast.empty()) {
                pendingOpen = file;
                openConfirm = true;   // asks about the other one first
            } else if (openAny(file)) {
                return openWorkspace("Film");
            }
        }

        // A film stays where it was set up. If there is none yet, start again from where everyone stands now.
        if (!document.cast.empty() && (dirty || !path.empty())) {
            return;
        }

        document = Document{};
        pending.clear();
        nearby = host.nearbyActors();

        if (nearby.empty() || !addActor(nearby[0].ref, nearby[0].name)) {
            return;
        }

        history.clear();
        dirty = false;
        notes.clear();
        openWorkspace(workspace);
    }

    void Editor::closeStage() {
        addons->emit(BB_ON_STAGE_CLOSED);
        if (recording) {
            stopCapture(true);
        }
        if (filming()) {
            finishFilm("Stopped, because the interface was closed.");
        }
        if (modal.kind != Modal::None) {
            cancelModal();
        }

        playing = false;
        grab = {};
        dropEffects();
        player.close();
        host.releaseStage();
        linesOf.clear();
        assets = nullptr;   // some megabytes
        assetsFound.clear();
        lineHitsFor.clear();   // it may be another save next time
        arriving.clear();
        host.keepCopies({});   // back when the film is
    }

    // ---------------------------------------------------------------- which picture next
    Camera Editor::filmCamera(float frame) const {
        if (!document.camera.empty()) {
            return document.evaluateCamera(frame);
        }
        return lastView ? lastView->view.camera : Camera{};
    }

    void Editor::requestStage() {
        std::vector<std::pair<std::string, Transform>> moved(pendingShapes.begin(), pendingShapes.end());
        if (filming()) {
            if (film.shown) {
                return;   // the game is still drawing this step
            }

            film.shown = true;
            moments(film.last, film.step.frame, false);
            film.last = film.step.frame;

            // Holding still between pictures keeps the world's clock exactly in step with the film.
            StageState stage = stageAt(film.step.frame, filmCamera(film.step.frame));
            film.scale = Projector(stage.camera, float(film.gameWidth), float(film.gameHeight)).scale;
            const float even = film.step.probe ? 1 : evenTurns(film.gameWidth, film.scale);
            film.shiftX = film.step.shiftX * even;
            film.shiftY = film.step.shiftY * even;
            stage.turn = viewTurn(film.shiftX, film.shiftY, film.scale);
            host.showStage(
                stage,
                {film.step.seconds > 0 ? WorldTime::Step : WorldTime::Paused, film.step.seconds, worldLife() == 2}
            );

            return;
        }

        for (int s : scheduler.unused()) {
            host.dropPicture(s);
        }

        const int life = worldLife();
        WorldTime time;
        time.people = life == 2 || recording;

        if (playing) {
            dropEffects();
        }

        // The game only loads and moves an effect while time runs.
        const float step = playing || recording ? 0 : previewEffects();
        if (recording || life > 0 || (playing && effectsNear(current))) {
            time.mode = WorldTime::Run;
        } else if (step > 0) {
            time.mode = WorldTime::Step;
            time.seconds = step;
        }

        Pose pose = currentPose();
        if (interfaceHidden) {
            return host.showStage(stageAt(current, filmCamera(current), &pose, &moved), time);
        }

        // People arriving, or changing clothes: what was taken meanwhile shows them half done.
        const bool ready = host.isReady();
        revision += ready && !wasReady;
        wasReady = ready;
        scheduler.settleFrames = settings.settleFrames;
        scheduler.playsAll = settings.playAll;
        scheduler.playSettle = host.mixesFrames() ? std::max(1, settings.settleFrames / 2) : 0;
        scheduler.isAlive = life > 0 && modal.kind == Modal::None;
        scheduler.pass(frameTime);

        const auto* shot = scheduler.next(playing);
        if (!shot) {
            return host.showStage(stageAt(current, filmCamera(current), &pose, &moved), time);
        }

        if (shot->ghost) {
            host.showStage(stageAt(shot->frame, shot->camera), time);
        } else {
            host.showStage(
                stageAt(shot->frame, shot->camera, document.activeCast >= 0 ? &pose : nullptr, &moved),
                time
            );
        }
    }

    bool Editor::effectsNear(float frame) const {
        return std::any_of(
            document.vfx.begin(),
            document.vfx.end(),
            [&](auto& v) {
                return !v.muted && frame >= v.frame - 2 && frame <= v.frame + v.duration + document.fps / 2;
            }
        );
    }

    void Editor::dropEffects() {
        if (effectsShown) {
            host.stopEffects();
            ++revision;
        }

        effectsShown = false;
        effectsFor = 0;
        effectsRoll = 0;
    }

    // Shows the effects of the current frame while nothing plays: starts them, and lets time run until they are as old
    // as they would be here. Returns how much time should pass now, in seconds.
    float Editor::previewEffects() {
        if (modal.kind != Modal::None) {
            return 0;
        }

        uint64_t key = 1469598103934665603ull;
        auto add = [&](const void* user, size_t n) {
            for (size_t i = 0; i < n; ++i) {
                key = (key ^ static_cast<const unsigned char*>(user)[i]) * 1099511628211ull;
            }
        };

        std::vector<const VfxEvent*> on;
        for (auto& effect : document.vfx) {
            if (effect.muted || current < effect.frame || current > effect.frame + effect.duration) {
                continue;
            }
            if (effect.source.find("0x") == std::string::npos) {
                continue;   // may be an animation event, which would make the actor act
            }

            on.push_back(&effect);
            add(&effect.frame, sizeof effect.frame);
            add(&effect.duration, sizeof effect.duration);

            for (auto* t : {&effect.source, &effect.bone, &effect.actor}) {
                add(t->data(), t->size() + 1);
            }
        }

        if (!on.empty()) {
            add(&current, sizeof current);
        }

        if (key != effectsFor) {
            dropEffects();
            effectsFor = key;
            effectsWait = on.empty() ? 0 : .25f;   // not while still scrubbing
        }

        if (effectsWait > 0) {
            if ((effectsWait -= frameTime) > 0) {
                return 0;
            }

            float age = 0;
            for (auto* effect : on) {
                std::string ref;
                if (document.activeCast >= 0) {
                    ref = document.cast[size_t(document.activeCast)].ref;
                }

                for (auto& member : document.cast) {
                    if (member.name == effect->actor) {
                        ref = member.ref;
                    }
                }

                host.playEffect(ref, *effect, 3600);
                age = std::max(age, (current - effect->frame) / document.fps);
            }

            effectsShown = true;
            effectsRoll = std::clamp(age, .4f, 4.f);   // at least long enough to load and begin
        }

        if (effectsRoll <= 0) {
            return 0;
        }

        const float step = std::min(effectsRoll, .05f);
        effectsRoll -= step;
        ++revision;   // the pictures are out of date

        return step;
    }

    void Editor::moments(float from, float to, bool wrapped) {
        auto crossed = [&](float x) { return wrapped ? x > from || x <= to : x > from && x <= to; };
        auto ref = [&](const std::string& who) {
            for (auto& member : document.cast) {
                if (member.name == who) {
                    return member.ref;
                }
            }

            return document.activeCast >= 0 ? document.cast[size_t(document.activeCast)].ref : std::string();
        };

        for (auto& effect : document.vfx) {
            if (!effect.muted && crossed(effect.frame)) {
                host.playEffect(ref(effect.actor), effect, effect.duration / document.fps);
            }
        }

        for (auto& marker : document.markers) {
            if (marker.kind == MarkerKind::Event && crossed(marker.frame)) {
                host.sendEvent(ref(""), marker.text);
            }
        }
    }

    // ---------------------------------------------------------------- filming
    bool Editor::startFilm(const FilmSettings& settings, const std::string& out, bool png, std::string& error) {
        if (filming()) {
            error = "A film is already being rendered.";
            return false;
        }

        std::error_code problem;
        if (auto path = toPath(out).parent_path(); !path.empty()) {
            std::filesystem::create_directories(path, problem);
        }

        if (!png && !VideoWriter::available()) {
            error =
                "ffmpeg was not found. Install the mod again, or put ffmpeg.exe in the game folder, or choose PNG frames.";

            return false;
        }

        playing = false;
        dropEffects();
        player.stop();

        // The sound is mixed first, from the same timeline, so it cannot drift from the pictures.
        film.sound.clear();
        film.subtitles = filmSubtitles;
        burnt = {};

        if (std::any_of(document.sounds.begin(), document.sounds.end(), [](auto& c) { return !c.file.empty(); })) {
            for (auto& cue : document.sounds) {
                clipOf(cue.file);
            }
            while (bank.loading()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }

            updateSounds();

            // Beside PNG frames it is part of the result. For a video, only ffmpeg needs it.
            film.sound = png ? out + ".wav" : scratchFile(".wav");
            if (!writeWav(
                film.sound,
                mixFilm(
                    document,
                    settings.start,
                    settings.end - settings.start + 1,
                    [this](float f) {
                        return filmCamera(f);
                    },
                    [this](auto& f) { return clipOf(f); }),
                error
                )) {
                return false;
            }
        }

        const FilmSettings complete = filmFor(settings);
        film.gameWidth = film.gameHeight = 0;
        host.pictureSize(film.gameWidth, film.gameHeight);
        sizeOfFilm(this->settings.filmHeight, film.gameWidth, film.gameHeight, film.width, film.height);
        film.plan = std::make_unique<FilmPlan>(complete, document);
        film.png = png;
        film.base = out;
        film.settings = settings;
        film.out = out + (png ? "" : ".mp4");
        film.done = 0;
        film.began = std::chrono::steady_clock::now();
        film.last = float(settings.start) - .5f;

        film.shown = false;
        film.sum = {};
        film.sum.setSize(film.width, film.height, film.plan->isShifting());

        if (!film.plan->next(film.step)) {
            film.plan = nullptr;
            error = "The film has no frames.";
            return false;
        }

        return true;
    }

    void Editor::sizeOfFilm(int asked, int gameWidth, int gameHeight, int& width, int& height) {
        width = gameWidth;
        height = gameHeight;
        if (asked > 0 && gameHeight > 0 && asked != gameHeight) {
            height = std::max(2, asked / 2 * 2);   // videos need even sizes
            width = std::max(2, int(std::lround(double(gameWidth) * height / gameHeight / 2)) * 2);
        }
    }

    FilmSettings Editor::filmFor(const FilmSettings& asked) const {
        FilmSettings complete = asked;
        int gameWidth = 0, gameHeight = 0, width = 0, height = 0;
        if (host.pictureSize(gameWidth, gameHeight) && gameHeight > 0) {
            sizeOfFilm(settings.filmHeight, gameWidth, gameHeight, width, height);
            complete.enlarge = float(height) / float(gameHeight);
        }

        complete.detailed = settings.filmDetailed;
        constexpr int kUntilMixed = 12;   // frames until TAA and DLSS show little of what was before
        complete.settle = host.mixesFrames() ? std::max(kUntilMixed, asked.hold) : asked.hold;

        if (complete.detailed && complete.enlarge > 1) {
            complete.hold = 0;   // each shifted picture waits by itself
        }

        return complete;
    }

    // Another mod may move the camera too, so look whether the shift does what it should.
    void Editor::probeShift() {
        if (!host.readFrame(film.image)) {
            return;
        }

        if (film.step.probe == 1) {
            film.probe = middleOf(film.image);   // towards the rim, turning moves things further
            return;
        }

        float x = 0, y = 0;
        const bool seen = measureShift(film.probe, middleOf(film.image), x, y);
        film.probe = {};
        constexpr float kCloseEnough = .5f;
        const bool works = seen && std::fabs(x - FilmPlan::kProbeX) < kCloseEnough
            && std::fabs(y - FilmPlan::kProbeY) < kCloseEnough;
        char measured[120];

        std::snprintf(
            measured,
            sizeof measured,
            "Shifted the view by %.1f %.1f pixels, and saw %.2f %.2f%s.",
            double(FilmPlan::kProbeX),
            double(FilmPlan::kProbeY),
            double(x),
            double(y),
            seen ? "" : ", but the picture has too little in it to tell"
        );

        host.writeLog(measured);
        if (!works) {
            film.plan->shiftWorks(false);
            film.sum.setSize(film.width, film.height, false);
            notify("More detail is not possible here, so the film is only enlarged. Blenderborn.log says why.", true);
        }
    }

    void Editor::videoEnded(const std::string& error) {
        std::string reason = error;
        if (!film.png && !film.video.close(reason)) {
            reason = reason.empty() ? "ffmpeg stopped." : reason;
        }
        if (film.png || !film.video.canStartOver()) {
            return finishFilm(reason);
        }

        // Each encoder that fails is not used again, so this ends.
        const std::string base = film.base;
        const FilmSettings again = film.settings;
        host.writeLog(reason);
        std::error_code problem;
        std::filesystem::remove(toPath(film.sound), problem);
        film.plan = nullptr;
        notify("ffmpeg broke down at frame " + std::to_string(film.done) + ". Starting over in another way.", true);

        std::string cannot;
        if (!startFilm(again, base, false, cannot)) {
            finishFilm(cannot);
        }
    }

    void Editor::framesInstead() {
        notify(
            "ffmpeg does not work on this computer, so the film is saved as PNG frames. Blenderborn.log says why.",
            true
        );

        film.png = true;
        film.out = film.base;

        if (!film.sound.empty()) {
            const std::string sound = std::exchange(film.sound, film.base + ".wav");
            std::error_code problem;
            std::filesystem::copy_file(
                toPath(sound),
                toPath(film.sound),
                std::filesystem::copy_options::overwrite_existing,
                problem
            );

            std::filesystem::remove(toPath(sound), problem);
        }
    }

    void Editor::finishFilm(const std::string& error) {
        std::string reason = error;
        if (!film.png) {
            std::string e;
            if (!film.video.close(e) && reason.empty()) {
                reason = e;
            }
        }

        bool beside = false;
        if (std::error_code problem; !film.png && !film.sound.empty()) {
            // A video that could only be made without its sound gets it as a file.
            beside = film.video.isSilent() && reason.empty()
                && std::filesystem::copy_file(
                toPath(film.sound),
                toPath(film.base + ".wav"),
                std::filesystem::copy_options::overwrite_existing,
                problem
                );

            std::filesystem::remove(toPath(film.sound), problem);
        }

        if (!film.png && reason.empty()) {
            film.out = film.video.savedAs();
        }

        const bool isElsewhere = !film.png && film.out != film.base + ".mp4";
        film.plan = nullptr;
        scheduler.reset();
        ++revision;

        if (reason.empty()) {
            notify(
                "Saved " + fullPath(film.out) + (film.png ? "_00000.png and so on" : "")
                + (isElsewhere ? ". The film with the usual name is open in another program." : "")
                + (beside ? ". Its sound is beside it, as a WAV file." : "")
            );
        } else {
            notify(reason, true);
        }
    }

    void Editor::gameFrameFinished() {
        if (!filming()) {
            if (int slot = scheduler.finished(); slot >= 0) {
                host.storeFrame(slot);
            }
            return;
        }

        if (!film.shown) {
            return;
        }

        film.shown = false;
        if (film.step.probe) {
            probeShift();
        }

        if (film.step.grab) {
            std::string error;
            if (!host.readFrame(film.image)) {
                return finishFilm(
                    "The game's picture is in a format Blenderborn cannot read. Turn off HDR output and try again."
                );
            }

            if (film.image.width != film.gameWidth || film.image.height != film.gameHeight) {
                return videoEnded("The game's resolution changed, so the film stopped.");
            }

            if (film.done == 0 && film.sum.count() == 0 && !film.png && !film.video.open(
                film.out,
                film.width,
                film.height,
                document.fps,
                error,
                film.sound,
                settings.filmOnCard
                )) {
                host.writeLog(error);
                framesInstead();
            }

            film.sum.add(film.image, film.shiftX, film.shiftY, film.scale);
            if (film.step.last) {
                Image done = film.sum.take();
                if (film.subtitles) {
                    burnSubtitle(done, std::round(film.step.frame));
                }

                char n[24];
                std::snprintf(n, sizeof n, "_%05d.png", film.step.index);
                if (film.png ? !writePng(film.out + n, done, error) : !film.video.add(done, error)) {
                    return videoEnded(error);
                }

                ++film.done;
            }
        }

        if (!film.plan->next(film.step)) {
            videoEnded("");
        }
    }
}   // namespace bb
