// Turns what happens in the game into a project. The game side looks at the world once per frame and tells a take
// what it sees. The take puts that on an even row of frames, keeps only what changes, and in the end writes keys
// that can be edited like any others. It knows nothing about Skyrim itself, so tests can feed it.
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "blenderborn/core/document.h"

namespace bb {
    // An effect at a place instead of on a body, such as sparks on a wall. It travels in VfxEvent::source.
    struct SpotEffect {
        std::string model;   // below Data/meshes
        Transform at;   // on stage, evenly scaled
        std::string source() const;   // "spot:model.nif|x y z|w x y z|scale"
        static bool parse(const std::string& source, SpotEffect& out);   // false for any other source
    };

    // Which of these moments are needed so that straight lines between them come this close to all the others.
    std::vector<size_t> neededKeys(
        const std::vector<float>& frames,
        const std::vector<Transform>& values,
        float units,
        float radians
    );

    // The game's own model with nothing in it ("FXEmptyObject.nif"), for spells and triggers that must have a model.
    bool isPlaceholder(const std::string& model);

    class ReplayTake {
    public:
        static constexpr float kFps = 30;
        ReplayTake(std::string place, Vec3 origin, float heading, float hour);

        // Whoever is worth recording. Returns their number. `s` has no placement bone.
        int join(const std::string& ref, const std::string& name, const Skeleton& skeleton);

        // One frame of the game: begin, then everything there is to see, then end. Positions are on stage.
        void begin(float seconds, Vec3 eye, Quat view, float fov);
        void actor(int who, const Pose& pose, const std::vector<float>& face, bool armed);   // face: by faceSliders()
        // `id` tells one effect or projectile from another for as long as it is there.
        void effect(uint64_t id, int who, const std::string& source, const std::string& bone, const std::string& name);
        void spot(uint64_t id, const SpotEffect& spot, float seconds, const std::string& name);   // plays by itself once begun
        void flying(
            uint64_t id,
            const std::string& model,
            const std::string& name,
            const Transform& at,
            const std::string& explosion
        );
        void end();

        // Moments, at the time of the last frame.
        void sound(uint64_t file, float volume, const Vec3* at);
        void subtitle(int who, const std::string& text);
        void mark();
        void setHour(float hour) {
            hourNow_ = hour;
        }

        void setArea(const std::string& area) {
            area_ = area;
        }

        void setWeather(const std::string& id, const std::string& name) {
            weather_ = id;
            weatherName_ = name;
        }

        float seconds() const {
            return last_;
        }

        size_t people() const {
            return cast_.size();
        }

        struct Result {
            size_t keys = 0, samples = 0, sounds = 0, unknownSounds = 0;
        };
        // The files of the sounds that were heard, for finish().
        std::vector<uint64_t> soundsHeard() const;
        struct SoundSource {
            std::string path;
            std::shared_ptr<const std::string> bytes;
        };
        Document finish(
            const std::string& name,
            const std::map<uint64_t, SoundSource>& files,
            Result* result = nullptr
        ) const;

    private:
        // The values something had, one entry per change. In between it stood still.
        struct Log {
            struct Sample {
                int frame;
                Vec3 translation;
                float scale;
                int16_t rotation[4];
            };
            std::vector<Sample> kept;
            Transform now;
            int at = -1;   // the last frame seen
            bool still = false;   // frames were left out since the last sample
            void add(int frame, const Transform& transform, float units, float half);
            void put(int frame, const Transform& transform);
            std::vector<Transform> everyFrame() const;   // from the first one kept
            void series(std::vector<float>& frames, std::vector<Transform>& values) const;
        };
        struct Slide {   // a face slider
            std::vector<std::pair<int, float>> kept;
            float now = 0;
            int at = -1;
            bool still = false;
            void add(int frame, float value);
        };
        struct Person {
            std::string ref, name;
            Skeleton skeleton;   // with placement
            std::vector<Log> bones;
            std::vector<Slide> face;
            Pose before, now;
            std::vector<float> faceBefore, faceNow;
            bool seen = false, had = false, here = false, armed = false;
        };
        struct Seen {
            int who = -1;
            std::string source, bone, name;
            float from = 0, to = 0;
            bool open = true, fresh = true, first = false;
        };
        struct Flight {
            std::string model, name, explosion;
            Transform before, now;
            Log path;
            float from = 0, to = 0;
            bool open = true, fresh = true, had = false;
        };
        struct Heard {
            float frame;
            uint64_t file;
            int who;
            float volume;
        };
        struct Said {
            float frame;
            int who;
            std::string text;
        };
        float frameNow() const {
            return last_ * kFps;
        }

        template <class T>
        T* current(std::map<uint64_t, size_t>& ids, std::vector<T>& list, uint64_t id);

        std::string place_;
        Vec3 origin_;
        float heading_, hour_, hourNow_;
        std::string weather_, weatherName_, area_;
        float last_ = 0, next_ = 0;
        int frame_ = -1;   // the last one written
        bool begun_ = false;
        std::vector<Person> cast_;
        Camera cameraBefore_, cameraNow_;
        std::vector<Camera> cameras_;
        std::vector<char> cuts_;
        std::vector<Seen> effects_;
        std::vector<Flight> flights_;
        std::map<uint64_t, size_t> effectIds_, flightIds_;
        std::map<uint64_t, bool> spots_;
        std::vector<std::pair<float, VfxEvent>> placed_;
        std::vector<Heard> heard_;
        std::vector<Said> said_;
        std::vector<float> marks_;
    };
}   // namespace bb
