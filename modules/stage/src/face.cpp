#include "blenderborn/stage/face.h"

namespace bb {
    const std::vector<FaceSlider>& faceSliders() {
        using Slider = FaceSlider;
        static const std::vector<Slider> all = [] {
            std::vector<Slider> sliders;
            auto add = [&](Slider::Group group,
                           std::initializer_list<const char*> names) {
                int i = 0; for (auto* n : names) {
                    sliders.push_back({group, i++, n});
                }
            };

            add(
                Slider::Expression,
                {"Expression: Anger", "Expression: Fear", "Expression: Happy",
                 "Expression: Sad", "Expression: Surprise",
                 "Expression: Puzzled",
                 "Expression: Disgust",
                 "Mood: Neutral", "Mood: Anger", "Mood: Fear", "Mood: Happy",
                 "Mood: Sad", "Mood: Surprise", "Mood: Puzzled", "Mood: Disgust",
                 "Combat: Anger", "Combat: Shout"}
            );

            add(
                Slider::Eyes,
                {"BlinkLeft", "BlinkRight", "BrowDownLeft", "BrowDownRight",
                 "BrowInLeft", "BrowInRight", "BrowUpLeft", "BrowUpRight",
                 "LookDown",
                 "LookLeft", "LookRight", "LookUp", "SquintLeft", "SquintRight"}
            );

            add(
                Slider::Mouth,
                {"Aah", "BigAah", "BMP", "ChJSh", "DST", "Eee", "Eh", "FV", "I",
                 "K",
                 "N", "Oh", "OohQ", "R", "Th", "W"}
            );

            return sliders;
        }();

        return all;
    }

    const FaceSlider* findFaceSlider(const std::string& name) {
        for (auto& slider : faceSliders()) {
            if (name == slider.name) {
                return &slider;
            }
        }

        return nullptr;
    }
}   // namespace bb
