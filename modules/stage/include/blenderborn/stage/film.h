// Turns the timeline into video, frame by frame, from pictures the game draws. The game may take as long
// as it likes per frame, so heavy ENB presets and high resolutions do not cause dropped frames.
#pragma once
#include "blenderborn/core/document.h"
#include "image.h"

namespace bb {
    struct FilmSettings {
        int start = 0, end = 0;
        float fps = 30;
        // Motion blur: each video frame is the average of this many pictures taken while the shutter is open.
        // This is real blur of the game's own image, and also removes jagged edges.
        int samples = 1;
        float shutter = .5f;   // fraction of a frame, 0.5 = 180 degrees
        int warmup = 45;   // frames before the first picture, for effects and exposure to settle
        int cutSettle = 12;   // the same after each camera cut
        int hold = 0;   // extra still frames before each video frame, for TAA and DLSS to gather detail
        // How many times larger than the game's picture the film is. Above 1, with `detailed`, each video frame is woven
        // from several pictures taken with the view shifted by parts of a pixel. That shows what is between the pixels.
        float enlarge = 1;
        bool detailed = true;
        int settle = 0;   // frames before each shifted picture, for TAA and DLSS to take in the shift
    };
    class FilmPlan {
    public:
        struct Step {
            float frame = 0;   // moment on the timeline
            float seconds = 0;   // how far the world moves before this picture, 0 = hold still
            bool grab = false;   // use this picture
            bool last = false;   // it completes video frame `index`
            int index = 0;
            float shiftX = 0, shiftY = 0;   // of the view, in pixels to the right and down
            int probe = 0;   // 1 and 2: two pictures to see whether shifting works. Answer with shiftWorks()
        };
        FilmPlan(const FilmSettings& settings, const Document& document);
        bool next(Step& out);   // false when the film is complete
        int frames() const {
            return settings_.end - settings_.start + 1;
        }

        int pictures() const {   // for each video frame
            return pictures_;
        }

        int gameFrames() const {   // the game has to draw for each video frame
            return pictures_ * (1 + (cells_ > 1 ? settings_.settle : 0)) + settings_.hold;
        }

        bool isShifting() const {
            return cells_ > 1;
        }

        void shiftWorks(bool yes);   // without it, every picture is taken from the same place
        static constexpr float kProbeX = 2.5f, kProbeY = 1.5f;

    private:
        FilmSettings settings_;
        std::vector<int> cuts_;
        int frame_, wait_, sample_ = 0, hold_;
        int cells_ = 1, across_ = 1, pictures_ = 1;   // parts of a pixel, and pictures for them
        int settling_ = -1, probing_ = 0;
        bool moved_ = false;   // the world is where the next picture needs it
        void shiftOf(int picture, Step& step) const;
    };
    // How to turn a camera so that the middle of its picture moves by parts of a pixel, to the right and down. Turning
    // works in any game with any shaders, where moving the picture itself does not. `scale` is Projector::scale.
    Quat viewTurn(float shiftX, float shiftY, float scale);
    // Turning moves things near the sides further than those in the middle. Shifts times this are right on average.
    float evenTurns(int width, float scale);
    // Makes one video frame of several pictures, at any size.
    class Accumulator {
    public:
        // 0 x 0: as large as the pictures. `weave`: they are shifted, and each goes where it belongs. Otherwise their
        // average is resized.
        void setSize(int width, int height, bool weave);
        // `scale`: the picture was taken with the camera turned by viewTurn(). 0: its pixels moved all alike.
        void add(const Image& image, float shiftX = 0, float shiftY = 0, float scale = 0);
        Image take();
        int count() const {
            return count_;
        }

    private:
        int width_ = 0, height_ = 0, count_ = 0;
        int outWidth_ = 0, outHeight_ = 0;
        bool weave_ = false;
        std::vector<uint32_t> sum_;
        std::vector<float> woven_;   // red, green, blue and weight
    };
    Image resized(const Image& image, int width, int height);
    Image middleOf(const Image& image);   // half as wide and high
    // How far the view moved from one picture to the next, in pixels to the right and down. False if there is too little
    // to see for that.
    bool measureShift(const Image& before, const Image& after, float& x, float& y);
}   // namespace bb
