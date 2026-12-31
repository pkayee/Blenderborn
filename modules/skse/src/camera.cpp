#include "camera.h"

#include "convert.h"
#include "engine.h"

namespace bb {
    static RE::NiCamera* niCamera() {
        auto* camera = RE::PlayerCamera::GetSingleton();
        if (!camera || !camera->cameraRoot) {
            return nullptr;
        }

        for (auto& child : camera->cameraRoot->GetChildren()) {
            if (auto* camera = child ? netimmerse_cast<RE::NiCamera*>(child.get()) : nullptr) {
                return camera;
            }
        }

        return nullptr;
    }

    void CameraRig::show(const Camera& camera, const Transform& stage, const Quat& turn) {
        auto* playerCamera = RE::PlayerCamera::GetSingleton();
        if (!playerCamera) {
            return;
        }

        if (!taken_) {
            savedAngle_ = engine::worldViewAngle(*playerCamera);
            wasFirstPerson_ = playerCamera->IsInFirstPerson();
            if (wasFirstPerson_) {
                playerCamera->ForceThirdPerson();   // the first-person body has no legs or head
            }

            taken_ = true;
        }

        if (!playerCamera->IsInFreeCameraMode()) {
            playerCamera->ToggleFreeCameraMode(false);
        }

        auto* free = engine::freeCamera(*playerCamera);
        if (!free) {
            return;
        }

        const Camera shot = camera.physical();
        Vec3 eye = stage.apply(shot.eye()), look = rotate(stage.rotation, rotate(shot.rotation(), {0, 0, -1}));
        free->translation = toNi(eye);
        roll_ = shot.roll;
        turn_ = turn;

        // Skyrim's angles: X is pitch, positive looking down. Y is heading, clockwise from north.
        free->rotation.x = -std::asin(std::clamp(look.z, -1.f, 1.f));
        if (std::hypot(look.x, look.y) > 1e-4f) {
            free->rotation.y = std::atan2(look.x, look.y);
        } else {
            Vec3 up = rotate(stage.rotation, rotate(shot.rotation(), {0, 1, 0}));
            free->rotation.y = std::atan2(up.x, up.y);
        }

        // The game's field-of-view number depends on the screen shape. Compare it with the lens actually in use
        // and correct, instead of assuming a formula.
        if (auto* camera = niCamera()) {
            float real = camera->GetRuntimeData2().viewFrustum.fTop,
                  asked = std::tan(rad(engine::worldViewAngle(*playerCamera)) / 2);
            if (real > 1e-4f && asked > 1e-4f) {
                angleRatio_ = std::clamp(asked / real, .2f, 5.f);
            }
        }

        engine::worldViewAngle(*playerCamera) = std::clamp(
            deg(2 * std::atan(std::tan(rad(shot.fov) / 2) * angleRatio_)),
            1.f,
            170.f
        );
    }

    void CameraRig::lean(RE::NiQuaternion& quaternion) const {
        const bool isTurned = turn_.x != 0 || turn_.y != 0 || turn_.z != 0;
        if (!taken_ || (roll_ == 0 && !isTurned)) {
            return;
        }

        // The game's cameras look along Y, with Z up. Ours look along -Z, with Y up.
        const Quat ours{turn_.w, turn_.x, -turn_.z, turn_.y};
        const Quat r = Quat{quaternion.w, quaternion.x, quaternion.y, quaternion.z}
        *axisAngle({0, 1, 0}, -rad(roll_)) * ours;
        quaternion = RE::NiQuaternion(r.w, r.x, r.y, r.z);
    }

    void CameraRig::release() {
        roll_ = 0;
        turn_ = {};

        auto* camera = RE::PlayerCamera::GetSingleton();
        if (!taken_ || !camera) {
            return;
        }
        if (camera->IsInFreeCameraMode()) {
            camera->ToggleFreeCameraMode(false);
        }

        engine::worldViewAngle(*camera) = savedAngle_;
        taken_ = false;
    }

    bool CameraRig::actual(const Transform& stage, float width, float height, Projector& out) {
        auto* camera = niCamera();
        if (!camera) {
            return false;
        }

        const auto& frustum = camera->GetRuntimeData2().viewFrustum;
        if (frustum.fTop < 1e-5f) {
            return false;
        }

        // A NiCamera looks along its X axis, with Y up and Z to the right.
        const auto& matrix = camera->world.rotate;
        Quat world = fromAxes(column(matrix, 2), column(matrix, 1), -column(matrix, 0)),
             inverse = stage.rotation.conjugate();
        out.rotation = normalize(inverse * world);
        out.eye = rotate(inverse, fromNi(camera->world.translate) - stage.translation);
        out.width = width;
        out.height = height;
        out.scale = height / (2 * frustum.fTop);

        return true;
    }
}   // namespace bb
