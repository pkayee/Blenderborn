// Which parts of a creature are bones, and which file its animations are made for. Every race can have its own
// answer, and skeleton mods change it, so nothing here knows any race by name.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "blenderborn/core/skeleton.h"

namespace bb {
    // What the game says about someone's body. Paths are below meshes/, empty if unknown.
    struct BodyFiles {
        std::string model;   // the skeleton as a NIF. Races can share one animation skeleton between several of these
        std::string project;   // the behavior project, which names the character, which names the animation skeleton
        bool humanoid() const;
    };
    using ReadFile = std::function<bool (const std::string& path, std::string& bytes)>;
    // Finds and reads the skeleton animations are made for. `from` is the file it came from.
    bool findAnimationSkeleton(
        const BodyFiles& files,
        const ReadFile& read,
        Skeleton& out,
        std::string& from,
        std::string& error
    );
    // Names of other files inside a Havok file, in the order they appear.
    std::vector<std::string> hkxReferences(const std::string& bytes);

    // One node of a 3D model, parents first. The first is the model itself.
    struct BodyNode {
        std::string name;
        int parent = -1;
        Transform local;
    };
    // Picks the bones out of the nodes someone has right now. `model` is the untouched skeleton, for the pose at rest,
    // and `rig` the animation skeleton, if one was found. Bones only the model has, added by a mod or moved by
    // physics, are marked as extra: they can be posed, and are left alone until they are.
    Skeleton bodyFrom(
        const std::vector<BodyNode>& live,
        const std::vector<BodyNode>& model,
        const Skeleton* rig,
        bool humanoid,
        Pose& now
    );
}   // namespace bb
