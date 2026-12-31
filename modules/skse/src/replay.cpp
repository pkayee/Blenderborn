#include "replay.h"

#include <chrono>

#include "blenderborn/io/project.h"
#include "blenderborn/stage/face.h"
#include "blenderborn/core/text.h"
#include "convert.h"
#include "forms.h"

namespace bb {
    namespace {
        constexpr float kReach = 4000;   // units around the player, about 57 meters
        constexpr std::size_t kMostFiles = 250, kMostBytes = 64u << 20;

        // "Meshes\Magic\Fire.nif" to "magic\fire.nif", and what to call it.
        std::string modelPath(const char* m) {
            std::string path = gamePath(m ? m : "");

            for (const char* top : {"data\\", "meshes\\"}) {
                if (path.starts_with(top)) {
                    path.erase(0, std::strlen(top));
                }
            }

            return path;
        }

        std::string shortName(const std::string& path) {
            std::string n = path.substr(path.find_last_of("\\/") + 1);
            return n.substr(0, n.rfind('.'));
        }

        const void* whereabouts() {
            auto* playerCharacter = RE::PlayerCharacter::GetSingleton();
            if (auto* worldSpace = playerCharacter ? playerCharacter->GetWorldspace() : nullptr) {
                return worldSpace;
            }
            return playerCharacter ? playerCharacter->GetParentCell() : nullptr;
        }

        std::uint64_t idOf(const void* user) {
            return std::uint64_t(reinterpret_cast<std::uintptr_t>(user));
        }

        // BSXAudio2GameSound::PlayImpl. Everything that can be heard comes through here, whoever asked for it.
        struct SoundHook {
            static void thunk(RE::BSGameSound* self) {
                Replay::get().soundBegins(self);
                original(self);
            }

            static inline REL::Relocation<decltype(thunk)> original;
            static void install() {
                REL::Relocation<std::uintptr_t> v{RE::VTABLE_BSXAudio2GameSound[0]};
                original = v.write_vfunc(0x15, thunk);
            }
        };
    }   // namespace

    Replay& Replay::get() {
        static Replay& replay = *new Replay;   // never destroyed, see overlay.cpp
        return replay;
    }

    void Replay::install() {
        if (!REL::Module::IsVR()) {
            SoundHook::install();
        }
    }

    void Replay::say(const std::string& text) {
        SKSE::log::info("{}", text);
        RE::SendHUDMessage::ShowHUDMessage(text.c_str(), nullptr, false);
    }

    void Replay::soundBegins(RE::BSGameSound* sound) {
        if (!listening_ || !sound || sound->IsMusic()) {
            return;
        }

        Noise noise;
        noise.file = std::uint64_t(sound->resourceID.dir) << 32 | sound->resourceID.file;
        if (!noise.file) {
            return;
        }

        noise.volume = std::clamp(sound->volume, 0.f, 2.f) * std::pow(10.f, -float(sound->staticAttenuation) / 2000);   // in hundredths of a decibel

        // The player's own volume sliders. Without them everything is far louder than it was in the game.
        auto slider = [](float v) { return std::isfinite(v) ? std::clamp(v, .02f, 1.f) : 1.f; };
        if (sound->category) {
            noise.volume *= slider(sound->category->GetCategoryVolume());
        }
        if (auto* audioManager = RE::BSAudioManager::GetSingleton()) {
            noise.volume *= slider(audioManager->masterVolume);
        }

        noise.volume *= loud_;
        noise.placed = sound->QPositionSet();
        if (noise.placed) {
            RE::NiPoint3 at;
            sound->GetEmitterPositionImpl(at);
            noise.at = fromNi(at);
            noise.placed = std::isfinite(noise.at.x) && std::isfinite(noise.at.y) && std::isfinite(noise.at.z);
        }

        std::scoped_lock lock(lock_);
        if (noises_.size() < 512) {
            noises_.push_back(noise);
        }
    }

    // ---------------------------------------------------------------- recording
    void Replay::start(const Limits& limits) {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* body = player ? player->Get3D(false) : nullptr;
        if (!body) {
            return;
        }
        if (busy()) {
            return say(step_ == Step::Record ? "Already recording." : "Still saving the last replay.");
        }

        // The player's place becomes the middle of the stage, facing the same way.
        const Transform at = fromNi(body->world);
        const Vec3 nose = rotate(at.rotation, {0, 1, 0});
        const float heading = std::atan2(-nose.x, nose.y);
        stage_ = {at.translation, axisAngle({0, 0, 1}, heading), {1, 1, 1}};
        limits_ = limits;
        place_ = whereabouts();
        placeName_ = GameHost::get().place().name;
        auto* calendar = RE::Calendar::GetSingleton();

        take_ = std::make_unique<ReplayTake>(
            placeName_,
            at.translation,
            heading,
            calendar && calendar->gameHour ? calendar->gameHour->value : -1.f
        );

        take_->setArea(GameHost::get().place().area);
        if (const auto sky = GameHost::weatherNow(); !sky.id.empty()) {
            take_->setWeather(sky.id, sky.label);
        }

        people_.clear();
        byHandle_.clear();
        spoken_.clear();
        files_.clear();
        toRead_.clear();
        bytes_ = 0;
        lastTime_ = metAt_ = -1;

        {
            std::scoped_lock lock(lock_);
            clock_ = 0;
            noises_.clear();
        }

        step_ = Step::Record;
        loud_ = limits.volume;
        if (limits.sounds) {
            names_.prepare();
            listening_ = true;
        }

        meet(std::size_t(limits.people));
        say(
            "Recording a replay of " + std::to_string(people_.size()) + (people_.size() ==
                                                                         1 ? " person." : " people.")
        );
    }

    void Replay::stop(const char* why) {
        if (!recording()) {
            return;
        }

        listening_ = false;
        people_.clear();   // lets go of their bodies, which may be about to be unloaded
        if (take_->seconds() < .2f) {
            take_ = nullptr;
            step_ = Step::Idle;
            return say("The replay was too short to keep.");
        }

        step_ = Step::Names;
        say(
            (why ? std::string(why) + " " : "") + "Saving " + std::to_string(int(take_->seconds() + .5f))
            + " seconds of replay..."
        );
    }

    void Replay::mark() {
        if (recording()) {
            take_->mark();
            say("Marked.");
        }
    }

    void Replay::meet(std::size_t most) {
        std::size_t added = 0;
        for (auto& one : GameHost::get().nearbyActors()) {
            if (people_.size() >= std::size_t(limits_.people) || added >= most || one.distance > kReach) {
                break;
            }

            auto* form = one.ref == "player" ? RE::PlayerCharacter::GetSingleton() : findForm(one.ref);
            auto* actor = form ? form->As<RE::Actor>() : nullptr;
            if (!actor) {
                continue;
            }

            const RE::ActorHandle actorHandle = actor->GetHandle();
            if (byHandle_.count(actorHandle.native_handle())) {
                continue;
            }

            Skeleton skeleton;
            Pose now;
            if (!GameHost::get().readActor(one.ref, skeleton, now)) {
                continue;
            }

            Person person;
            person.id = take_->join(one.ref, one.name, skeleton);
            person.who = actorHandle;
            person.rig.skeleton = std::move(skeleton);
            byHandle_[actorHandle.native_handle()] = person.id;
            people_.push_back(std::move(person));
            ++added;
        }
    }

    void Replay::look() {
        float time;
        std::vector<Noise> noises;
        {
            std::scoped_lock lock(lock_);
            time = clock_;
            noises.swap(noises_);
        }

        if (time <= lastTime_) {
            return;   // the game is paused, by a menu for example
        }
        if (whereabouts() != place_) {
            return stop("You went somewhere else.");
        }
        if (time > limits_.seconds) {
            return stop("The replay is as long as it can be.");
        }
        if (metAt_ < 0) {
            metAt_ = time;
        }

        if (time - metAt_ > .5f) {
            metAt_ = time;
            meet(1);   // reading a skeleton takes a moment, so one at a time
        }

        Projector view;
        if (!CameraRig::actual(stage_, 1920, 1080, view)) {
            return;
        }

        lastTime_ = time;
        const Transform toStage = stage_.inverse();
        take_->begin(time, view.eye, view.rotation, deg(2 * std::atan(view.height / (2 * view.scale))));

        if (auto* calendar = RE::Calendar::GetSingleton(); calendar && calendar->gameHour) {
            take_->setHour(calendar->gameHour->value);
        }

        std::vector<float> face;
        for (auto& person : people_) {
            const auto actor = person.who.get();
            auto* root = actor ? actor->Get3D(false) : nullptr;
            if (!root) {
                person.rig.root = nullptr;
                person.body.reset();
                continue;
            }

            if (person.body.get() != root) {
                person.body.reset(root);
                person.rig.bind(root);
            }

            face.clear();
            if (auto* faceGenAnimationData = actor->GetFaceGenAnimationData()) {
                RE::BSSpinLockGuard guard(faceGenAnimationData->lock);
                for (auto& slider : faceSliders()) {
                    const auto& keyframe = slider.group ==
                        FaceSlider::Expression ? faceGenAnimationData->expression3
                        : slider.group ==
                        FaceSlider::Eyes ? faceGenAnimationData->modifier3
                        : faceGenAnimationData->phoneme3;

                    const bool isThere = keyframe.values && std::uint32_t(slider.index) < keyframe.count;
                    face.push_back(isThere ? clamp01(keyframe.values[slider.index]) : 0.f);
                }
            }

            auto* state = actor->AsActorState();
            take_->actor(
                person.id,
                person.rig.read(toStage * fromNi(root->world)),
                face,
                state && state->IsWeaponDrawn()
            );
        }

        effects();
        projectiles();
        take_->end();
        words();

        for (auto& noise : noises) {
            const Vec3 at = toStage.apply(noise.at);
            take_->sound(noise.file, noise.volume, noise.placed ? &at : nullptr);
        }
    }

    void Replay::effects() {
        for (auto& person : people_) {
            const auto actor = person.who.get();
            if (!actor || !person.body) {
                continue;
            }

            for (auto [side, bone] : {std::pair{RE::MagicSystem::CastingSource::kLeftHand, "NPC L MagicNode [LMag]"},
                                      {RE::MagicSystem::CastingSource::kRightHand, "NPC R MagicNode [RMag]"}}) {
                auto* actorMagicCaster = static_cast<RE::ActorMagicCaster*>(actor->GetMagicCaster(side));
                if (!actorMagicCaster || !actorMagicCaster->currentSpell
                    || !actorMagicCaster->castingArtData.attachedArt) {
                    continue;
                }

                for (auto* effect : actorMagicCaster->currentSpell->effects) {
                    auto* art = effect && effect->baseEffect ? effect->baseEffect->data.castingArt : nullptr;
                    if (!art) {
                        continue;
                    }

                    take_->effect(
                        idOf(actorMagicCaster),
                        person.id,
                        formName(art),
                        bone,
                        actorMagicCaster->currentSpell->GetName() ? actorMagicCaster->currentSpell->GetName() : ""
                    );

                    break;
                }
            }
        }

        auto* lists = RE::ProcessLists::GetSingleton();
        if (!lists) {
            return;
        }

        const Transform toStage = stage_.inverse();
        auto see = [&](RE::BSTempEffect* effect) {
            if (!effect) {
                return;
            }

            const auto kind = effect->GetType();
            if (kind == RE::TEMP_EFFECT_TYPE::kRefModel || kind == RE::TEMP_EFFECT_TYPE::kRefShader) {
                auto* shown = static_cast<RE::ReferenceEffect*>(effect);
                const auto who = byHandle_.find(shown->target.native_handle());
                if (shown->finished || who == byHandle_.end()) {
                    return;
                }

                if (kind == RE::TEMP_EFFECT_TYPE::kRefModel) {
                    auto* modelReferenceEffect = static_cast<RE::ModelReferenceEffect*>(shown);
                    if (!modelReferenceEffect->artObject) {
                        return;
                    }

                    const char* node = modelReferenceEffect->hitEffectArtData.nodeName.c_str();
                    take_->effect(
                        idOf(shown),
                        who->second,
                        formName(modelReferenceEffect->artObject),
                        node ? node : "",
                        shortName(modelPath(modelReferenceEffect->artObject->GetModel()))
                    );
                } else if (auto* shader = static_cast<RE::ShaderReferenceEffect*>(shown)->effectData) {
                    const char* id = shader->GetFormEditorID();
                    take_->effect(
                        idOf(shown),
                        who->second,
                        formName(shader),
                        "",
                        id && *id ? id : "Glow"
                    );
                }
            } else if (kind == RE::TEMP_EFFECT_TYPE::kParticle) {
                auto* empEffectParticle = static_cast<RE::BSTempEffectParticle*>(effect);
                const std::string model = modelPath(empEffectParticle->modelName);
                if (model.size() < 5 || !model.ends_with(".nif")) {
                    return;
                }

                const Transform at = toStage * fromNi(empEffectParticle->particleEffectTransform);
                if (length(at.translation) < kReach * 1.5f) {
                    take_->spot(
                        idOf(empEffectParticle),
                        {model, at},
                        empEffectParticle->lifetime,
                        shortName(model)
                    );
                }
            }
        };

        {
            RE::BSSpinLockGuard guard(lists->magicEffectsLock);
            for (auto& t : lists->magicEffects) {
                see(t.get());
            }
        }

        RE::BSSpinLockGuard guard(lists->globalEffectsLock);
        for (auto& t : lists->globalTempEffects) {
            see(t.get());
        }
    }

    void Replay::projectiles() {
        auto* manager = RE::Projectile::Manager::GetSingleton();
        if (!manager) {
            return;
        }

        std::vector<RE::ProjectileHandle> all;
        {
            RE::BSSpinLockGuard guard(manager->projectileLock);
            for (auto* list : {&manager->unlimited, &manager->limited}) {
                for (auto& h : *list) {
                    all.push_back(h);
                }
            }
        }

        const Transform toStage = stage_.inverse();
        for (auto& h : all) {
            const auto projectile = h.get();
            auto* seen = projectile ? projectile->Get3D() : nullptr;

            auto* base = seen ? projectile->GetProjectileBase() : nullptr;
            if (!base || base->IsBeam()) {
                continue;   // a beam is stretched between two points, which a prop cannot be
            }

            const Transform at = toStage * fromNi(seen->world);
            if (length(at.translation) > kReach * 2) {
                continue;
            }

            const auto& flight = projectile->GetProjectileRuntimeData();
            const char* name =
                flight.spell ? flight.spell->GetName()
                : flight.ammoSource ? flight.ammoSource->GetName()
                : base->GetName();

            const std::string model = modelPath(base->GetModel());
            take_->flying(
                idOf(projectile.get()),
                model,
                name && *name ? name : shortName(model),
                at,
                base->data.explosionType ? modelPath(base->data.explosionType->GetModel()) : ""
            );
        }
    }

    void Replay::words() {
        auto* subtitleManager = RE::SubtitleManager::GetSingleton();
        if (!subtitleManager) {
            return;
        }

        std::vector<std::pair<std::uint32_t, std::string>> now;
        {
            RE::BSSpinLockGuard guard(subtitleManager->lock);
            for (auto& s : subtitleManager->subtitles) {
                if (s.subtitle.c_str() && *s.subtitle.c_str()) {
                    now.emplace_back(s.speaker.native_handle(), s.subtitle.c_str());
                }
            }
        }

        for (auto& s : now) {
            if (std::find(spoken_.begin(), spoken_.end(), s) != spoken_.end()) {
                continue;
            }

            const auto who = byHandle_.find(s.first);
            if (who != byHandle_.end()) {
                take_->subtitle(who->second, s.second);
            }
        }

        spoken_ = std::move(now);
    }

    // ---------------------------------------------------------------- saving
    std::string Replay::tick(const std::string& folder) {
        if (step_ == Step::Record) {
            look();
        }

        if (step_ == Step::Names && (!limits_.sounds || names_.ready())) {
            step_ = Step::Files;
            std::size_t unknown = 0;

            if (limits_.sounds) {
                for (auto id : take_->soundsHeard()) {
                    std::string path = names_.path(id);

                    // Clicks of menus, and wind that would start again with every cut, do not belong to the scene.
                    if (path.empty()) {
                        ++unknown;
                    } else if (path.find("\\ui\\") == path.npos && path.find("\\amb\\") == path.npos
                               && toRead_.size() < kMostFiles) {
                        toRead_.emplace_back(id, std::move(path));
                    }
                }
            }

            SKSE::log::info("Replay: {} different sounds to keep, {} without a name.", toRead_.size(), unknown);
        }

        if (step_ == Step::Files) {
            for (int i = 0; i < 3 && !toRead_.empty(); ++i) {
                const auto [id, path] = toRead_.back();
                toRead_.pop_back();

                auto bytes = std::make_shared<std::string>();
                if (bytes_ < kMostBytes && GameHost::get().readGameFile(path, *bytes)) {
                    bytes_ += bytes->size();
                    files_[id] = {path, std::move(bytes)};
                }
            }

            if (!toRead_.empty()) {
                return {};
            }

            step_ = Step::Write;
            written_ = false;
            problem_.clear();

            std::string name = timeStamp() + (placeName_.empty() ? "" : " " + placeName_);
            for (char& c : name) {
                if (std::strchr("<>:\"/\\|?*", c) || (unsigned char)c < 32) {
                    c = ' ';
                }
            }

            while (!name.empty() && (name.back() == ' ' || name.back() == '.')) {
                name.pop_back();
            }

            file_ = folder + "/" + name + ".bborn";
            writer_ = std::thread(
                [this, name] {
                    const auto began = std::chrono::steady_clock::now();
                    ReplayTake::Result result;
                    const Document document = take_->finish(name, files_, &result);
                    writeFile(file_, saveProject(document), problem_);

                    SKSE::log::info(
                        "Replay: {:.1f} s, {} people, {} keys from {} samples, {} effects, {} projectiles, {} sounds, {} sounds left out. Took {:.1f} s.",
                        take_->seconds(),
                        document.cast.size(),
                        result.keys,
                        result.samples,
                        document.vfx.size(),
                        document.shapes.size(),
                        result.sounds,
                        result.unknownSounds,
                        std::chrono::duration<float>(std::chrono::steady_clock::now() - began).count()
                    );

                    written_ = true;
                }
            );
        }

        if (step_ != Step::Write || !written_) {
            return {};
        }

        writer_.join();
        take_ = nullptr;
        files_.clear();
        step_ = Step::Idle;

        if (!problem_.empty()) {
            return say(problem_), "";
        }

        return file_;
    }
}   // namespace bb
