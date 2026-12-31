// Skyrim as a film set. Implements Host with the live game: its actors, scene graph, camera, clock and
// finished frames. Nothing is left behind in a save, see beforeSave().
#pragma once
#include <optional>

#include "pch.h"

#include <functional>
#include <map>
#include <set>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

#include "blenderborn/stage/host.h"
#include "camera.h"
#include "convert.h"
#include "frames.h"
#include "lines.h"
#include "rig.h"
#include "set.h"
#include "wardrobe.h"

namespace bb {
    struct EngineNodes {
        using Node = RE::NiAVObject;
        using Strong = RE::NiPointer<Node>;
        static Strong keep(Node* node) {
            return Strong(node);
        }

        static Node* get(const Strong& strong) {
            return strong.get();
        }

        static Node* parent(Node* node) {
            return node->parent;
        }

        static Node* find(Node* root, const std::string& name) {
            return root->GetObjectByName(RE::BSFixedString(name));
        }

        static Transform local(Node* node) {
            return fromNi(node->local);
        }

        static Transform world(Node* node) {
            return fromNi(node->world);
        }

        static void setLocal(Node* node, const Transform& transform) {
            toNi(transform, node->local);
        }

        template <class F>
        static void children(Node* parent, F&& action) {
            if (auto* node = parent->AsNode()) {
                for (auto& child : node->GetChildren()) {
                    if (child) {
                        action(child.get());
                    }
                }
            }
        }

        static void refresh(Node* root) {
            RE::NiUpdateData update;
            root->Update(update);
        }
    };

    class GameHost final : public Host {
    public:
        static GameHost& get();
        static void install();   // hooks actor updates; call once, after kDataLoaded
        void setOpen(bool on) {
            if (open_ = on; !on) {
                wardrobe_.giveBack(false);
            }
        }

        static void tick();   // on every frame, also while closed
        static void forgetCopies();   // another save is about to be loaded, which removes everybody
        // What the sky is doing now. Empty indoors.
        static GameAsset weatherNow();
        void beforeSave();   // puts back what a save would remember, the next frame changes it again

        std::string status() const override;
        void showStage(const StageState& stage, WorldTime time) override;
        void storeFrame(int slot) override;
        bool picture(int slot, Picture& out) const override {
            return frames_.picture(slot, out);
        }

        void dropPicture(int slot) override {
            frames_.drop(slot);
        }

        bool pictureSize(int& width, int& height) const override;
        bool mixesFrames() const override;
        bool isReady() const override {
            return !arriving_ && settle_ == 0;
        }

        bool readFrame(Image& out) override {
            return frames_.read(out);
        }

        void releaseStage() override;
        std::vector<ActorInfo> nearbyActors() override;
        bool readActor(const std::string& ref, Skeleton& skeleton, Pose& now) override;
        bool keepCopies(const std::vector<std::string>& refs) override;
        bool faceMarks(const std::string& ref, FaceMarks& out) const override;
        bool hit(Vec3 from, Vec3 to, Vec3& at) const override;
        Place place() const override;
        bool travel(const Place& destination) override;
        // A trip starts when the interface has closed, and goes on over many frames.
        enum class Trip { None,
                          Going,
                          Arrived,
                          Failed };
        Trip continueTrip(float seconds);
        void cancelTrip() {
            travel_.reset();
        }

        float hour() const override;
        bool readGameFile(const std::string& path, std::string& out) override;
        BodyFiles bodyFiles(const std::string& ref) const override;
        std::shared_ptr<const AssetIndex> assetIndex(AssetKind kind) override;
        std::vector<GameAsset> findAssets(AssetKind kind, const std::string& filter, size_t limit) override;
        bool findLines(const std::string& ref, bool restart, std::vector<SpokenLine>& out, float& done) override {
            return lines_.step(ref, restart, find(ref).get(), out, done);
        }

        std::string loadOrder() const override;
        void playEffect(const std::string& ref, const VfxEvent& effect, float seconds) override;
        void stopEffects() override;
        std::string takeProblem() override {
            return std::exchange(set_.problem, {});
        }

        void sendEvent(const std::string& ref, const std::string& event) override;
        void startRecording(const std::vector<RecordOf>& who) override;
        std::vector<std::vector<Pose>> stopRecording(float& fps) override;
        bool sendMessage(const std::string& plugin, uint32_t type, void* data, uint32_t size) override {
            return SKSE::GetMessagingInterface()->Dispatch(type, data, size, plugin.c_str());
        }

        bool garment(const std::string& ref, uint32_t id, Garment& out) override;
        std::vector<Garment> worn(const std::string& ref) override;
        bool dress(const std::string& ref, const std::vector<std::string>* items) override;
        ActorFacts facts(const std::string& ref) override;
        void writeLog(const std::string& text) override {
            SKSE::log::warn("{}", text);
        }

        void later(std::function<void()> action) override;
        size_t recordedFrames() const override;

        // Runs right after the game has moved and animated an actor, so what we set is what gets drawn.
        void afterUpdate(RE::Actor* actor, float delta);
        // Runs just before the game draws. While time stands still, puts right what other mods moved since.
        void beforeDraw();
        void leanCamera(RE::NiQuaternion& quaternion) const {
            if (open_) {
                camera_.lean(quaternion);
            }
        }

    private:
        struct Performer {
            Rig<EngineNodes> rig;
            Pose pose;
            std::vector<std::pair<std::string, float>> face;
            bool seen = false;
        };
        static RE::NiPointer<RE::Actor> find(const std::string& ref);
        // The actor's current 3D, bound to the rig. Null while it has none.
        static RE::NiAVObject* prepare(RE::Actor* actor, Performer& performer, bool held);
        void perform(RE::Actor* actor, Performer& performer);
        void clock(WorldTime time);

        LineFinder lines_;
        Wardrobe wardrobe_;
        int settle_ = 0;   // frames the world still has to run, for new clothes to be loaded and put on
        mutable std::mutex lock_;
        std::unordered_map<RE::FormID, Performer> cast_;
        Transform stage_;   // stage space to world space
        CameraRig camera_;
        Frames frames_;
        Set set_;
        struct Played {
            RE::ObjectRefHandle target;
            const void* form;
            std::set<const void*> before;
        };
        std::vector<Played> played_;
        static void eachEffect(const Played& played, const std::function<void(RE::ReferenceEffect*)>& action);
        std::map<std::string, bool> armed_;   // who was told to draw or put away a weapon, and whether they had it out
        // The trip under way, if any.
        struct Travel {
            Place destination;
            RE::TESForm* area = nullptr;   // a worldspace or an interior cell
            float seconds = 0;   // since it began
            int settled = 0;   // frames since everything was loaded
            bool started = false;
        };
        std::optional<Travel> travel_;
        static void leaveFor(RE::TESForm* area, const RE::NiPoint3& position);
        bool open_ = false, live_ = false;
        bool held_ = false;   // time stands still, by our doing
        float savedHour_ = -1;
        float shownHour_ = -1;   // what the sky was last told
        int skyWait_ = 0;   // frames the world still has to run for the sky to follow
        // Weather. Everything is put back when Blenderborn closes, and before a save.
        void showSky(const StageState& stage, bool paused);
        void giveSkyBack();
        std::string weatherName_;
        RE::TESWeather* weather_ = nullptr, * oldWeather_ = nullptr;
        bool weatherHeld_ = false, oldForced_ = false;
        int weatherAgain_ = 0;
        // Characters wait while the rest of the world moves: the game's own "toggle AI", as in the console.
        void letPeopleLive(bool on);
        bool peopleWait_ = false, waitedAlready_ = false;
        // Copies of people from elsewhere. Made and removed on the game's thread.
        struct Copy {
            RE::ActorHandle actor;
            RE::NiPointer<RE::Actor> held;   // so that nobody else deletes them during the film
            RE::NiPointer<RE::NiAVObject> body;   // what is seen of them
            int frames = 0, loaded = 0;
            int lost = 0;   // how often they went missing
            bool failed = false;
        };
        static void make(const std::string& ref, int place);
        // Taking one away needs several frames. The game disables people later, in a task of its own, and crashes if they
        // have been deleted by then, or while their movement is not set up, as right after a pause. So they are hidden at
        // once, disabled when they have lived for a while, and deleted when the game is done with them.
        struct Leaver {
            RE::ActorHandle actor;
            std::string person;
            RE::NiPointer<RE::Actor> held;
            RE::NiPointer<RE::NiAVObject> body;
            int lived = 0, frames = 0;
            bool disabled = false;
        };
        static void lose(const std::string& ref, Copy& copy, const char* why);
        static void leave(const std::string& ref, const Copy& copy);
        static void seeOut();
        static inline std::vector<Leaver> leaving_;
        static inline std::mutex copyLock_;
        static inline std::map<std::string, Copy> copies_;
        bool arriving_ = false;
        // recording
        struct Take {
            RE::FormID id = 0;
            Performer body;
            float clock = 0;
            std::vector<Pose> poses;
        };
        std::vector<Take> takes_;
        Take* takeOf(RE::FormID id) {
            for (auto& take : takes_) {
                if (take.id && take.id == id) {
                    return &take;
                }
            }

            return nullptr;
        }
    };
}   // namespace bb
