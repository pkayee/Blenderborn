// Voices, sound effects and music: loading files, hearing them along the timeline, and the mix for the film.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "blenderborn/core/document.h"

namespace bb {
    constexpr int kSoundRate = 48000;
    struct SoundClip {
        std::vector<int16_t> samples;   // left, right, left, right...
        std::shared_ptr<const std::vector<uint8_t>> loudness;
        float seconds() const {
            return float(samples.size() / 2) / kSoundRate;
        }
    };
    using SharedClip = std::shared_ptr<const SoundClip>;

    // WAV, MP3, FLAC and OGG are read directly. Everything else, such as Skyrim's FUZ and XWM, goes through ffmpeg.
    bool isSoundFile(const std::string& name);
    bool decodeSound(const std::string& bytes, SoundClip& out, std::string& error);

    // Loads files beside the game, one at a time.
    class SoundBank {
    public:
        ~SoundBank();
        // Null until it is loaded, which the first call starts, and forever if the file cannot be read.
        SharedClip get(const std::string& name, const SoundFile& file);
        bool loading();   // something is still on its way
        std::string takeProblem();   // each message is returned once
        void forgetUnused();   // drops what no document or undo step refers to

    private:
        struct Entry {
            std::string name;
            std::shared_ptr<const std::string> bytes;
            SharedClip clip;
            bool done = false;
        };
        void work();
        std::mutex lock_;
        std::map<const std::string*, Entry> entries_;
        std::vector<std::string> problems_;
        std::thread worker_;
        bool working_ = false, stop_ = false;
    };
    using ClipOf = std::function<SharedClip (const std::string& file)>;

    // One cue as the mixer sees it.
    struct SoundVoice {
        SharedClip clip;
        double from = 0;   // where it starts, in seconds along the timeline
        float skip = 0, length = 0, fadeIn = 0, fadeOut = 0, left = 1, right = 1;
    };
    // Every cue that can be heard within `ahead` seconds of `frame`, placed left or right of the camera where its
    // speaker stands.
    std::vector<SoundVoice> voicesAt(
        const Document& document,
        float frame,
        float ahead,
        const Camera& camera,
        const ClipOf& clip
    );

    // Adds voices together. Gains glide between calls to set(), so a moving speaker does not crackle.
    class SoundMix {
    public:
        void set(std::vector<SoundVoice> voices);
        void add(double at, float* stereo, size_t frames);   // `at`: seconds along the timeline
        static void limit(float* stereo, size_t frames);   // bends peaks instead of cutting them off

    private:
        struct Voice {
            SoundVoice voice;
            float left, right;
        };
        std::vector<Voice> voices_;
    };
    // The whole film's sound, `frames` video frames from `start`.
    std::vector<float> mixFilm(
        const Document& document,
        int start,
        int frames,
        const std::function<Camera(float)>& camera,
        const ClipOf& clip
    );
    bool writeWav(const std::string& path, const std::vector<float>& stereo, std::string& error);

    // Plays through the computer's speakers, separately from the game's own sound, which pauses with the world.
    class SoundPlayer {
    public:
        explicit SoundPlayer(bool speakers)
            : speakers_(speakers) {}

        ~SoundPlayer() {
            close();
        }

        // Call every frame while the timeline plays. The sound keeps its own time and is moved only if it drifts.
        void play(std::vector<SoundVoice> voices, double at);
        void scrub(std::vector<SoundVoice> voices, double at);   // a moment of sound, to find a word by dragging the playhead
        void stop();
        void listen(SharedClip clip, float skip = 0);   // one file on its own. Null stops it
        bool listening();
        void close();
        void render(float* stereo, size_t frames);   // called by the sound device, and by tests
        double at() {
            std::scoped_lock lock(lock_);
            return at_;
        }

    private:
        void open();
        bool speakers_;
        void* device_ = nullptr;
        bool tried_ = false;
        std::mutex lock_;
        SoundMix mix_, solo_;
        double at_ = 0, soloAt_ = 0, soloEnd_ = 0;
        float gain_ = 0;
        bool running_ = false;
        long left_ = -1;   // samples until a scrub ends
    };

    // Mouth shapes of someone saying `c`, `t` seconds in, in the order of the game's sliders. They follow the
    // loudness of the recording and the letters of the text, whichever there is.
    constexpr int kMouthShapes = 16;
    void speak(const SoundCue& cue, const std::vector<uint8_t>* loudness, float time, float (& mouth)[kMouthShapes]);
    // The line being said on this frame, or null. For subtitles.
    const SoundCue* lineAt(const Document& document, float frame);
}   // namespace bb
