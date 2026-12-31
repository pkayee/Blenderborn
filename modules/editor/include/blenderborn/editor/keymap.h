// Operators and the keys that trigger them. Every command in the program is an Operator, which is what
// makes F3 search, the shortcut editor and the menu hints work without extra code.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "imgui.h"

namespace bb {
    enum class Context { Global,
                         View3D,
                         Keys,
                         Markers };   // Keys: Timeline, Dope Sheet and Graph Editor

    struct Operator {
        std::string id, label;
        Context context = Context::Global;
        ImGuiKeyChord key = 0, defaultKey = 0;
        bool repeat = false;
        std::function<void()> run;
        std::string owner{};   // the add-on it came from
    };
    class Keymap {
    public:
        void add(
            std::string id,
            std::string label,
            Context context,
            ImGuiKeyChord key,
            std::function<void()> run,
            bool repeat = false
        );
        Operator* find(const std::string& id);
        // Runs the operator bound to a key pressed this frame. The hovered editor's context wins over Global.
        bool dispatch(Context hovered, bool numpadFromDigits);
        // Another operator that would clash with this chord, or null.
        const Operator* conflict(const Operator& operation, ImGuiKeyChord chord) const;
        static std::string name(ImGuiKeyChord chord);
        static ImGuiKeyChord parse(const std::string& text);
        static ImGuiKeyChord pressed();   // chord pressed this frame, for the shortcut editor
        std::vector<Operator> operations;
    };
}   // namespace bb
