#include "blenderborn/core/view.h"

namespace bb {
    Projector::Projector(const Camera& camera, float w_, float h_)
        : width(w_)
        , height(h_) {
        Camera shot = camera.physical();
        rotation = shot.rotation();
        eye = shot.eye();
        scale = height / (2 * std::tan(rad(shot.fov) / 2));
    }

    bool Projector::project(Vec3 point, float& x, float& y, float* depth) const {
        Vec3 seen = rotate(rotation.conjugate(), point - eye);
        if (depth) {
            *depth = -seen.z;
        }
        if (seen.z > -1) {
            return false;
        }

        x = width / 2 + seen.x * scale / -seen.z;
        y = height / 2 - seen.y * scale / -seen.z;
        return true;
    }

    void Projector::ray(float x, float y, Vec3& origin, Vec3& direction) const {
        origin = eye;
        direction = normalize(rotate(rotation, {(x - width / 2) / scale, (height / 2 - y) / scale, -1}));
    }

    float Projector::pixelsPerUnit(Vec3 point) const {
        return scale / std::max(1.f, -rotate(rotation.conjugate(), point - eye).z);
    }

    Projector Projector::scaled(float factor) const {
        Projector projector = *this;
        projector.width *= factor;
        projector.height *= factor;
        projector.scale *= factor;
        return projector;
    }
}   // namespace bb
