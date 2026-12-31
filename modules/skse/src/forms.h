// Names for the game's records that stay the same when the load order changes.
#pragma once
#include "pch.h"

namespace bb {
    // "Plugin.esp|0xFormID", a bare "0xFormID", or an editor ID.
    RE::TESForm* findForm(const std::string& name);
    // Every record of one kind. Not GetFormArray<T>(): that takes the address of each record for the address of a T, and
    // where the record is not the first part of a T, as in a movable static, everything read from it is wrong.
    template <class T, class Action>
    void eachForm(Action action) {
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) {
            return;
        }

        for (RE::TESForm* form : data->GetFormArray(T::FORMTYPE)) {
            if (form && form->GetFormType() == T::FORMTYPE) {
                action(static_cast<T*>(form));
            }
        }
    }

    std::string formName(RE::TESForm* form);
    std::string personName(RE::Actor* actor);   // the same for someone in the world, also safe across saves
}   // namespace bb
