// A key that works during the game, such as the one that opens Blenderborn, and the logic for choosing another. The mod feeds it every key
// the game reports, so it works while our interface, SKSE Menu Framework's, or neither is on screen.
#pragma once
#include <string>
#include <vector>

#include "keymap.h"

namespace bb {
    class OpenKey {
    public:
        static constexpr ImGuiKeyChord kDefault = ImGuiKey_F10;
        enum class Result { None,
                            Toggle,
                            Captured,
                            Cancelled,
                            Rejected };

        explicit OpenKey(ImGuiKeyChord usual = kDefault)
            : standard(usual)
            , chord(usual) {}

        ImGuiKeyChord standard, chord;
        std::string name() const {
            return Keymap::name(chord);
        }

        void listen() {
            listening_ = true;
            problem_.clear();
        }   // the next key becomes the new one

        void cancel() {
            listening_ = false;
        }

        bool listening() const {
            return listening_;
        }

        const std::string& problem() const {
            return problem_;
        }   // why the last choice was refused

        // `typing`: a text box has focus, so a plain letter is text and not a command.
        Result press(
            ImGuiKey key,
            int mods,
            const Keymap& taken,
            bool typing = false,
            const std::vector<ImGuiKeyChord>& others = {}

        );
        void release(ImGuiKey key) {
            if (key == held_) {
                held_ = ImGuiKey_None;
            }
        }

    private:
        bool listening_ = false;
        ImGuiKey held_ = ImGuiKey_None;   // the key just chosen must be let go before it can trigger anything
        std::string problem_;
    };
}   // namespace bb
