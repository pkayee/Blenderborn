// Bone hierarchy and poses. Bones are always addressed by NAME in saved data, never by index,
// so a project survives a different skeleton mod (XPMSSE, vanilla, creature rigs).
#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "math.h"

namespace bb {
    struct Bone {
        std::string name;
        int parent = -1;   // index into Skeleton::bones, always lower than the bone's own index
        Transform rest;   // local to the parent
        bool extra = false;   // not moved by animations: physics or the game may, so it is left alone until posed
    };

    using Pose = std::vector<Transform>;   // one local transform per bone

    struct Skeleton {
        std::string name = "NPC Root [Root]";
        std::vector<Bone> bones;

        // `near` is where to look first. Going through things in bone order, pass the last result plus one.
        int find(std::string_view name, int near = 0) const;
        Pose restPose() const;
        // Local to model space.
        Pose toWorld(const Pose& local) const;
        // Length to the first child (used for drawing and picking).
        float boneLength(int i) const;
        // "NPC L Hand [LHnd]" <-> "NPC R Hand [RHnd]"; returns i when there is no opposite bone.
        int mirrorOf(int i) const;
    };

    // A stand-in humanoid with Skyrim's bone names and Blenderborn's own proportions. It contains no
    // Bethesda data. Load your own skeleton.hkx before exporting for the game.
    constexpr const char* kMannequinName = "Blenderborn mannequin";
    Skeleton makeHumanoid();

    // Bone 0 of every actor on stage is this extra bone. Its transform places the actor in the scene, so
    // walking a character across the set uses the same keys, curves and gizmos as bending an elbow.
    // Exporters and retargeting leave it out.
    constexpr const char* kPlaceBone = "@Actor";
    Skeleton withPlacement(Skeleton skeleton, const Transform& at = {});

    // Analytic two-bone IK. Moves `end` (hand or foot) to `target` in model space by rotating its parent
    // and grandparent, and keeps the end bone's model-space orientation. Returns false without two parents.
    bool solveTwoBoneIK(const Skeleton& skeleton, Pose& local, int end, Vec3 target);

    // Mirrors a pose left/right across the X=0 plane, for any rest orientation.
    Pose mirrorPose(const Skeleton& skeleton, const Pose& local);

    // Carries a pose from one rig to another by bone name, preserving each bone's model-space change from
    // rest. Bones missing from `src` stay at rest. Root/COM translation scales with rig height.
    Pose retarget(const Skeleton& skeleton, const Pose& pose, const Skeleton& body);
    // Strips prefixes and side markers so "mixamorig:LeftHand", "Hand.L" and "NPC L Hand [LHnd]" compare equal.
    std::string canonicalBoneName(std::string_view name);
}   // namespace bb
