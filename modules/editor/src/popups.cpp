// The windows that ask something: files, export, rendering, search, preferences.
#include "blenderborn/editor/editor.h"

#include <filesystem>
#include <utility>

#include "blenderborn/io/project.h"
#include "blenderborn/core/text.h"
#include "each_key.h"
#include "logo.h"
#include "manual.h"
#include "ui.h"

namespace fs = std::filesystem;
namespace bb {
    using namespace ui;

    static void centerNextWindow() {
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {.5f, .5f});
    }

    // How large the film is, whatever the size of the game.
    void Editor::sizePicker() {
        int gameWidth = 0, gameHeight = 0;
        if (!host.pictureSize(gameWidth, gameHeight) || gameHeight <= 0) {
            return;
        }

        struct Size {
            int height;
            const char* name;
        };

        static constexpr Size kSizes[] = {{720, "720p"}, {1080, "1080p"}, {1440, "1440p"}, {2160, "4K"}};
        auto label = [&](int height, const char* name) {
            int width = 0, exact = 0;
            sizeOfFilm(height, gameWidth, gameHeight, width, exact);
            return std::string(name) + ", " + std::to_string(width) + " x " + std::to_string(exact);
        };

        const auto known = std::find_if(
            std::begin(kSizes),
            std::end(kSizes),
            [&](const Size& size) {
                return size.height == settings.filmHeight;
            }
        );

        const bool isOwn = settings.filmHeight > 0 && known == std::end(kSizes);
        const std::string now = settings.filmHeight == 0 ? label(0, "As the game")
            : label(settings.filmHeight, isOwn ? "Your own" : known->name);

        if (ImGui::BeginCombo("Resolution", now.c_str())) {
            if (ImGui::Selectable(label(0, "As the game").c_str(), settings.filmHeight == 0)) {
                settings.filmHeight = 0;
            }

            for (auto& size : kSizes) {
                if (size.height != gameHeight
                    && ImGui::Selectable(label(size.height, size.name).c_str(), size.height == settings.filmHeight)) {
                    settings.filmHeight = size.height;
                }
            }

            if (ImGui::Selectable("Your own...", isOwn)) {
                settings.filmHeight = isOwn ? settings.filmHeight : 1800;
            }

            ImGui::EndCombo();
        }

        if (isOwn) {
            ImGui::DragInt("Height", &settings.filmHeight, 2, 240, 4320, "%d", ImGuiSliderFlags_AlwaysClamp);
        }
        if (settings.filmHeight <= gameHeight) {
            return;
        }

        int method = settings.filmDetailed ? 0 : 1;
        ImGui::Combo("Larger by", &method, "More detail\0Enlarging\0");
        settings.filmDetailed = method == 0;
        tip(
            "More detail: several pictures for each frame, with the view shifted by parts of a pixel, woven into one. Edges, hair and leaves gain most.\nEnlarging: as quick as before, and no sharper than the game."
        );

        if (settings.filmDetailed) {
            const FilmPlan plan(filmFor(filmOption), document);
            ImGui::TextDisabled("The game draws %d frames for each one of the film.", plan.gameFrames());
            if (host.mixesFrames()) {
                ImGui::PushStyleColor(ImGuiCol_Text, kGold);
                ImGui::TextWrapped(
                    "TAA, DLSS or FSR is on. They blur the detail this is for, and each picture has to wait for them. Turn them off for the film, in Community Shaders under Upscaling."
                );
                ImGui::PopStyleColor();
            }
        }
    }

    void Editor::filePopup() {
        static const char* title[] = {"", "Open or import", "Save project", "Import OBJ", "Load game skeleton",
                                      "Choose a folder to scan", "Choose a sound", "Choose a folder of sounds",
                                      "Save a copy to share"};

        int mode = int(fileMode);
        const bool folder = fileMode == FileMode::LibraryRoot || fileMode == FileMode::SoundRoot,
                   saves = fileMode == FileMode::Save || fileMode == FileMode::Share;

        if (!ImGui::IsPopupOpen(title[mode])) {
            if (fileFolder.empty()) {
                std::error_code problem;
                fileFolder = fromPath(fs::current_path(problem));
            }

            fileName = saves ? document.name + ".bborn" : "";
            ImGui::OpenPopup(title[mode]);
        }

        ImGui::SetNextWindowSize({scaled(640), scaled(460)}, ImGuiCond_Appearing);
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {.5f, .5f});

        bool open = true;
        if (ImGui::BeginPopupModal(title[mode], &open)) {
            ImGui::SetNextItemWidth(-1);
            inputText("##dir", fileFolder, "Folder");
            ImGui::BeginChild("list", {0, -ImGui::GetFrameHeightWithSpacing() * 1.2f}, ImGuiChildFlags_Borders);

            // Read the folder when it changes, not on every frame: with a mod manager's Data folder that takes a while.
            if (std::string now = std::to_string(mode) + fileFolder; fileListFor != now) {
                fileListFor = now;
                fileList.clear();
                const char* want = fileMode == FileMode::Obj ? ".obj" : fileMode == FileMode::Skeleton ? ".hkx"
                    : saves                            ? ".bborn"
                    : nullptr;

                std::error_code problem;
                for (fs::directory_iterator it(
                    toPath(fileFolder),
                    fs::directory_options::skip_permission_denied,
                    problem
                     ), end;
                     !problem && it != end && fileList.size() < 5000; it.increment(problem)) {
                    std::error_code ignored;
                    bool isFolder = it->is_directory(ignored);

                    std::string fileName = fromPath(it->path().filename()), extension = extensionOf(fileName);
                    if (fileName.empty() || fileName[0] == '.') {
                        continue;
                    }

                    if (!isFolder
                        && (folder || (fileMode == FileMode::Sound ? !isSoundFile(fileName) : want ? extension != want
                                       : (extension != ".bborn" && extension != ".hkx"
                                          && extension != ".fbx" && extension != ".bbjson"
                                          && extension != ".obj" && extension != ".blend"
                                          && !isSoundFile(fileName))))) {
                        continue;
                    }

                    fileList.emplace_back(fileName, isFolder);
                }

                std::sort(
                    fileList.begin(),
                    fileList.end(),
                    [](auto& a, auto& b) {
                        return a.second != b.second ? a.second > b.second : a.first < b.first;
                    }
                );
            }

            if (ImGui::Selectable("..  (up one folder)", false, ImGuiSelectableFlags_NoAutoClosePopups)) {
                fileFolder = fromPath(toPath(fileFolder).parent_path());
            }

            ImGuiListClipper clip;
            clip.Begin(int(fileList.size()));

            std::string into;
            while (clip.Step()) {
                for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                    auto& [n, folder] = fileList[size_t(i)];
                    if (ImGui::Selectable(
                        (folder ? n + "/" : n).c_str(),
                        fileName == n,
                        ImGuiSelectableFlags_NoAutoClosePopups
                        )) {
                        (folder ? into : fileName) = n;
                    }
                }
            }

            if (!into.empty()) {
                fileFolder = fromPath(toPath(fileFolder) / toPath(into));
            }

            if (fileList.empty()) {
                ImGui::TextDisabled(
                    folder ? "No folders in here. Scan looks through this one."
                    : "Nothing here that Blenderborn can open."
                );
            }

            ImGui::EndChild();
            ImGui::SetNextItemWidth(-scaled(150));

            bool go = false;
            if (fileMode == FileMode::SoundRoot) {
                ImGui::TextDisabled("Pick a folder with recordings, or your mods folder.");
            } else if (folder) {
                ImGui::TextDisabled("Pick Data, a mod's folder, or your mod manager's mods folder.");
            } else {
                go = inputText("##name", fileName, "File name", ImGuiInputTextFlags_EnterReturnsTrue);
            }

            ImGui::SameLine(ImGui::GetWindowWidth() - scaled(150));
            go |= ImGui::Button(
                saves ? "Save" : folder ? "Scan"
                : "Open",
                {scaled(66), 0}
            );

            ImGui::SameLine();
            if (ImGui::Button("Cancel", {scaled(66), 0})) {
                open = false;
            }

            if (go && (!fileName.empty() || folder)) {
                std::string full = fromPath(toPath(fileFolder) / toPath(fileName));
                FileMode was = fileMode;
                open = false;

                if (was == FileMode::Save) {
                    saveAs(full);
                } else if (was == FileMode::Share) {
                    std::string error;
                    if (extensionOf(full) != ".bborn") {
                        full += ".bborn";
                    }

                    if (writeFile(full, portableCopy(), error)) {
                        notify("Saved a copy to share. It opens wherever the other player stands.");
                    } else {
                        notify(
                            error,
                            true
                        );
                    }
                } else if (was == FileMode::SoundRoot) {
                    scanSounds(fileFolder);
                } else if (was == FileMode::Sound) {
                    soundForSelected ? giveSound(full) : addSound(full);
                } else if (was == FileMode::LibraryRoot) {
                    startScan(fileFolder);
                } else if (extensionOf(full) == ".bborn" && dirty) {
                    pendingOpen = full;
                    openConfirm = true;
                } else {
                    openAny(full);
                }
            }

            if (!open) {
                ImGui::CloseCurrentPopup();
            }

            ImGui::EndPopup();
        }

        if (!open) {
            fileMode = FileMode::None;
            fileListFor.clear();
        }
    }

    void Editor::doExport() {
        std::string error;
        Skeleton* skeleton = skeletonForGame(error);

        std::vector<std::string> files;
        if (!skeleton || !exportPackage(document, *skeleton, exportOption, settings.exportFolder, files, error)) {
            return notify(error, true);
        }

        settings.modName = exportOption.modName;
        notify("Exported " + std::to_string(files.size()) + " files to " + settings.exportFolder);
    }

    void Editor::popups() {
        if (fileMode != FileMode::None) {
            filePopup();
        }

        centerNextWindow();
        tripPopup();
        unsavedPopup();
        interpolationPopup();
        searchPopup();
        exportPopup();
        renderPopup();
        gettingStartedPopup();
        preferencesPopup();
    }

    void Editor::unsavedPopup() {
        if (openConfirm) {
            openConfirm = false;
            if (dirty) {
                ImGui::OpenPopup("Unsaved changes");
            } else {
                deferred.push_back(
                    [this] {
                        if (pendingOpen == "*new") {
                            host.releaseStage();
                            document = Document{};
                            path.clear();
                            history.clear();
                            scheduler.reset();

                            applyLoaded("New project");
                            openStage();
                        } else {
                            openAny(pendingOpen);
                        }
                    }
                );
            }
        }

        centerNextWindow();
        if (ImGui::BeginPopupModal("Unsaved changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("Save changes to \"%s\" first?", document.name.c_str());
            ImGui::Spacing();
            if (ImGui::Button("Save")) {
                ImGui::CloseCurrentPopup();
                run("save");
            }

            ImGui::SameLine();
            if (ImGui::Button("Discard changes")) {
                ImGui::CloseCurrentPopup();
                dirty = false;
                openConfirm = true;
            }

            ImGui::SameLine();
            if (ImGui::Button("Cancel")) {
                ImGui::CloseCurrentPopup();
            }

            ImGui::EndPopup();
        }
    }

    void Editor::interpolationPopup() {
        if (openInterpolation) {
            openInterpolation = false;
            ImGui::OpenPopup("interp");
        }

        if (ImGui::BeginPopup("interp")) {
            ImGui::TextDisabled("Interpolation");
            if (ImGui::MenuItem("Constant", "holds, then snaps")) {
                setInterpolation(Interpolation::Constant);
            }
            if (ImGui::MenuItem("Linear", "steady speed")) {
                setInterpolation(Interpolation::Linear);
            }
            if (ImGui::MenuItem("Bezier", "eases in and out")) {
                setInterpolation(Interpolation::Bezier);
            }

            ImGui::EndPopup();
        }
    }

    void Editor::searchPopup() {
        if (openSearch) {
            openSearch = false;
            ImGui::OpenPopup("search");
        }

        centerNextWindow();
        ImGui::SetNextWindowSize({scaled(420), scaled(330)});

        if (ImGui::BeginPopup("search")) {
            if (ImGui::IsWindowAppearing()) {
                ImGui::SetKeyboardFocusHere();
            }

            ImGui::SetNextItemWidth(-1);
            bool enter = inputText("##q", search, "What do you want to do?", ImGuiInputTextFlags_EnterReturnsTrue);

            ImGui::BeginChild("hits");
            bool first = true;

            for (auto& operation : keymap.operations) {
                if (lowered(operation.label).find(lowered(search)) == std::string::npos) {
                    continue;
                }

                bool go = ImGui::MenuItem(
                    operation.label.c_str(),
                    Keymap::name(operation.key).c_str(),
                    first
                    ) || (first && enter);

                first = false;
                if (go) {
                    ImGui::CloseCurrentPopup();
                    deferred.push_back(operation.run);
                    break;
                }
            }

            if (first) {
                ImGui::TextDisabled("No command matches.");
            }

            ImGui::EndChild();
            ImGui::EndPopup();
        }
    }

    void Editor::exportPopup() {
        if (openExport) {
            openExport = false;
            ImGui::OpenPopup("Export animation");
        }

        centerNextWindow();
        ImGui::SetNextWindowSize({scaled(500), 0});

        if (ImGui::BeginPopupModal("Export animation", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            auto& options = exportOption;
            int kind = int(options.kind), target = int(options.target);
            ImGui::Combo(
                "Package",
                &kind,
                "HKX file only\0Open Animation Replacer\0FNIS list (also read by Nemesis and Pandora)\0"
            );

            options.kind = PackageKind(kind);
            ImGui::Combo("Game", &target, "Special / Anniversary Edition, VR\0Legendary Edition (2011)\0");

            options.target = HkxTarget(target);
            inputText("Animation name", document.name);
            if (options.kind != PackageKind::Loose) {
                inputText("Mod name", options.modName);
            }

            if (options.kind == PackageKind::OAR) {
                inputText("Submod name", options.submodName);
                ImGui::InputInt("Priority", &options.priority);

                ImGui::Checkbox(
                    "Only for the player",
                    &options.playerOnly
                );
            }

            ImGui::Checkbox(
                "Write root movement as animmotion events (MCO and Animation Motion Revolution)",
                &options.rootMotion
            );

            inputText("Folder", settings.exportFolder);
            ImGui::TextDisabled(
                "Exports %s. Mods can then play it without Blenderborn.",
                document.activeCast >= 0 ? document.activeName().c_str() : "the open animation"
            );

            for (auto& w : checkEvents(document)) {
                ImGui::PushStyleColor(ImGuiCol_Text, kGold);
                ImGui::TextWrapped("%s", w.c_str());

                ImGui::PopStyleColor();
            }

            ImGui::Spacing();
            if (ImGui::Button("Export", {scaled(90), 0})) {
                doExport();
                ImGui::CloseCurrentPopup();
            }

            ImGui::SameLine();
            if (ImGui::Button("Cancel", {scaled(90), 0})) {
                ImGui::CloseCurrentPopup();
            }

            ImGui::EndPopup();
        }
    }

    void Editor::renderPopup() {
        if (openBake) {
            openBake = false;
            filmOption.start = document.start;
            filmOption.end = document.end;
            filmOption.fps = document.fps;

            if (!isHoldChosen) {
                constexpr int kUntilClear = 8;   // frames in which DLSS and TAA gather most of the detail
                filmOption.hold = host.mixesFrames() ? kUntilClear : 0;
            }

            ImGui::OpenPopup("Render film");
        }

        centerNextWindow();
        ImGui::SetNextWindowSize({scaled(480), 0});

        if (ImGui::BeginPopupModal("Render film", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            auto& filmSettings = filmOption;
            if (filming()) {
                ImGui::Text("Frame %d of %d", film.done + 1, film.plan->frames());
                ImGui::ProgressBar(float(film.done) / float(film.plan->frames()), {scaled(440), 0});
                if (!film.png && !film.video.encoder().empty()) {
                    ImGui::TextDisabled("Made by: %s", film.video.encoder().c_str());
                }

                if (film.done > 0) {
                    const std::chrono::duration<float> spent = std::chrono::steady_clock::now() - film.began;
                    const float each = spent.count() / float(film.done);
                    const int left = int(each * float(film.plan->frames() - film.done) + .5f);
                    ImGui::Text("About %d:%02d left", left / 60, left % 60);
                }

                ImGui::TextDisabled("The game draws each frame at full quality, however long that takes.");
                if (ImGui::Button("Stop")) {
                    finishFilm("Stopped. The frames so far were kept.");
                }
            } else {
                ImGui::TextWrapped(
                    "Films the game's own picture, with your lighting, ENB or shaders."
                );
                ImGui::DragInt("First frame", &filmSettings.start);
                ImGui::DragInt("Last frame", &filmSettings.end);
                static const int counts[] = {1, 4, 8, 16, 32, 64};

                int blur = 0;
                for (int i = 0; i < 6; ++i) {
                    if (counts[i] <= filmSettings.samples) {
                        blur = i;
                    }
                }

                if (ImGui::Combo(
                    "Motion blur",
                    &blur,
                    "Off\0Draft, 4 pictures per frame\0Good, 8 pictures\0High, 16 pictures\0Very high, 32 pictures\0Best, 64 pictures\0"
                    )) {
                    filmSettings.samples = counts[blur];
                }

                float angle = filmSettings.shutter * 360;
                if (blur && ImGui::SliderFloat("Shutter", &angle, 10, 360, "%.0f\xC2\xB0")) {
                    filmSettings.shutter = angle / 360;
                }

                isHoldChosen |= ImGui::SliderInt("Hold frames", &filmSettings.hold, 0, 30);
                tip(
                    "The game draws each moment this many times more before the picture is taken. DLSS, FSR and TAA build a sharp picture from several frames, so with them 8 looks much better than 0. It takes longer. Raise it if you still see smears."
                );
                if (filmSettings.hold == 0 && host.mixesFrames()) {
                    ImGui::PushStyleColor(ImGuiCol_Text, kGold);
                    ImGui::TextWrapped(
                        "DLSS, FSR or TAA is on. With 0 hold frames, the film looks softer than the game."
                    );
                    ImGui::PopStyleColor();
                }

                sizePicker();
                int f = filmPng;
                ImGui::Combo("Format", &f, "MP4 video\0PNG frames\0");
                filmPng = f;

                if (!filmPng) {
                    int encoder = settings.filmOnCard;
                    ImGui::Combo("Made by", &encoder, "Processor\0Graphics card\0");
                    settings.filmOnCard = encoder;
                    tip(
                        "The processor makes the smallest files. The graphics card is quicker and leaves the game more memory, but its files are larger. If one does not work, the other is used."
                    );
                }

                if (std::any_of(
                    document.sounds.begin(),
                    document.sounds.end(),
                    [](auto& c) {
                        return !c.text.empty();
                    }
                    )) {
                    ImGui::Checkbox("Subtitles in the picture", &filmSubtitles);
                }

                if (!document.sounds.empty()) {
                    ImGui::TextDisabled(
                        filmPng ? "The sound is saved beside the frames as a WAV file."
                        : "The film gets the sounds on the timeline, not the game's own."
                    );
                }

                inputText("Folder", settings.exportFolder);
                if (document.camera.empty()) {
                    ImGui::TextDisabled("No camera keys yet, so this uses the viewport you last worked in.");
                }

                const std::string file =
                    settings.exportFolder + "/" + fileNameFrom(document.name) + (filmPng ? "_00000.png" : ".mp4");
                if (renderCheck.first != file || ImGui::IsWindowAppearing()) {
                    std::error_code problem;
                    renderCheck = {file, std::filesystem::exists(toPath(file), problem)};
                }

                const int frames = std::max(1, filmSettings.end - filmSettings.start + 1);
                ImGui::TextDisabled("%d frames, %.1f seconds", frames, double(float(frames) / document.fps));
                ImGui::PushStyleColor(ImGuiCol_Text, renderCheck.second ? kGold : kDim);

                ImGui::TextWrapped(
                    "%s %s",
                    renderCheck.second ? "Replaces" : "Saves as",
                    fullPath(file).c_str()
                );

                ImGui::PopStyleColor();
                int gameWidth = 0, gameHeight = 0, width = 0, height = 0;
                host.pictureSize(gameWidth, gameHeight);
                sizeOfFilm(settings.filmHeight, gameWidth, gameHeight, width, height);

                if (const int memory = freeMemory(); memory >= 0 && memory < memoryFor(width, height)) {
                    ImGui::PushStyleColor(ImGuiCol_Text, kGold);
                    ImGui::TextWrapped(
                        "Only %.1f GB of memory is free, which makes everything slow. Close other programs, such as a browser, before a long film.",
                        double(memory) / 1024
                    );

                    ImGui::PopStyleColor();
                }

                if (ImGui::Button("Render", {scaled(90), 0})) {
                    std::string error;
                    filmSettings.end = std::max(filmSettings.start, filmSettings.end);

                    if (!startFilm(
                        filmSettings,
                        settings.exportFolder + "/" + fileNameFrom(document.name),
                        filmPng,
                        error
                        )) {
                        notify(error, true);
                    }
                }

                ImGui::SameLine();
                if (ImGui::Button("Close", {scaled(90), 0})) {
                    ImGui::CloseCurrentPopup();
                }
            }

            ImGui::EndPopup();
        }
    }

    void Editor::gettingStartedPopup() {
        if (openSplash) {
            openSplash = false;
            ImGui::OpenPopup("Getting started");
        }

        centerNextWindow();
        ImGui::SetNextWindowSize({scaled(600), 0});

        if (ImGui::BeginPopupModal("Getting started", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            if (*logo) {
                const float high = scaled(84);
                ImGui::Spacing();
                const ImVec2 at = ImGui::GetCursorScreenPos();

                logo->paint(
                    ImGui::GetWindowDrawList(),
                    {ImGui::GetWindowPos().x + (ImGui::GetWindowWidth() - logo->width(high)) / 2, at.y},
                    high
                );

                ImGui::Dummy({0, high});
                ImGui::Spacing();
            }

            heading("New to animation");
            const char* const steps[] = {
                "Your character is already in the film, and the world is paused.",
                "Click a hand, press G and move the mouse: the arm follows. Click to accept.",
                "Drag the blue playhead to another frame and pose again. Every pose is keyed for you.",
                "Space plays.",
                "Point the view where you like and choose Add > Key the camera.",
                "File > Render film."
            };

            for (int i = 0; i < int(std::size(steps)); ++i) {
                ImGui::TextColored(ImColor(kGold), "%d", i + 1);
                ImGui::SameLine(scaled(28));
                ImGui::TextWrapped("%s", steps[i]);
            }

            heading("Coming from Blender");
            ImGui::TextWrapped(
                "The viewports are the live game. You are always in Pose Mode. G, R, S, axis locks, typed values, I, Alt+I, T, V, Shift+D, numpad views, F3 and Ctrl+Space all do what you expect. The number row stands in for the numpad unless you turn that off in Preferences."
            );
            heading("Coming from modding");
            ImGui::TextWrapped(
                "The Library lists animations from your mods, and every spell effect and model in your load order. A double click uses one. Add > Actor brings anyone nearby into the film. Nothing you do here is written to your save."
            );
            ImGui::Spacing();

            if (ImGui::Button("Show me step by step")) {
                ImGui::CloseCurrentPopup();
                openManual("first-scene.md");
            }

            ImGui::SameLine();
            if (ImGui::Button("Close", {scaled(90), 0})) {
                ImGui::CloseCurrentPopup();
            }

            ImGui::EndPopup();
        }
    }

    void Editor::preferencesPopup() {
        if (openPreferences) {
            openPreferences = false;
            ImGui::OpenPopup("Preferences");
        }

        centerNextWindow();
        ImGui::SetNextWindowSize({scaled(620), scaled(560)}, ImGuiCond_Appearing);

        bool keep = true;
        if (ImGui::BeginPopupModal("Preferences", &keep)) {
            if (ImGui::BeginTabBar("tabs")) {
                if (ImGui::BeginTabItem("General")) {
                    if (ImGui::SliderFloat("Interface size", &settings.uiScale, .75f, 2.5f, "%.2fx");
                        ImGui::IsItemDeactivatedAfterEdit()) {
                        setInterfaceSize(settings.uiScale);
                    }

                    ImGui::Checkbox("Play in every view", &settings.playAll);
                    tip(
                        "Skyrim draws one view at a time. With this, they take turns while you play: three views run at a third of the speed. Without it, only the view under the mouse moves."
                    );
                    ImGui::SliderInt("Settle frames", &settings.settleFrames, 0, 30);
                    tip(
                        "Skyrim draws one camera at a time, so other viewports are stills. This is how long the picture settles before one is kept."
                    );
                    ImGui::Checkbox("Number row works as numpad", &settings.digitsAsNumpad);
                    ImGui::Checkbox("Show hints in the status bar", &settings.hints);
                    ImGui::Checkbox("Show subtitles in the camera view", &settings.subtitles);
                    ImGui::Checkbox("Hear sounds while dragging the playhead", &settings.scrubSound);
                    heading("Replays");
                    ImGui::SliderInt("Longest, in minutes", &settings.replayMinutes, 1, 20);
                    tip(
                        "A replay ends by itself after this time. Long ones with many people take a lot of memory, and make the editor slower."
                    );
                    ImGui::SliderInt("Most people", &settings.replayPeople, 1, 40);
                    tip("The nearest ones are recorded.");
                    ImGui::Checkbox("Record sounds and voices", &settings.replaySounds);

                    if (settings.replaySounds) {
                        float percent = settings.replayVolume * 100;
                        if (ImGui::SliderFloat("Their volume", &percent, 0, 100, "%.0f%%")) {
                            settings.replayVolume = percent / 100;
                        }

                        tip(
                            "For replays recorded from now on. In one you have, drag the volume beside Sounds in the timeline."
                        );
                    }

                    ImGui::TextDisabled(
                        keysInFramework
                        ? "Their keys are in SKSE Menu Framework, under Blenderborn > Replays."
                        : "Their keys are in the Shortcuts tab."
                    );

                    heading("Skyrim");
                    inputText("skeleton.hkx", settings.skeletonPath, "Not set: read from the game");
                    inputText("Animation folder", settings.libraryRoot, "Data or mods folder");
                    ImGui::EndTabItem();
                }

                if (ImGui::BeginTabItem("Shortcuts")) {
                    ImGui::TextDisabled("Click a shortcut, then press the new keys. Esc cancels, Backspace clears.");
                    ImGui::BeginChild("keys", {0, -ImGui::GetFrameHeightWithSpacing()});

                    if (ImGui::BeginTable("k", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                        for (auto& gameKey : gameKeys()) {
                            if (keysInFramework && gameKey.key != &openKey) {
                                continue;
                            }

                            ImGui::TableNextRow();
                            ImGui::TableNextColumn();
                            ImGui::AlignTextToFramePadding();
                            ImGui::TextUnformatted(gameKey.label);
                            ImGui::TableNextColumn();
                            ImGui::TextDisabled("In game");
                            ImGui::TableNextColumn();

                            // Any key may arrive, so the mod captures these itself.
                            if (ImGui::Button(
                                ((gameKey.key->listening() ? "Press keys..." : gameKey.key->name()) + "##"
                                 + gameKey.id).c_str(),
                                {-1, 0}
                                )) {
                                for (auto& choice : gameKeys()) {
                                    choice.key->cancel();
                                }
                                rebinding.clear();
                                gameKey.key->listen();
                            }

                            if (!gameKey.key->problem().empty()) {
                                ImGui::TextWrapped("%s", gameKey.key->problem().c_str());
                            }
                        }

                        const char* where[] = {"Everywhere", "3D Viewport", "Key editors", "Markers"};
                        for (auto& operation : keymap.operations) {
                            ImGui::TableNextRow();
                            ImGui::TableNextColumn();
                            ImGui::AlignTextToFramePadding();
                            ImGui::TextUnformatted(operation.label.c_str());
                            ImGui::TableNextColumn();
                            ImGui::TextDisabled("%s", where[int(operation.context)]);
                            ImGui::TableNextColumn();
                            ImGui::PushID(operation.id.c_str());

                            bool wait = rebinding == operation.id;
                            if (ImGui::Button(
                                wait ? "Press keys..." : operation.key ? Keymap::name(operation.key).c_str()
                                : "None",
                                {-1, 0}
                                )) {
                                rebinding = operation.id;
                                wait = false;
                            }

                            if (wait) {
                                if (ImGuiKeyChord chord = Keymap::pressed()) {
                                    rebinding.clear();
                                    if (chord == ImGuiKey_Backspace) {
                                        operation.key = 0;
                                    } else if (chord != ImGuiKey_Escape) {
                                        const auto keys = gameKeys();
                                        const auto choice = std::find_if(
                                            keys.begin(),
                                            keys.end(),
                                            [&](auto& x) {
                                                return x.key->chord == chord;
                                            }
                                        );

                                        if (choice != keys.end()) {
                                            notify(
                                                "\"" + std::string(choice->label) + "\" already uses "
                                                + Keymap::name(chord),
                                                true
                                            );
                                        } else if (auto* conflict = keymap.conflict(operation, chord)) {
                                            notify(
                                                "\"" + conflict->label + "\" already uses "
                                                + Keymap::name(chord),
                                                true
                                            );
                                        } else {
                                            operation.key = chord;
                                        }
                                    }
                                }
                            }

                            ImGui::PopID();
                        }

                        ImGui::EndTable();
                    }

                    ImGui::EndChild();
                    if (ImGui::Button("Reset all to Blender defaults")) {
                        for (auto& operation : keymap.operations) {
                            operation.key = operation.defaultKey;
                        }

                        for (auto& gameKey : gameKeys()) {
                            gameKey.key->cancel();
                            gameKey.key->chord = gameKey.key->standard;
                        }
                    }

                    ImGui::EndTabItem();
                }

                if (ImGui::BeginTabItem("Add-ons", nullptr, preferencesTab == 2 ? ImGuiTabItemFlags_SetSelected : 0)) {
                    addons->preferences();
                    ImGui::EndTabItem();
                }

                preferencesTab = -1;
                ImGui::EndTabBar();
            }

            if (!keep) {
                saveSettings();
                rebinding.clear();
                openKey.cancel();
                replayKey.cancel();
                markKey.cancel();
            }

            ImGui::EndPopup();
        }
    }
}   // namespace bb
