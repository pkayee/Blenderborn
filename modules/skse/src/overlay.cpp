#include "overlay.h"

#include "game_host.h"

#include <imgui.h>
#include <imgui_impl_dx11.h>

#include <chrono>
#include <filesystem>
#include <memory>

#include "blenderborn/editor/editor.h"
#include "blenderborn/editor/font.h"
#include "engine.h"
#include "input.h"
#include "input_gate.h"
#include "input_sync.h"
#include "menu_framework.h"
#include "replay.h"

namespace bb::overlay {
    namespace {
        // Never destroyed, and neither is GameHost. When the game exits, Windows ends every thread first and cleans up
        // afterwards, so closing the sound device there would wait forever for its thread. The game would stay behind
        // unseen, still holding the mouse. Windows takes everything back by itself.
        Editor* editor = nullptr;
        bool open = false, ready = false, openSoon = false, showReplay = false;
        ImVec2 cursor;

        ImVec2 screenSize() {
            auto screenSize = RE::BSGraphics::Renderer::GetScreenSize();
            return {float(screenSize.width), float(screenSize.height)};
        }

        // See input_sync.h. Also starts clean whenever the player switches to another window.
        void syncInput() {
            static bool inFront = true;
            const bool front = input::windowInFront(engine::renderer()->renderWindows[0].hWnd);
            if (inFront && !front) {
                ImGui::GetIO().ClearInputKeys();
                ImGui::GetIO().ClearInputMouse();
                editor->saveSettings();
            }

            inFront = front;
            input::releaseStuck(ImGui::GetIO(), input::physicallyDown);
        }

        void startReplay() {
            const auto& settings = editor->settings;
            Replay::get().start(
                {float(settings.replayMinutes) * 60, settings.replayPeople, settings.replaySounds,
                 settings.replayVolume}
            );
        }

        void replays() {
            if (!ready) {
                return;
            }

            if (editor->wantsReplay) {
                editor->wantsReplay = false;
                if (open) {
                    setOpen(false);
                }
                startReplay();
            }

            if (open && Replay::get().recording()) {
                Replay::get().stop();   // from another mod's menu
            }

            const std::string file = Replay::get().tick(editor->replayFolder());
            if (file.empty()) {
                return;
            }
            if (open) {
                return editor->notify("The replay is saved. You find it in File > Replays.");
            }

            editor->replaySaved(file);
            if (std::exchange(showReplay, false)) {
                setOpen(true);
            } else {
                RE::SendHUDMessage::ShowHUDMessage(
                    ("Replay saved. Press " + editor->openKey.name()
                     + " to watch it.").c_str(),
                    nullptr,
                    false
                );
            }
        }

        // Going to where a film was made needs the interface out of the way. It comes back by itself.
        void continueTrip() {
            if (!ready || open) {
                return;
            }

            using Clock = std::chrono::steady_clock;
            static Clock::time_point last = Clock::now();
            const Clock::time_point now = Clock::now();
            const float seconds = std::chrono::duration<float>(now - last).count();
            last = now;

            const GameHost::Trip trip = GameHost::get().continueTrip(std::min(seconds, 1.f));
            if (trip == GameHost::Trip::Arrived || trip == GameHost::Trip::Failed) {
                setOpen(true);
                if (open) {
                    editor->arrived(trip == GameHost::Trip::Arrived);
                }
            }
        }

        // The heart of the mod. When the game presents a frame it is finished: ENB, shaders and all. Keep it,
        // let the user work, tell the game what to draw next, and only then paint the interface on top.
        void draw() {
            GameHost::tick();

            // Asked for from SKSE Menu Framework: wait until its menu has closed and given the keyboard back.
            if (openSoon && !menu_framework::blocking()) {
                openSoon = false;
                setOpen(true);
            }

            replays();
            continueTrip();
            if (!open || !ready) {
                return;
            }

            ImGuiIO& io = ImGui::GetIO();
            static auto last = std::chrono::steady_clock::now();
            auto now = std::chrono::steady_clock::now();
            io.DeltaTime = std::clamp(std::chrono::duration<float>(now - last).count(), 1e-4f, .25f);
            last = now;
            io.DisplaySize = screenSize();
            io.MouseDrawCursor = true;
            syncInput();
            editor->gameFrameFinished();
            ImGui_ImplDX11_NewFrame();
            ImGui::NewFrame();
            editor->frame(io.DeltaTime);
            ImGui::Render();
            auto* data = engine::renderer();
            auto* target = data->renderWindows[0].renderView;

            data->context->OMSetRenderTargets(
                1,
                reinterpret_cast<REX::W32::ID3D11RenderTargetView**>(&target),
                nullptr
            );

            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
            if (editor->wantsQuit) {
                editor->wantsQuit = false;
                setOpen(false);
            }
        }

        // Replacing the swap chain's own Present entry needs no game addresses, so it survives game updates.
        struct PresentHook {
            static REX::W32::HRESULT thunk(REX::W32::IDXGISwapChain* self, std::uint32_t sync, std::uint32_t flags) {
                draw();
                return original(self, sync, flags);
            }

            static inline decltype(&thunk) original = nullptr;
        };

        InputGate gate;

        // Feeds an event to the editor.
        void toEditor(RE::InputEvent* event) {
            ImGuiIO& io = ImGui::GetIO();
            if (event->GetEventType() == RE::INPUT_EVENT_TYPE::kMouseMove) {
                auto* mouseMoveEvent = static_cast<RE::MouseMoveEvent*>(event);
                if (editor->isFlying()) {
                    return editor->look(float(mouseMoveEvent->mouseInputX), float(mouseMoveEvent->mouseInputY));
                }

                ImVec2 z = screenSize();
                cursor = {std::clamp(cursor.x + float(mouseMoveEvent->mouseInputX), 0.f, z.x - 1),
                          std::clamp(cursor.y + float(mouseMoveEvent->mouseInputY), 0.f, z.y - 1)};

                io.AddMousePosEvent(cursor.x, cursor.y);
            } else if (auto* button = event->AsButtonEvent()) {
                bool down = button->IsPressed();
                std::uint32_t id = button->GetIDCode();

                if (button->GetDevice() == RE::INPUT_DEVICE::kMouse) {
                    if (id == 8 && down) {
                        io.AddMouseWheelEvent(0, 1);
                    } else if (id == 9 && down) {
                        io.AddMouseWheelEvent(0, -1);
                    } else if (id < 5) {
                        io.AddMouseButtonEvent(int(id), down);
                    }
                } else if (button->GetDevice() == RE::INPUT_DEVICE::kKeyboard) {
                    if (int mod = modifierFor(id)) {
                        io.AddKeyEvent(ImGuiKey(mod), down);
                    }
                    if (ImGuiKey key = keyFor(id); key != ImGuiKey_None) {
                        io.AddKeyEvent(key, down);
                    }

                    if (button->IsDown() && !io.KeyCtrl && !io.KeyAlt) {
                        if (char c = charFor(id, io.KeyShift)) {
                            io.AddInputCharacter(unsigned(c));
                        }
                    }
                }
            }
        }

        // Handles one event. True if nobody else should see it.
        bool consume(RE::InputEvent* event) {
            // Another mod's menu is up: its keys are not ours, unless it is our settings page that is asking.
            if (!open && menu_framework::blocking()) {
                return false;
            }

            using Action = Editor::GameAction;
            const auto gameAction = input::gameKey(*editor, event, open, open && ImGui::GetIO().WantTextInput);
            const bool wanted = open || gameAction != Action::None;

            auto& replay = Replay::get();
            if (gameAction == Action::Toggle) {
                // While recording, the key that opens Blenderborn ends it and shows it, as soon as it is written.
                if (open || !replay.busy()) {
                    setOpen(!open);
                } else if (showReplay = true; replay.recording()) {
                    replay.stop();
                }
            } else if (gameAction == Action::Replay) {
                if (replay.recording()) {
                    replay.stop();
                } else {
                    startReplay();
                }
            } else if (gameAction == Action::Mark) {
                replay.mark();
            } else if (gameAction == Action::None && open) {
                toEditor(event);
            }

            auto* button = event->AsButtonEvent();
            if (!button) {
                return wanted;
            }

            return gate.take(
                std::uint32_t(button->GetDevice()) << 16 | button->GetIDCode(),
                    button->IsDown() ? InputGate::Pressed : button->IsUp() ? InputGate::Released
                    : InputGate::Held,
                    wanted
            );
        }

        // Right after a device has been read, its events wait in a queue. The game and every mod get them from there
        // later in the frame, whichever way they listen, so what is taken out here reaches nobody else.
        template <class Device>
        struct PollHook {
            static void thunk(Device* self, float delta) {
                auto* inputEventQueue = RE::BSInputEventQueue::GetSingleton();
                RE::InputEvent* kept = inputEventQueue ? inputEventQueue->GetQueueTail() : nullptr;   // from devices read earlier, already looked at
                original(self, delta);

                if (!inputEventQueue || !ready) {
                    return;
                }

                for (auto* event = kept ? kept->next : inputEventQueue->GetQueueHead(); event;) {
                    auto* next = event->next;
                    if (consume(event)) {
                        (kept ? kept->next : inputEventQueue->GetQueueHead()) = next;
                    } else {
                        kept = event;
                    }

                    event = next;
                }

                inputEventQueue->GetQueueTail() = kept;
            }

            static inline REL::Relocation<decltype(thunk)> original;
            static void install(REL::VariantID variantID) {
                REL::Relocation<std::uintptr_t> v{variantID};
                original = v.write_vfunc(0x02, thunk);   // BSIInputDevice::Poll
            }
        };
    }   // namespace

    bool isOpen() {
        return open;
    }

    void setOpen(bool on) {
        if (!ready || on == open) {
            return;
        }

        auto* player = RE::PlayerCharacter::GetSingleton();
        if (on && (!player || !player->Get3D(false))) {
            return;   // main menu or loading screen
        }

        ImGui::GetIO().ClearInputKeys();
        ImGui::GetIO().ClearInputMouse();
        open = on;
        menu_framework::allowHotkey(!on);

        if (on) {
            GameHost::get().setOpen(true);
            editor->openStage();
        } else {
            editor->closeStage();
            GameHost::get().setOpen(false);
            editor->saveSettings();
        }
    }

    void saveIsLoading() {
        setOpen(false);
        GameHost::get().cancelTrip();
        if (editor) {
            editor->forgetTheWayBack();
        }
    }

    void install() {
        auto* data = engine::renderer();
        if (!data || !data->renderWindows[0].swapChain) {
            SKSE::log::error("No swap chain. Blenderborn cannot run."sv);
            return;
        }

        ImGui::CreateContext();
        ImGui::GetIO().IniFilename = nullptr;
        loadFont();
        editor = new Editor(GameHost::get(), "Data/SKSE/Plugins/Blenderborn");
        applyTheme(editor->settings.uiScale);
        ImGui_ImplDX11_Init(
            reinterpret_cast<ID3D11Device*>(data->forwarder),
            reinterpret_cast<ID3D11DeviceContext*>(data->context)
        );

        ImVec2 z = screenSize();
        cursor = {z.x / 2, z.y / 2};

        auto* table = *reinterpret_cast<std::uintptr_t**>(data->renderWindows[0].swapChain);   // the COM object's vtable
        constexpr size_t kPresent = 8;   // IDXGISwapChain::Present, fixed by COM
        PresentHook::original = reinterpret_cast<decltype(PresentHook::original)>(table[kPresent]);
        REL::safe_write(
            reinterpret_cast<std::uintptr_t>(&table[kPresent]),
            reinterpret_cast<std::uintptr_t>(&PresentHook::thunk)
        );

        PollHook<RE::BSWin32KeyboardDevice>::install(RE::VTABLE_BSWin32KeyboardDevice[0]);
        PollHook<RE::BSWin32MouseDevice>::install(RE::VTABLE_BSWin32MouseDevice[0]);
        PollHook<RE::BSPCGamepadDeviceHandler>::install(RE::VTABLE_BSPCGamepadDeviceHandler[0]);
        ready = true;
        Replay::install();
        menu_framework::install(*editor, [] { openSoon = true; });
        SKSE::log::info("Blenderborn is ready. Press {} in game.", editor->openKey.name());
    }
}   // namespace bb::overlay
