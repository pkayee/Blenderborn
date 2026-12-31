// Turns the game's keyboard events into presses of the keys that work during the game.
#pragma once
#include "pch.h"

#include "blenderborn/editor/editor.h"
#include "scancodes.h"

namespace bb::input {
    // From user32.dll by name, because CommonLib does not declare these two.
    template <class F>
    F* user32(const char* name) {
        auto module = REX::W32::GetModuleHandleW(L"user32.dll");
        return module ? reinterpret_cast<F*>(REX::W32::GetProcAddress(module, name)) : nullptr;
    }

    inline bool physicallyDown(int virtualKey) {
        static auto* state = user32<short(int)>("GetAsyncKeyState");
        return !state || (state(virtualKey) & 0x8000) != 0;
    }

    inline bool windowInFront(const void* window) {
        static auto* front = user32<void* ()>("GetForegroundWindow");
        return !front || front() == window;
    }

    inline Editor::GameAction gameKey(Editor& editor, RE::InputEvent* event, bool open, bool typing = false) {
        static int mods = 0;
        auto* button = event->AsButtonEvent();
        if (!button || button->GetDevice() != RE::INPUT_DEVICE::kKeyboard) {
            return Editor::GameAction::None;
        }

        const std::uint32_t id = button->GetIDCode();
        if (int m = modifierFor(id)) {
            mods = button->IsPressed() ? mods | m : mods & ~m;
        }

        // A release can go missing while another window has the keyboard, and then the open key would not match.
        for (auto [m, code] : {std::pair{int(ImGuiMod_Ctrl), 0x11}, {int(ImGuiMod_Shift), 0x10},
                               {int(ImGuiMod_Alt), 0x12}}) {
            if ((mods & m) && !physicallyDown(code)) {
                mods &= ~m;
            }
        }

        if (button->IsUp()) {
            for (auto& gameKey : editor.gameKeys()) {
                gameKey.key->release(keyFor(id));
            }
        }

        return button->IsDown() ? editor.gameKey(keyFor(id), mods, open, typing) : Editor::GameAction::None;
    }
}   // namespace bb::input
