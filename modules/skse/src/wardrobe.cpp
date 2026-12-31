#include "wardrobe.h"

namespace bb {
    namespace {
        constexpr std::uint32_t kShield = 1u << (39 - 30);
        bool has(const Wardrobe::Clothes& clothes, RE::TESObjectARMO* armor) {
            return std::find(clothes.begin(), clothes.end(), armor) != clothes.end();
        }

        // What makes one piece different from others of its kind, such as tempering. A tempered or enchanted piece is
        // only taken off when the game is told which one it is.
        RE::ExtraDataList* detailsOf(RE::Actor* actor, RE::TESObjectARMO* armor, bool wornOnly) {
            const auto inventory = actor->GetInventory(
                [armor](RE::TESBoundObject& object) {
                    return &object == armor;
                }
            );

            for (auto& [item, data] : inventory) {
                if (!data.second || !data.second->extraLists) {
                    continue;
                }

                for (auto* details : *data.second->extraLists) {
                    if (details && (!wornOnly || details->HasType<RE::ExtraWorn>())) {
                        return details;
                    }
                }
            }

            return nullptr;
        }

        // The game does this by itself for people who go about their day. Those in a film stand still.
        void showChanges(RE::Actor* actor) {
            if (auto* process = actor->GetActorRuntimeData().currentProcess) {
                process->Set3DUpdateFlag(RE::RESET_3D_FLAGS::kModel);
                process->Update3DModel(actor);
            }
        }
    }   // namespace

    Wardrobe::Clothes Wardrobe::worn(RE::Actor* actor) {
        Clothes clothes;
        for (auto& [item, data] : actor->GetInventory([](RE::TESBoundObject& object) { return object.IsArmor(); })) {
            if (auto* armor =
                    item->As<RE::TESObjectARMO>();
                armor && data.second && data.second->IsWorn() && !(armor->GetSlotMask().underlying() & kShield)) {
                clothes.push_back(armor);
            }
        }

        return clothes;
    }

    void Wardrobe::expand(RE::TESForm* form, Clothes& out) {
        if (out.size() > 40) {
            return;
        }

        if (auto* armor = form->As<RE::TESObjectARMO>()) {
            if (!(armor->GetSlotMask().underlying() & kShield) && !has(out, armor)) {
                out.push_back(armor);
            }
        } else if (auto* outfit = form->As<RE::BGSOutfit>()) {
            for (auto* piece : outfit->outfitItems) {
                if (piece) {
                    expand(piece, out);
                }
            }
        } else if (auto* list = form->As<RE::TESLeveledList>()) {
            // The game draws from these by level and luck. A film wants the same thing every time: all of a list that is
            // meant to be given whole, else its last entry, which is the best.
            const bool whole = (list->llFlags & RE::TESLeveledList::kUseAll) != 0;
            for (std::uint32_t i = 0; i < list->numEntries; ++i) {
                if (auto* entry = list->entries[i].form; entry && (whole || i + 1 == list->numEntries)) {
                    expand(entry, out);
                }
            }
        }
    }

    void Wardrobe::change(Dressed& dressed, const Clothes& wear, bool forced) {
        auto actor = dressed.who.get();
        auto* equip = RE::ActorEquipManager::GetSingleton();
        if (!actor || !equip) {
            return;
        }

        for (auto* armor : worn(actor.get())) {
            if (!has(wear, armor)) {
                equip->UnequipObject(
                    actor.get(),
                    armor,
                    detailsOf(actor.get(), armor, true),
                    1,
                    nullptr,
                    false,
                    true,
                    false,
                    true
                );
            }
        }

        const Clothes still = worn(actor.get());
        for (auto* armor : wear) {
            if (has(still, armor)) {
                continue;
            }

            if (actor->GetInventory([armor](RE::TESBoundObject& object) { return &object == armor; }).empty()) {
                if (!forced) {
                    continue;   // their own, and gone since
                }
                actor->AddObjectToContainer(armor, nullptr, 1, nullptr);
                dressed.lent.push_back(armor);
            }

            RE::ExtraDataList* details = forced ? nullptr : detailsOf(actor.get(), armor, false);
            equip->EquipObject(actor.get(), armor, details, 1, nullptr, false, forced, false, true);
        }

        showChanges(actor.get());
    }

    void Wardrobe::undo(Dressed& dressed) {
        change(dressed, dressed.own, false);
        if (auto actor = dressed.who.get()) {
            for (auto* armor : dressed.lent) {
                actor->RemoveItem(armor, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
            }
        }

        dressed.lent.clear();
    }

    void Wardrobe::dress(const std::string& ref, RE::Actor* person, const Clothes* wear) {
        SKSE::GetTaskInterface()->AddTask(
            [this, ref, who = person->GetHandle(), list = wear ? *wear : Clothes{}, own = !wear, era = era_,
             began = *era_] {
                auto actor = who.get();
                if (*era != began || !actor || !actor->Get3D(false) || actor->IsChild()) {
                    return;
                }

                auto it = all_.find(ref);
                if (it != all_.end() && it->second.who != who) {
                    it = all_.erase(it);
                    it = all_.end();   // somebody else by now, such as a new copy
                }

                if (own) {
                    if (it != all_.end()) {
                        undo(it->second);
                        all_.erase(it);
                    }

                    SKSE::log::info("{} wears their own clothes again.", ref);
                    return;
                }

                if (it == all_.end()) {
                    it = all_.emplace(ref, Dressed{who, worn(actor.get()), {}, {}}).first;
                }

                change(it->second, list, true);
                it->second.now = list;
                it->second.wait = kUntilCheck;
                it->second.tries = 0;

                SKSE::log::info(
                    "{} is dressed in {} pieces, {} of them lent.",
                    ref,
                    list.size(),
                    it->second.lent.size()
                );
            }
        );
    }

    void Wardrobe::watch() {
        for (auto& [ref, dressed] : all_) {
            if (dressed.wait > 0 && --dressed.wait == 0) {
                SKSE::GetTaskInterface()->AddTask(
                    [this, ref, era = era_, began = *era_] {
                        if (auto it = all_.find(ref); *era == began && it != all_.end()) {
                            check(ref, it->second);
                        }
                    }
                );
            }
        }
    }

    void Wardrobe::check(const std::string& ref, Dressed& dressed) {
        auto actor = dressed.who.get();
        auto* equip = RE::ActorEquipManager::GetSingleton();
        if (!actor || !equip) {
            return;
        }

        showChanges(actor.get());
        std::string left;
        for (auto* armor : worn(actor.get())) {
            if (!has(dressed.now, armor)) {
                left += (left.empty() ? "" : ", ") + std::string(armor->GetName());
                // The way the game's own inventory does it.
                equip->UnequipObject(actor.get(), armor, detailsOf(actor.get(), armor, true));
            }
        }

        if (left.empty()) {
            return;
        }

        constexpr int kMostTries = 2;
        if (++dressed.tries <= kMostTries) {
            SKSE::log::info("{} still wears {}. Trying again.", ref, left);
            dressed.wait = kUntilCheck;
            return;
        }

        SKSE::log::warn("{} still wears {}. Another mod may keep it on.", ref, left);
        problem = "This could not be taken off: " + left + ". Another mod may keep it on.";
    }

    void Wardrobe::giveBack(bool forNow) {
        ++*era_;
        later_.clear();
        for (auto& [ref, d] : all_) {
            if (forNow) {
                later_[ref] = {d.who, d.now};
            }
            undo(d);
        }

        all_.clear();
    }

    bool Wardrobe::putBackOn() {
        const auto list = std::exchange(later_, {});
        for (auto& [ref, l] : list) {
            if (auto actor = l.first.get()) {
                dress(ref, actor.get(), &l.second);
            }
        }

        return !list.empty();
    }
}   // namespace bb
