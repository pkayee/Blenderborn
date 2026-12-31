// Handles to take hold of a face by. Skyrim's faces have no bones: the game bends them with a fixed set of shapes.
// Each handle sits where such shapes act, and pulling it blends in the ones that move that spot the same way.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "blenderborn/core/math.h"

namespace bb {
    // Where things are on somebody's face, relative to the head bone but along the body's axes: X to their right,
    // Y forward, Z up.
    struct FaceMarks {
        Vec3 eyes{0, 7, 4}, mouth{0, 6, -.6f}, brows{0, 8, 5.7f};   // each in the middle between left and right
        float gap = 2.2f;   // from the middle to an eye
        bool found = false;
    };
    enum class FaceHandle { Nose,
                            Jaw,
                            UpperLip,
                            LowerLip,
                            CornerL,
                            CornerR,
                            BrowL,
                            BrowR,
                            LidL,
                            LidR,
                            UnderEyeL,
                            UnderEyeR,
                            EyeL,
                            EyeR,
                            Count };
    constexpr int kHandles = int(FaceHandle::Count);
    const char* handleName(FaceHandle handle);
    FaceHandle otherSide(FaceHandle handle);   // itself if it has none
    std::vector<const char*> handleSliders(FaceHandle handle);   // the face sliders it moves. None for the nose, which turns the head
    using FaceGet = std::function<float (const char*)>;
    using FaceSet = std::function<void (const char*, float)>;
    // How far it is pulled now, in units along X and Z, and pulling it. Goes no further than the shapes do.
    struct Pull {
        float x = 0, z = 0;
    };
    Pull handlePull(FaceHandle handle, const FaceMarks& marks, const FaceGet& get);
    void pullHandle(FaceHandle handle, const FaceMarks& marks, Pull to, const FaceSet& set);
    Vec3 handleAt(FaceHandle handle, const FaceMarks& marks, const FaceGet& get);
}   // namespace bb
