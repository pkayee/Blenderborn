// Outliner, Properties and Animation Library.
#include <map>
#include <utility>

#include "blenderborn/stage/face.h"
#include "blenderborn/core/text.h"
#include "each_key.h"
#include "ui.h"

namespace bb {
    using namespace ui;

    void Editor::drawOutliner() {
        static std::string filter;
        ImGui::SetNextItemWidth(-1);
        inputText("##f", filter, "Filter");

        ImGui::BeginChild("tree");
        std::vector<std::vector<int>> kids(document.skeleton.bones.size());

        std::vector<int> roots;
        for (size_t i = 0; i < kids.size(); ++i) {
            int p = document.skeleton.bones[i].parent;
            (p < 0 ? roots : kids[size_t(p)]).push_back(int(i));
        }

        std::set<std::string> keyed;
        for (auto& track : document.tracks) {
            keyed.insert(
                (track.isShape ? "s:" : "b:")
                + (track.target.starts_with("look:") ? track.target.substr(5) : track.target)
            );
        }

        auto row = [&](const std::string& id, const std::string& label, const std::string& full, bool leaf, bool open,
                       bool selection, Icon symbol) {
            ImGuiTreeNodeFlags guiTreeNodeFlags = ImGuiTreeNodeFlags_SpanAvailWidth
                | ImGuiTreeNodeFlags_OpenOnArrow
                | (selection ? int(ImGuiTreeNodeFlags_Selected) : 0)
                | (leaf ? int(ImGuiTreeNodeFlags_Leaf) : 0)
                | (open ? int(ImGuiTreeNodeFlags_DefaultOpen) : 0);

            ImGui::PushStyleColor(ImGuiCol_Header, alpha(kBlue, .75f));
            bool isOpen = ImGui::TreeNodeEx(id.c_str(), guiTreeNodeFlags, "      %s", label.c_str());
            ImGui::PopStyleColor();
            ImVec2 low = ImGui::GetItemRectMin(), high = ImGui::GetItemRectMax();

            icon(
                ImGui::GetWindowDrawList(),
                symbol,
                {low.x + ImGui::GetTreeNodeToLabelSpacing() + scaled(8), (low.y + high.y) / 2},
                scaled(5),
                selection ? IM_COL32_WHITE : kDim
            );

            if (keyed.count(id)) {
                diamond(
                    ImGui::GetWindowDrawList(),
                    {high.x - scaled(9), (low.y + high.y) / 2},
                    scaled(3.5f),
                    kGold,
                    0
                );
            }

            if (full != label) {
                tip(full.c_str());
            }

            return isOpen;
        };

        auto boneMenu = [&](const std::string& n) {
            if (ImGui::IsItemClicked(1) && !selected.count(n)) {
                selectBone(n, false);
            }

            if (ImGui::BeginPopupContextItem(("ctx" + n).c_str())) {
                poseMenu(nullptr);
                ImGui::Separator();
                menuItem("frame_selected");
                ImGui::EndPopup();
            }
        };

        std::function<void(int)> bone = [&](int i) {
            const std::string& name = document.skeleton.bones[size_t(i)].name;
            if (!filter.empty()) {
                if (lowered(name + friendlyBone(name)).find(lowered(filter)) !=
                    std::string::npos) {
                    bool isOpen = row(
                        "b:" + name,
                        friendlyBone(name)
                        + (document.skeleton.bones[size_t(i)].extra ? "  (extra)" : ""),
                        name,
                        true,
                        false,
                        selected.count(name) > 0,
                        Icon::Bone
                    );

                    if (ImGui::IsItemClicked()) {
                        selectBone(name, ImGui::GetIO().KeyShift);
                    }

                    boneMenu(name);
                    if (isOpen) {
                        ImGui::TreePop();
                    }
                }

                for (int k : kids[size_t(i)]) {
                    bone(k);
                }

                return;
            }

            bool open = row(
                "b:" + name,
                friendlyBone(name)
                + (document.skeleton.bones[size_t(i)].extra ? "  (extra)" : ""),
                name,
                kids[size_t(i)].empty(),
                name.find("Hand") == name.npos,
                selected.count(name) > 0,
                Icon::Bone
            );

            if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
                selectBone(name, ImGui::GetIO().KeyShift);
            }

            boneMenu(name);
            if (open) {
                for (int k : kids[size_t(i)]) {
                    bone(k);
                }
                ImGui::TreePop();
            }
        };

        // Everyone in the film. Clicking a name makes that actor the one you pose.
        for (size_t i = 0; i < document.cast.size(); ++i) {
            bool on = int(i) == document.activeCast;
            ImGui::PushID(int(i) + 9000);

            if (ImGui::Selectable(
                (document.cast[i].name
                 + (document.cast[i].ref.empty() ? "  (nobody yet)" : document.cast[i].person.empty() ? ""
                    : "  (" + document.cast[i].person + ")")
                 + "##cast")
                .c_str(),
                on
                )) {
                deferred.push_back([this, i] { activateActor(int(i)); });
            }

            if (ImGui::BeginPopupContextItem()) {
                if (ImGui::BeginMenu("Give this role to")) {
                    if (ImGui::IsWindowAppearing()) {
                        nearby = host.nearbyActors();
                    }

                    for (auto& person : nearby) {
                        const bool in = std::any_of(
                            document.cast.begin(),
                            document.cast.end(),
                            [&](auto& c) {
                                return c.ref == person.ref;
                            }
                        );

                        if (ImGui::MenuItem(
                            (person.name + "##" + person.ref).c_str(),
                            in ? "in the film" : nullptr,
                            false,
                            !in
                            )) {
                            deferred.push_back([this, i, person] { changeRole(i, person); });
                        }
                    }

                    personPicker(document.cast[i].name);
                    ImGui::EndMenu();
                }

                if (ImGui::MenuItem("Rename")) {
                    renameMarker = renameSound = -1;
                    renameCast = int(i);
                    renameText = document.cast[i].name;

                    openRename = true;
                }

                if (ImGui::MenuItem("Bring into view", Keymap::name(keymap.find("bring_here")->key).c_str())) {
                    deferred.push_back([this, i] { activateActor(int(i)); bringIntoView(); });
                }

                if (ImGui::MenuItem("Remove from the film")) {
                    deferred.push_back(
                        [this, i] {
                            edit("Remove actor");
                            document.activate(-1);
                            document.cast.erase(document.cast.begin() + long(i));

                            document.activate(document.cast.empty() ? -1 : 0);
                            selected.clear();
                            active.clear();
                            host.releaseStage();
                            scheduler.reset();
                        }
                    );
                }

                ImGui::EndPopup();
            }

            ImGui::PopID();
        }

        if (document.cast.empty()) {
            ImGui::TextDisabled("No actors yet: Add > Actor.");
        }

        if (ImGui::TreeNodeEx("Props and lights", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth)) {
            for (auto& shape : document.shapes) {
                bool isOpen = row(
                    "s:" + shape.name,
                    shape.name + (document.evaluateLook(
                        size_t(document.shapeIndex(shape.name)),
                        current
                    ).shown > .5f ? "" : "  (hidden)"),
                    shape.name,
                    true,
                    false,
                    activeShape == shape.name,
                    shape.kind == ShapeKind::Light ? Icon::Sun : Icon::Shape
                );

                if (ImGui::IsItemClicked()) {
                    selected.clear();
                    active.clear();
                    activeShape = shape.name;
                    ++revision;
                }

                if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
                    renameMarker = renameSound = renameCast = -1;
                    renameText = shape.name;
                    openRename = true;
                }

                if (ImGui::BeginPopupContextItem(("ctx" + shape.name).c_str())) {
                    shapeMenu(shape.name);
                    ImGui::EndPopup();
                }

                if (isOpen) {
                    ImGui::TreePop();
                }
            }

            if (document.shapes.empty()) {
                ImGui::TextDisabled("Add one from the Add menu.");
            }

            ImGui::TreePop();
        }

        if (document.activeCast >= 0 && ImGui::TreeNodeEx(
            (document.activeName() + "'s bones").c_str(),
            ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth
            )) {
            for (int r : roots) {
                bone(r);
            }
            ImGui::TreePop();
        }

        addons->panels(BB_SPACE_OUTLINER);

        // Anywhere else: add something.
        if (ImGui::BeginPopupContextWindow(
            "addhere",
            ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems
            )) {
            ImGui::TextDisabled("Add");
            ImGui::Separator();
            addMenu();
            ImGui::EndPopup();
        }

        ImGui::EndChild();
    }

    // Mods first, because nobody looks for theirs among everything that came with the game.
    void Editor::assetPluginPicker() {
        const auto& plugins = assets->plugins();
        const std::string now =
            assetPlugin < 0 ? "All " + std::to_string(plugins.size()) + " plugins" : plugins[size_t(assetPlugin)].name;
        ImGui::SetNextItemWidth(-1);

        if (!ImGui::BeginCombo("##plugin", now.c_str(), ImGuiComboFlags_HeightLarge)) {
            return;
        }

        if (ImGui::IsWindowAppearing()) {
            assetPluginFilter.clear();
            ImGui::SetKeyboardFocusHere();
        }

        ImGui::SetNextItemWidth(-1);
        inputText("##name", assetPluginFilter, "Name of a plugin");

        const std::string wanted = lowered(assetPluginFilter);
        for (int i = -1; i < int(plugins.size()); ++i) {
            if (i < 0 ? !wanted.empty() : lowered(plugins[size_t(i)].name).find(wanted) == std::string::npos) {
                continue;
            }

            const std::string label =
                i < 0 ? "All plugins" : plugins[size_t(i)].name + "  " + std::to_string(plugins[size_t(i)].count);
            ImGui::PushID(i);
            if (ImGui::Selectable(label.c_str(), i == assetPlugin)) {
                assetPlugin = i;
                assetsStale = true;
            }

            ImGui::PopID();
        }

        ImGui::EndCombo();
    }

    static ImU32 frameworkColor(const std::string& framework) {
        static const std::map<std::string, ImU32> kColors = {
            {"OAR", IM_COL32(0x6f, 0xb8, 0xe8, 255)}, {"DAR", IM_COL32(0x86, 0x9c, 0xc8, 255)},
            {"MCO", IM_COL32(0xe8, 0x8c, 0x5c, 255)}, {"FNIS", IM_COL32(0x9c, 0xc8, 0x6c, 255)},
            {"Nemesis", IM_COL32(0xc0, 0x9c, 0xe4, 255)}};

        const auto found = kColors.find(framework);
        return found == kColors.end() ? kDim : found->second;
    }

    void Editor::drawLibrary() {
        static const char* tabs[] = {"Animations", "Effects", "Props", "Sounds"};
        for (int i = 0; i < 4; ++i) {
            if (i) {
                ImGui::SameLine();
            }

            ImGui::PushStyleColor(ImGuiCol_Button, libraryTab == i ? kBlue : kField);
            if (ImGui::Button(
                tabs[i],
                {(ImGui::GetContentRegionAvail().x - scaled(6) * float(3 - i)) / float(4 - i), 0}
                )) {
                libraryTab = i;
            }

            ImGui::PopStyleColor();
        }

        if (libraryTab == 3) {
            return drawSoundLibrary();
        }

        if (libraryTab) {
            // Straight from the running game, so every plugin you have enabled is here.
            if (!assets || assetsTab != libraryTab) {
                assets = host.assetIndex(libraryTab == 1 ? AssetKind::Effect : AssetKind::Model);
                assetsTab = libraryTab;
                assetPlugin = -1;
                assetsStale = true;
            }

            ImGui::SetNextItemWidth(-1);
            assetsStale |= inputText(
                "##assets",
                assetFilter,
                libraryTab == 1 ? "Search spells and effects in your load order" : "Search models in your load order"
            );

            assetPluginPicker();
            if (std::exchange(assetsStale, false)) {
                assetsFound = assets->find(assetFilter, assetPlugin);
            }

            ImGui::TextDisabled("%d of %d. Double-click to add.", int(assetsFound.size()), int(assets->size()));
            ImGui::BeginChild("assets");

            // Only the lines in sight are made: there can be a hundred thousand.
            ImGuiListClipper clipper;
            clipper.Begin(int(assetsFound.size()));

            while (clipper.Step()) {
                for (int line = clipper.DisplayStart; line < clipper.DisplayEnd; ++line) {
                    const GameAsset asset = assets->at(assetsFound[size_t(line)]);
                    ImGui::PushID(int(assetsFound[size_t(line)]));

                    if (ImGui::Selectable(
                        asset.label.c_str(),
                        false,
                        ImGuiSelectableFlags_AllowDoubleClick
                        ) && ImGui::IsMouseDoubleClicked(0)) {
                        if (libraryTab == 1) {
                            edit("Add effect");
                            deselectKeys();
                            VfxEvent effect;
                            effect.frame = std::round(current);
                            effect.duration = document.fps;
                            effect.source = asset.id;
                            effect.name = asset.label;

                            effect.actor = document.activeName();
                            effect.selected = true;
                            if (document.skeleton.find(active) > 0) {
                                effect.bone = active;
                            }

                            document.vfx.push_back(effect);
                            notify(asset.label + " plays at frame " + std::to_string(int(effect.frame)));
                        } else {
                            edit("Add prop");
                            Shape shape;
                            shape.kind = ShapeKind::Model;
                            shape.name = asset.label;
                            shape.model = asset.id;
                            shape.low = asset.low;

                            shape.high = asset.high;

                            // Beside the active actor, clear of them, and standing on the ground whatever its own middle is.
                            const Vec3 by = document.activeCast >= 0 ? currentPose()[0].translation : Vec3{},
                                       middle = (asset.low + asset.high) * .5f,
                                       size = asset.high - asset.low;
                            const float away = 60 + std::hypot(size.x, size.y) / 2;
                            shape.base.translation = by + Vec3{away* .78f - middle.x, away* .62f - middle.y,
                                                               1 - asset.low.z};
                            for (int n = 2; document.shapeIndex(shape.name) >= 0; ++n) {
                                shape.name = asset.label + " " + std::to_string(n);
                            }

                            document.shapes.push_back(shape);
                            activeShape = shape.name;
                            selected.clear();
                            active.clear();

                            const bool hasActor = document.activeCast >= 0;
                            const std::string beside = hasActor ? document.activeName() : "the middle of the stage";
                            const std::string key = Keymap::name(keymap.find("frame_selected")->key);
                            notify(shape.name + " is beside " + beside + ". " + key + " over a 3D view shows it");
                        }
                    }

                    auto chosen = libraryTab == 1 ? std::find_if(
                        document.vfx.begin(),
                        document.vfx.end(),
                        [](auto& v) {
                            return v.selected;
                        }
                        ) : document.vfx.end();

                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
                        ImGui::SetTooltip(
                            "%s\nDouble-click to add it at frame %d%s",
                            asset.id.c_str(),
                            int(current),
                            chosen == document.vfx.end() ? "" : "\nRight-click to use it for the selected effect"
                        );
                    }

                    if (chosen != document.vfx.end() && ImGui::BeginPopupContextItem("effect")) {
                        const auto n = size_t(chosen - document.vfx.begin());
                        if (ImGui::MenuItem(("Use instead of " + chosen->label()).c_str())) {
                            edit("Change effect");
                            document.vfx[n].source = asset.id;
                            document.vfx[n].name = asset.label;
                        }

                        ImGui::EndPopup();
                    }

                    ImGui::SameLine(ImGui::GetContentRegionAvail().x * .62f);
                    ImGui::TextDisabled("%s", asset.plugin.c_str());
                    ImGui::PopID();
                }
            }

            if (assetsFound.empty()) {
                ImGui::TextDisabled("Nothing in your load order matches.");
            }

            ImGui::EndChild();
            return;
        }

        float w = ImGui::GetContentRegionAvail().x;
        ImGui::SetNextItemWidth(w - scaled(150));
        inputText("##filter", libraryFilter, "Search animations, mods or OAR / MCO / FNIS");
        ImGui::SameLine();

        if (scanner.joinable()) {
            if (ImGui::Button("Stop", {scaled(142), 0})) {
                stopScan();
            }
        } else {
            if (ImGui::Button("Rescan", {scaled(66), 0}) && !settings.libraryRoot.empty()) {
                startScan(settings.libraryRoot);
            }

            ImGui::SameLine();
            if (ImGui::Button("Folder...", {scaled(70), 0})) {
                fileMode = FileMode::LibraryRoot;
            }
        }

        // The folder from last time. Not while its path is still being typed in Preferences.
        if (library.empty() && !scanner.joinable() && !settings.libraryRoot.empty()
            && libraryTried != settings.libraryRoot && !ImGui::IsAnyItemActive()) {
            startScan(settings.libraryRoot, true);
        }

        if (scanner.joinable()) {
            ImGui::TextDisabled("Looking for animations. %d so far. You can keep working.", int(scan.found));
        }

        if (library.empty()) {
            if (scanner.joinable()) {
                return;
            }

            ImGui::Spacing();
            ImGui::TextWrapped(
                "Choose your Data folder, or your mod manager's mods folder. Blenderborn lists every loose animation file it finds, grouped by the framework that plays it."
            );
            return;
        }

        if (libraryStale || libraryHitsFor != libraryFilter) {
            // Typing on only narrows the list, so the entries already left out need no second look.
            const bool narrower = !libraryStale && !libraryHitsFor.empty() && libraryFilter.starts_with(libraryHitsFor);

            std::vector<int> from = std::move(libraryHits);
            std::vector<std::string> words;

            std::string word;
            for (char c : lowered(libraryFilter) + " ") {
                if (c != ' ') {
                    word += c;
                } else if (!word.empty()) {
                    words.push_back(std::exchange(word, {}));
                }
            }

            libraryHits.clear();
            libraryStale = false;
            libraryHitsFor = libraryFilter;

            for (size_t n = narrower ? from.size() : libraryText.size(), i = 0; i < n; ++i) {
                const int entryIndex = narrower ? from[i] : int(i);
                if (std::all_of(
                    words.begin(),
                    words.end(),
                    [&](auto& w2) {
                        return libraryText[size_t(entryIndex)].find(w2) != std::string::npos;
                    }
                    )) {
                    libraryHits.push_back(entryIndex);
                }
            }
        }

        ImGui::TextDisabled("%d of %d", int(libraryHits.size()), int(library.size()));
        tip("Several words find what has all of them, for example: oar sword attack");
        if (!ImGui::BeginTable(
            "lib",
            3,
            ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp
            )) {
            return;
        }

        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Animation", 0, 1.5f);
        ImGui::TableSetupColumn("Mod", 0, 1.2f);

        ImGui::TableSetupColumn(
            "From",
            ImGuiTableColumnFlags_WidthFixed,
            scaled(62)
        );

        ImGui::TableHeadersRow();
        ImGuiListClipper clip;
        clip.Begin(int(libraryHits.size()));

        std::string load;
        while (clip.Step()) {
            for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                auto& entry = library[size_t(libraryHits[size_t(i)])];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::PushID(i);

                if (ImGui::Selectable(
                    entry.label().c_str(),
                    document.name + ".hkx" == entry.label(),
                    ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick
                )
                    && ImGui::IsMouseDoubleClicked(0)) {
                    load = entry.path;
                }

                if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
                    ImGui::SetTooltip(
                        "%s\n%s%s\nDouble-click to open",
                        entry.path.c_str(),
                        entry.submod.empty() ? "" : ("Submod: " + entry.submod + ", priority "
                                                     + std::to_string(entry.priority)).c_str(),
                        entry.event.empty() ? "" : ("\nEvent: " + entry.event).c_str()
                    );
                }

                ImGui::PopID();
                ImGui::TableNextColumn();
                ImGui::TextDisabled("%s", entry.mod.c_str());
                ImGui::TableNextColumn();

                ImGui::PushStyleColor(ImGuiCol_Text, frameworkColor(entry.framework));
                ImGui::TextUnformatted(entry.framework.c_str());

                ImGui::PopStyleColor();
            }
        }

        ImGui::EndTable();

        // Opening a clip is an edit of the active actor that can be undone, so there is nothing to save first.
        if (!load.empty()) {
            deferred.push_back([this, load] { openAny(load); });
        }
    }
}   // namespace bb
