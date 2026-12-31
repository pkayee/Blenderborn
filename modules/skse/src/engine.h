// The engine fields whose place depends on the Skyrim version. Everything else in this folder may use a
// field directly only if it sits at the same offset in every version, so new version differences belong here.
#pragma once
#include "pch.h"

namespace bb::engine {
    inline auto* renderer() {
        return RE::BSGraphics::Renderer::GetRendererDataSingleton();
    }

    inline bool& freezeTime(RE::Main& main) {
        return main.GetRuntimeData().freezeTime;
    }

    inline float& worldViewAngle(RE::PlayerCamera& camera) {
        return camera.GetRuntimeData2().worldFOV;
    }

    // What moves a person. Set up some time after they arrive, and the game does not check that before it uses it. The
    // same place in every version, but without a name in CommonLib.
    inline bool hasMovement(const RE::MovementControllerNPC& controller) {
        return REL::RelocateMember<std::uintptr_t>(&controller, 0x150, 0x150) != 0;
    }

    inline RE::FreeCameraState* freeCamera(RE::PlayerCamera& camera) {
        constexpr auto slot = RE::CameraStates::kFree;   // VR adds a state, but after this one
        auto* state =
            REL::Module::IsVR() ? camera.GetVRRuntimeData()->cameraStates[slot].get()
            : camera.GetRuntimeData().cameraStates[slot].get();
        return static_cast<RE::FreeCameraState*>(state);
    }
}   // namespace bb::engine
