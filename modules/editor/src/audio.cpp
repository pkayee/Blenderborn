// Sound in the editor: adding lines and files, keeping playback in step, the Sounds library and subtitles.
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <utility>

#include <imgui_internal.h>

#include "blenderborn/io/project.h"
#include "blenderborn/core/text.h"
#include "each_key.h"
#include "ui.h"

namespace fs = std::filesystem;
namespace bb {
    using namespace ui;

    SharedClip Editor::clipOf(const std::string& file) {
        auto it = document.soundFiles.find(file);
        return it == document.soundFiles.end() ? nullptr : bank.get(file, it->second);
    }

    void Editor::updateSounds() {
        // What loading a file tells us: how long it is, and how loud. Neither is an edit.
        for (auto& [name, f] : document.soundFiles) {
            if (f.loudness) {
                continue;
            }

            if (auto clip = bank.get(name, f)) {
                f.loudness = clip->loudness;
                ++revision;
            }
        }

        for (auto& cue : document.sounds) {
            if (cue.length > 0 || cue.file.empty()) {
                continue;
            }

            if (auto clip = clipOf(cue.file)) {
                cue.length = std::max(.05f, clip->seconds() - cue.skip);
                if (cue.length > 20 && cue.text.empty()) {
                    cue.actor.clear();
                    cue.lips = false;   // music, not a line
                }
            }
        }

        if (std::string p = bank.takeProblem(); !p.empty()) {
            notify(p, true);
        }

        if (toHear.bytes) {
            if (auto clip = bank.get("The sound", toHear)) {
                player.listen(clip);
                toHear = {};
            }
        }

        const bool runs = playing && !reverse && modal.kind == Modal::None && !filming();
        auto voices = [&](float ahead) {
            return voicesAt(
                document,
                current,
                ahead,
                filmCamera(current),
                [this](auto& f) {
                    return clipOf(f);
                }
            );
        };

        if (document.sounds.empty()) {
            player.stop();
        } else if (runs) {
            player.play(voices(.3f), double(current) / double(document.fps));
        } else {
            player.stop();
            if (settings.scrubSound && !filming() && !playing && current != heardAt && heardAt > -1e8f
                && std::fabs(current - heardAt) < document.fps) {
                player.scrub(voices(.1f), double(current) / double(document.fps));
            }
        }

        heardAt = current;
    }

    std::string Editor::loadSoundFile(const std::string& path) {
        std::string bytes, error;
        const bool game = path.starts_with("sound/") || path.starts_with("sound\\");   // the game's own, archives included

        if (game ? !host.readGameFile(path, bytes) && (error = "The game could not find " + path,
                                                       true) : !readFile(
                path,
                bytes,
                error
            )) {
            return notify(error, true), "";
        }

        if (bytes.size() > (200u << 20)) {
            return notify("That file is larger than 200 MB. Cut out the part you need first.", true), "";
        }

        const std::string stem = fromPath(toPath(path).stem()), extension = fromPath(toPath(path).extension());
        std::string name = stem + extension;
        for (int n = 2;
             document.soundFiles.count(name) && document.soundFiles[name].bytes
             && *document.soundFiles[name].bytes != bytes;
             ++n) {
            name = stem + " " + std::to_string(n) + extension;
        }

        if (!document.soundFiles.count(name) || !document.soundFiles[name].bytes) {
            document.soundFiles[name].bytes = std::make_shared<const std::string>(std::move(bytes));
        }

        return name;
    }

    bool Editor::addSound(const std::string& path) {
        const std::string name = loadSoundFile(path);
        if (name.empty()) {
            return false;
        }

        edit("Add sound");
        deselectKeys();
        SoundCue cue;
        cue.frame = std::round(current);
        cue.file = name;
        cue.actor = document.activeName();
        cue.selected = true;
        document.sounds.push_back(cue);
        document.sortMarkers();
        notify(name + " starts at frame " + std::to_string(int(cue.frame)));

        return true;
    }

    void Editor::addLine() {
        edit("Add line");
        deselectKeys();
        SoundCue cue;
        cue.frame = std::round(current);
        cue.actor = document.activeName();
        cue.selected = true;
        document.sounds.push_back(cue);
        document.sortMarkers();
        startRename();   // type what is said straight away
    }

    // ---------------------------------------------------------------- who says it
    ImU32 Editor::speakerColor(const std::string& name) const {
        static const ImU32 colors[] = {
            IM_COL32(0x5c, 0xb8, 0x9a, 255),
            IM_COL32(0xd0, 0x8a, 0x5c, 255),
            IM_COL32(0x8c, 0x9c, 0xe0, 255),
            IM_COL32(0xc8, 0x7c, 0xb4, 255),
            IM_COL32(0xc4, 0xb4, 0x58, 255),
            IM_COL32(0x62, 0xb0, 0xd0, 255),
            IM_COL32(0x9c, 0xc0, 0x6c, 255),
            IM_COL32(0xd0, 0x78, 0x78, 255)
        };

        for (size_t i = 0; i < document.cast.size(); ++i) {
            if (document.cast[i].name == name) {
                return colors[i % std::size(colors)];
            }
        }

        return IM_COL32(0x90, 0x96, 0x9e, 255);
    }

    void Editor::giveLines(const std::string& row, const std::string& speaker) {
        std::vector<SoundCue*> given;   // first, because giving one away changes its row
        eachSound(row, [&](SoundCue& cue) { given.push_back(&cue); });
        if (std::all_of(given.begin(), given.end(), [&](auto* cue) { return cue->actor == speaker; })) {
            return;
        }

        edit("Speaker");
        for (auto* cue : given) {
            cue->actor = speaker;
        }

        changed();
        const std::string what = given.size() == 1 ? "This" : "These " + std::to_string(given.size());
        const char* const from = given.size() == 1 ? " now comes from " : " now come from ";
        notify(what + from + (speaker.empty() ? "nobody" : speaker));
    }

    std::string Editor::speakerOf(const std::string& row, bool& mixed) {
        const std::string* first = nullptr;
        mixed = false;
        eachSound(
            row,
            [&](SoundCue& cue) {
                mixed |= first && *first != cue.actor;
                first = first ? first : &cue.actor;
            }
        );

        return first && !mixed ? *first : "";
    }

    void Editor::speakerItems(const std::string& row) {
        bool mixed = false;
        const std::string now = speakerOf(row, mixed);

        auto item = [&](const std::string& label, const std::string& speaker, const char* key) {
            const float size = ImGui::GetTextLineHeight();
            const ImVec2 at = ImGui::GetCursorScreenPos();
            ImGui::Dummy({size* .7f, size});

            ImGui::GetWindowDrawList()->AddCircleFilled(
                {at.x + size * .35f, at.y + size / 2},
                size * .28f,
                speakerColor(speaker)
            );

            ImGui::SameLine();
            if (ImGui::MenuItem(label.c_str(), key, !mixed && now == speaker)) {
                deferred.push_back([this, row, speaker] { giveLines(row, speaker); });
            }
        };

        for (size_t i = 0; i < document.cast.size(); ++i) {
            const std::string& name = document.cast[i].name;
            const std::string key = i < 9 ? std::to_string(i + 1) : "";
            ImGui::PushID(int(i));
            item(name, name, key.c_str());
            ImGui::PopID();
        }

        ImGui::Separator();
        item("Nobody: music or surroundings", "", "0");
    }

    void Editor::speakerCombo(const std::string& row) {
        bool mixed = false;
        const std::string now = speakerOf(row, mixed);
        if (ImGui::BeginCombo("Speaker", mixed ? "Several people" : now.empty() ? "Nobody" : now.c_str())) {
            speakerItems(row);
            ImGui::EndCombo();
        }

        tip(
            "Who says it. The voice comes from where they stand, and their mouth moves.\nYou can also drag a line to another person's row in the timeline."
        );
    }

    bool Editor::giveSound(const std::string& path) {
        const auto it = std::find_if(
            document.sounds.begin(),
            document.sounds.end(),
            [](auto& c) {
                return c.selected;
            }
        );

        if (it == document.sounds.end()) {
            return addSound(path);
        }

        const auto at = it - document.sounds.begin();
        const std::string name = loadSoundFile(path);
        if (name.empty()) {
            return false;
        }

        edit("Change sound file");
        auto& c = document.sounds[size_t(at)];
        c.file = name;
        c.skip = c.length = 0;

        return true;
    }

    // ---------------------------------------------------------------- Library > Sounds
    void Editor::scanSounds(const std::string& folder, bool useIndex) {
        soundScan.stop = true;
        if (soundScanner.joinable()) {
            soundScanner.join();
        }

        settings.soundRoot = soundsTried = folder;
        soundScan.stop = false;
        soundScan.found = 0;
        soundScanDone = false;

        soundScanner = std::thread(
            [this, folder, useIndex, index = configFolder + "/sounds.txt"] {
                soundFound.clear();
                try {
                    // The folder on the first line, then what was found in it last time.
                    std::string bytes, error;
                    if (useIndex && readFile(index, bytes, error) && bytes.size() > folder.size() && bytes.compare(
                        0,
                        folder.size(),
                        folder
                        ) == 0 && bytes[folder.size()] == '\n') {
                        for (size_t at = folder.size() + 1; at < bytes.size();) {
                            // How much is the same as in the line before, then the rest.
                            const size_t to = std::min(bytes.find('\n', at), bytes.size()), tab = bytes.find('\t', at);
                            if (tab < to) {
                                const size_t same = size_t(std::strtoul(bytes.c_str() + at, nullptr, 10));
                                soundFound.push_back(
                                    (soundFound.empty() ? "" : soundFound.back().substr(
                                        0,
                                        same
                                     )) + bytes.substr(tab + 1, to - tab - 1)
                                );

                                ++soundScan.found;
                            }

                            at = to + 1;
                        }

                        if (!soundFound.empty()) {
                            soundScanDone = true;
                            return;
                        }
                    }

                    std::error_code problem;
                    for (fs::recursive_directory_iterator it(
                        toPath(folder),
                        fs::directory_options::skip_permission_denied,
                        problem
                         ), end;
                         !problem && it != end && !soundScan.stop && soundFound.size() < 400000;
                         it.increment(problem)) {
                        const std::string path = fromPath(it->path());
                        std::error_code ignored;

                        if (isSoundFile(path) && it->is_regular_file(ignored)) {
                            soundFound.push_back(
                                path.substr(
                                    std::min(
                                        path.size(),
                                        folder.size() + (folder.ends_with('/') || folder.ends_with('\\') ? 0 : 1)
                                    )
                                )
                            );

                            ++soundScan.found;
                        }
                    }

                    std::sort(soundFound.begin(), soundFound.end());
                    if (!soundScan.stop && !soundFound.empty()) {
                        bytes = folder;
                        const std::string* last = nullptr;

                        for (auto& found : soundFound) {
                            size_t same = 0;
                            if (last) {
                                while (same < found.size() && same < last->size() && found[same] == (*last)[same]) {
                                    ++same;
                                }
                            }

                            bytes += "\n" + std::to_string(same) + "\t" + found.substr(same);
                            last = &found;
                        }

                        if (bytes.size() < (10u << 20)) {
                            writeFile(index, bytes, error);   // not worth more than 10 MB
                        }
                    }
                } catch (...) {}

                soundScanDone = true;
            }
        );
    }

    bool Editor::addSpoken(const std::string& actor, const SpokenLine& line) {
        if (!addSound(line.file)) {
            return false;
        }

        for (auto& cue : document.sounds) {
            if (cue.selected) {
                cue.actor = actor;
                cue.text = line.text;
            }
        }

        changed();
        return true;
    }

    // What someone can say is worked out once and kept, until the load order changes.
    static std::string linesFile(const std::string& folder, const std::string& ref) {
        std::string name = isCopy(ref) ? ref.substr(0, ref.rfind('#')) : ref;   // every copy of a person says the same
        for (char& c : name) {
            if (!std::isalnum((unsigned char)c) && c != '.' && c != '-' && c != ' ') {
                c = '_';
            }
        }

        return folder + "/voices/" + name + ".txt";
    }

    void Editor::loadLines(const std::string& ref, bool fresh) {
        Lines& lines = linesOf[ref];
        lines = {};
        lines.begun = true;
        std::string bytes, error;

        const std::string head = "1 " + host.loadOrder() + "\n";
        if (fresh || !readFile(linesFile(configFolder, ref), bytes, error) || bytes.compare(
            0,
            head.size(),
            head
            ) != 0) {
            return;
        }

        std::string folder, quest;
        for (size_t at = head.size(); at < bytes.size();) {
            const size_t to = std::min(bytes.find('\n', at), bytes.size());
            std::vector<std::string> fields(1);
            for (size_t i = at; i < to; ++i) {
                if (bytes[i] == '\t') {
                    fields.emplace_back();
                } else {
                    fields.back() += bytes[i];
                }
            }

            // Folder and quest are left out where they are the same as in the line before.
            if (fields.size() == 5) {
                if (fields[2] != "=") {
                    folder = fields[2];
                }
                if (fields[4] != "=") {
                    quest = fields[4];
                }

                lines.all.push_back({fields[1], folder + fields[3], quest, fields[0] == "1"});
            }

            at = to + 1;
        }

        lines.complete = lines.sorted = !lines.all.empty();
        lines.done = 1;
    }

    void Editor::saveLines(const std::string& ref) {
        const std::string head = "1 " + host.loadOrder();
        std::string bytes = head, error;

        auto flat = [](std::string text) {
            for (char& c : text) {
                if (c == '\t' || c == '\n' || c == '\r') {
                    c = ' ';
                }
            }

            return text;
        };

        std::string folder = "\n", quest = "\n";
        for (auto& spoken : linesOf[ref].all) {
            const size_t cut = spoken.file.find_last_of('\\') + 1;
            const std::string in = flat(spoken.file.substr(0, cut)), questWords = flat(spoken.quest);
            bytes += std::string("\n") + (spoken.own ? "1" : "0") + "\t" + flat(spoken.text) + "\t" + (in ==
                                                                                                       folder ? "="
                                                                                                       : in) + "\t"
                + flat(spoken.file.substr(cut)) + "\t" + (questWords == quest ? "=" : questWords);

            folder = in;
            quest = questWords;
        }

        // At most 20 MB for everybody together. What was read with another load order goes first, then the oldest.
        std::error_code problem;
        struct Old {
            fs::file_time_type when;
            fs::path at;
            uintmax_t size;
        };

        std::vector<Old> kept;
        uintmax_t all = bytes.size();

        for (fs::directory_iterator it(toPath(configFolder + "/voices"), problem), end; !problem && it != end;
             it.increment(problem)) {
            std::error_code ignored;
            std::ifstream in(it->path());
            std::string first;
            std::getline(in, first);
            in.close();

            if (first != head) {
                fs::remove(it->path(), ignored);
                continue;
            }

            kept.push_back({it->last_write_time(ignored), it->path(), it->file_size(ignored)});
            all += kept.back().size;
        }

        std::sort(kept.begin(), kept.end(), [](auto& x, auto& y) { return x.when < y.when; });
        for (auto& o : kept) {
            if (all > (20u << 20)) {
                fs::remove(o.at, problem);
                all -= o.size;
            }
        }

        if (!writeFile(linesFile(configFolder, ref), bytes, error)) {
            notify(error, true);
        }
    }

    void Editor::drawDialogue() {
        if (document.activeCast < 0) {
            return ImGui::TextWrapped("Add an actor to see what they can say. Add > Actor finds anyone in the game.");
        }

        const std::string ref = document.cast[size_t(document.activeCast)].ref, name = document.activeName();
        ImGui::SetNextItemWidth(-1);

        if (ImGui::BeginCombo("##speaker", name.c_str())) {
            for (size_t i = 0; i < document.cast.size(); ++i) {
                if (ImGui::Selectable(
                    (document.cast[i].name + "##" + std::to_string(i)).c_str(),
                    int(i) == document.activeCast
                    )) {
                    deferred.push_back([this, i] { activateActor(int(i)); });
                }
            }

            ImGui::EndCombo();
        }

        tip("Whose lines to look for: anyone in the film");
        if (ref.empty()) {
            return ImGui::TextWrapped("Nobody plays this role yet.");
        }

        ImGui::SetNextItemWidth(-1);
        inputText("##lines", lineFilter, "Search what they say, or a quest");
        ImGui::Checkbox("Only lines written for them", &ownLines);
        tip(
            "Most people share a voice with others, and could say everything recorded with it. This leaves what is meant for this person alone"
        );

        bool restart = false;
        if (!linesOf[ref].begun) {
            loadLines(ref, false);
            restart = true;
            lineHitsFor.clear();
        }

        Lines& lines = linesOf[ref];
        ImGui::SameLine();
        if (lines.complete && ImGui::SmallButton("Rescan")) {
            loadLines(ref, true);
            restart = true;
            lineHitsFor.clear();
        }

        bool sortedNow = false;
        const size_t had = lines.all.size();
        if (!lines.complete) {
            lines.complete = host.findLines(ref, restart, lines.all, lines.done);
        }

        const std::string low = lowered(lineFilter), key = ref + "\n" + low + (ownLines ? "\n1" : "\n0");
        if (lines.complete && !lines.sorted) {
            lines.sorted = sortedNow = true;

            // In reading order, with a character's own lines first. The same words turn up in many quests.
            std::stable_sort(
                lines.all.begin(),
                lines.all.end(),
                [](auto& a, auto& b) {
                    return a.own != b.own ? a.own : a.text != b.text ? a.text < b.text
                           : a.file < b.file;
                }
            );

            lines.all.erase(
                std::unique(lines.all.begin(), lines.all.end(), [](auto& a, auto& b) { return a.file == b.file; }),
                lines.all.end()
            );

            saveLines(ref);
        }

        if (lineHitsFor != key || had != lines.all.size() || sortedNow) {
            std::vector<std::string> words;
            std::string word;
            for (char c : low + " ") {
                if (c != ' ') {
                    word += c;
                } else if (!word.empty()) {
                    words.push_back(std::exchange(word, {}));
                }
            }

            lineHits.clear();
            lineHitsFor = key;

            for (size_t i = 0; i < lines.all.size(); ++i) {
                if (ownLines && !lines.all[i].own) {
                    continue;
                }

                const std::string t = words.empty() ? "" : lowered(
                    lines.all[i].text + "\n" + lines.all[i].quest + "\n"
                    + lines.all[i].file
                );

                if (std::all_of(words.begin(), words.end(), [&](auto& x) { return t.find(x) != t.npos; })) {
                    lineHits.push_back(int(i));
                }
            }
        }

        if (!lines.complete) {
            ImGui::TextDisabled(
                "Going through the game's dialogue: %d%%. %d lines so far.",
                int(lines.done * 100),
                int(lines.all.size())
            );
        } else if (lines.all.empty()) {
            return ImGui::TextWrapped(
                "No recorded lines were found for %s. Creatures have none, and lines without a voice file are left out.",
                name.c_str()
            );
        } else {
            ImGui::TextDisabled(
                "%d of %d. Click to listen, double-click to use.",
                int(lineHits.size()),
                int(lines.all.size())
            );
        }

        ImGui::BeginChild("linelist");
        ImGuiListClipper clip;
        clip.Begin(int(lineHits.size()));

        while (clip.Step()) {
            for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                const SpokenLine& spoken = lines.all[size_t(lineHits[size_t(i)])];
                ImGui::PushID(i);
                if (spoken.own) {
                    ImGui::PushStyleColor(ImGuiCol_Text, kGold);
                }

                const bool hit = ImGui::Selectable(
                    (spoken.text + "##").c_str(),
                    false,
                    ImGuiSelectableFlags_AllowDoubleClick
                );

                if (spoken.own) {
                    ImGui::PopStyleColor();
                }

                if (hit) {
                    player.listen(nullptr);
                    toHear = {};

                    std::string b;
                    if (ImGui::IsMouseDoubleClicked(0)) {
                        deferred.push_back([this, name, spoken] { addSpoken(name, spoken); });
                    } else if (host.readGameFile(spoken.file, b)) {
                        toHear.bytes = std::make_shared<const std::string>(std::move(b));
                    } else {
                        notify("The game could not open " + spoken.file, true);
                    }
                }

                if (ImGui::BeginItemTooltip()) {
                    ImGui::PushTextWrapPos(scaled(380));
                    ImGui::TextUnformatted(spoken.text.c_str());
                    ImGui::TextDisabled(
                        "%s\n%s%s",
                        spoken.quest.c_str(),
                        spoken.file.c_str(),
                        spoken.own ? "\nWritten for this character" : ""
                    );

                    ImGui::PopTextWrapPos();
                    ImGui::EndTooltip();
                }

                ImGui::PopID();
            }
        }

        ImGui::EndChild();
    }

    void Editor::drawSoundLibrary() {
        const float w = ImGui::GetContentRegionAvail().x;
        for (int i = 0; i < 2; ++i) {
            if (i) {
                ImGui::SameLine();
            }

            ImGui::PushStyleColor(ImGuiCol_Button, dialogueTab == (i == 1) ? kBlue : kField);
            if (ImGui::Button(i ? "Game dialogue" : "Files", {(w - scaled(6)) / 2, 0})) {
                dialogueTab = i == 1;
            }

            ImGui::PopStyleColor();
        }

        if (dialogueTab) {
            return drawDialogue();
        }

        ImGui::SetNextItemWidth(w - scaled(150));
        inputText("##sounds", soundFilter, "Search sounds and voices");
        ImGui::SameLine();

        if (ImGui::Button("Rescan", {scaled(66), 0}) && !settings.soundRoot.empty()) {
            scanSounds(settings.soundRoot);
        }

        ImGui::SameLine();
        if (ImGui::Button("Folder...", {scaled(70), 0})) {
            fileMode = FileMode::SoundRoot;
        }

        if (!soundScanner.joinable() && soundFiles.empty() && !settings.soundRoot.empty()
            && soundsTried != settings.soundRoot) {
            scanSounds(settings.soundRoot, true);
        }

        if (soundScanner.joinable()) {
            if (soundScanDone) {
                soundScanner.join();
                soundFiles = std::move(soundFound);
                soundFound.clear();
                soundHitsFor = "\n";
            } else {
                ImGui::TextDisabled("Looking for sounds. %d so far. You can keep working.", int(soundScan.found));
            }
        }

        const std::string low = lowered(soundFilter);
        if (low.starts_with("sound/") || low.starts_with("sound\\")) {
            if (ImGui::Button("Add this file from the game's archives", {-1, 0})) {
                deferred.push_back([this, p = soundFilter] { addSound(p); });
            }
        }

        if (soundFiles.empty()) {
            if (soundScanner.joinable()) {
                return;
            }

            ImGui::Spacing();
            ImGui::TextWrapped(
                "Choose a folder with your recordings, or your mod manager's mods folder. WAV, MP3, OGG, FLAC and Skyrim's own FUZ and XWM voices all work."
            );
            return;
        }

        if (soundHitsFor != low) {
            std::vector<std::string> words;
            std::string word;
            for (char c : low + " ") {
                if (c != ' ') {
                    word += c;
                } else if (!word.empty()) {
                    words.push_back(std::exchange(word, {}));
                }
            }

            soundHits.clear();
            soundHitsFor = low;
            for (size_t i = 0; i < soundFiles.size(); ++i) {
                const std::string t = lowered(soundFiles[i]);
                if (std::all_of(words.begin(), words.end(), [&](auto& x) { return t.find(x) != t.npos; })) {
                    soundHits.push_back(int(i));
                }
            }
        }

        ImGui::TextDisabled(
            "%d of %d. Click to listen, double-click to use.",
            int(soundHits.size()),
            int(soundFiles.size())
        );

        ImGui::BeginChild("soundlist");
        ImGuiListClipper clip;
        clip.Begin(int(soundHits.size()));

        while (clip.Step()) {
            for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                const std::string& file = soundFiles[size_t(soundHits[size_t(i)])];
                const std::string full = settings.soundRoot + "/" + file;
                ImGui::PushID(i);

                if (ImGui::Selectable(
                    file.substr(file.find_last_of('/') + 1).c_str(),
                    false,
                    ImGuiSelectableFlags_AllowDoubleClick
                    )) {
                    if (ImGui::IsMouseDoubleClicked(0)) {
                        player.listen(nullptr);
                        toHear = {};
                        deferred.push_back([this, full] { addSound(full); });
                    } else {
                        std::string b, error;
                        player.listen(nullptr);
                        if (readFile(full, b, error)) {
                            toHear.bytes = std::make_shared<const std::string>(std::move(b));
                        } else {
                            notify(error, true);
                        }
                    }
                }

                if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
                    ImGui::SetTooltip("%s", file.c_str());
                }

                ImGui::PopID();
            }
        }

        ImGui::EndChild();
    }

    // ---------------------------------------------------------------- Properties
    void Editor::drawSoundProperties() {
        auto it = std::find_if(document.sounds.begin(), document.sounds.end(), [](auto& c) { return c.selected; });
        if (it == document.sounds.end()) {
            return;
        }

        SoundCue& cue = *it;
        auto live = [&](const char* label, bool did) {
            if (ImGui::IsItemActivated()) {
                edit(label);
            }
            if (did) {
                changed();
            }
        };

        const auto many = std::count_if(
            document.sounds.begin(),
            document.sounds.end(),
            [](auto& x) {
                return x.selected;
            }
        );

        auto others = [&](auto&& f) {
            for (auto& candidate : document.sounds) {
                if (candidate.selected && &candidate != &cue) {
                    f(candidate);
                }
            }
        };

        if (many > 1) {
            // Together, only what makes sense for all of them.
            heading((std::to_string(many) + " sounds").c_str());
            speakerCombo("*");
            const float was = cue.volume;

            const bool louder = ImGui::DragFloat(
                "Volume",
                &cue.volume,
                .01f,
                0,
                3,
                "%.2f",
                ImGuiSliderFlags_AlwaysClamp
            );

            live("Sound volume", louder);
            tip("Changes all of them by as much, so the loud ones stay louder");

            if (louder) {
                others(
                    [&](SoundCue& candidate) {
                        candidate.volume = was > .001f ? std::clamp(
                            candidate.volume * cue.volume / was,
                            0.f,
                            3.f
                            ) : cue.volume;
                    }
                );
            }

            for (auto [label, m] : {std::pair{"Fade in", &SoundCue::fadeIn}, {"Fade out", &SoundCue::fadeOut}}) {
                const bool did = ImGui::DragFloat(
                    label,
                    &(cue.*m),
                    .02f,
                    0,
                    60,
                    "%.2f s",
                    ImGuiSliderFlags_AlwaysClamp
                );

                live("Sound fade", did);
                if (did) {
                    others([&](SoundCue& candidate) { candidate.*m = cue.*m; });
                }
            }

            if (ImGui::Button("Mute or unmute")) {
                run("strip_mute");
            }

            return;
        }

        heading(cue.actor.empty() ? "Sound" : "Voice line");
        live("Edit line", inputText("Says", cue.text, "What is said"));
        tip("Shown as a subtitle, and gives the mouth its shapes");
        speakerCombo("*");
        ImGui::TextDisabled("%s", cue.file.empty() ? "No recording yet" : cue.file.c_str());

        if (ImGui::Button("Choose file...")) {
            fileMode = FileMode::Sound;
            soundForSelected = true;
        }

        if (!cue.file.empty()) {
            ImGui::SameLine();
            const bool on = player.listening();
            if (ImGui::Button(on ? "Stop" : "Listen")) {
                player.listen(on ? nullptr : clipOf(cue.file), cue.skip);
            }

            ImGui::SameLine();
            if (ImGui::Button("Remove file")) {
                edit("Remove sound file");
                cue.file.clear();
                cue.length = cue.skip = 0;
            }
        }

        live("Sound timing", ImGui::DragFloat("Start", &cue.frame, .2f, 0, 0, "%.0f"));
        live("Sound volume", ImGui::SliderFloat("Volume", &cue.volume, 0, 3, "%.2f"));
        float length = cue.seconds();
        const bool did = ImGui::DragFloat("Length", &length, .02f, .05f, 7200, "%.2f s", ImGuiSliderFlags_AlwaysClamp);
        live(
            "Sound length",
            did
        );

        if (did) {
            cue.length = length;
        }

        if (!cue.file.empty()) {
            live(
                "Sound start",
                ImGui::DragFloat("Skip", &cue.skip, .02f, 0, 7200, "%.2f s", ImGuiSliderFlags_AlwaysClamp)
            );

            tip("Leaves out this much of the start of the file");
            live(
                "Sound fade",
                ImGui::DragFloat(
                    "Fade in",
                    &cue.fadeIn,
                    .02f,
                    0,
                    60,
                    "%.2f s",
                    ImGuiSliderFlags_AlwaysClamp
                )
            );

            live(
                "Sound fade",
                ImGui::DragFloat(
                    "Fade out",
                    &cue.fadeOut,
                    .02f,
                    0,
                    60,
                    "%.2f s",
                    ImGuiSliderFlags_AlwaysClamp
                )
            );
        }

        if (!cue.actor.empty()) {
            bool lips = cue.lips;
            if (ImGui::Checkbox("Move the mouth", &lips)) {
                edit("Lip movement");
                cue.lips = lips;
            }
        }
    }

    // ---------------------------------------------------------------- Timeline lane
    void Editor::drawSoundStrip(
        ImDrawList* drawList,
        const SoundCue& cue,
        ImVec2 a,
        ImVec2 b,
        float pixelsPerFrame,
        float left,
        float right
    ) {
        const ImU32 color = cue.selected ? kOrange : speakerColor(cue.actor);
        drawList->AddRectFilled(
            a,
            b,
            alpha(
                color,
                cue.selected ? .55f : cue.file.empty() ? .14f
                : .30f
            ),
            scaled(3)
        );

        if (auto f = document.soundFiles.find(cue.file); f != document.soundFiles.end() && f->second.loudness) {
            const auto& loudness = *f->second.loudness;
            const float middle = (a.y + b.y) / 2, half = (b.y - a.y) / 2 - scaled(1);

            for (float x = std::max(a.x, left); x < std::min(b.x, right); x += 2) {
                const size_t i = size_t(std::max(
                    0.f,
                    ((x - a.x) / pixelsPerFrame / document.fps + cue.skip) * kLoudnessRate
                ));

                if (i < loudness.size()) {
                    drawList->AddLine(
                        {x, middle - half * float(loudness[i]) / 255},
                        {x, middle + half * float(loudness[i]) / 255 + 1},
                        alpha(
                            color,
                            .55f
                        )
                    );
                }
            }
        }

        drawList->AddRect(a, b, color, scaled(3));
    }

    // ---------------------------------------------------------------- subtitles
    void Editor::drawSubtitle(ImDrawList* drawList, ImVec2 origin, ImVec2 area) {
        const SoundCue* cue = settings.subtitles ? lineAt(document, current) : nullptr;
        if (!cue) {
            return;
        }

        ImFont* font = ImGui::GetFont();
        const float size = std::max(11.f, area.y / 24), wrap = area.x * .8f;
        const ImVec2 t = font->CalcTextSizeA(size, FLT_MAX, wrap, cue->text.c_str());
        const ImVec2 at{origin.x + (area.x - t.x) / 2, origin.y + area.y * .93f - t.y};

        const float o = std::max(1.f, size / 14);
        for (ImVec2 q : {ImVec2{-o, 0}, ImVec2{o, 0}, ImVec2{0, -o}, ImVec2{0, o}, ImVec2{o, o}}) {
            drawList->AddText(font, size, at + q, IM_COL32(0, 0, 0, 190), cue->text.c_str(), nullptr, wrap);
        }

        drawList->AddText(font, size, at, IM_COL32_WHITE, cue->text.c_str(), nullptr, wrap);
    }

    // The same in the film itself, drawn into the finished picture.
    void Editor::burnSubtitle(Image& picture, float frame) {
        const SoundCue* cue = lineAt(document, frame);
        if (!cue) {
            return;
        }

        const std::string key = cue->text + "\n" + std::to_string(picture.width) + "x" + std::to_string(picture.height);
        if (burnt.key != key) {
            burnt = {};
            burnt.key = key;
            ImFontBaked* font = ImGui::GetFont()->GetFontBaked(std::round(std::max(11.f, float(picture.height) / 24)));

            // Break into lines at spaces.
            struct Line {
                std::vector<unsigned> text;
                float w = 0;
            };

            std::vector<Line> lines(1);
            std::vector<unsigned> word;
            float wordWidth = 0;

            const float space = font->GetCharAdvance(' ');
            auto flush = [&] {
                if (word.empty()) {
                    return;
                }

                if (lines.back().w > 0
                    && lines.back().w + space + wordWidth > float(picture.width) * .8f) {
                    lines.emplace_back();
                }

                if (lines.back().w > 0) {
                    lines.back().text.push_back(' ');
                    lines.back().w += space;
                }

                lines.back().text.insert(lines.back().text.end(), word.begin(), word.end());

                lines.back().w += wordWidth;
                word.clear();
                wordWidth = 0;
            };

            for (const char* q = cue->text.c_str(); *q;) {
                unsigned character = 0;
                q += std::max(1, ImTextCharFromUtf8(&character, q, nullptr));
                if (character == ' ' || character == '\n') {
                    flush();
                } else {
                    word.push_back(character);
                    wordWidth += font->GetCharAdvance(ImWchar(character));
                }
            }

            flush();
            const float lineHeight = font->Size * 1.15f, edge = std::max(1.f, font->Size / 14);
            burnt.height = int(lineHeight * float(lines.size()) + font->Size);

            burnt.y = int(float(picture.height) * .93f - lineHeight * float(lines.size()));
            burnt.y = std::clamp(burnt.y, 0, std::max(0, picture.height - burnt.height));
            burnt.height = std::min(burnt.height, picture.height);
            burnt.white.assign(size_t(picture.width) * size_t(burnt.height), 0);
            burnt.black = burnt.white;

            ImTextureData* texture = ImGui::GetFont()->OwnerAtlas->TexData;
            auto put = [&](std::vector<uint8_t>& to, float shiftX, float shiftY) {
                for (size_t lineIndex = 0; lineIndex < lines.size(); ++lineIndex) {
                    float x = std::round((float(picture.width) - lines[lineIndex].w) / 2);
                    for (unsigned ch : lines[lineIndex].text) {
                        const ImFontGlyph* fontGlyph = font->FindGlyph(ImWchar(ch));
                        if (!fontGlyph) {
                            continue;
                        }

                        const int sourceLeft = int(std::lround(fontGlyph->U0 * float(texture->Width))),
                                  sourceTop = int(std::lround(fontGlyph->V0 * float(texture->Height))),
                                  sourceRight = int(std::lround(fontGlyph->U1 * float(texture->Width))),
                                  sourceBottom = int(std::lround(fontGlyph->V1 * float(texture->Height)));

                        // The atlas may hold a letter wider than it is drawn, so average what falls into each pixel.
                        const int w = std::max(1, int(std::lround(fontGlyph->X1 - fontGlyph->X0))),
                                  rows = std::max(1, int(std::lround(fontGlyph->Y1 - fontGlyph->Y0)));
                        for (int row = 0; fontGlyph->Visible && row < rows; ++row) {
                            for (int column = 0; column < w; ++column) {
                                const int pixelX = int(std::lround(x + fontGlyph->X0 + shiftX)) + column,
                                          pixelY = int(std::lround(
                                    float(lineIndex) * lineHeight
                                    + fontGlyph->Y0 + shiftY
                                                       )) + row;

                                if (pixelX < 0 || pixelY < 0 || pixelX >= picture.width
                                    || pixelY >= burnt.height) {
                                    continue;
                                }

                                const int sourceX = sourceLeft + (sourceRight - sourceLeft) * column / w,
                                          sourceY = std::max(
                                    sourceX + 1,
                                    sourceLeft + (sourceRight - sourceLeft) * (column + 1) / w
                                    ),
                                          sourceRow = sourceTop + (sourceBottom - sourceTop) * row / rows,
                                          vb = std::max(
                                    sourceRow + 1,
                                    sourceTop + (sourceBottom - sourceTop) * (row + 1) / rows
                                          );

                                int sum = 0, count = 0;   // coverage is the last byte in both texture formats
                                for (int v = sourceRow; v < vb; ++v) {
                                    for (int u = sourceX; u < sourceY; ++u) {
                                        sum += static_cast<const uint8_t*>(texture->GetPixelsAt(
                                            u,
                                            v
                                                                           ))[texture->BytesPerPixel - 1];

                                        ++count;
                                    }
                                }

                                auto& o = to[size_t(pixelY) * size_t(picture.width) + size_t(pixelX)];
                                o = std::max(o, uint8_t(sum / count));
                            }
                        }

                        x += fontGlyph->AdvanceX;
                    }
                }
            };

            // Looking glyphs up can move the atlas to a larger texture, so all of them come before the first read.
            for (auto& line : lines) {
                for (unsigned ch : line.text) {
                    font->FindGlyph(ImWchar(ch));
                }
            }

            texture = ImGui::GetFont()->OwnerAtlas->TexData;
            for (float a = 0; a < 6.2f; a += .7f) {
                put(burnt.black, std::cos(a) * edge, std::sin(a) * edge);
            }

            put(burnt.white, 0, 0);
        }

        for (int y = 0; y < burnt.height; ++y) {
            for (int x = 0; x < picture.width; ++x) {
                const size_t i = size_t(y) * size_t(picture.width) + size_t(x);
                if (!burnt.black[i] && !burnt.white[i]) {
                    continue;
                }

                uint8_t* p = picture.at(x, y + burnt.y);
                for (int k = 0; k < 3; ++k) {
                    const int dark = p[k] * (255 - burnt.black[i] * 4 / 5) / 255;
                    p[k] = uint8_t(dark + (250 - dark) * burnt.white[i] / 255);
                }
            }
        }
    }
}   // namespace bb
