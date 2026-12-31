#include "view_shift.h"

#include <atomic>
#include <cstring>

namespace bb::view_shift {
    namespace {
        // Of the whole picture. Set between two frames, read while one is drawn.
        std::atomic<float> right = 0, down = 0;
        std::atomic<bool> mixes = false;

        void look() {
            auto* manager = RE::ImageSpaceManager::GetSingleton();
            auto* smoothing = manager ? manager->GetRuntimeData().BSImagespaceShaderISTemporalAA : nullptr;
            // Community Shaders switches it on for DLSS and FSR too, but only while the world is drawn.
            mixes = smoothing && smoothing->taaEnabled;
        }

        struct CameraMatrices {
            static void thunk(RE::BSGraphics::State* state, RE::NiCamera* camera, std::uint32_t flags) {
                if (!camera || camera != RE::Main::WorldRootCamera()) {
                    return original(state, camera, flags);
                }
                look();
                const float x = right, y = down;
                auto& frustum = camera->GetRuntimeData2().viewFrustum;
                if ((x == 0 && y == 0) || frustum.bOrtho) {
                    return original(state, camera, flags);
                }
                const RE::NiFrustum before = frustum;
                const float across = (before.fRight - before.fLeft) * x, along = (before.fTop - before.fBottom) * y;
                frustum.fLeft += across;
                frustum.fRight += across;
                frustum.fTop -= along;
                frustum.fBottom -= along;
                original(state, camera, flags);
                frustum = before;
            }

            static inline REL::Relocation<decltype(thunk)> original;
        };

        // The first instruction of the function, in every version we know: mov [rsp+8], rbx.
        constexpr std::uint8_t kFirst[] = {0x48, 0x89, 0x5C, 0x24, 0x08};

        // Those five bytes, and a jump to what follows them.
        std::uintptr_t keepOriginal(std::uintptr_t function) {
            constexpr std::uint8_t kJump[] = {0xFF, 0x25, 0, 0, 0, 0};   // to the address behind it
            auto* code = static_cast<std::uint8_t*>(
                SKSE::GetTrampoline().allocate(sizeof kFirst + sizeof kJump + sizeof(std::uintptr_t))
            );
            const std::uintptr_t rest = function + sizeof kFirst;
            std::memcpy(code, kFirst, sizeof kFirst);
            std::memcpy(code + sizeof kFirst, kJump, sizeof kJump);
            std::memcpy(code + sizeof kFirst + sizeof kJump, &rest, sizeof rest);
            return reinterpret_cast<std::uintptr_t>(code);
        }
    }   // namespace

    void install() {
        const auto version = REL::Module::get().version();
        if (REL::Module::IsVR() || version < SKSE::RUNTIME_SSE_1_5_97 || version > SKSE::RUNTIME_SSE_1_6_1179_GOG) {
            SKSE::log::info(
                "Detailed films larger than the game are not available for this Skyrim. They are enlarged."
            );
            return;
        }
        const std::uintptr_t function = REL::RelocationID(75694, 77503).address();
        const auto* bytes = reinterpret_cast<const std::uint8_t*>(function);
        constexpr std::uint8_t kJumpNear = 0xE9;
        if (bytes[0] == kJumpNear) {
            // Another plugin is there already, Community Shaders for one. It runs inside of ours.
            CameraMatrices::original = SKSE::GetTrampoline().write_branch<5>(function, CameraMatrices::thunk);
            SKSE::log::info("Shifting the view, together with another plugin.");
        } else if (std::memcmp(bytes, kFirst, sizeof kFirst) == 0) {
            CameraMatrices::original = keepOriginal(function);
            SKSE::GetTrampoline().write_branch<5>(function, CameraMatrices::thunk);
            SKSE::log::info("Shifting the view.");
        } else {
            SKSE::log::warn("The game's camera code looks different here. Films larger than the game are enlarged.");
        }
    }

    void set(float x, float y, float width, float height) {
        right = width > 0 ? x / width : 0;
        down = height > 0 ? y / height : 0;
    }

    bool mixesFrames() {
        return mixes;
    }
}   // namespace bb::view_shift
