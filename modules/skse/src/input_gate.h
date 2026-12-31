// Decides which key events belong to Blenderborn and which go on to the game and other mods. A key belongs to
// whoever saw it go down, until it is let go: otherwise holding W while opening Blenderborn would leave the
// player walking forever, and the key that closes it would reach the game as well.
#pragma once
#include <cstdint>
#include <unordered_set>

namespace bb {
    class InputGate {
    public:
        enum Phase { Pressed,
                     Held,
                     Released };
        // True if the event is ours. `wanted`: we are open, or this very press is our open key.
        bool take(std::uint32_t key, Phase phase, bool wanted) {
            if (phase == Released) {
                return ours_.erase(key) > 0;
            }
            if (phase == Held) {
                return wanted || ours_.contains(key);
            }

            return wanted ? (ours_.insert(key), true) : (ours_.erase(key), false);
        }

    private:
        std::unordered_set<std::uint32_t> ours_;
    };
}   // namespace bb
