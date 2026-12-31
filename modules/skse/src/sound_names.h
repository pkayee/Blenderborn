// The game knows a playing sound only by a number made from its path. This finds the path again.
#pragma once
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace bb {
    class SoundNames {
    public:
        // Reads the name of every sound in Data, loose or in an archive. Slow, so it has its own thread. Once per session.
        void prepare();
        bool ready() const {
            return ready_;
        }

        std::string path(std::uint64_t id) const;   // below Data, or empty. Only once ready

    private:
        void read();
        struct Entry {
            std::uint64_t id;
            std::uint32_t folder, name;
        };
        std::vector<Entry> all_;
        std::vector<std::string> folders_;
        std::string names_;
        std::atomic<bool> begun_ = false, ready_ = false;
    };
}   // namespace bb
