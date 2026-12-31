// Skyrim renders one camera per frame. The scheduler shares it between any number of viewports: the one
// in use stays live, the others are retaken when what they show has changed, and a little later once more: textures,
// shaders and people often arrive after the first picture.
#pragma once
#include <cstdint>
#include <map>
#include <vector>

#include "blenderborn/core/document.h"

namespace bb {
    class ViewScheduler {
    public:
        struct Shot {
            int slot = -1;
            Camera camera;
            float frame = 0;
            uint64_t key = 0;   // changes when the picture would look different
            bool active = false;   // the viewport being worked in
            bool ghost = false;   // an onion skin: a still from another moment
        };
        // Temporal effects (TAA, DLSS, ENB adaptation) need a few frames to settle after the camera jumps.
        int settleFrames = 4;
        bool playsAll = false;   // while playing, the views take turns. Otherwise only the active one moves
        int playSettle = 0;   // settleFrames for that. Each one costs speed
        bool isAlive = false;   // the world moves by itself, so no picture stays right

        void begin() {
            wanted_.clear();
        }

        void pass(float seconds);   // since the last time
        void lost(int slot);   // its picture is gone, or could not be kept: try again, but not all the time

        void want(const Shot& shot) {
            wanted_.push_back(shot);
        }

        // Picks what the game should draw next. While playing, only the active viewport is updated.
        const Shot* next(bool playing);
        // The game finished a frame. Returns the slot to store it in, or -1 while settling.
        int finished();
        // Slots nobody asked for since begin().
        std::vector<int> unused();
        void reset() {
            have_.clear();
            current_ = {};
            settle_ = 0;
            looking_ = -1;
            inFlight_ = false;
        }

    private:
        std::vector<Shot> wanted_;
        struct Taken {
            uint64_t key = 0;
            int again = 0;   // how often it was taken once more
            float age = 0;
            bool lost = false;
        };
        bool isDue(const Shot& shot) const;   // for another look, though nothing has changed
        std::map<int, Taken> have_;
        int looking_ = -1;   // the slot that gets one now
        Shot current_;
        int settle_ = 0;
        size_t turn_ = 0;
        bool inFlight_ = false;
        bool isWaiting_ = false;   // while playing in turn: the current view has not had its picture yet
    };
}   // namespace bb
