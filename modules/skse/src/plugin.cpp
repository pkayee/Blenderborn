// SKSE entry point. Waits for the game to finish loading, then installs the hooks.
#include "pch.h"

#include "game_host.h"
#include "overlay.h"
#include "replay.h"
#include "target.h"

#ifndef BB_SKYRIM_NAME
    #define BB_SKYRIM_NAME "universal"
#endif

// CommonLib's TESObjectCELL.cpp uses these two without including the header that defines them, and counts on
// another file happening to provide them. With clang none does, so we do.
template RE::BGSKeyword* RE::TESForm::As<RE::BGSKeyword, void>() noexcept;
template RE::Actor* RE::TESForm::As<RE::Actor, void>() noexcept;

SKSEPluginLoad(const SKSE::LoadInterface * loadInterface) {
    SKSE::Init(loadInterface);
    const auto game = REL::Module::get().version();

    if (!bb::kTarget.accepts(game[0], game[1], game[2])) {
        SKSE::log::critical(
            "This Blenderborn.dll was built for Skyrim {}, and this is {}. It stays off.",
            BB_SKYRIM_NAME,
            game.string(".")
        );

        return false;   // before anything in the game is touched
    }

    SKSE::log::info("Skyrim {}, built for {}.", game.string("."), BB_SKYRIM_NAME);
    if (game > SKSE::RUNTIME_SSE_LATEST) {
        SKSE::log::warn("This Skyrim is newer than any this DLL knows. If it misbehaves, look for an update.");
    }

    return SKSE::GetMessagingInterface()->RegisterListener(
        [](SKSE::MessagingInterface::Message* message) {
            switch (message->type) {
                case SKSE::MessagingInterface::kDataLoaded:
                    bb::GameHost::install();
                    bb::overlay::install();
                    break;
                case SKSE::MessagingInterface::kSaveGame:
                    bb::GameHost::get().beforeSave();
                    break;
                case SKSE::MessagingInterface::kPreLoadGame:   // the posed actor is about to be destroyed
                case SKSE::MessagingInterface::kNewGame:
                    bb::Replay::get().stop();
                    bb::overlay::saveIsLoading();
                    bb::GameHost::forgetCopies();
                    break;
                default:
                    break;
            }
        }
    );
}
