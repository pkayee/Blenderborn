// Knows how Skyrim's animation frameworks lay files out on disk: finds existing animations, checks a
// clip's events, and writes installable folders. Behavior is documented in docs/FRAMEWORKS.md.
#pragma once
#include <atomic>
#include <string>
#include <vector>

#include "hkx.h"

namespace bb {
    struct AnimationEntry {
        std::string framework;   // "OAR", "DAR", "MCO", "FNIS", "Nemesis" or "Vanilla"
        std::string mod;   // folder or display name
        std::string submod;
        std::string path;   // the .hkx on disk
        std::string event;   // FNIS animation event, when there is one
        int priority = 0;
        std::string label() const;   // file name
    };
    // Walks a Data folder or a mod manager's mods folder. Unreadable folders are skipped.
    constexpr size_t kMaxAnimations = 400000;
    // How a scan is getting on, readable from another thread while it runs.
    struct ScanProgress {
        std::atomic<size_t> found{0};
        std::atomic<bool> stop{false};   // set to end it early
    };
    // `root` is a Data folder, a mod's folder, or a mod manager's folder of mods. Reads the disk, so it can take a
    // while: call it from a thread of its own.
    std::vector<AnimationEntry> scanAnimations(
        const std::string& root,
        size_t limit = kMaxAnimations,
        ScanProgress* progress = nullptr
    );
    // The result of a scan as a file, so that the next session has it at once. Loading fails if it is for another folder.
    bool saveLibrary(const std::string& file, const std::string& root, const std::vector<AnimationEntry>& library);
    bool loadLibrary(const std::string& file, const std::string& root, std::vector<AnimationEntry>& library);
    // Reads a FNIS_*_List.txt and returns (event, file) pairs.
    std::vector<std::pair<std::string, std::string>> parseFnisList(const std::string& text);

    // Problems a player would only discover in game, such as a combo window that never closes.
    std::vector<std::string> checkEvents(const Document& document);

    enum class PackageKind { Loose,
                             OAR,
                             FNIS };
    struct ExportOptions {
        PackageKind kind = PackageKind::OAR;
        HkxTarget target = HkxTarget::SE;
        std::string modName = "My Blenderborn Animations", submodName = "Default";
        int priority = 1000;
        bool playerOnly = true;   // OAR: add an IsActorBase condition for the player
        bool rootMotion = false;   // turn NPC Root movement into "animmotion" events for AMR / MCO
    };
    // Writes the HKX and the framework's own files below `folder`. Returns the paths written.
    bool exportPackage(
        const Document& document,
        const Skeleton& gameSkeleton,
        const ExportOptions& options,
        const std::string& folder,
        std::vector<std::string>& written,
        std::string& error
    );
}   // namespace bb
