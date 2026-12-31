#include "game_host.h"

#include <atomic>
#include <charconv>
#include <functional>

#include "blenderborn/stage/face.h"
#include "blenderborn/stage/replay.h"
#include "blenderborn/core/text.h"
#include "convert.h"
#include "engine.h"
#include "forms.h"
#include "replay.h"
#include "mixed_frames.h"

namespace bb {
    // "Plugin.esp|0xFormID", a bare "0xFormID", or an editor ID.
    RE::TESForm* findForm(const std::string& name) {
        auto bar = name.find('|');
        std::string_view id = bar == name.npos ? std::string_view(name) : std::string_view(name).substr(bar + 1);

        if (id.starts_with("0x") || id.starts_with("0X")) {
            id.remove_prefix(2);
            RE::FormID form = 0;
            if (std::from_chars(id.data(), id.data() + id.size(), form, 16).ec != std::errc{}) {
                return nullptr;
            }
            if (bar == name.npos) {
                return RE::TESForm::LookupByID(form);
            }

            auto* data = RE::TESDataHandler::GetSingleton();
            return data ? data->LookupForm(form & 0x00FFFFFF, name.substr(0, bar)) : nullptr;
        }

        return name.empty() ? nullptr : RE::TESForm::LookupByEditorID(name);
    }

    std::string formName(RE::TESForm* form) {
        char text[24];
        const RE::FormID id = form->GetFormID(), top = id >> 24;
        auto* data = RE::TESDataHandler::GetSingleton();

        // The plugin is the one whose number is in the ID. The list of plugins that touch the record is no help: for
        // people placed in the world, such as followers, it can begin with one that only edits them.
        const RE::TESFile* file = !data
            || top == 0xFF ? nullptr : top ==
            0xFE ? data->LookupLoadedLightModByIndex(std::uint16_t(id >> 12 & 0xFFF))
            : data->LookupLoadedModByIndex(std::uint8_t(top));

        std::snprintf(
            text,
            sizeof text,
            "0x%06X",
            unsigned(!file ? id : top == 0xFE ? id & 0xFFF
                     : id & 0xFFFFFF)
        );

        return file ? std::string(file->GetFilename()) + "|" + text : std::string(text);
    }

    // The base of an actor, by a name that is the same in every save.
    static std::string baseName(RE::Actor* actor) {
        const char* n = actor->GetActorBase() ? actor->GetActorBase()->GetName() : nullptr;
        std::string s = n && *n ? n : "nobody";
        std::erase_if(s, [](char c) { return c == '|' || c == '#' || c == '@'; });
        return s;
    }

    std::string personName(RE::Actor* actor) {
        const std::string id = formName(actor);
        // Bandits, guards and the like are made while you play. Their numbers mean somebody else in the next save.
        return actor->GetFormID() >> 24 == 0xFF ? id + "@" + baseName(actor) : id;
    }

    namespace {
        constexpr float kRecordFps = 30;

        bool contains(std::string_view text, std::string_view lowerNeedle) {
            auto it = std::search(
                text.begin(),
                text.end(),
                lowerNeedle.begin(),
                lowerNeedle.end(),
                [](char a, char b) {
                    return lowered(a) == b;
                }
            );

            return it != text.end();
        }

        // Every node, for bodyFrom.
        std::vector<BodyNode> readNodes(RE::NiAVObject* root) {
            std::vector<BodyNode> out;
            std::function<void(RE::NiAVObject*, int)> walk = [&](RE::NiAVObject* object, int parent) {
                auto* node = object ? object->AsNode() : nullptr;
                if (!node) {
                    return;
                }

                out.push_back(
                    {object->name.c_str() ? object->name.c_str() : "",
                     parent,
                     parent < 0 ? Transform{} : fromNi(object->local)}
                );

                const int me = int(out.size()) - 1;
                for (auto& child : node->GetChildren()) {
                    walk(child.get(), me);
                }
            };

            walk(root, -1);
            return out;
        }

        // What a spell or effect shows on a body. Nothing, for the many that only change numbers.
        void visualsOf(
            RE::TESForm* form,
            std::vector<RE::BGSArtObject*>& art,
            std::vector<RE::TESEffectShader*>& shaders
        ) {
            auto once = [](auto& list, auto* x) {
                if (x && std::find(list.begin(), list.end(), x) == list.end()) {
                    list.push_back(x);
                }
            };

            once(art, form->As<RE::BGSArtObject>());
            once(shaders, form->As<RE::TESEffectShader>());

            auto* magic = form->As<RE::MagicItem>();
            if (!magic) {
                return;
            }

            for (auto* effect : magic->effects) {
                if (!effect || !effect->baseEffect) {
                    continue;
                }

                auto& effectSettingData = effect->baseEffect->data;
                once(
                    art,
                    effectSettingData.castingArt ? effectSettingData.castingArt : effectSettingData.hitEffectArt
                    ? effectSettingData.hitEffectArt
                    : effectSettingData.enchantEffectArt
                );

                once(
                    shaders,
                    effectSettingData.effectShader ? effectSettingData.effectShader : effectSettingData.enchantShader
                );
            }
        }

        // Actor::Update for the player and for everyone else.
        template <class T>
        struct UpdateHook {
            static void thunk(T* self, float delta) {
                original(self, delta);
                GameHost::get().afterUpdate(self, delta);
            }

            static inline REL::Relocation<decltype(thunk)> original;
            static void install(REL::VariantID variantID) {
                REL::Relocation<std::uintptr_t> v{variantID};
                original = v.write_vfunc(REL::Module::IsVR() ? 0xAF : 0xAD, thunk);
            }
        };

        // The free camera moves on every frame, also while time stands still, after other mods have had their turn
        // and before anything is drawn.
        struct CameraHook {
            static void thunk(RE::FreeCameraState* self, RE::BSTSmartPointer<RE::TESCameraState>& next) {
                original(self, next);
                GameHost::get().beforeDraw();
            }

            static inline REL::Relocation<decltype(thunk)> original;
            static void install() {
                REL::Relocation<std::uintptr_t> v{RE::VTABLE_FreeCameraState[0]};
                original = v.write_vfunc(REL::Module::IsVR() ? 0x04 : 0x03, thunk);
            }
        };
        struct CameraLeanHook {
            static void thunk(RE::FreeCameraState* self, RE::NiQuaternion& quaternion) {
                original(self, quaternion);
                GameHost::get().leanCamera(quaternion);
            }

            static inline REL::Relocation<decltype(thunk)> original;
            static void install() {
                REL::Relocation<std::uintptr_t> v{RE::VTABLE_FreeCameraState[0]};
                original = v.write_vfunc(REL::Module::IsVR() ? 0x05 : 0x04, thunk);
            }
        };
    }   // namespace

    GameHost& GameHost::get() {
        static GameHost& gameHost = *new GameHost;   // never destroyed, see overlay.cpp
        return gameHost;
    }

    void GameHost::install() {
        UpdateHook<RE::PlayerCharacter>::install(RE::VTABLE_PlayerCharacter[0]);
        UpdateHook<RE::Character>::install(RE::VTABLE_Character[0]);
        CameraHook::install();
        CameraLeanHook::install();
    }

    bool GameHost::pictureSize(int& width, int& height) const {
        float x = 0, y = 0;
        if (!Frames::size(x, y)) {
            return false;
        }

        width = int(x);
        height = int(y);
        return true;
    }

    bool GameHost::mixesFrames() const {
        return mixed_frames::areMixed();
    }

    std::string GameHost::status() const {
        float w = 0, h = 0;
        Frames::size(w, h);
        return place().name + ", " + std::to_string(int(w)) + " x " + std::to_string(int(h));
    }

    RE::NiPointer<RE::Actor> GameHost::find(const std::string& ref) {
        if (ref == "player") {
            return RE::NiPointer<RE::Actor>(RE::PlayerCharacter::GetSingleton());
        }

        if (isCopy(ref)) {
            std::scoped_lock lock(copyLock_);
            auto c = copies_.find(ref);
            return c == copies_.end() ? nullptr : c->second.actor.get();
        }

        auto* form = findForm(ref);
        auto* actor = form ? form->As<RE::Actor>() : nullptr;
        if (const auto at = ref.find('@'); actor&& at != ref.npos && ref.substr(at + 1) != baseName(actor)) {
            actor = nullptr;   // another save, where this number is somebody else
        }

        return RE::NiPointer<RE::Actor>(actor);
    }

    // ---------------------------------------------------------------- the stage
    void GameHost::clock(WorldTime time) {
        auto* main = RE::Main::GetSingleton();
        auto* timer = RE::BSTimer::GetSingleton();
        if (!main || !timer) {
            return;
        }

        engine::freezeTime(*main) = time.mode == WorldTime::Paused;

        // A step should last t.seconds of world time however long the last frame really took.
        float speed = time.mode == WorldTime::Step ? std::clamp(
            time.seconds / std::max(timer->realTimeDelta, 1e-4f),
            .001f,
            20.f
            ) : 1.f;

        timer->SetGlobalTimeMultiplier(speed, true);
    }

    void GameHost::showStage(const StageState& stage, WorldTime time) {
        if (!open_) {
            return;
        }

        live_ = true;
        if (wardrobe_.putBackOn()) {
            settle_ = 45;
        }

        wardrobe_.watch();
        if (!wardrobe_.problem.empty()) {
            set_.problem = std::exchange(wardrobe_.problem, {});
        }

        const bool waiting = arriving_ || settle_ > 0;
        settle_ = std::max(0, settle_ - 1);
        stage_ = {stage.document->stageOrigin, axisAngle({0, 0, 1}, stage.document->stageHeading), {1, 1, 1}};

        if (auto* ui = RE::UI::GetSingleton()) {
            ui->ShowMenus(false);   // no compass in the shot
        }

        const bool hold = time.mode == WorldTime::Paused && takes_.empty() && !waiting, stopping = hold && !held_;
        {
            std::scoped_lock lock(lock_);
            held_ = hold;
            for (auto& c : cast_) {
                c.second.seen = false;
            }

            for (auto& person : stage.actors) {
                auto actor = find(person.ref);
                if (!actor || person.pose.size() != person.skeleton->bones.size() || person.pose.empty()) {
                    continue;
                }

                if (person.armed >= 0 && !armed_.count(person.ref) && !actor->IsDead() && actor->Get3D(false)) {
                    // Once per person: drawing a sword takes the game a moment, so it cannot follow a playhead.
                    auto* state = actor->AsActorState();
                    const bool has = state && state->IsWeaponDrawn();
                    armed_[person.ref] = has;

                    if (has != (person.armed > 0)) {
                        actor->DrawWeaponMagicHands(person.armed > 0);
                        settle_ = 60;
                    }
                }

                Performer& performer = cast_[actor->GetFormID()];
                auto sameBone = [](const Bone& bone, const Bone& candidate) {
                    return bone.name == candidate.name && bone.parent == candidate.parent;
                };

                const auto& had = performer.rig.skeleton.bones, & has = person.skeleton->bones;
                if (!std::equal(had.begin(), had.end(), has.begin(), has.end(), sameBone)) {
                    performer.rig.letGo();
                    performer.rig.root = nullptr;
                    performer.rig.skeleton = *person.skeleton;
                }

                performer.pose = person.pose;
                performer.face = person.face;
                performer.seen = true;

                const bool known = performer.rig.root && performer.rig.root == actor->Get3D(false);
                if (known && stopping) {
                    performer.rig.catchLoose();
                }
                if (known && !hold) {
                    performer.rig.letGo();
                }

                if (!known && prepare(actor.get(), performer, hold)) {
                    SKSE::log::info(
                        "Posing {}: {} bones, {} parts moved by physics.",
                        person.ref,
                        has.size() - 1,
                        performer.rig.looseCount()
                    );
                }

                // While paused the game does not update actors, so do it here.
                if (!takeOf(actor->GetFormID())) {
                    perform(actor.get(), performer);
                }
            }

            std::erase_if(cast_, [](auto& c) { return !c.second.seen; });
        }

        set_.show(stage.props, stage_, stage.frame / (stage.document ? std::max(stage.document->fps, 1.f) : 30.f));
        showSky(stage, time.mode == WorldTime::Paused);
        if (skyWait_ > 0 && time.mode == WorldTime::Paused) {
            time = {WorldTime::Step, 1 / 60.f, false};   // the game only paints the sky anew while time runs
        }

        skyWait_ = std::max(0, skyWait_ - 1);
        camera_.show(stage.camera, stage_, stage.turn);

        const WorldTime now = takes_.empty() && !waiting ? time : WorldTime{WorldTime::Run, 0, true};
        if (now.mode != WorldTime::Paused) {
            letPeopleLive(now.people);
        }

        clock(now);
    }

    RE::NiAVObject* GameHost::prepare(RE::Actor* actor, Performer& performer, bool held) {
        auto* root = actor->Get3D(false);
        if (root && performer.rig.root != root) {   // equipment changes and reloads replace the 3D
            performer.rig.bind(root);
            if (held) {
                performer.rig.catchLoose();
            }
        }

        return root;
    }

    void GameHost::perform(RE::Actor* actor, Performer& performer) {
        if (!prepare(actor, performer, held_)) {
            return;
        }

        // Only the picture moves. The actor's real position is untouched, so letting go puts it right back.
        performer.rig.pose(performer.pose, stage_ * performer.pose[0]);
        if (auto* face = performer.face.empty() ? nullptr : actor->GetFaceGenAnimationData()) {
            float mood[17] = {};
            bool moody = false;
            RE::BSSpinLockGuard guard(face->lock);

            for (auto& [name, value] : performer.face) {
                auto* slider = findFaceSlider(name);
                if (!slider) {
                    continue;
                }

                float amount = clamp01(value);
                auto& keys = slider->group == FaceSlider::Eyes ? face->modifierKeyFrame : face->phenomeKeyFrame;
                if (slider->group == FaceSlider::Expression) {
                    mood[slider->index] = amount;
                    moody = true;   // they mix, as in the game's own transitions
                } else if (keys.values && std::uint32_t(slider->index) < keys.count) {
                    keys.SetValue(std::uint32_t(slider->index), amount);
                }
            }

            auto& keys = face->expressionKeyFrame;
            for (std::uint32_t i = 0; moody && keys.values && i < keys.count && i < std::size(mood); ++i) {
                keys.SetValue(i, mood[i]);
            }
        }
    }

    void GameHost::beforeDraw() {
        if (!open_) {
            return;
        }

        set_.beforeDraw();
        if (!held_) {
            return;
        }

        std::scoped_lock lock(lock_);
        for (auto& c : cast_) {
            auto* form = RE::TESForm::LookupByID(c.first);
            auto* actor = form ? form->As<RE::Actor>() : nullptr;
            if (actor && prepare(actor, c.second, true)) {
                c.second.rig.pose(c.second.pose, stage_ * c.second.pose[0]);
            }
        }
    }

    void GameHost::afterUpdate(RE::Actor* actor, float delta) {
        if (actor == RE::PlayerCharacter::GetSingleton()) {
            Replay::get().timePasses(delta);
        }
        if (!open_) {
            return;   // one branch per actor when Blenderborn is closed
        }

        std::scoped_lock lock(lock_);
        if (auto* take = takeOf(actor->GetFormID())) {
            auto* root = actor->Get3D(false);
            if (!root) {
                return;
            }

            prepare(actor, take->body, false);
            for (take->clock += delta; take->clock >= 1 / kRecordFps; take->clock -= 1 / kRecordFps) {
                if (take->poses.size() >= size_t(kRecordFps) * 300) {
                    return;   // five minutes
                }
                take->poses.push_back(take->body.rig.read(stage_.inverse() * fromNi(root->world)));
            }

            return;
        }

        if (auto it = cast_.find(actor->GetFormID()); it != cast_.end()) {
            perform(actor, it->second);
        }
    }

    // ---------------------------------------------------------------- the sky
    void GameHost::showSky(const StageState& stage, bool paused) {
        auto* calendar = RE::Calendar::GetSingleton();
        if (calendar && calendar->gameHour) {
            if (stage.hour >= 0) {
                if (savedHour_ < 0) {
                    savedHour_ = calendar->gameHour->value;
                }

                // Not quite midnight: the clock runs on a little by itself, and would begin another day each time.
                const float hour = std::min(std::fmod(stage.hour, 24.f), 23.98f);
                calendar->gameHour->value = hour;
                if (paused && std::fabs(hour - shownHour_) > .001f) {
                    skyWait_ = std::max(skyWait_, 6);
                }

                shownHour_ = hour;
            } else if (savedHour_ >= 0) {
                calendar->gameHour->value = savedHour_;
                savedHour_ = shownHour_ = -1;
                skyWait_ = 6;
            }
        }

        auto* sky = RE::Sky::GetSingleton();
        if (!sky) {
            return;
        }

        if (stage.weather != weatherName_) {
            auto* form = findForm(stage.weather);
            weatherName_ = stage.weather;
            weather_ = form ? form->As<RE::TESWeather>() : nullptr;
            weatherAgain_ = 0;

            if (!weather_ && !stage.weather.empty()) {
                set_.problem = "This weather is not in your load order: " + stage.weather;
            }
        }

        const bool outdoors = sky->mode == RE::Sky::Mode::kFull || sky->mode == RE::Sky::Mode::kSkyDomeOnly;
        if (!weather_ || !outdoors) {
            if (weatherHeld_) {
                giveSkyBack();
                skyWait_ = 30;
            }
            return;
        }

        if (!weatherHeld_) {
            oldWeather_ = sky->currentWeather;
            oldForced_ = oldWeather_ && sky->overrideWeather == oldWeather_;

            weatherHeld_ = true;
            weatherAgain_ = 0;
        }

        weatherAgain_ = std::max(0, weatherAgain_ - 1);
        if (sky->currentWeather != weather_ && weatherAgain_ == 0) {
            sky->ForceWeather(weather_, true);
            weatherAgain_ = 60;   // a moment before trying again, if another mod disagrees
            SKSE::log::info("Weather: {}.", weatherName_);

            if (paused) {
                skyWait_ = 45;   // clouds are there at once, rain and snow have to fall first
            }
        }

        if (calendar && calendar->gameHour) {
            sky->lastWeatherUpdate = calendar->gameHour->value;   // else the game soon picks another
        }
    }

    void GameHost::giveSkyBack() {
        if (auto* sky = RE::Sky::GetSingleton(); sky && weatherHeld_) {
            sky->ReleaseWeatherOverride();
            sky->ResetWeather();
            if (oldWeather_) {
                sky->ForceWeather(oldWeather_, oldForced_);
            }
        }

        weatherHeld_ = false;
        weatherAgain_ = 0;
    }

    float GameHost::hour() const {
        auto* calendar = RE::Calendar::GetSingleton();
        return savedHour_ >= 0 ? savedHour_ : calendar && calendar->gameHour ? calendar->gameHour->value : 12;
    }

    // The game forgets the names that most things have in the Creation Kit. powerofthree's Tweaks remembers them.
    static std::string editorName(RE::TESForm* form) {
        using Names = const char* (*)(std::uint32_t);
        static const Names names = [] {
            auto library = REX::W32::GetModuleHandleW(L"po3_Tweaks");
            return library ? reinterpret_cast<Names>(REX::W32::GetProcAddress(
                library,
                "GetFormEditorID"
            ))
                   : nullptr;
        }();

        const char* name = names ? names(form->GetFormID()) : form->GetFormEditorID();
        return name ? name : "";
    }

    static std::string weatherLabel(RE::TESWeather* weather) {
        const std::string name = editorName(weather);
        using Flag = RE::TESWeather::WeatherDataFlag;
        const auto& is = weather->data.flags;

        const char* kind = "other";
        if (is.any(Flag::kSnow)) {
            kind = "snow";
        } else if (is.any(Flag::kRainy)) {
            kind = "rain";
        } else if (is.any(Flag::kCloudy)) {
            kind = "cloudy";
        } else if (is.any(Flag::kPleasant)) {
            kind = "clear";
        }

        if (!name.empty()) {
            return name + ", " + kind;
        }

        char id[16];
        std::snprintf(id, sizeof id, " %08X", unsigned(weather->GetFormID()));
        std::string label = kind + std::string(id);
        label[0] = char(std::toupper(static_cast<unsigned char>(label[0])));

        return label;
    }

    GameAsset GameHost::weatherNow() {
        auto* sky = RE::Sky::GetSingleton();
        auto* weather = sky && sky->mode == RE::Sky::Mode::kFull ? sky->currentWeather : nullptr;
        return weather ? GameAsset{weatherLabel(weather), formName(weather), ""} : GameAsset{};
    }

    void GameHost::storeFrame(int slot) {
        float w, h;
        Projector projector;
        if (Frames::size(w, h) && CameraRig::actual(stage_, w, h, projector)) {
            frames_.store(slot, projector);
        }
    }

    void GameHost::releaseStage() {
        {
            std::scoped_lock lock(lock_);
            for (auto& member : cast_) {
                auto* form = RE::TESForm::LookupByID(member.first);
                auto* actor = form ? form->As<RE::Actor>() : nullptr;
                if (actor && member.second.rig.root && member.second.rig.root == actor->Get3D(false)) {
                    member.second.rig.restore();   // else that 3D is gone
                }
                if (auto* face = actor && !member.second.face.empty() ? actor->GetFaceGenAnimationData() : nullptr) {
                    face->Reset(0, true, true, true, false);
                }
            }

            cast_.clear();
            takes_.clear();
            held_ = false;
        }

        for (auto& [ref, had] : armed_) {
            if (auto actor =
                    find(ref);
                actor && actor->Get3D(false) && actor->AsActorState()
                && actor->AsActorState()->IsWeaponDrawn() != had) {
                actor->DrawWeaponMagicHands(had);
            }
        }

        armed_.clear();
        letPeopleLive(true);
        stopEffects();
        set_.clear();
        camera_.release();
        frames_.clear();
        SKSE::log::info("Closed. The world is back as it was.");

        if (auto* calendar = RE::Calendar::GetSingleton(); calendar&& calendar->gameHour && savedHour_ >= 0) {
            calendar->gameHour->value = savedHour_;
        }

        savedHour_ = shownHour_ = -1;
        skyWait_ = 0;
        giveSkyBack();

        if (!live_) {
            return;
        }

        live_ = false;
        clock({WorldTime::Run, 0});
        if (auto* ui = RE::UI::GetSingleton()) {
            ui->ShowMenus(true);
        }
    }

    void GameHost::beforeSave() {
        wardrobe_.giveBack(true);
        letPeopleLive(true);   // copies of people are marked as temporary, which the game leaves out by itself
        if (auto* calendar = RE::Calendar::GetSingleton(); calendar&& calendar->gameHour && savedHour_ >= 0) {
            calendar->gameHour->value = savedHour_;
            savedHour_ = shownHour_ = -1;
        }

        giveSkyBack();
    }

    // ---------------------------------------------------------------- casting
    std::string GameHost::loadOrder() const {
        // Names and places of all plugins, as one number.
        std::uint64_t hash = 1469598103934665603ull;
        auto add = [&hash](const RE::TESFile* file) {
            if (file) {
                for (char c : file->GetFilename()) {
                    hash = (hash ^ std::uint8_t(c)) * 1099511628211ull;
                }
            }

            hash = (hash ^ 0x100) * 1099511628211ull;
        };

        if (auto* data = RE::TESDataHandler::GetSingleton()) {
            for (unsigned i = 0; i < 0xFE; ++i) {
                add(data->LookupLoadedModByIndex(std::uint8_t(i)));
            }
            for (unsigned i = 0; i < 0x1000; ++i) {
                add(data->LookupLoadedLightModByIndex(std::uint16_t(i)));
            }
        }

        return std::to_string(hash);
    }

    bool GameHost::faceMarks(const std::string& ref, FaceMarks& out) const {
        auto actor = find(ref);
        auto* root = actor ? actor->Get3D(false) : nullptr;
        auto* head = root ? root->GetObjectByName(RE::BSFixedString("NPC Head [Head]")) : nullptr;

        auto* parts = actor ? actor->GetFaceNodeSkinned() : nullptr;
        if (!head || !parts || !actor->GetFaceGenAnimationData()) {
            return false;
        }

        // The game keeps a sphere around every piece of a head. The middle of the one around both eyes is between them.
        const Transform to = fromNi(head->world).inverse();
        const float size = std::max(head->world.scale, .01f);
        bool eyes = false;
        Vec3 whole;
        float wide = 0;

        RE::BSVisit::TraverseScenegraphGeometries(
            parts,
            [&](RE::BSGeometry* geometry) {
                std::string name = lowered(geometry->name.c_str() ? geometry->name.c_str() : "");

                const Vec3 at = to.apply(fromNi(geometry->worldBound.center));
                const float radius = geometry->worldBound.radius / size;

                if (name.find("brow") != name.npos) {
                    out.brows = at;
                } else if (name.find("mouth") != name.npos) {
                    out.mouth = at;
                } else if (name.find("eye") != name.npos && name.find("lash") == name.npos && !eyes) {
                    out.eyes = at;
                    out.gap = radius - .95f;
                    eyes = true;
                } else if (name.find("head") != name.npos && radius > wide) {
                    whole = at;
                    wide = radius;
                }

                return RE::BSVisit::BSVisitControl::kContinue;
            }
        );

        if (auto* node = actor->GetHeadPartObject(RE::BGSHeadPart::HeadPartType::kEyes)) {
            out.eyes = to.apply(fromNi(node->worldBound.center));
            out.gap = node->worldBound.radius / size - .95f;
            eyes = true;
        }

        SKSE::log::info(
            "Face of {}: eyes {} at {:.1f} {:.1f} {:.1f}, {:.1f} from the middle. Mouth {:.1f} {:.1f} {:.1f}. Head {:.1f} {:.1f} {:.1f}, {:.1f} wide.",
            ref,
            eyes ? "found" : "not found",
            out.eyes.x,
            out.eyes.y,
            out.eyes.z,
            out.gap,
            out.mouth.x,
            out.mouth.y,
            out.mouth.z,
            whole.x,
            whole.y,
            whole.z,
            wide
        );

        return eyes || wide > 0;
    }

    bool GameHost::hit(Vec3 from, Vec3 to, Vec3& at) const {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* cell = player ? player->GetParentCell() : nullptr;

        auto* world = cell ? cell->GetbhkWorld() : nullptr;
        if (!world) {
            return false;
        }

        const float scale = RE::bhkWorld::GetWorldScale();
        RE::bhkPickData pick;
        pick.rayInput.from = RE::hkVector4(from.x * scale, from.y * scale, from.z * scale, 0);

        pick.rayInput.to = RE::hkVector4(
            to.x * scale,
            to.y * scale,
            to.z * scale,
            0
        );

        pick.rayInput.filterInfo.SetCollisionLayer(RE::COL_LAYER::kLOS);   // what blocks a view: ground, walls, furniture
        {
            RE::BSReadLockGuard readLockGuard(world->worldLock);
            world->PickObject(pick);
        }

        if (!pick.rayOutput.HasHit()) {
            return false;
        }

        at = from + (to - from) * pick.rayOutput.hitFraction;
        return true;
    }

    namespace {
        std::string personOf(const std::string& copy) {
            return copy.substr(0, copy.rfind('#'));
        }

        void hide(RE::Actor* actor, bool on) {
            if (auto* root = actor->Get3D(false)) {
                root->SetAppCulled(on);
            }
        }

        // A body can stay in the scene when the person it belonged to is gone.
        void clearAway(const RE::NiPointer<RE::NiAVObject>& body) {
            if (!body) {
                return;
            }

            body->SetAppCulled(true);
            SKSE::GetTaskInterface()->AddTask(
                [body] {
                    if (body->parent) {
                        body->parent->DetachChild(body.get());
                    }
                }
            );
        }

        // The game sets up how somebody moves some time after they arrive, and again after a pause. It crashes when it
        // has to disable them without that: it follows this pointer and does not check it.
        bool canBeDisabled(RE::Actor* actor) {
            const auto& controller = actor->GetActorRuntimeData().movementController;
            return !controller || engine::hasMovement(*controller);
        }
    }   // namespace

    void GameHost::make(const std::string& ref, int place) {
        auto* form = findForm(ref.substr(5, ref.rfind('#') - 5));
        auto* person = form ? form->As<RE::TESNPC>() : nullptr;
        auto* player = RE::PlayerCharacter::GetSingleton();
        std::scoped_lock lock(copyLock_);

        auto copy = copies_.find(ref);
        if (copy == copies_.end() || copy->second.actor.get()) {
            return;   // no longer wanted, or there already
        }

        // Someone who was about to go can stay instead. Opening a film often asks for the same people again.
        for (auto it = leaving_.begin(); it != leaving_.end(); ++it) {
            const auto actor = it->actor.get();
            if (actor && !it->disabled && it->person == personOf(ref) && actor->Get3D(false) && player
                && actor->GetPosition().GetDistance(player->GetPosition()) < 4000) {
                hide(actor.get(), false);
                copy->second.actor = it->actor;
                copy->second.held = it->held;
                copy->second.body = it->body;
                leaving_.erase(it);
                SKSE::log::info("{} stays, as {:08X}.", ref, actor->GetFormID());

                return;
            }
        }

        const auto made = person && player && player->GetParentCell() ? player->PlaceObjectAtMe(
            person,
            false
            ) : nullptr;

        auto* actor = made ? made->As<RE::Actor>() : nullptr;
        if (!actor) {
            copy->second.failed = true;
            SKSE::log::warn(
                "Could not bring in {}.",
                ref
            );

            return;
        }

        actor->SetTemporary();   // the game leaves it out of saves
        actor->AsActorValueOwner()->SetActorValue(RE::ActorValue::kAggression, 0);   // a bandit should act, not attack

        // In front of the player, looking back, the next ones to either side.
        const float turn = player->GetAngleZ(), side = float((place + 1) / 2) * (place % 2 ? 80.f : -80.f);
        const RE::NiPoint3 at = player->GetPosition();
        actor->SetPosition(
            RE::NiPoint3{at.x + std::sin(turn) * 150 + std::cos(turn) * side,
                         at.y + std::cos(turn) * 150 - std::sin(turn) * side, at.z},
            true
        );

        actor->SetAngle(RE::NiPoint3{0, 0, turn + kPi});
        copy->second.actor = actor->GetHandle();
        copy->second.held.reset(actor);
        SKSE::log::info("Brought in {} as {:08X}.", ref, actor->GetFormID());
    }

    // With copyLock_ held.
    void GameHost::leave(const std::string& ref, const Copy& copy) {
        if (copy.actor) {
            leaving_.push_back({copy.actor, personOf(ref), copy.held, copy.body});
        }
    }

    void GameHost::tick() {
        mixed_frames::look();
        static std::atomic<bool> asked = false;
        std::scoped_lock lock(copyLock_);

        if (!leaving_.empty() && !asked.exchange(true)) {
            SKSE::GetTaskInterface()->AddTask([] { asked = false; seeOut(); });
        }
    }

    void GameHost::forgetCopies() {
        std::scoped_lock lock(copyLock_);
        leaving_.clear();
        copies_.clear();
    }

    void GameHost::seeOut() {
        auto* main = RE::Main::GetSingleton();
        const bool running = main && !engine::freezeTime(*main);
        std::scoped_lock lock(copyLock_);

        std::erase_if(
            leaving_,
            [&](Leaver& leaver) {
                const auto actor = leaver.actor.get();
                if (!actor) {
                    clearAway(leaver.body);
                    return true;   // the game has removed them
                }

                const bool here = actor->Get3D(false) != nullptr;
                hide(actor.get(), true);
                if (!running) {
                    return false;
                }

                if (GameHost::get().peopleWait_) {
                    leaver.lived = 0;
                    return false;   // time runs, but not for people
                }

                ++leaver.frames;
                leaver.lived = here ? leaver.lived + 1 : 0;

                if (!leaver.disabled) {
                    // Someone who has only just arrived is not complete yet. Someone far away never loads.
                    if ((leaver.lived >= 180 || (!here && leaver.frames >= 600)) && canBeDisabled(actor.get())) {
                        actor->Disable();
                        leaver.disabled = true;
                        leaver.frames = 0;
                    }

                    return false;
                }

                if (here || leaver.frames < 60) {
                    return false;
                }

                SKSE::log::info("Copy {:08X} has left.", actor->GetFormID());
                clearAway(leaver.body);
                actor->SetDelete(true);

                // The last hold on them ends on the game's own thread.
                return true;
            }
        );
    }

    // Someone in the film went missing. Their body must not stay behind, and they are asked for again.
    void GameHost::lose(const std::string& ref, Copy& copy, const char* why) {
        const auto* held = copy.held.get();
        SKSE::log::warn(
            "{} went missing: {}. Deleted {}, disabled {}, in a cell {}.",
            ref,
            why,
            held && held->IsDeleted(),
            held && held->IsDisabled(),
            held && held->GetParentCell()
        );

        clearAway(copy.body);
        SKSE::GetTaskInterface()->AddTask([held = copy.held] {});   // see seeOut
        const int lost = copy.lost + 1;
        copy = {};
        copy.lost = lost;
        copy.failed = lost > 3;
    }

    bool GameHost::keepCopies(const std::vector<std::string>& refs) {
        std::scoped_lock lock(copyLock_);
        for (auto it = copies_.begin(); it != copies_.end();) {
            if (std::find(refs.begin(), refs.end(), it->first) != refs.end()) {
                ++it;
                continue;
            }

            leave(it->first, it->second);
            it = copies_.erase(it);
        }

        arriving_ = false;
        for (auto& ref : refs) {
            const bool fresh = !copies_.count(ref);
            Copy& copy = copies_[ref];
            if (fresh) {
                SKSE::GetTaskInterface()->AddTask([ref, place = int(copies_.size()) - 1] { make(ref, place); });
            }
            if (copy.failed) {
                continue;
            }

            ++copy.frames;
            const auto actor = copy.actor.get();

            if (copy.held && (!actor || actor->IsDeleted() || actor->IsDisabled())) {
                lose(ref, copy, !actor ? "the game has let go of them" : "another mod or the game removed them");
                if (!copy.failed) {
                    SKSE::GetTaskInterface()->AddTask([ref, place = int(copies_.size()) - 1] { make(ref, place); });
                    arriving_ = true;
                } else {
                    set_.problem = "The game keeps removing " + ref.substr(5) + ". Blenderborn.log says more.";
                }
                continue;
            }

            RE::NiAVObject* const body = actor ? actor->Get3D(false) : nullptr;
            if (body && copy.body.get() != body) {
                clearAway(copy.body);   // new clothes can mean a new body
                copy.body.reset(body);
            } else if (!body && copy.body) {
                SKSE::log::warn("{} has no body for the moment. Letting time run until it is back.", ref);
                clearAway(std::exchange(copy.body, nullptr));
                copy.frames = 0;
            }

            // The first moments are spent falling into place, so give it time to stand like a person.
            if (body) {
                if (++copy.loaded < 30) {
                    arriving_ = true;
                }
                continue;
            }

            copy.loaded = 0;
            if (copy.frames < 600) {
                arriving_ = true;
                continue;
            }

            copy.failed = true;
            set_.problem = "The game did not load " + ref.substr(5) + ".";
        }

        return !arriving_;
    }

    std::vector<ActorInfo> GameHost::nearbyActors() {
        std::vector<ActorInfo> people;
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || !player->Get3D(false)) {
            return people;
        }

        people.push_back({"player", player->GetDisplayFullName(), 0});
        std::set<RE::Actor*> copied;

        {
            std::scoped_lock lock(copyLock_);
            for (auto& c : copies_) {
                copied.insert(c.second.actor.get().get());
            }
            for (auto& leaver : leaving_) {
                copied.insert(leaver.actor.get().get());
            }
        }

        if (auto* lists = RE::ProcessLists::GetSingleton()) {
            for (auto& h : lists->highActorHandles) {
                if (auto actor = h.get(); actor && actor->Get3D(false) && !copied.count(actor.get())) {
                    people.push_back(
                        {personName(actor.get()), actor->GetDisplayFullName(),
                         actor->GetPosition().GetDistance(player->GetPosition())}
                    );
                }
            }
        }

        std::sort(people.begin() + 1, people.end(), [](auto& a, auto& b) { return a.distance < b.distance; });
        return people;
    }

    bool GameHost::readActor(const std::string& ref, Skeleton& skeleton, Pose& now) {
        auto actor = find(ref);
        auto* root = actor ? actor->Get3D(false) : nullptr;
        if (!root) {
            return false;
        }

        // The untouched skeleton model gives the true rest pose. The live one is in the middle of something.
        std::vector<BodyNode> model;
        const BodyFiles files = bodyFiles(ref);

        if (!files.model.empty()) {
            RE::NiPointer<RE::NiNode> nif;
            RE::BSModelDB::DBTraits::ArgsType argumentsType;
            if (RE::BSModelDB::Demand(
                files.model.c_str(),
                nif,
                argumentsType
                ) == RE::BSResource::ErrorCode::kNone && nif) {
                model = readNodes(nif.get());
            }
        }

        Skeleton rig;
        std::string from, error;
        const bool people = files.humanoid(), known = !people && findAnimationSkeleton(
            files,
            [this](auto& p, auto& b) {
                return readGameFile(p, b);
            },
            rig,
            from,
            error
        );

        Pose bones;
        const Skeleton body = bodyFrom(readNodes(root), model, known ? &rig : nullptr, people, bones);
        if (body.bones.empty()) {
            return false;
        }

        skeleton = {};
        skeleton.bones.push_back({kPlaceBone, -1, {}});
        for (Bone bone : body.bones) {
            ++bone.parent;
            skeleton.bones.push_back(bone);
        }

        now = {fromNi(root->world)};
        now.insert(now.end(), bones.begin(), bones.end());
        const auto extra = std::count_if(body.bones.begin(), body.bones.end(), [](auto& b) { return b.extra; });

        SKSE::log::info(
            "{}: {} bones, {} more left to physics. Model {}, animations made for {}.",
            ref,
            body.bones.size() - std::size_t(extra),
            extra,
            files.model,
            people ? "people" : known ? from
            : error
        );

        return true;
    }

    // ---------------------------------------------------------------- places
    namespace {
        RE::TESForm* currentArea() {
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!player) {
                return nullptr;
            }
            if (auto* world = player->GetWorldspace()) {
                return world;
            }

            return player->GetParentCell();
        }

        // Films from before 0.8 only remember what a place is called. That is enough if just one place has that name.
        RE::TESForm* findArea(const Place& place) {
            if (!place.area.empty()) {
                auto* form = findForm(place.area);
                return form && (form->Is(RE::FormType::WorldSpace) || form->Is(RE::FormType::Cell)) ? form : nullptr;
            }

            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data || place.name.empty()) {
                return nullptr;
            }

            for (auto* world : data->GetFormArray<RE::TESWorldSpace>()) {
                if (world && place.name == world->GetName()) {
                    return world;   // the first is the original, mods come after it
                }
            }

            RE::TESForm* found = nullptr;
            for (auto* cell : data->interiorCells) {
                if (cell && place.name == cell->GetName()) {
                    if (found) {
                        return nullptr;
                    }
                    found = cell;
                }
            }

            return found;
        }

        void runConsoleCommand(const std::string& command) {
            const auto factory = RE::IFormFactory::GetConcreteFormFactoryByType<RE::Script>();
            if (auto* script = factory ? factory->Create() : nullptr) {
                script->SetCommand(command);
                script->CompileAndRun(RE::PlayerCharacter::GetSingleton());
                delete script;
            }
        }

        constexpr float kCellSize = 4096;   // units, outdoors
        constexpr float kWalkable = 3000;   // close enough that everything around the destination is loaded
    }   // namespace

    Place GameHost::place() const {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* area = currentArea();
        if (!player || !area) {
            return {"", "Skyrim", {}, 0};
        }

        const RE::NiPoint3 position = player->GetPosition();
        return {formName(area), area->GetName(), {position.x, position.y, position.z}, -player->GetAngleZ()};
    }

    bool GameHost::travel(const Place& destination) {
        auto* area = findArea(destination);
        if (!area) {
            return false;
        }

        travel_ = Travel{destination, area};
        return true;
    }

    // The same as the console's "cow" and "coc". They bring the player to the middle of the right area, loading screen
    // and all, and the last steps to the exact spot follow once it is there.
    void GameHost::leaveFor(RE::TESForm* area, const RE::NiPoint3& position) {
        if (auto* cell = area->As<RE::TESObjectCELL>()) {
            RE::PlayerCharacter::GetSingleton()->CenterOnCell(cell);
            return;
        }

        const auto column = int(std::floor(position.x / kCellSize));
        const auto row = int(std::floor(position.y / kCellSize));
        runConsoleCommand(
            "cow " + std::string(area->GetFormEditorID()) + " " + std::to_string(column) + " " + std::to_string(row)
        );
    }

    GameHost::Trip GameHost::continueTrip(float seconds) {
        constexpr float kPatience = 90;   // a big load order on a slow disk takes its time
        constexpr int kLoadedFrames = 20, kStandingFrames = 60;
        if (!travel_) {
            return Trip::None;
        }

        Travel& trip = *travel_;
        auto* player = RE::PlayerCharacter::GetSingleton();
        const Vec3& goal = trip.destination.position;

        const RE::NiPoint3 position{goal.x, goal.y, goal.z};
        if (!trip.started) {
            trip.started = true;
            const bool isClose = currentArea() == trip.area && player->GetPosition().GetDistance(position) < kWalkable;
            SKSE::log::info("Going to {}{}.", trip.destination.name, isClose ? ", which is close by" : "");

            if (!isClose) {
                SKSE::GetTaskInterface()->AddTask([area = trip.area, position] { leaveFor(area, position); });
                return Trip::Going;
            }
        }

        trip.seconds += seconds;
        if (trip.seconds > kPatience) {
            SKSE::log::warn("The game did not get to {}.", trip.destination.name);
            travel_.reset();
            return Trip::Failed;
        }

        auto* menus = RE::UI::GetSingleton();
        const bool loading = !menus || menus->IsMenuOpen(RE::LoadingMenu::MENU_NAME);
        if (loading || !player || !player->Get3D(false) || currentArea() != trip.area) {
            trip.settled = 0;
            return Trip::Going;
        }

        ++trip.settled;
        if (trip.settled == kLoadedFrames) {
            SKSE::GetTaskInterface()->AddTask(
                [position, heading = trip.destination.heading] {
                    auto* traveller = RE::PlayerCharacter::GetSingleton();
                    traveller->SetPosition(position, true);
                    traveller->SetAngle(RE::NiPoint3{0, 0, -heading});
                }
            );
        }

        if (trip.settled < kLoadedFrames + kStandingFrames) {
            return Trip::Going;
        }

        travel_.reset();
        return Trip::Arrived;
    }

    BodyFiles GameHost::bodyFiles(const std::string& ref) const {
        auto actor = find(ref);
        auto* race = actor ? actor->GetRace() : nullptr;

        auto* base = actor ? actor->GetActorBase() : nullptr;
        if (!race || !base) {
            return {};
        }

        auto text = [](const char* s) { return std::string(s ? s : ""); };
        const std::size_t sex = base->GetSex() == RE::SEXES::kFemale ? 1 : 0;
        return {text(race->skeletonModels[sex].GetModel()), text(race->behaviorGraphs[sex].GetModel())};
    }

    bool GameHost::readGameFile(const std::string& path, std::string& out) {
        RE::BSResourceNiBinaryStream in(path);
        if (!in.good() || !in.stream) {
            return false;
        }

        out.resize(in.stream->totalSize);
        return !out.empty() && in.read(out.data(), std::uint32_t(out.size()));
    }

    // ---------------------------------------------------------------- the load order as a library
    std::vector<GameAsset> GameHost::findAssets(AssetKind kind, const std::string& filter, size_t limit) {
        std::vector<GameAsset> out;
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) {
            return out;
        }

        std::string wanted = lowered(filter);

        auto add = [&](RE::TESForm* form, std::string label, std::string id) {
            if (label.empty()) {
                return;
            }

            const std::string named = formName(form), plugin = named.substr(
                0,
                named.find('|') == named.npos ? 0 : named.find('|')
            );

            if (contains(label, wanted) || contains(plugin, wanted) || contains(id, wanted)) {
                out.push_back({std::move(label), std::move(id), plugin});
            }
        };

        if (kind == AssetKind::Person) {
            struct Found {
                bool unique;
                GameAsset is;
            };

            std::vector<Found> found;
            for (auto* person : data->GetFormArray<RE::TESNPC>()) {
                const char* name = person ? person->GetName() : nullptr;
                if (!name || !*name || person->GetFormID() == 7 || person->IsPreset()) {
                    continue;   // 7 is the player
                }

                const std::string id = formName(person), plugin = id.substr(
                    0,
                    id.find('|') == id.npos ? 0 : id.find('|')
                );

                if (contains(name, wanted) || contains(plugin, wanted)) {
                    found.push_back({person->IsUnique(), {name, id, plugin}});
                }
            }

            // Ulfric before the two hundred bandits.
            std::sort(
                found.begin(),
                found.end(),
                [](auto& a, auto& b) {
                    return a.unique != b.unique ? a.unique : a.is.label != b.is.label ? a.is.label < b.is.label
                           : a.is.id < b.is.id;
                }
            );

            for (auto& entry : found) {
                if (out.size() < limit) {
                    out.push_back(std::move(entry.is));
                }
            }
        } else if (kind == AssetKind::Weather) {
            for (auto* weather : data->GetFormArray<RE::TESWeather>()) {
                if (weather) {
                    add(weather, weatherLabel(weather), formName(weather));
                }
            }

            std::sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.label < b.label; });
            out.resize(std::min(out.size(), limit));
        }

        return out;
    }

    std::shared_ptr<const AssetIndex> GameHost::assetIndex(AssetKind kind) {
        auto index = std::make_shared<AssetIndex>();
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) {
            return index;
        }

        auto fileName = [](const char* path) {
            const std::string_view whole = path;
            return std::string(whole.substr(whole.find_last_of("\\/") + 1));   // all of it without a folder
        };

        auto pluginOf = [](const std::string& named) {
            const auto end = named.find('|');
            return named.substr(0, end == named.npos ? 0 : end);
        };

        if (kind == AssetKind::Effect) {
            // Only what can be seen. Most spells in a big load order change numbers and nothing else.
            std::vector<RE::BGSArtObject*> art;
            std::vector<RE::TESEffectShader*> shaders;
            auto add = [&](RE::TESForm* form, const std::string& label) {
                const std::string id = formName(form);
                index->add({label, id, pluginOf(id)});
            };

            auto spells = [&](auto* spell) {
                const char* name = spell->GetName();
                if (!name || !*name) {
                    return;
                }

                art.clear();
                shaders.clear();
                visualsOf(spell, art, shaders);

                if (!art.empty() || !shaders.empty()) {
                    add(spell, name);
                }
            };

            eachForm<RE::SpellItem>(spells);
            eachForm<RE::ScrollItem>(spells);
            eachForm<RE::EnchantmentItem>(spells);

            for (auto* object : data->GetFormArray<RE::BGSArtObject>()) {
                const char* model = object ? object->GetModel() : nullptr;
                if (model && *model && !isPlaceholder(model)) {
                    add(object, fileName(model));
                }
            }

            for (auto* shader : data->GetFormArray<RE::TESEffectShader>()) {
                if (const std::string name = shader ? editorName(shader) : ""; !name.empty()) {
                    add(shader, name + ", skin");
                }
            }
        } else if (kind == AssetKind::Model) {
            std::unordered_set<std::string> seen;   // many records share one model
            auto models = [&](auto* record) {
                const char* model = record->GetModel();
                if (!model || !*model) {
                    return;
                }

                const std::string file = fileName(model);

                // Signs for the people who build levels. The game never shows them.
                const bool isSign = record->Is(RE::FormType::Static)
                    && (record->GetFormFlags() & RE::TESObjectSTAT::RecordFlags::kIsMarker);
                if (isSign || contains(file, "marker") || isPlaceholder(file)) {
                    return;
                }

                const char* name = record->GetName();
                const std::string label = name && *name ? name : file;

                // The same model under another name counts: that is how it is searched for.
                std::string key = lowered(label + "|" + model);

                if (!seen.insert(std::move(key)).second) {
                    return;
                }

                const auto& box = record->boundData;
                index->add(
                {
                    label,
                    model,
                    pluginOf(formName(record)),
                    {float(box.boundMin.x), float(box.boundMin.y), float(box.boundMin.z)},
                    {float(box.boundMax.x), float(box.boundMax.y), float(box.boundMax.z)}
                }
                );
            };

            eachForm<RE::TESObjectWEAP>(models);
            eachForm<RE::TESAmmo>(models);
            eachForm<RE::TESObjectMISC>(models);
            eachForm<RE::TESObjectBOOK>(models);
            eachForm<RE::AlchemyItem>(models);
            eachForm<RE::IngredientItem>(models);
            eachForm<RE::TESSoulGem>(models);
            eachForm<RE::TESObjectCONT>(models);
            eachForm<RE::TESFurniture>(models);
            eachForm<RE::TESObjectDOOR>(models);
            eachForm<RE::TESObjectACTI>(models);
            eachForm<RE::TESFlora>(models);
            eachForm<RE::TESObjectTREE>(models);
            eachForm<RE::TESObjectLIGH>(models);
            eachForm<RE::BGSMovableStatic>(models);
            eachForm<RE::TESObjectSTAT>(models);
        }

        index->sort();
        SKSE::log::info(
            "Found {} {} in {} plugins.",
            index->size(),
            kind == AssetKind::Effect ? "effects" : "models",
            index->plugins().size()
        );

        return index;
    }

    // ---------------------------------------------------------------- moments
    // The running effects of this art or shader on this actor, except the ones that were there before ours.
    void GameHost::eachEffect(const Played& played, const std::function<void(RE::ReferenceEffect*)>& action) {
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!lists) {
            return;
        }

        lists->ForEachMagicTempEffect(
            [&](RE::BSTempEffect* effect) {
                const auto kind = effect->GetType();
                const bool model = kind == RE::TEMP_EFFECT_TYPE::kRefModel;

                if (model || kind == RE::TEMP_EFFECT_TYPE::kRefShader) {
                    auto* shown = static_cast<RE::ReferenceEffect*>(effect);
                    const void* shows =
                        model ? static_cast<const void*>(static_cast<RE::ModelReferenceEffect*>(shown)->artObject)
                        : static_cast<const void*>(static_cast<RE::ShaderReferenceEffect*>(shown)->effectData);
                    if (shown->target == played.target && shows == played.form && !shown->finished
                        && !played.before.count(shown)) {
                        action(shown);
                    }
                }

                return RE::BSContainer::ForEachResult::kContinue;
            }
        );
    }

    void GameHost::playEffect(const std::string& ref, const VfxEvent& effect, float seconds) {
        if (SpotEffect spot; SpotEffect::parse(effect.source, spot)) {
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* cell = player ? player->GetParentCell() : nullptr;
            if (!cell) {
                return;
            }

            const Transform at = stage_ * spot.at;
            RE::NiTransform transform;
            toNi(at, transform);

            // 7 is what the game itself uses for sparks. Not kept: what this returns is as doubtful as below.
            RE::BSTempEffectParticle::Spawn(
                cell,
                seconds,
                spot.model.c_str(),
                transform.rotate,
                transform.translate,
                at.scale.x,
                7,
                nullptr
            );

            return;
        }

        auto actor = find(ref);
        auto* root = actor ? actor->Get3D(false) : nullptr;
        if (!root || effect.source.empty()) {
            return;
        }

        // Everything a spell shows on a body. The visuals only: nothing is cast, nobody is hurt, no magicka is spent.
        std::vector<RE::BGSArtObject*> art;
        std::vector<RE::TESEffectShader*> shaders;

        auto* form = findForm(effect.source);
        if (form) {
            visualsOf(form, art, shaders);
        }

        auto* at = root->GetObjectByName(RE::BSFixedString(effect.bone));

        // What these two return is no use: on 1.6.1170 it is 1 for "done", not the effect the headers promise. So note
        // which effects were there before, and find ours in the game's own list when they have to go.
        for (auto* candidate : art) {
            Played played{actor->GetHandle(), candidate, {}};
            eachEffect(played, [&](RE::ReferenceEffect* running) { played.before.insert(running); });
            actor->ApplyArtObject(candidate, seconds, nullptr, false, false, at);
            played_.push_back(std::move(played));
        }

        for (auto* effectShader : shaders) {
            Played played{actor->GetHandle(), effectShader, {}};
            eachEffect(played, [&](RE::ReferenceEffect* running) { played.before.insert(running); });
            actor->ApplyEffectShader(effectShader, seconds);
            played_.push_back(std::move(played));
        }

        if (!form) {
            actor->NotifyAnimationGraph(effect.source);
        } else if (art.empty() && shaders.empty()) {
            set_.problem = effect.label() + " has nothing to show. It only changes numbers.";
        }

        SKSE::log::info("Effect {} on {}: {} art, {} shaders.", effect.source, ref, art.size(), shaders.size());
    }

    void GameHost::stopEffects() {
        for (auto& played : played_) {
            eachEffect(
                played,
                [](RE::ReferenceEffect* effect) {
                    effect->finished = true;   // the game removes it once time runs
                    if (auto* seen = effect->Get3D()) {
                        seen->SetAppCulled(true);
                    }
                }
            );
        }

        played_.clear();
    }

    void GameHost::sendEvent(const std::string& ref, const std::string& event) {
        if (auto actor = find(ref)) {
            actor->NotifyAnimationGraph(event);
        }
    }

    void GameHost::startRecording(const std::vector<RecordOf>& who) {
        std::vector<RE::FormID> ids;
        for (auto& wanted : who) {
            auto actor = find(wanted.ref);
            ids.push_back(actor ? actor->GetFormID() : 0);
        }

        std::scoped_lock lock(lock_);
        takes_.clear();
        takes_.resize(who.size());

        for (size_t i = 0; i < who.size(); ++i) {
            takes_[i].id = ids[i];
            takes_[i].body.rig.skeleton = who[i].skeleton;
        }
    }

    std::vector<std::vector<Pose>> GameHost::stopRecording(float& fps) {
        std::scoped_lock lock(lock_);
        std::vector<std::vector<Pose>> out;
        for (auto& take : takes_) {
            out.push_back(std::move(take.poses));
        }

        takes_.clear();
        fps = kRecordFps;
        return out;
    }

    size_t GameHost::recordedFrames() const {
        std::scoped_lock lock(lock_);
        size_t n = 0;
        for (auto& take : takes_) {
            n = std::max(n, take.poses.size());
        }

        return n;
    }

    // ---------------------------------------------------------------- people, and other mods
    void GameHost::letPeopleLive(bool on) {
        if (on != peopleWait_) {
            return;
        }

        auto* processLists = RE::ProcessLists::GetSingleton();
        if (!processLists) {
            return;
        }

        peopleWait_ = !on;
        if (on) {
            if (!waitedAlready_) {
                processLists->ToggleAI();
            }
            SKSE::log::info("Characters go on.");
            return;
        }

        const bool before = processLists->processHigh;
        processLists->ToggleAI();

        // It is a toggle: if the player had already switched AI off, that has just switched it on.
        waitedAlready_ = !before && processLists->processHigh;
        if (waitedAlready_) {
            processLists->ToggleAI();
        }

        SKSE::log::info("Characters wait. Processing was {}, is {}.", before, processLists->processHigh);
    }

    bool GameHost::garment(const std::string& ref, uint32_t id, Garment& out) {
        auto* form = ref.empty() ? RE::TESForm::LookupByID(id) : findForm(ref);
        auto* armor = form ? form->As<RE::TESObjectARMO>() : nullptr;

        auto* outfit = form ? form->As<RE::BGSOutfit>() : nullptr;
        if (!armor && !outfit) {
            return false;
        }

        out = {};
        out.ref = formName(form);
        out.plugin = out.ref.substr(0, out.ref.find('|') == out.ref.npos ? 0 : out.ref.find('|'));

        out.id = form->GetFormID();
        out.outfit = outfit != nullptr;
        const char* name = form->GetName();
        out.name = name && *name ? name : out.ref;

        if (armor) {
            out.slots = armor->GetSlotMask().underlying();
        }

        return true;
    }

    std::vector<Garment> GameHost::worn(const std::string& ref) {
        std::vector<Garment> clothes;
        if (auto actor = find(ref)) {
            for (auto* armor : Wardrobe::worn(actor.get())) {
                if (Garment garmentInfo; garment("", armor->GetFormID(), garmentInfo)) {
                    clothes.push_back(std::move(garmentInfo));
                }
            }
        }

        return clothes;
    }

    bool GameHost::dress(const std::string& ref, const std::vector<std::string>* items) {
        auto actor = find(ref);
        if (!actor || !actor->Get3D(false) || actor->IsChild()) {
            return false;
        }

        std::vector<RE::TESObjectARMO*> list;
        if (items) {
            for (auto& i : *items) {
                if (auto* form = findForm(i)) {
                    Wardrobe::expand(form, list);
                }
            }
        }

        wardrobe_.dress(ref, actor.get(), items ? &list : nullptr);
        settle_ = 45;
        return true;
    }

    ActorFacts GameHost::facts(const std::string& ref) {
        auto actor = find(ref);
        if (!actor || !actor->Get3D(false)) {
            return {};
        }
        return {actor.get(), actor->GetFormID(), actor->IsChild()};
    }

    void GameHost::later(std::function<void()> action) {
        SKSE::GetTaskInterface()->AddTask(std::move(action));
    }
}   // namespace bb
