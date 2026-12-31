// How the timeline sorts what it shows into a few rows with names people know.
#pragma once
#include <string>

#include "blenderborn/core/document.h"

namespace bb {
    // Which part of a body a track moves. In the order they are listed.
    enum class BodyPart { Position,
                          Head,
                          Torso,
                          LeftArm,
                          RightArm,
                          LeftLeg,
                          RightLeg,
                          Weapons,
                          Other,
                          Stage,
                          Count };
    const char* partName(BodyPart part);
    BodyPart partOf(const Track& track);
    // "fx_ImpactDirt_03.nif" and "fx_ImpactDirt_01.nif" are the same kind of thing: "fx ImpactDirt".
    std::string familyName(const std::string& name);
    // Whether a cue is something said, and not a noise or music.
    bool isVoice(const SoundCue& cue);
}   // namespace bb
