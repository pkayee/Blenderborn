// Props and lights. They hang directly in the loaded cell's scene graph, so the game lights, shadows and shades
// them like anything else, also while time stands still. No reference is ever created, so none can end up in a
// save.
#pragma once
#include "pch.h"

#include <map>

#include "blenderborn/stage/host.h"

namespace bb {
    class Set {
    public:
        void show(const std::vector<StageState::Prop>& props, const Transform& stage, float seconds);
        void beforeDraw();   // on every frame
        void clear();
        std::string problem;   // the last thing that went wrong, for the user

    private:
        struct Item {
            std::string made;   // what it was built from, to notice changes
            RE::NiPointer<RE::NiAVObject> node;   // a model, or a NiPointLight
            RE::NiPointer<RE::BSLight> light;   // the renderer's side of a light
            bool wanted = false, fresh = false;
        };
        void build(Item& item, const Shape& shape);
        void remove(Item& item);
        std::map<std::string, Item> items_;
    };
}   // namespace bb
