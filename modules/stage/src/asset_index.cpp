#include "blenderborn/stage/asset_index.h"

#include "blenderborn/core/text.h"

#include <algorithm>
#include <cctype>
#include <string_view>

namespace bb {
    static bool holds(std::string_view text, std::string_view loweredPart) {
        const auto found = std::search(
            text.begin(),
            text.end(),
            loweredPart.begin(),
            loweredPart.end(),
            [](char c, char wanted) {
                return lowered(c) == wanted;
            }
        );

        return found != text.end() || loweredPart.empty();
    }

    bool isFromTheGame(const std::string& plugin) {
        const std::string name = lowered(plugin);
        for (const char* own : {"skyrim.esm", "update.esm", "dawnguard.esm", "hearthfires.esm", "dragonborn.esm",
                                "_resourcepack.esl"}) {
            if (name == own) {
                return true;
            }
        }

        // Creation Club: "ccbgssse001-fish.esm", and nothing else has that form.
        const size_t dash = name.find('-');
        return name.starts_with("cc") && dash != name.npos && dash > 8
               && name.substr(dash - 6, 3) == "sse" && std::isdigit((unsigned char)name[dash - 1]);
    }

    void AssetIndex::add(const GameAsset& asset) {
        const auto [place, isNew] = places_.try_emplace(asset.plugin, uint32_t(plugins_.size()));
        if (isNew) {
            plugins_.push_back({asset.plugin, 0});
        }

        ++plugins_[place->second].count;
        entries_.push_back({asset.label, asset.id, place->second, asset.low, asset.high});
    }

    void AssetIndex::sort() {
        std::vector<uint32_t> order(plugins_.size());
        for (uint32_t i = 0; i < order.size(); ++i) {
            order[i] = i;
        }

        std::stable_partition(
            order.begin(),
            order.end(),
            [this](uint32_t i) {
                return !isFromTheGame(plugins_[i].name);
            }
        );

        std::vector<uint32_t> now(order.size());
        std::vector<Plugin> plugins(order.size());
        for (uint32_t i = 0; i < order.size(); ++i) {
            now[order[i]] = i;
            plugins[i] = std::move(plugins_[order[i]]);
        }

        plugins_ = std::move(plugins);
        for (auto& entry : entries_) {
            entry.plugin = now[entry.plugin];
        }

        std::stable_sort(
            entries_.begin(),
            entries_.end(),
            [](const Entry& a, const Entry& b) {
                return a.plugin < b.plugin;
            }
        );

        entries_.shrink_to_fit();
        places_.clear();
    }

    GameAsset AssetIndex::at(size_t i) const {
        const Entry& entry = entries_[i];
        return {entry.label, entry.id, plugins_[entry.plugin].name, entry.low, entry.high};
    }

    std::vector<uint32_t> AssetIndex::find(const std::string& text, int plugin) const {
        const std::string wanted = lowered(text);
        std::vector<char> named(plugins_.size());
        for (size_t i = 0; i < plugins_.size(); ++i) {
            named[i] = holds(plugins_[i].name, wanted);
        }

        std::vector<uint32_t> found;
        for (size_t i = 0; i < entries_.size(); ++i) {
            const Entry& entry = entries_[i];
            if ((plugin < 0 || entry.plugin == uint32_t(plugin))
                && (named[entry.plugin] || holds(entry.label, wanted) || holds(entry.id, wanted))) {
                found.push_back(uint32_t(i));
            }
        }

        return found;
    }
}   // namespace bb
