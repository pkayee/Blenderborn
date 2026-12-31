#include "blenderborn/editor/keymap.h"

namespace bb {
    void Keymap::add(
        std::string id,
        std::string label,
        Context context,
        ImGuiKeyChord key,
        std::function<void()> run,
        bool repeat
    ) {
        operations.push_back({std::move(id), std::move(label), context, key, key, repeat, std::move(run)});
    }

    Operator* Keymap::find(const std::string& id) {
        for (auto& operation : operations) {
            if (operation.id == id) {
                return &operation;
            }
        }

        return nullptr;
    }

    static bool hit(ImGuiKeyChord chord, bool repeat, bool digits) {
        if (!chord || ImGui::GetIO().KeyMods != (chord & ImGuiMod_Mask_)) {
            return false;
        }

        ImGuiKey key = ImGuiKey(chord & ~ImGuiMod_Mask_);
        if (ImGui::IsKeyPressed(key, repeat)) {
            return true;
        }
        if (key == ImGuiKey_Delete) {
            return ImGui::IsKeyPressed(ImGuiKey_Backspace, false);   // laptops without Delete
        }
        if (digits && key >= ImGuiKey_Keypad0 && key <= ImGuiKey_Keypad9) {
            return ImGui::IsKeyPressed(ImGuiKey(ImGuiKey_0 + (key - ImGuiKey_Keypad0)), repeat);
        }
        if (digits && key == ImGuiKey_KeypadDecimal) {
            return ImGui::IsKeyPressed(ImGuiKey_Period, repeat);
        }

        return false;
    }

    bool Keymap::dispatch(Context hovered, bool numpadFromDigits) {
        for (int pass = 0; pass < 2; ++pass) {
            for (auto& operation : operations) {
                bool here = pass ? operation.context == Context::Global : (operation.context == hovered
                                                                           && hovered != Context::Global)
                    || (hovered == Context::Markers && operation.context == Context::Keys);
                if (here && hit(operation.key, operation.repeat, numpadFromDigits)) {
                    const auto f = operation.run;
                    f();
                    return true;
                }   // a copy: it may add operators
            }
        }

        return false;
    }

    const Operator* Keymap::conflict(const Operator& operation, ImGuiKeyChord chord) const {
        for (auto& candidate : operations) {
            if (&candidate != &operation && chord && candidate.key == chord
                && candidate.context == operation.context) {
                return &candidate;
            }
        }

        return nullptr;
    }

    std::string Keymap::name(ImGuiKeyChord chord) {
        if (!chord) {
            return "";
        }

        std::string text;
        if (chord & ImGuiMod_Ctrl) {
            text += "Ctrl ";
        }
        if (chord & ImGuiMod_Shift) {
            text += "Shift ";
        }
        if (chord & ImGuiMod_Alt) {
            text += "Alt ";
        }

        std::string keyName = ImGui::GetKeyName(ImGuiKey(chord & ~ImGuiMod_Mask_));
        if (keyName.starts_with("Keypad")) {
            keyName = "Numpad " + keyName.substr(6);
        }
        if (keyName.ends_with("Arrow")) {
            keyName.resize(keyName.size() - 5);   // "UpArrow" -> "Up"
        }

        return text + keyName;
    }

    ImGuiKeyChord Keymap::parse(const std::string& text) {
        for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; ++k) {
            for (int m = 0; m < 8; ++m) {
                ImGuiKeyChord chord = k | (m & 1 ? int(ImGuiMod_Ctrl) : 0) | (m & 2 ? int(ImGuiMod_Shift) : 0)
                    | (m & 4 ? int(ImGuiMod_Alt) : 0);
                if (name(chord) == text) {
                    return chord;
                }
            }
        }

        return 0;
    }

    ImGuiKeyChord Keymap::pressed() {
        for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_MouseLeft; ++k) {
            if ((k < ImGuiKey_LeftCtrl || k > ImGuiKey_Menu)
                && (k < ImGuiKey_GamepadStart || k > ImGuiKey_GamepadRStickDown) && ImGui::IsKeyPressed(
                    ImGuiKey(k),
                    false
                )) {
                return k | (ImGui::GetIO().KeyMods & ImGuiMod_Mask_);
            }
        }

        return 0;
    }
}   // namespace bb
