// The face sliders every Skyrim head has: expressions, eye and brow modifiers, and mouth shapes for speech.
#pragma once
#include <string>
#include <vector>

namespace bb {
    struct FaceSlider {
        enum Group { Expression,
                     Eyes,
                     Mouth } group;
        int index;   // position in the game's own table
        const char* name;   // stored in projects as "face:<name>"
    };
    const std::vector<FaceSlider>& faceSliders();
    const FaceSlider* findFaceSlider(const std::string& name);
}   // namespace bb
