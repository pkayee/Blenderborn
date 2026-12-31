// DirectInput scan codes, which the game reports, to ImGui keys and characters (US layout).
#pragma once
#include <imgui.h>

#include <cstdint>

namespace bb {
    inline ImGuiKey keyFor(std::uint32_t code) {
        static const ImGuiKey row1[] = {ImGuiKey_Escape, ImGuiKey_1, ImGuiKey_2, ImGuiKey_3, ImGuiKey_4, ImGuiKey_5,
                                        ImGuiKey_6, ImGuiKey_7, ImGuiKey_8, ImGuiKey_9, ImGuiKey_0, ImGuiKey_Minus,
                                        ImGuiKey_Equal, ImGuiKey_Backspace, ImGuiKey_Tab, ImGuiKey_Q, ImGuiKey_W,
                                        ImGuiKey_E, ImGuiKey_R, ImGuiKey_T, ImGuiKey_Y, ImGuiKey_U, ImGuiKey_I,
                                        ImGuiKey_O, ImGuiKey_P, ImGuiKey_LeftBracket, ImGuiKey_RightBracket,
                                        ImGuiKey_Enter, ImGuiKey_LeftCtrl, ImGuiKey_A, ImGuiKey_S, ImGuiKey_D,
                                        ImGuiKey_F, ImGuiKey_G, ImGuiKey_H, ImGuiKey_J, ImGuiKey_K, ImGuiKey_L,
                                        ImGuiKey_Semicolon, ImGuiKey_Apostrophe, ImGuiKey_GraveAccent,
                                        ImGuiKey_LeftShift, ImGuiKey_Backslash, ImGuiKey_Z, ImGuiKey_X, ImGuiKey_C,
                                        ImGuiKey_V, ImGuiKey_B, ImGuiKey_N, ImGuiKey_M, ImGuiKey_Comma, ImGuiKey_Period,
                                        ImGuiKey_Slash, ImGuiKey_RightShift, ImGuiKey_KeypadMultiply, ImGuiKey_LeftAlt,
                                        ImGuiKey_Space, ImGuiKey_CapsLock, ImGuiKey_F1, ImGuiKey_F2, ImGuiKey_F3,
                                        ImGuiKey_F4, ImGuiKey_F5, ImGuiKey_F6, ImGuiKey_F7, ImGuiKey_F8, ImGuiKey_F9,
                                        ImGuiKey_F10, ImGuiKey_NumLock, ImGuiKey_ScrollLock, ImGuiKey_Keypad7,
                                        ImGuiKey_Keypad8, ImGuiKey_Keypad9, ImGuiKey_KeypadSubtract, ImGuiKey_Keypad4,
                                        ImGuiKey_Keypad5, ImGuiKey_Keypad6, ImGuiKey_KeypadAdd, ImGuiKey_Keypad1,
                                        ImGuiKey_Keypad2, ImGuiKey_Keypad3, ImGuiKey_Keypad0, ImGuiKey_KeypadDecimal};

        if (code >= 1 && code <= sizeof(row1) / sizeof(row1[0])) {
            return row1[code - 1];
        }

        switch (code) {
            case 0x57:
                return ImGuiKey_F11;
            case 0x58:
                return ImGuiKey_F12;
            case 0x9C:
                return ImGuiKey_KeypadEnter;
            case 0x9D:
                return ImGuiKey_RightCtrl;
            case 0xB5:
                return ImGuiKey_KeypadDivide;
            case 0xB8:
                return ImGuiKey_RightAlt;
            case 0xC7:
                return ImGuiKey_Home;
            case 0xC8:
                return ImGuiKey_UpArrow;
            case 0xC9:
                return ImGuiKey_PageUp;
            case 0xCB:
                return ImGuiKey_LeftArrow;
            case 0xCD:
                return ImGuiKey_RightArrow;
            case 0xCF:
                return ImGuiKey_End;
            case 0xD0:
                return ImGuiKey_DownArrow;
            case 0xD1:
                return ImGuiKey_PageDown;
            case 0xD2:
                return ImGuiKey_Insert;
            case 0xD3:
                return ImGuiKey_Delete;
            default:
                return ImGuiKey_None;
        }
    }

    inline int modifierFor(std::uint32_t code) {
        return code == 0x1D || code == 0x9D ? int(ImGuiMod_Ctrl) : code == 0x2A || code == 0x36 ? int(ImGuiMod_Shift)
               : code == 0x38 || code == 0xB8   ? int(ImGuiMod_Alt)
               : 0;
    }

    inline char charFor(std::uint32_t code, bool shift) {
        static const char lower[] = "\0\0"
            "1234567890-=\0\0qwertyuiop[]\0\0asdfghjkl;'`\0\\zxcvbnm,./\0*\0 ";
        static const char upper[] = "\0\0"
            "!@#$%^&*()_+\0\0QWERTYUIOP{}\0\0ASDFGHJKL:\"~\0|ZXCVBNM<>?\0*\0 ";
        static const char pad[] = "789-456+1230.";

        if (code < sizeof(lower) - 1) {
            return shift ? upper[code] : lower[code];
        }

        return code >= 0x47 && code <= 0x53 ? pad[code - 0x47] : 0;
    }
}   // namespace bb
