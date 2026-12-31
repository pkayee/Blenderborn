// The contract with the game. Skyrim draws every picture: the editor only says what should be on stage and
// where the camera is, then shows the frame the game made. skse/ implements this for the real game and
// sim/ for tests.
#pragma once
#include <memory>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "blenderborn/core/view.h"
#include "blenderborn/io/body.h"
#include "face_rig.h"
#include "image.h"
#include "blenderborn/stage/asset_index.h"

namespace bb {
    // Everything the game must show for one frame. Positions are relative to the stage origin.
    struct StageState {
        struct Actor {
            std::string name, ref;
            const Skeleton* skeleton = nullptr;
            Pose pose;   // bone 0 is the actor's place on stage
            std::vector<std::pair<std::string, float>> face;   // slider name and value, 0 to 1
            int armed = -1;   // 1: weapon in hand. -1: as they are
        };
        struct Prop {
            const Shape* shape = nullptr;
            Transform at;
            int part = -1;   // which piece, for shapes made of several
            Look look{};   // right now. Only lights change color, a mesh has its own
        };
        const Document* document = nullptr;
        float frame = 0;
        Camera camera;   // perspective, shake applied
        std::vector<Actor> actors;
        std::vector<Prop> props;   // shapes, models and lights that are visible
        float hour = -1;   // time of day, or -1 to leave the game's
        std::string weather;   // what the game calls it, or empty to leave the game's
        Quat turn;   // on top of the camera, in its own frame: X right, Y up, looking along -Z. See viewTurn()
    };
    // Fills a StageState. `activePose` replaces the active actor's keyed pose, and `moved` replaces props.
    StageState evaluateStage(
        const Document& document,
        float frame,
        const Camera& camera,
        const Pose* activePose = nullptr,
        const std::vector<std::pair<std::string, Transform>>* moved = nullptr
    );

    // How the world's clock runs while a frame is made.
    struct WorldTime {
        enum Mode { Paused,
                    Step,
                    Run } mode = Paused;
        float seconds = 0;   // for Step: cloth, particles and grass advance this much
        bool people = true;   // characters think and move by themselves. False: only grass, wind, water and the like do
    };

    struct ActorInfo {
        std::string ref, name;
        float distance = 0;
    };
    // What the game knows about someone. `object` is its RE::Actor*, for add-ons that work with other mods.
    struct ActorFacts {
        void* object = nullptr;
        uint32_t formId = 0;
        bool child = false;
    };
    // Somewhere in the game world.
    struct Place {
        std::string area;   // the record of the worldspace or interior, "Plugin.esp|0xFormID"
        std::string name;   // as people know it
        Vec3 position;   // of the player's feet
        float heading = 0;   // radians, as Document::stageHeading
    };
    enum class AssetKind { Effect,
                           Model,
                           Person,
                           Weather };
    // Someone who is not here can still be cast, as a copy: "copy:Plugin.esp|0xFormID#2" is the second one of that person.
    inline bool isCopy(const std::string& ref) {
        return ref.starts_with("copy:");
    }

    inline std::string copyRef(const std::string& person, int number) {
        return "copy:" + person + "#" + std::to_string(number);
    }

    // Something a character says in the game. `file` is its recording, below Data. `own`: written for them alone, not for
    // everyone with that voice.
    struct SpokenLine {
        std::string text, file, quest;
        bool own = false;
    };

    // Something to wear, or a whole outfit.
    struct Garment {
        std::string ref, name, plugin;
        uint32_t id = 0, slots = 0;
        bool outfit = false;
    };

    class Host {
    public:
        virtual ~Host() = default;
        virtual std::string status() const = 0;

        // --- pictures
        // Puts the stage in place. The game's next finished frame shows it.
        virtual void showStage(const StageState& stage, WorldTime time) = 0;
        // Keeps the frame the game just finished, before the interface is drawn, as picture `slot`.
        virtual void storeFrame(int slot) = 0;
        struct Picture {
            uint64_t texture = 0;   // ImTextureID
            Projector view;   // the camera it was really taken with, so overlays always line up
        };
        virtual bool picture(int slot, Picture& out) const = 0;
        virtual void dropPicture(int slot) = 0;
        virtual bool readFrame(Image& out) = 0;   // the finished frame as pixels, for video
        virtual bool pictureSize(int& width, int& height) const = 0;   // of that
        // Whether everything in the film is there. False while somebody arrives or changes clothes.
        virtual bool isReady() const {
            return true;
        }

        // Whether each frame is mixed with earlier ones, as TAA, DLSS and FSR do.
        virtual bool mixesFrames() const {
            return false;
        }

        // Gives actors, camera and clock back to the game.
        virtual void releaseStage() = 0;

        // Something the user should know, such as a model that does not load. Each message is returned once.
        virtual std::string takeProblem() {
            return {};
        }

        // The game's own time of day, before a film changes it.
        virtual float hour() const {
            return 12;
        }

        // Whether sound may go to the computer's speakers.
        virtual bool hasSpeakers() const {
            return true;
        }

        // --- casting
        virtual std::vector<ActorInfo> nearbyActors() = 0;   // the player, then whoever is loaded
        // Reads an actor's bones at rest, and its present pose. Bone 0 is its position in the world.
        virtual bool readActor(const std::string& ref, Skeleton& skeleton, Pose& now) = 0;
        // Makes sure that exactly these copies of people exist, beside the player. Called every frame. False while any is
        // still on its way. Time may run until it has arrived. They are never saved.
        virtual bool keepCopies(const std::vector<std::string>& refs) = 0;
        // Where the eyes, mouth and brows are, along the head bone's own axes. False for those without a face.
        virtual bool faceMarks(const std::string& ref, FaceMarks& out) const = 0;
        // The first solid thing between two points of the world, if any. Actors do not count.
        virtual bool hit(Vec3 from, Vec3 to, Vec3& at) const = 0;
        virtual Place place() const = 0;
        // Takes the player to another place, for real and with a loading screen, once the interface has closed. False
        // if there is no such place in this game.
        virtual bool travel(const Place&) {
            return false;
        }

        // Reads a file the way the game does: loose files first, then archives. `path` is relative to Data.
        virtual bool readGameFile(const std::string& path, std::string& out) = 0;
        virtual BodyFiles bodyFiles(const std::string& actorRef) const = 0;

        // --- the player's own load order as an asset library
        // All effects or all models. Takes a moment, so keep it while it is needed.
        virtual std::shared_ptr<const AssetIndex> assetIndex(AssetKind kind) = 0;
        virtual std::vector<GameAsset> findAssets(AssetKind kind, const std::string& filter, size_t limit) = 0;

        // Everything an actor can say. Call every frame: each adds a few lines, and `done` goes to 1. True at the end.
        // `restart`: from the beginning.
        virtual bool findLines(const std::string& ref, bool restart, std::vector<SpokenLine>& out, float& done) = 0;
        // Changes when plugins are added, removed or moved, and what was found in them may be out of date.
        virtual std::string loadOrder() const = 0;

        // --- moments
        virtual void playEffect(const std::string& actorRef, const VfxEvent& effect, float seconds) = 0;
        virtual void stopEffects() {}   // takes away every effect played so far

        virtual void sendEvent(const std::string& actorRef, const std::string& event) = 0;

        // Records whatever the game itself plays on an actor, so any framework's animation can be captured.
        struct RecordOf {
            std::string ref;
            Skeleton skeleton;
        };
        virtual void startRecording(const std::vector<RecordOf>& who) = 0;
        virtual std::vector<std::vector<Pose>> stopRecording(float& fps) = 0;   // in the same order
        virtual size_t recordedFrames() const = 0;

        // --- for add-ons
        virtual bool sendMessage(const std::string& plugin, uint32_t type, void* data, uint32_t size) = 0;
        virtual bool garment(const std::string& ref, uint32_t id, Garment& out) = 0;   // by ref, or by id if that is empty
        virtual std::vector<Garment> worn(const std::string& actorRef) = 0;
        // Null: their own clothes. Undone when Blenderborn closes, and before the game saves. Never for children.
        virtual bool dress(const std::string& actorRef, const std::vector<std::string>* items) = 0;
        virtual ActorFacts facts(const std::string& ref) = 0;
        virtual void writeLog(const std::string&) {}   // for bug reports

        virtual void later(std::function<void()> action) = 0;   // on the game's own thread, soon
    };
}   // namespace bb
