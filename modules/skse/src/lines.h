// Finds everything someone can say, in every plugin, with the recording that goes with it.
#pragma once
#include "pch.h"

#include "blenderborn/stage/host.h"

namespace bb {
    class LineFinder {
    public:
        // Works for a few milliseconds and adds what it found. True when there is no more.
        bool step(const std::string& ref, bool restart, RE::Actor* who, std::vector<SpokenLine>& out, float& done);

    private:
        void start(const std::string& ref);
        void look(RE::TESTopicInfo* info, RE::Actor* who, std::vector<SpokenLine>& out);
        std::string ref_;
        std::vector<RE::TESTopic*> topics_;
        std::size_t topic_ = 0;
        std::uint32_t info_ = 0;
        std::size_t asked_ = 0, voiced_ = 0;
        bool finished_ = false;
    };
}   // namespace bb
