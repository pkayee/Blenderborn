// Flies the game's own free camera, so culling, shadows, ENB and shader mods all follow it as they would
// follow the player.
#pragma once
#include "pch.h"

#include "blenderborn/core/view.h"

namespace bb {
    class CameraRig {
    public:
        void show(const Camera& camera, const Transform& stage, const Quat& turn = {});   // `turn`: see StageState
        void release();
        // The free camera itself cannot lean, or turn by parts of a pixel, so this is added where the game asks which way it points.
        void lean(RE::NiQuaternion& quaternion) const;
        // The camera the finished frame was really drawn with, in stage space.
        static bool actual(const Transform& stage, float width, float height, Projector& out);

    private:
        bool taken_ = false, wasFirstPerson_ = false;
        float savedAngle_ = 80, angleRatio_ = 1, roll_ = 0;
        Quat turn_;
    };
}   // namespace bb
