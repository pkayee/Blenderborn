// Maps between the stage and the pixels of a picture taken with a given camera. Overlays and picking use it.
#pragma once
#include "document.h"

namespace bb {
    struct Projector {
        Projector() = default;
        Projector(const Camera& camera, float width, float height);
        bool project(Vec3 point, float& x, float& y, float* depth = nullptr) const;   // false when behind the camera
        void ray(float x, float y, Vec3& origin, Vec3& direction) const;
        float pixelsPerUnit(Vec3 point) const;
        Projector scaled(float factor) const;   // the same picture shown k times larger
        Quat rotation;   // camera frame: looks down -Z, +Y is up
        Vec3 eye;
        float width = 1, height = 1, scale = 1;   // scale: pixels per unit at distance 1
    };
}   // namespace bb
