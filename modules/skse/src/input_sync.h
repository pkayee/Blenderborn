// Lets go of keys and buttons whose release never arrived. The game forgets its key states when its window loses
// focus, so after Alt+Tab it never says that Alt was released. With Alt stuck down, dragging would only
// ever orbit the view, and no shortcut would work.
#pragma once
#include <imgui.h>

namespace bb::input {
    // `down` answers for a Windows virtual key code whether it is physically held.
    template <class F>
    void releaseStuck(ImGuiIO& io, F&& down) {
        struct Mod {
            bool held;
            ImGuiKey mod, left, right;
            int code;
        };

        for (auto& m : {Mod{io.KeyCtrl, ImGuiMod_Ctrl, ImGuiKey_LeftCtrl, ImGuiKey_RightCtrl, 0x11},
                        Mod{io.KeyShift, ImGuiMod_Shift, ImGuiKey_LeftShift, ImGuiKey_RightShift, 0x10},
                        Mod{io.KeyAlt, ImGuiMod_Alt, ImGuiKey_LeftAlt, ImGuiKey_RightAlt, 0x12}}) {
            if (m.held && !down(m.code)) {
                for (ImGuiKey key : {m.mod, m.left, m.right}) {
                    io.AddKeyEvent(key, false);
                }
            }
        }

        // Left and right are looked at together, because Windows can have them swapped.
        const bool any = (io.MouseDown[0] || io.MouseDown[1]) && (down(0x01) || down(0x02));
        for (int b : {0, 1}) {
            if (io.MouseDown[b] && !any) {
                io.AddMouseButtonEvent(b, false);
            }
        }

        if (io.MouseDown[2] && !down(0x04)) {
            io.AddMouseButtonEvent(2, false);
        }
    }
}   // namespace bb::input
