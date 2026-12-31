#include "pch.h"

#include "menu_framework.h"

#include <array>

#include "input.h"

// The framework is found at run time through the functions its DLL exports, so there is nothing to link and
// nothing to ship. Any of them may be missing in an older version.
namespace bb::menu_framework {
    namespace {
        struct Size {
            float x, y;
        };
        struct Api {
            void (*addSectionItem)(const char* path, void (*render)());
            std::int64_t (*addInputEvent)(bool (*callback)(RE::InputEvent*));
            bool (*blocking)();
            bool (*closeMenu)();
            void (*setHotkey)(bool);
            void (*text)(const char* begin, const char* end);
            bool (*button)(const char* label, Size size);
            void (*sameLine)(float offset, float spacing);
            void (*separator)();
            void (*spacing)();
            bool (*check)(const char* label, bool* v);
            bool (*slider)(const char* label, float* v, float low, float high, const char* format, int flags);
        } api{};
        Editor* editor = nullptr;
        void (*openBlenderborn)() = nullptr;

        void line(const std::string& s) {
            api.text(s.data(), s.data() + s.size());
        }

        void keys(bool replays) {
            for (auto& gameKey : editor->gameKeys()) {
                OpenKey& key = *gameKey.key;
                if ((gameKey.key != &editor->openKey) != replays) {
                    continue;
                }

                const std::string id = std::string("###") + gameKey.id;
                line(gameKey.label);

                if (api.button(
                    ((key.listening() ? "Press a key...  (Esc cancels)" : key.name()) + id).c_str(),
                    {0, 0}
                    )) {
                    for (auto& choice : editor->gameKeys()) {
                        choice.key->cancel();
                    }
                    key.listen();
                }

                if (key.chord != key.standard) {
                    api.sameLine(0, -1);
                    if (api.button(("Reset to " + Keymap::name(key.standard) + id + "reset").c_str(), {0, 0})) {
                        key.cancel();
                        key.chord = key.standard;
                        editor->saveSettings();
                    }
                }

                if (!key.problem().empty()) {
                    line(key.problem());
                }
            }

            line("Hold Ctrl, Shift or Alt to make a combination. Avoid keys the game or this menu already uses.");
        }

        void page() {
            keys(false);
            api.spacing();
            api.separator();
            api.spacing();

            if (api.slider) {
                static bool unsaved = false;
                float scale = editor->settings.uiScale;
                if (api.slider("Interface size", &scale, .75f, 2.5f, "%.2f", 0)) {
                    editor->setInterfaceSize(scale);
                    unsaved = true;
                } else if (unsaved) {
                    unsaved = false;
                    editor->saveSettings();   // once the slider rests
                }
            }

            if (api.button("Open Blenderborn now", {0, 0})) {
                if (api.closeMenu) {
                    api.closeMenu();
                }
                openBlenderborn();
            }

            line("All other shortcuts are in Blenderborn: Edit > Preferences > Shortcuts.");
        }

        void replayPage() {
            line(
                "Records what happens while you play, and saves it as a project. File > Replays in Blenderborn lists them."
            );
            api.spacing();
            keys(true);
            api.spacing();
            api.separator();
            api.spacing();
            static bool unsaved = false;
            auto& settings = editor->settings;

            bool moved = false;
            if (api.slider) {
                float minutes = float(settings.replayMinutes), people = float(settings.replayPeople),
                      loud = settings.replayVolume * 100;
                if (api.slider("Longest, in minutes", &minutes, 1, 20, "%.0f", 0)) {
                    settings.replayMinutes = int(std::lround(minutes));
                    moved = true;
                }

                if (api.slider("Most people", &people, 1, 40, "%.0f", 0)) {
                    settings.replayPeople = int(std::lround(people));
                    moved = true;
                }

                if (settings.replaySounds && api.slider("Volume of recorded sounds", &loud, 0, 100, "%.0f%%", 0)) {
                    settings.replayVolume = loud / 100;
                    moved = true;
                }
            }

            if (api.check && api.check("Record sounds and voices", &settings.replaySounds)) {
                moved = true;
            }

            if (moved) {
                unsaved = true;
            } else if (unsaved) {
                unsaved = false;
                editor->saveSettings();
            }
        }

        // While the framework's menu is up the game's own event stream is empty, so the new key arrives here.
        bool onInput(RE::InputEvent* event) {
            const auto keys = editor->gameKeys();
            const auto asking = std::find_if(keys.begin(), keys.end(), [](auto& g) { return g.key->listening(); });
            if (asking == keys.end()) {
                return false;
            }

            // This very press closed the menu, so it belongs to the framework: Esc, or its own open key.
            if (event->AsButtonEvent() && event->AsButtonEvent()->IsDown() && !blocking()) {
                asking->key->cancel();
                return false;
            }

            return input::gameKey(*editor, event, false) != Editor::GameAction::None;
        }
    }   // namespace

    bool blocking() {
        return api.blocking && api.blocking();
    }

    void allowHotkey(bool allowed) {
        if (api.setHotkey) {
            api.setHotkey(allowed);
        }
    }

    void install(Editor& owner, void (*open)()) {
        auto module = REX::W32::GetModuleHandleW(L"SKSEMenuFramework");
        if (!module) {
            SKSE::log::info("SKSE Menu Framework is not installed. The open key can be changed in Preferences."sv);
            return;
        }

        auto get = [&](auto& f, const char* name) {
            f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(REX::W32::GetProcAddress(
                module,
                name
            ));
        };

        get(api.addSectionItem, "AddSectionItem");
        get(api.addInputEvent, "RegisterInpoutEvent");   // spelled this way in the framework
        get(api.blocking, "IsAnyBlockingWindowOpened");
        get(api.closeMenu, "CloseMainMenu");
        get(
            api.setHotkey,
            "SetHotkeyEnabled"
        );

        get(api.text, "igTextUnformatted");
        get(api.button, "igButton");
        get(api.sameLine, "igSameLine");
        get(api.separator, "igSeparator");
        get(api.spacing, "igSpacing");
        get(api.slider, "igSliderFloat");

        get(
            api.check,
            "igCheckbox"
        );

        if (!api.addSectionItem || !api.addInputEvent || !api.blocking || !api.text || !api.button || !api.sameLine
            || !api.separator || !api.spacing) {
            api = {};
            SKSE::log::warn("This version of SKSE Menu Framework is too old. Update it to get Blenderborn's page."sv);
            return;
        }

        editor = &owner;
        openBlenderborn = open;
        api.addInputEvent(onInput);
        api.addSectionItem("Blenderborn/Settings", page);
        api.addSectionItem("Blenderborn/Replays", replayPage);
        editor->keysInFramework = true;
        SKSE::log::info("Added two pages to SKSE Menu Framework."sv);
    }
}   // namespace bb::menu_framework
