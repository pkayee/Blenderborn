// The part of Modex's interface for other mods that this add-on uses, written after include/ModexAPI.h of
// https://github.com/patchulidev/ModExplorerMenu, Copyright (c) 2026 Patchuli, used under the MIT license, which is
// in THIRD_PARTY.md. The functions have to stay complete and in this order up to the last one used, with the same
// names where names repeat: compilers sort functions that share a name next to each other.
#pragma once
#include <cstdint>

namespace modex {
    constexpr const char* kPlugin = "Modex";
    constexpr uint32_t kAsk = 0x4D4F4458;   // 'MODX'
    struct Message {
        void* (*get)(unsigned int revision) = nullptr;
    };

    enum class Cache : uint32_t { Item,
                                  Npc,
                                  Object,
                                  Cell,
                                  Outfit,
                                  Kit,
                                  Spell };
    constexpr uint32_t kArmor = 26;   // the game's number for this kind of form
    struct Form {
        uint32_t id, ref, type;
        const char* name, * editorId, * plugin;   // these last until the game closes
    };
    struct Options;
    using Chosen = void (*)(const uint32_t* ids, uint32_t count);

    struct Interface {
        virtual bool IsDataReady() = 0;
        virtual void UpdateSettings() = 0;
        virtual void AddItemToPlayer(uint32_t, uint32_t) = 0;
        virtual void AddItemToInventory(uint32_t, uint32_t, uint32_t) = 0;
        virtual void AddLeveledListToInventory(uint32_t, uint32_t, uint16_t) = 0;
        virtual void RemoveAllItems(uint32_t) = 0;
        virtual void OpenModexContainer() = 0;
        virtual void OpenInventory(uint32_t) = 0;
        virtual unsigned int GetCachedFormCount(Cache) = 0;
        virtual bool IsFormCached(uint32_t, Cache) = 0;
        virtual void RemoveItem(uint32_t, uint32_t, uint32_t) = 0;
        virtual void PlaceAtMe(uint32_t, uint32_t, bool, bool) = 0;
        virtual void TeleportPlayerToNPC(uint32_t) = 0;
        virtual void TeleportNPCToPlayer(uint32_t) = 0;
        virtual void CenterOnCell(const char*) = 0;
        virtual void KillActor(uint32_t) = 0;
        virtual void ResurrectActor(uint32_t) = 0;
        virtual void DisableReference(uint32_t) = 0;
        virtual void EnableReference(uint32_t, bool) = 0;
        virtual void OpenMenu() = 0;
        virtual void CloseMenu() = 0;
        virtual bool IsMenuOpen() = 0;
        virtual void OpenFormSelector(Cache, Chosen) = 0;
        virtual uint32_t GetCachedForms(Cache, Form* out, uint32_t max) = 0;   // returns how many there are
        virtual bool GetFormProperty(uint32_t, Cache, uint32_t property, char*, uint32_t) = 0;
        virtual void OpenFormSelector(Cache, const Options&, Chosen) = 0;
    };
}   // namespace modex
