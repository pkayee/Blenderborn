// The project: everything a user can edit, and how it evaluates at a given frame.
// A Document is a plain value. Undo is a stack of Documents and evaluation never changes one.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "skeleton.h"

namespace bb {
    enum class Interpolation { Constant,
                               Linear,
                               Bezier };
    enum class Handle { Auto,
                        Free };   // Auto handles are recomputed to give smooth, non-overshooting curves

    struct Key {
        float frame = 0, value = 0;
        Interpolation interpolation = Interpolation::Bezier;   // shape of the segment that STARTS at this key, as in Blender
        Handle handle = Handle::Auto;
        float leftX = -1, leftY = 0, rightX = 1, rightY = 0;   // handle offsets from the key
        bool selected = false;   // editor state: part of undo, never saved
    };

    struct FCurve {
        std::vector<Key> keys;   // sorted, one key per frame
        float evaluate(float frame, float fallback) const;
        int find(float frame) const;   // index of the key on this frame, or -1
        Key& set(float frame, float value, Interpolation interpolation = Interpolation::Bezier);
        void sortAndMerge();   // later duplicates win
        void updateHandles();
    };

    // Channel order inside a Track.
    enum Channel { LocX,
                   LocY,
                   LocZ,
                   RotW,
                   RotX,
                   RotY,
                   RotZ,
                   SclX,
                   SclY,
                   SclZ,
                   ChannelCount };
    extern const char* const kChannelNames[ChannelCount];

    struct Track {
        // What the keys drive. For actor tracks: a bone name, or "face:<slider>". For stage tracks (isShape):
        // a prop or light name, or "world:hour" for the time of day. Sliders use only the first curve.
        std::string target;
        bool isShape = false;
        std::array<FCurve, ChannelCount> curves;
        bool empty() const;
        Transform evaluate(float frame, const Transform& rest) const;
        std::vector<float> keyFrames() const;   // sorted, unique
    };

    struct MeshData {
        std::vector<Vec3> positions;
        std::vector<uint32_t> indices;   // triangles
    };
    // Everything on stage that is not an actor. Model is any mesh the game can load.
    enum class ShapeKind { Box,
                           Plane,
                           Sphere,
                           Cylinder,
                           Mesh,
                           Model,
                           Light,
                           Rope };
    struct Shape {
        std::string name;
        ShapeKind kind = ShapeKind::Box;
        Transform base;   // used until the shape has keys
        Vec3 color{.55f, .58f, .62f};
        std::string attachBone;   // empty = the stage itself
        std::string attachActor;   // cast member the bone belongs to
        std::string model;   // Model: path below Data/meshes
        float intensity = 1.5f;   // Light: brightness. The radius is the X scale
        // Rope: hangs from the shape's own place to this bone, or straight down while there is none. The X scale is how
        // thick it is and the Z scale how long, so a rope longer than the gap sags. Keying X to 0 hides it.
        std::string ropeActor, ropeBone;
        std::shared_ptr<const MeshData> mesh;   // for ShapeKind::Mesh
        bool visible = true;
        Vec3 low, high;   // Model: the box around it, as the game's records give it. Equal when they do not
        // The box around it, before its own transform.
        void bounds(Vec3& from, Vec3& to) const;
    };

    // The game can only scale a mesh evenly, so a rope is a chain of short pieces of one size.
    constexpr int kRopeParts = 48;
    inline float ropePart(const Shape& shape) {
        return shape.base.scale.z / kRopeParts * 1.12f;
    }   // they overlap a little

    // Where each piece goes between two points, in the units of the base scale.
    std::vector<Transform> ropeParts(const Shape& shape, const Transform& from, const Vec3* to);

    // What a prop or light looks like at one moment. Keys for it are on a stage track called "look:<name>", on the
    // first five curves.
    struct Look {
        float brightness = 1;
        Vec3 color{1, 1, 1};
        float shown = 1;
    };
    enum LookChannel { LookBrightness,
                       LookRed,
                       LookGreen,
                       LookBlue,
                       LookShown,
                       LookChannels };

    enum class MarkerKind { Note,
                            Event,
                            Weather };   // Note: text for humans. Event: exported as an HKX annotation. Weather: from here on
    struct Marker {
        float frame = 0;
        std::string text;
        MarkerKind kind = MarkerKind::Note;
        bool selected = false;
        std::string source{};   // Weather: which one, "Plugin.esp|0xFormID"
    };

    enum class VfxKind { Fire,
                         Frost,
                         Shock,
                         Heal,
                         Ward,
                         Slash,
                         Shout };
    extern const char* const kVfxNames[];
    struct VfxEvent {
        float frame = 0, duration = 20;
        VfxKind kind = VfxKind::Fire;   // category, and the stand-in's look in tests
        std::string bone = "WEAPON";
        std::string source;   // what plays: "Skyrim.esm|0x12FCD", an editor ID, or an animation event
        std::string actor;   // cast member it plays on
        float scale = 1;
        bool selected = false;
        std::string name{};   // what the library calls it
        bool muted = false;   // stays on the timeline, but does not play
        std::string label() const;   // for the timeline
    };

    // A voice line, sound effect or piece of music. Without a file it is a line still to be recorded: it shows as
    // a subtitle and moves the mouth, so a scene can be timed before anyone has spoken it.
    struct SoundCue {
        float frame = 0;
        std::string file;   // key into Document::soundFiles, or empty
        std::string text;   // what is said, for the subtitle and the shape of the mouth
        std::string actor;   // the cast member who says it, or empty for music and everything around the scene
        float volume = 1;
        float skip = 0;   // seconds left out at the start of the file
        float length = 0;   // seconds. 0 = not known yet, see seconds()
        float fadeIn = 0, fadeOut = 0;   // seconds
        bool lips = true;   // move the speaker's mouth
        bool selected = false;
        bool muted = false;   // stays on the timeline, but is not heard
        float seconds() const {
            return length > 0 ? length : std::max(1.f, float(text.size()) / 14.f);
        }   // a calm speaking rate
    };
    // A sound file as it was on disk. It travels inside the project, so a shared film never misses one.
    struct SoundFile {
        std::shared_ptr<const std::string> bytes;
        std::shared_ptr<const std::vector<uint8_t>> loudness;   // kLoudnessRate values per second, worked out after loading
    };
    constexpr float kLoudnessRate = 50;

    struct Camera {
        Vec3 target{0, 0, 68};
        float yaw = 35, pitch = 12, distance = 260, fov = 40;   // degrees, units
        bool ortho = false;   // viewports only: a long lens from far away, see physical()
        float shake = 0;   // handheld movement, in degrees
        float roll = 0;   // tilts the picture, in degrees. Positive leans the camera to the left
        Quat rotation() const;   // camera looks down -Z of this frame, +Y is up
        Vec3 eye() const;
        // The game draws perspective only. Flat views become an 8 degree lens moved back to frame the same area.
        Camera physical() const;
        Camera shaken(float frame) const;
    };
    struct CameraKey {
        float frame = 0;
        Camera camera;
        bool cut = false;   // jump here instead of moving here from the previous key
        bool selected = false;
        bool straight = false;   // even speed to the next key, for recorded cameras. Else it starts and stops softly
    };

    // On an actor's track of this name, a value above 0 means that they have their weapon out.
    constexpr const char* kArmedTrack = "state:armed";

    // The tracks of someone nobody is working on. Copies share them, so an undo step of a film with many people costs only
    // the one who changed.
    class TrackList {
    public:
        TrackList() = default;
        TrackList(std::vector<Track> tracks)
            : list_(tracks.empty() ? nullptr : std::make_shared<const std::vector<Track>>(std::move(tracks))) {}

        const std::vector<Track>& get() const {
            static const std::vector<Track> none;
            return list_ ? *list_ : none;
        }

        operator const std::vector<Track>&() const { return get(); }
        auto begin() const {
            return get().begin();
        }

        auto end() const {
            return get().end();
        }

        void clear() {
            list_ = nullptr;
        }

    private:
        std::shared_ptr<const std::vector<Track>> list_;
    };

    // An actor in the film. The active one's skeleton and tracks live in the Document itself, where the editor
    // works on them, and are swapped back here by activate().
    struct CastMember {
        std::string name;
        std::string ref;   // "player" or "Plugin.esp|0xFormID": a reference in the game world
        Skeleton skeleton;
        TrackList tracks;
        std::string person{};   // whoever plays it, when `name` is a role
    };

    struct Document {
        std::string name = "Untitled";
        std::string author;
        float fps = 30;
        int start = 0, end = 60;
        bool loop = true;
        Skeleton skeleton = makeHumanoid();
        std::vector<Track> tracks;
        std::vector<Shape> shapes;
        std::vector<Marker> markers;
        std::vector<VfxEvent> vfx;
        std::vector<CameraKey> camera;   // the render camera; empty = default Camera
        std::vector<SoundCue> sounds;
        std::map<std::string, SoundFile> soundFiles;   // by file name
        std::vector<CastMember> cast;
        int activeCast = -1;
        // Where the set stands in the game world. Everything above is relative to this.
        std::string stagePlace;   // the game's record of the area, "Plugin.esp|0xFormID". Empty in films from before 0.8
        std::string stageName;
        Vec3 stageOrigin;
        float stageHeading = 0;   // radians
        bool portable = false;   // not set up anywhere yet: opening it puts it where the player stands
        std::map<std::string, std::map<std::string, std::string>> addonData;   // what add-ons keep in this film
        // Chunks written by a newer Blenderborn. Kept untouched and written back on save.
        std::vector<std::pair<std::string, std::string>> unknownChunks;

        Track* track(const std::string& target, bool shape = false);
        const Track* track(const std::string& target, bool shape = false) const;
        Track& ensureTrack(const std::string& target, bool shape = false);
        int shapeIndex(const std::string& name) const;

        Pose evaluatePose(float frame) const;   // the active actor
        // Any cast member, in stage space. Empty when there is no such actor.
        Pose actorPose(const std::string& name, float frame) const;
        const Skeleton* actorSkeleton(const std::string& name) const;
        const std::vector<Track>& actorTracks(size_t i) const {
            return int(i) == activeCast ? tracks : cast[i].tracks.get();
        }

        void activate(int castIndex);
        std::string activeName() const {
            return activeCast < 0 ? "" : cast[size_t(activeCast)].name;
        }

        // In stage space. `activeWorld` replaces the active actor's keyed pose while it is being edited.
        Transform evaluateShape(size_t i, float frame, const Pose* activeWorld = nullptr) const;
        Look evaluateLook(size_t shape, float frame) const;
        // Whether a stage track belongs to this prop or light.
        static bool belongs(const Track& track, const std::string& shape) {
            return track.isShape && (track.target == shape || track.target == "look:" + shape);
        }

        Camera evaluateCamera(float frame) const;
        float evaluateSlider(
            const std::vector<Track>& from,
            const std::string& target,
            float frame,
            float fallback
        ) const;

        // Writes location/rotation/scale keys. `channels` is a bit mask, see KeyLoc and friends.
        void insertKey(
            const std::string& target,
            bool shape,
            float frame,
            const Transform& transform,
            unsigned channels,
            Interpolation interpolation = Interpolation::Bezier
        );
        void removeEmptyTracks();
        void sortMarkers();
        // Every bone keyed on every frame, for example after importing. Drops keys that a straight line
        // (within `tolerance`) already predicts. Returns the number of keys removed.
        int simplify(float tolerance = 1e-4f);
    };
    // Gives role `i` to someone else. Every keyed pose is fitted to their skeleton, and the keys stay on their frames.
    // The role must not be the active one.
    void recast(
        Document& document,
        size_t i,
        const std::string& ref,
        const std::string& person,
        const Skeleton& skeleton
    );

    enum KeyMask : unsigned { KeyLoc = 1,
                              KeyRot = 2,
                              KeyScl = 4,
                              KeyAll = 7 };

    // Undo stack over whole documents. Meshes are shared, so a step is cheap.
    class History {
    public:
        void push(const Document& before, std::string label);
        bool undo(Document& current);
        bool redo(Document& current);
        size_t steps() const {
            return undo_.size();
        }

        std::string undoLabel() const {
            return undo_.empty() ? "" : undo_.back().second;
        }

        void clear() {
            undo_.clear();
            redo_.clear();
        }

    private:
        static constexpr size_t kLimit = 128, kAtLeast = 8, kBytes = 256u << 20;
        std::vector<std::pair<Document, std::string>> undo_, redo_;
    };
}   // namespace bb
