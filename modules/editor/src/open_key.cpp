#include "blenderborn/editor/open_key.h"

namespace bb {
    OpenKey::Result OpenKey::press(
        ImGuiKey key,
        int mods,
        const Keymap& taken,
        bool typing,
        const std::vector<ImGuiKeyChord>& others
    ) {
        if (key == ImGuiKey_None || (key >= ImGuiKey_LeftCtrl && key <= ImGuiKey_RightSuper)) {
            return Result::None;   // half a chord
        }

        // The same press can arrive twice: from the game, and from SKSE Menu Framework.
        if (key == held_) {
            return Result::None;
        }

        const ImGuiKeyChord pressed = key | (mods & ImGuiMod_Mask_);
        if (listening_) {
            held_ = key;
            if (key == ImGuiKey_Escape) {
                listening_ = false;
                return Result::Cancelled;
            }

            for (auto& operation : taken.operations) {
                if (operation.key == pressed) {
                    problem_ = Keymap::name(pressed) + " is already \"" + operation.label
                        + "\" inside Blenderborn. Try another key.";
                    return Result::Rejected;
                }
            }

            for (auto o : others) {
                if (o == pressed) {
                    problem_ = Keymap::name(pressed) + " already does something else in the game. Try another key.";

                    return Result::Rejected;
                }
            }

            chord = pressed;
            listening_ = false;
            problem_.clear();

            return Result::Captured;
        }

        if (pressed != chord) {
            return Result::None;
        }

        const bool plain = !(mods & (ImGuiMod_Ctrl | ImGuiMod_Alt)) && !(key >= ImGuiKey_F1 && key <= ImGuiKey_F24);
        if (typing && plain) {
            return Result::None;
        }

        held_ = key;
        return Result::Toggle;
    }
}   // namespace bb
