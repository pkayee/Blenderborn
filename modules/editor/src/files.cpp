// Opening and saving films, and the settings.
#include "blenderborn/editor/editor.h"

#include <filesystem>
#include <utility>

#include "blenderborn/io/json.h"
#include "blenderborn/io/project.h"
#include "blenderborn/core/text.h"
#include "each_key.h"
#include "manual.h"
#include "ui.h"

namespace bb {
    using namespace ui;

    // The bone order of the game's animation files. Read from the game itself unless you chose another file.
    Skeleton* Editor::skeletonForGame(std::string& error) {
        const bool own = !settings.skeletonPath.empty();
        const bool asksGame = !own && document.activeCast >= 0;
        const BodyFiles files =
            asksGame ? host.bodyFiles(document.cast[size_t(document.activeCast)].ref) : BodyFiles{};
        if (!own && files.model.empty() && files.project.empty()) {
            return &document.skeleton;
        }

        const std::string from = settings.skeletonPath + "|" + files.model + "|" + files.project;
        if (gameSkeletonFrom != from) {
            std::string b, found;
            Skeleton skeleton;

            if (own ? !readFile(settings.skeletonPath, b, error) || !readHkxSkeleton(b, skeleton, error)
                : !findAnimationSkeleton(
                    files,
                    [this](auto& p, auto& o) { return host.readGameFile(p, o); },
                    skeleton,
                    found,
                    error
                )) {
                return nullptr;
            }

            gameSkeleton = skeleton;
            gameSkeletonFrom = from;
        }

        return &gameSkeleton;
    }

    void Editor::applyLoaded(const std::string& what) {
        pending.clear();
        pendingShapes.clear();
        std::erase_if(selected, [&](auto& b) { return document.skeleton.find(b) < 0; });

        if (document.skeleton.find(active) < 0) {
            active.clear();
        }

        current = float(document.start);
        playing = false;
        ++revision;

        std::function<void(Area&)> fit = [&](Area& area) {
            if (area.leaf) {
                area.keys.fit = true;
            } else {
                fit(*area.a);
                fit(*area.b);
            }
        };

        fit(*root);
        notify(what);
    }

    bool Editor::openAny(const std::string& file) {
        std::string bytes, error, extension = extensionOf(file), name = fromPath(toPath(file).stem());
        auto fail = [&] { notify(error, true); return false; };
        if (extension == ".blend") {
            error =
                "Blenderborn cannot read .blend files directly. In Blender's Scripting tab run tools/blender/export_blenderborn.py, then open the .bbjson it writes. FBX works too.";

            return fail();
        }

        // A path starting with meshes/ means the game's own files, archives included.
        if (file.starts_with("meshes/") || file.starts_with("meshes\\") ? !host.readGameFile(
            file,
            bytes
            ) && (error = "The game could not find " + file, true) : !readFile(file, bytes, error)) {
            return fail();
        }

        if (extension == ".bborn") {
            Document film;
            if (!loadProject(bytes, film, error)) {
                return fail();
            }

            host.releaseStage();
            document = std::move(film);
            history.clear();
            path = file;
            dirty = false;
            scheduler.reset();
            bank.forgetUnused();
            std::erase(settings.recent, file);
            settings.recent.insert(settings.recent.begin(), file);

            if (settings.recent.size() > 10) {
                settings.recent.resize(10);
            }

            applyLoaded("Opened " + name);
            if (document.portable) {
                // Placed here, it is no longer the file it came from. Saving asks for a name, so the original stays.
                if (playHere()) {
                    path.clear();

                    notify(
                        "The film starts where you stand. File > Move the film to where I stand brings it along if you go elsewhere."
                    );
                }

                openWorkspace("Film");
            } else if (filmIsElsewhere()) {
                offerTrip = true;
            } else {
                noteWhoIsMissing();
            }

            addons->emit(BB_ON_PROJECT_OPENED);
            return true;
        }

        if (isSoundFile(file)) {
            return addSound(file);
        }

        if (extension == ".obj") {
            auto meshData = std::make_shared<MeshData>();
            if (!importObj(bytes, *meshData, error)) {
                return fail();
            }

            edit("Import OBJ");
            Shape shape;
            shape.kind = ShapeKind::Mesh;
            shape.name = name;
            shape.mesh = meshData;

            for (int n = 2; document.shapeIndex(shape.name) >= 0; ++n) {
                shape.name = name + " " + std::to_string(n);
            }

            Vec3 low{1e9f, 1e9f, 1e9f}, high = -low;
            for (auto& v : meshData->positions) {
                for (int i = 0; i < 3; ++i) {
                    low[i] = std::min(low[i], v[i]);
                    high[i] = std::max(high[i], v[i]);
                }
            }

            float size = std::max({high.x - low.x, high.y - low.y, high.z - low.z, 1e-6f});
            if (size < 8 || size > 1000) {
                shape.base.scale = Vec3{1, 1, 1} *(64 / size);   // files in meters or millimeters
            }

            document.shapes.push_back(shape);
            activeShape = shape.name;
            selected.clear();
            active.clear();
            notify("Imported " + shape.name + ", " + std::to_string(meshData->indices.size() / 3) + " triangles");

            return true;
        }

        SampledClip clip;
        if (extension == ".hkx") {
            HkxInfo info;
            if (!inspectHkx(bytes, info, error)) {
                return fail();
            }

            if (info.hasSkeleton && !info.hasAnimation) {
                Skeleton skeleton;
                if (!readHkxSkeleton(bytes, skeleton, error)) {
                    return fail();
                }

                settings.skeletonPath = file;
                notify(
                    "Animation files will use this skeleton, with " + std::to_string(skeleton.bones.size())
                    + " bones"
                );

                return true;
            }

            if (info.isBehavior) {
                error = "This is a behavior graph (" + std::to_string(info.classes.size())
                    +
                    " objects), which holds no poses. Open the animation files it refers to. Nemesis, Pandora or FNIS edit the graph itself.";

                return fail();
            }

            Skeleton* skeleton = skeletonForGame(error);
            if (!skeleton || !readHkxAnimation(bytes, *skeleton, clip, error)) {
                return fail();
            }

            edit("Load animation");
            if (document.cast.empty()) {
                document.skeleton = *skeleton;
            }
        } else if (extension == ".fbx") {
            if (!importFbx(bytes, clip, error)) {
                return fail();
            }
            edit("Import FBX");
        } else if (extension == ".bbjson" || extension == ".json") {
            if (!importBlenderJson(bytes, clip, error)) {
                return fail();
            }
            edit("Import Blender action");
        } else {
            error = "Blenderborn does not know the file type \"" + extension + "\".";
            return fail();
        }

        if (extension == ".hkx" || clip.name.empty()) {
            clip.name = name;
        }

        int common = applyClip(clip, document);
        if (!common) {
            history.undo(document);

            error = "None of this file's bone names match the skeleton in use (its first bone is \""
                + clip.skeleton.bones[0].name + "\"). Rename them to Skyrim, Blender or Mixamo names.";
            return fail();
        }

        applyLoaded(
            "Imported " + document.name + ", " + std::to_string(clip.frames.size()) + " frames, "
            + std::to_string(common) + " matching bones"
        );

        return true;
    }

    bool Editor::saveAs(const std::string& p0) {
        std::string file = extensionOf(p0) == ".bborn" ? p0 : p0 + ".bborn", error;
        addons->emit(BB_ON_PROJECT_SAVING);
        if (!writeFile(file, saveProject(document), error)) {
            notify(error, true);
            return false;
        }

        path = file;
        dirty = false;
        std::erase(settings.recent, file);
        settings.recent.insert(settings.recent.begin(), file);
        notify("Saved " + fromPath(toPath(file).filename()));

        return true;
    }

    void Editor::loadSettings() {
        std::string b, e;
        Json json;
        if (!readFile(configFolder + "/settings.json", b, e) || !Json::parse(b, json, e)) {
            return;
        }

        Settings& loaded = settings;
        loaded.skeletonPath = json["skeleton"].asText();
        loaded.libraryRoot = json["library"].asText();

        loaded.exportFolder = json["exportFolder"].asText(loaded.exportFolder);
        loaded.modName = json["modName"].asText(loaded.modName);
        loaded.soundRoot = json["sounds"].asText();
        loaded.subtitles = json["subtitles"].asBool(true);
        loaded.scrubSound = json["scrubSound"].asBool(true);
        loaded.filmOnCard = json["filmOnCard"].asBool(false);
        loaded.playAll = json["playAll"].asBool(false);
        loaded.filmHeight = std::clamp(int(json["filmHeight"].asNumber(0)), 0, 4320);
        loaded.filmDetailed = json["filmDetailed"].asBool(true);

        loaded.faceShift = {0, json["faceForward"].asFloat(0), json["faceUp"].asFloat(0)};

        loaded.faceSize = std::clamp(json["faceSize"].asFloat(1), .3f, 3.f);
        loaded.uiScale = std::clamp(json["uiScale"].asFloat(1), .6f, 3.f);
        loaded.settleFrames = std::clamp(json["settleFrames"].asInteger(4), 0, 60);

        loaded.world = std::clamp(json["world"].asInteger(json["worldRuns"].asBool() ? 1 : 0), 0, 2);
        for (auto& gameKey : gameKeys()) {
            if (auto chord = Keymap::parse(json[gameKey.id].asText())) {
                gameKey.key->chord = chord;
            }
        }

        loaded.replayMinutes = std::clamp(json["replayMinutes"].asInteger(loaded.replayMinutes), 1, 20);

        loaded.replayPeople = std::clamp(json["replayPeople"].asInteger(loaded.replayPeople), 1, 40);

        loaded.replaySounds = json["replaySounds"].asBool(true);
        loaded.replayVolume = std::clamp(
            json["replayVolume"].asFloat(loaded.replayVolume),
            0.f,
            1.f
        );

        loaded.digitsAsNumpad = json["digitsAsNumpad"].asBool(true);
        loaded.autoKey = json["autoKey"].asBool(true);

        loaded.autoIK = json["autoIK"].asBool(true);
        loaded.hints = json["hints"].asBool(true);
        for (auto& item : json["recent"].items()) {
            loaded.recent.push_back(item.asText());
        }

        for (auto& [id, v] : json["keys"].members()) {
            if (auto* operation = keymap.find(id)) {
                operation->key = Keymap::parse(v.asText());
            } else {
                savedKeys[id] = v.asText();
            }
        }

        for (auto& item : json["addons"].items()) {
            loaded.addons.push_back(item.asText());
        }

        for (auto& [id, d] : json["addonData"].members()) {
            for (auto& [k, v] : d.members()) {
                loaded.addonData[id][k] = v.asText();
            }
        }
    }

    void Editor::setInterfaceSize(float scale) {
        settings.uiScale = std::clamp(scale, .6f, 3.f);
        restyle = true;
    }

    void Editor::saveSettings() {
        const Settings& current = settings;
        Json json = Json::array(), item = Json::object();
        for (auto& x : current.recent) {
            json.push(x);
        }

        for (auto& operation : keymap.operations) {
            if (operation.key != operation.defaultKey) {
                item.set(operation.id, Keymap::name(operation.key));   // only what you changed
            }
        }

        for (auto& [id, key] : savedKeys) {
            if (!keymap.find(id)) {
                item.set(id, key);
            }
        }

        Json on = Json::array(), data = Json::object();
        for (auto& x : current.addons) {
            on.push(x);
        }

        for (auto& [id, d] : current.addonData) {
            Json one = Json::object();
            for (auto& [a, v] : d) {
                one.set(a, v);
            }
            data.set(id, one);
        }

        Json root = Json::object().set("skeleton", current.skeletonPath).set(
            "library",
            current.libraryRoot
        ).set(
            "exportFolder",
            current.exportFolder
        ).set("modName", current.modName);

        root.set("addons", on).set("addonData", data).set("sounds", current.soundRoot).set(
            "subtitles",
            current.subtitles
        ).set(
            "filmOnCard",
            current.filmOnCard
        ).set("playAll", current.playAll).set("filmHeight", double(current.filmHeight)).set(
            "filmDetailed",
            current.filmDetailed
        ).set(
            "scrubSound",
            current.scrubSound
        ).set("faceForward", current.faceShift.y).set("faceUp", current.faceShift.z).set(
            "faceSize",
            current.faceSize
        );

        for (auto& gameKey : gameKeys()) {
            root.set(gameKey.id, gameKey.key->name());
        }

        root.set("replayMinutes", current.replayMinutes).set("replayPeople", current.replayPeople).set(
            "replaySounds",
            current.replaySounds
        ).set("replayVolume", current.replayVolume);

        root.set("uiScale", current.uiScale).set("settleFrames", current.settleFrames).set(
            "world",
            current.world
        ).set(
            "digitsAsNumpad",
            current.digitsAsNumpad
        ).set("autoKey", current.autoKey).set("autoIK", current.autoIK).set(
            "hints",
            current.hints
        ).set("recent", json).set("keys", item);

        std::string e;
        writeFile(configFolder + "/settings.json", root.dump(true), e);
    }
}   // namespace bb
