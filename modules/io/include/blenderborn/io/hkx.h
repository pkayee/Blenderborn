// Native reader and writer for Skyrim's Havok 2010.2 packfiles (.hkx): Special/Anniversary Edition
// (64-bit) and Legendary Edition (32-bit). No Havok SDK or external converter involved.
// Format notes: docs/HKX.md.
#pragma once
#include <string>
#include <vector>

#include "import.h"

namespace bb {
    enum class HkxTarget { SE,
                           LE };   // SE also covers AE and VR

    struct HkxInfo {
        bool is64 = true;
        std::string havokVersion;
        std::vector<std::string> classes;   // class of every object in the file
        bool hasSkeleton = false, hasAnimation = false, isBehavior = false;
        std::string summary() const;
    };
    bool inspectHkx(const std::string& bytes, HkxInfo& out, std::string& error);
    bool readHkxSkeleton(const std::string& bytes, Skeleton& out, std::string& error);
    // Animation files name bones only by index, so the skeleton they were made for is required.
    // Reads spline-compressed and interleaved clips with their annotations.
    bool readHkxAnimation(const std::string& bytes, const Skeleton& skeleton, SampledClip& out, std::string& error);
    // Writes a spline-compressed clip with one annotation track per bone, the layout the game's own clips use.
    bool writeHkxAnimation(const SampledClip& clip, HkxTarget target, std::string& out, std::string& error);
}   // namespace bb
