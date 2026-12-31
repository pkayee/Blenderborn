// Everything of one kind in a load order, such as every model: small enough to keep a hundred thousand, and quick to
// search while somebody types.
#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "blenderborn/core/math.h"

namespace bb {
    struct GameAsset {
        std::string label, id, plugin;   // id goes into VfxEvent::source, Shape::model or copyRef
        Vec3 low{}, high{};   // models: the box around it. Equal when the game does not know
    };

    // Skyrim itself, its expansions and the Creation Club.
    bool isFromTheGame(const std::string& plugin);

    class AssetIndex {
    public:
        struct Plugin {
            std::string name;
            size_t count = 0;
        };
        void add(const GameAsset& asset);
        void sort();   // mods first, each in the order it was added. Call once, after adding

        size_t size() const {
            return entries_.size();
        }

        GameAsset at(size_t i) const;
        // The ones with this text in their name, plugin or file. `plugin`: a place in plugins(), or -1 for all.
        std::vector<uint32_t> find(const std::string& text, int plugin = -1) const;
        const std::vector<Plugin>& plugins() const {   // in the same order
            return plugins_;
        }

    private:
        struct Entry {
            std::string label, id;
            uint32_t plugin = 0;
            Vec3 low{}, high{};
        };
        std::vector<Entry> entries_;
        std::vector<Plugin> plugins_;
        std::unordered_map<std::string, uint32_t> places_;   // of plugins, while adding
    };
}   // namespace bb
