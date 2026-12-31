#include "mixed_frames.h"

namespace bb::mixed_frames {
    namespace {
        constexpr int kRemembered = 60;   // frames
        int since = kRemembered;   // the last sign of it
        bool wasSeen = false;

        // All of them move the view by parts of a pixel in every frame, and shader mods put that where the game has it.
        bool isShaking() {
            auto* state = RE::BSGraphics::State::GetSingleton();
            return state && (state->projectionPosScaleX != 0 || state->projectionPosScaleY != 0);
        }

        bool isSmoothing() {
            auto* manager = RE::ImageSpaceManager::GetSingleton();
            auto* shader = manager ? manager->GetRuntimeData().BSImagespaceShaderISTemporalAA : nullptr;
            return shader && shader->taaEnabled;
        }
    }   // namespace

    void look() {
        const bool isMixed = isShaking() || isSmoothing();
        wasSeen |= isMixed;
        since = isMixed ? 0 : std::min(since + 1, kRemembered);
    }

    bool areMixed() {
        // DLSS is loaded, but there was never a sign of it: better too slow than blurred.
        return since < kRemembered || (!wasSeen && REX::W32::GetModuleHandleA("nvngx_dlss.dll"));
    }
}   // namespace bb::mixed_frames
