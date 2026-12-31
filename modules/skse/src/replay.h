// Records what happens while the player plays, and saves it as a project. What it looks at:
//   people, their faces and the camera   the live 3D, after the game has finished a frame
//   effects on bodies and on places      the game's own lists of running effects, so any mod's effects are in them
//   spells held in the hands             each person's two spell casters
//   arrows and bolts of magic            the game's list of projectiles
//   what is said                         the list of subtitles, which is filled even when they are not shown
//   sounds                               the one thing without a list: a hook where every sound begins to play
#pragma once
#include "pch.h"

#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>

#include "blenderborn/stage/replay.h"
#include "game_host.h"
#include "sound_names.h"

namespace bb {
    class Replay {
    public:
        struct Limits {
            float seconds = 300;
            int people = 12;
            bool sounds = true;
            float volume = 1;
        };
        static Replay& get();
        static void install();

        bool recording() const {
            return take_ != nullptr && step_ == Step::Record;
        }

        bool busy() const {
            return step_ != Step::Idle;
        }

        void start(const Limits& limits);
        void stop(const char* why = nullptr);   // the project is written in the background
        void mark();
        // Once per finished frame. Returns a file name when a replay has just been saved.
        std::string tick(const std::string& folder);

        void timePasses(float seconds) {
            if (recording()) {
                std::scoped_lock lock(lock_);
                clock_ += seconds;
            }
        }   // from the player's own update

        void soundBegins(RE::BSGameSound* sound);   // on the sound thread

    private:
        enum class Step { Idle,
                          Record,
                          Names,
                          Files,
                          Write };
        struct Person {
            int id = -1;
            RE::ActorHandle who;
            Rig<EngineNodes> rig;
            RE::NiPointer<RE::NiAVObject> body;
        };
        struct Noise {
            std::uint64_t file;
            float volume;
            bool placed;
            Vec3 at;
        };
        void look();
        void meet(size_t most);   // adds people who are near and not recorded yet
        void effects();
        void projectiles();
        void words();
        static void say(const std::string& text);

        Limits limits_;
        Step step_ = Step::Idle;
        std::unique_ptr<ReplayTake> take_;
        Transform stage_;
        std::vector<Person> people_;
        std::unordered_map<std::uint32_t, int> byHandle_;
        const void* place_ = nullptr;
        std::string placeName_;
        float lastTime_ = -1, metAt_ = -1;
        std::vector<std::pair<std::uint32_t, std::string>> spoken_;

        std::mutex lock_;   // what other threads add to
        float clock_ = 0;
        std::vector<Noise> noises_;
        std::atomic<bool> listening_ = false;
        std::atomic<float> loud_ = 1;

        // after recording
        SoundNames names_;
        std::vector<std::pair<std::uint64_t, std::string>> toRead_;
        std::map<std::uint64_t, ReplayTake::SoundSource> files_;
        std::size_t bytes_ = 0;
        std::thread writer_;
        std::atomic<bool> written_ = false;
        std::string file_, problem_;
    };
}   // namespace bb
