// Whether the game's picture is made of several frames, as with TAA, DLSS and FSR. Such a picture needs a few frames
// after each jump until it is sharp.
#pragma once
#include "pch.h"

namespace bb::mixed_frames {
    void look();   // after each frame
    bool areMixed();
}   // namespace bb::mixed_frames
