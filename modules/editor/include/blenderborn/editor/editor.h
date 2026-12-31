// The whole user interface, and the loop that makes the game draw what it shows. Each time the game has
// finished a picture: call gameFrameFinished(), then frame() between ImGui::NewFrame() and ImGui::Render().
#pragma once
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "blenderborn/core/head.h"
#include "blenderborn/io/frameworks.h"
#include "blenderborn/stage/film.h"
#include "blenderborn/stage/host.h"
#include "blenderborn/stage/sound.h"
#include "blenderborn/stage/video.h"
#include "blenderborn/stage/view_scheduler.h"
#include "addons.h"
#include "keymap.h"
#include "open_key.h"

namespace bb {
    enum class EditorType { View3D,
                            Timeline,
                            DopeSheet,
                            Graph,
                            Outliner,
                            Properties,
                            Library,
                            Addon,
                            Count };

    // State of one viewport: a camera onto the live game.
    struct ViewState {
        Camera camera;
        bool renderCamera = false;   // look through the film camera
        bool bones = true, gizmo = true, overlays = true;
        bool onion = false;
        bool face = false;   // handles on the active actor's face, instead of bones
        int onionRange = 2, onionStep = 4;
        std::string label = "User Perspective";
        int id = 0;   // picture slots are id * 32 and up
    };
    // Time axis (and value axis, for the Graph Editor) of one key editor.
    struct KeysState {
        float firstFrame = -4, lastFrame = 78, lowValue = -1.2f, highValue = 1.2f;
        bool onlySelected = true, fit = true;
        std::set<std::string> open;   // Graph Editor: channels that are hidden
        std::map<std::string, bool> folds;   // rows someone opened or closed. Others are as isOpen() is told
        bool isOpen(const std::string& row, bool usually) const;
        bool onlyActor = false;   // hide what belongs to anyone but the active actor
        float side = 0;   // width of the names
        std::vector<std::pair<std::string, float>> rows;   // as last drawn: which, and the height of its middle
        float content = 0, still = 0;
        std::string volumeRow;   // whose volume is being dragged. "*": the selected sounds
        bool volumeHeld = false;
        std::vector<float> volumes;   // as they were before
        float wanted = 0;   // height with everything open that would like to be
        bool sawHead = false;   // the playhead was in sight, so follow it while playing
        int barHeld = 0;   // zoom bar: 1 left end, 2 right end, 3 all of it
        float barLow = 0, barHigh = 0, barFirst = 0, barLast = 0;   // when it was grabbed
        float scroll = 0;
        bool boxing = false;
        bool grabbed = false;   // the button went down on a key, so moving the mouse drags it
        std::string row;   // where that was
        int end = 0;   // which end of a strip was grabbed: -1, 1, or 0 for all of it
        std::vector<float> anchors;
        ImVec2 boxStart{};
    };
    // The screen is a tree of areas. A leaf shows one editor, a branch splits its space in two.
    struct Area {
        bool leaf = true, sideBySide = true;
        float ratio = .5f;
        std::unique_ptr<Area> a, b;
        EditorType type = EditorType::View3D;
        std::string custom;   // for Addon: which editor
        ViewState view;
        KeysState keys;
        ImVec2 position, size;
    };

    struct Settings {
        std::string skeletonPath, libraryRoot, soundRoot, exportFolder = "export",
                    modName = "My Blenderborn Animations";
        float uiScale = 1;
        int settleFrames = 4;   // frames the game gets after a camera jump before a still is kept
        int world = 0;   // what moves by itself: 0 nothing, 1 grass, wind and water, 2 people too
        bool digitsAsNumpad = true, autoKey = true, autoIK = true, hints = true;
        bool subtitles = true, scrubSound = true;
        int filmHeight = 0;   // of films, or 0 for as large as the game
        bool playAll = false;   // every view moves while playing, not only the one in use
        bool filmDetailed = true;   // larger ones are woven from shifted pictures
        bool filmOnCard = false;   // the graphics card compresses videos
        Vec3 faceShift;   // moves the handles on faces, if they do not sit right
        float faceSize = 1;
        int replayMinutes = 5, replayPeople = 12;   // the most a replay holds
        bool replaySounds = true;
        float replayVolume = .6f;   // recorded sounds are this much of what the game played
        std::vector<std::string> recent, addons;   // addons: the ones switched on
        std::map<std::string, std::map<std::string, std::string>> addonData;
    };

    class Logo;
    class Manual;
    // Of the timeline, see src/timeline_frame.h.
    struct RowFamily;
    struct RowLook;
    struct RowMark;
    struct RowSection;
    struct RowStrip;
    struct TimelineFrame;
    struct TimelineHit;

    class Editor {
    public:
        Editor(Host& host, std::string configFolder);
        ~Editor();
        void frame(float seconds);   // fills the main ImGui viewport
        void gameFrameFinished();   // keeps or films the picture the game just drew
        void openWorkspace(const std::string& name);   // "Stage", "Posing", "Animation" or "Film"
        bool openAny(const std::string& path);   // picks the importer from the file name
        bool saveAs(const std::string& path);
        bool wantsQuit = false;
        void arrived(bool safely);   // after host.travel(), once the interface is open again
        void forgetTheWayBack() {
            cameFrom = {};
        }   // another save, where nobody has been moved

        void saveSettings();
        void setInterfaceSize(float scale);   // applied at the start of the next frame

        // Editing state. Public because panels, scripts and tests all work on it.
        Document document;
        float current = 0;
        std::set<std::string> selected;   // bones
        std::string active;   // last clicked bone
        std::string activeShape;
        Keymap keymap;
        OpenKey openKey;   // opens and closes the interface, see open_key.h
        OpenKey replayKey{ImGuiMod_Shift | ImGuiKey_F10}, markKey{ImGuiMod_Ctrl | ImGuiKey_F10};
        struct GameKey {
            const char* label, * id;
            OpenKey* key;
        };
        std::vector<GameKey> gameKeys() {
            return {{"Open and close Blenderborn", "openKey", &openKey},
                {"Start and finish a replay", "replayKey", &replayKey},
                {"Mark a moment in a replay", "markKey", &markKey}};
        }

        // A key went down in the game. `open`: the interface is showing.
        enum class GameAction { None,
                                Toggle,
                                Replay,
                                Mark,
                                Taken };
        GameAction gameKey(ImGuiKey key, int mods, bool open, bool typing);
        // Replays. The mod records them while the interface is closed, and says so when one has been saved.
        bool keysInFramework = false;   // SKSE Menu Framework has a page for the replay keys, so ours need not
        bool wantsReplay = false;   // asked for from the menu
        std::string replayFolder() const {
            return configFolder + "/replays";
        }

        void replaySaved(const std::string& file) {
            freshReplay = file;
        }   // opens with the interface

        Settings settings;
        std::unique_ptr<Area> root;
        void run(const std::string& id) {
            if (auto* operation = keymap.find(id)) {
                const auto f = operation->run;
                f();
            }
        }

        void notify(std::string text, bool error = false);
        std::vector<std::string> messages() const;   // on screen now, the oldest first
        void setFrame(float frame);
        Pose currentPose() const;   // keys plus changes not keyed yet
        void selectBone(const std::string& bone, bool extend);
        void insertKeys(unsigned channels);
        void keyLook(size_t shape, int channel, const float* value = nullptr);   // see LookChannel
        void showShape(size_t shape, bool shown);
        // Puts a loaded actor in the film, standing as it does now. The first one also sets the stage's origin.
        bool addActor(const std::string& ref, const std::string& name);
        // The manual. Without a page, the one about what the mouse points at.
        void openManual(const std::string& page = "");
        std::unique_ptr<Manual> manual;
        void activateActor(int castIndex);
        // Rows of the timeline, by their names in KeysState::rows.
        void selectInRow(const std::string& row, bool extend);
        void muteRow(const std::string& row);
        void splitStrips();
        // Changes how loud all sounds of a row are, or the selected ones if it is empty.
        void scaleVolume(const std::string& row, float by);
        float rowVolume(const std::string& row, bool& mixed);
        void deselectKeys();
        void openStage();   // called when the interface appears
        void closeStage();   // hands everything back to the game
        bool filming() const {
            return film.plan != nullptr;
        }

        bool startFilm(const FilmSettings& settings, const std::string& out, bool png, std::string& error);
        bool interfaceHidden = false;
        bool filmSubtitles = false;   // draw what is said into the film
        bool addSound(const std::string& path);   // at the playhead, said by the active actor
        void addLine();   // the same without a recording yet
        bool giveSound(const std::string& path);   // a file for the selected line
        // Lets someone else say what is in a timeline row ("voice:Lydia"), or the selected sounds ("*"). No name: nobody.
        void giveLines(const std::string& row, const std::string& speaker);
        // The active actor's face on this frame, by the names in face.h. Setting one keys it.
        float face(const std::string& slider) const {
            return document.evaluateSlider(document.tracks, "face:" + slider, current, 0);
        }

        void setFace(const std::string& slider, float value);
        // The list of what the active actor can say, and what is shown of it.
        void openDialogue() {
            openWorkspace("Film");
            libraryTab = 3;
            dialogueTab = true;
        }

        std::string lineFilter;
        bool ownLines = false;
        std::vector<int> lineHits;
        // Lets an actor say one of the game's lines at the playhead.
        bool addSpoken(const std::string& actor, const SpokenLine& line);
        // Handles on the face. The one last clicked, or -1 once something else is selected.
        int faceHandle() const {
            return selected.empty() && activeShape.empty() ? activeFace : -1;
        }

        int activeFace = -1;
        bool faceMirror = true;   // one side moves the other
        void toggleFace();
        void keyFaceSlider(const std::string& slider, float value);
        // Puts an actor where the current view looks, on the ground, facing it. If it is animated, its whole path moves along.
        void bringIntoView();
        // Flying the view with W A S D and the mouse. While it lasts, mouse movement comes in here instead of moving the pointer.
        bool isFlying() const {
            return fly.area != nullptr;
        }

        void look(float movedX, float movedY) {
            fly.movedX += movedX;
            fly.movedY += movedY;
        }

        // Brings in a copy of anyone in the load order, near or not. They join once the game has loaded them.
        void addCopy(const std::string& person, const std::string& name, const std::string& role = "");
        // Moves the film to where the player stands and finds someone nearby for every role.
        bool playHere();
        bool giveRole(size_t castIndex, const ActorInfo& to);
        std::string portableCopy() const;   // the project as others should get it
        std::vector<std::string> sharedScenes() const {
            return projectsIn(configFolder + "/scenes");
        }

        std::vector<std::string> projectsIn(const std::string& folder) const;
        std::unique_ptr<Addons> addons;
        // Records what the game plays on these cast members. Stopping turns it into keys, unless `keep` is false.
        bool startCapture(const std::vector<int>& castIndices);
        int stopCapture(bool keep);
        const std::vector<AnimationEntry>& animations() const {
            return library;
        }   // what the Library has found

    private:
        friend struct AddonBridge;
        friend class Addons;
        std::map<std::string, std::string> savedKeys;   // shortcuts of add-ons that are off right now
        std::vector<int> capturing;
        int worldLife() const;   // settings.world, unless an add-on asks for something else
        StageState stageAt(
            float frame,
            const Camera& camera,
            const Pose* active = nullptr,
            const std::vector<std::pair<std::string, Transform>>* moved = nullptr
        ) const;
        std::unique_ptr<Area> parseLayout(const std::string& text) const;
        void editorTypes(Area& area);   // menu entries
        // --- layout (editor.cpp)
        void layout(Area& area, ImVec2 origin, ImVec2 size);
        void drawArea(Area& area);
        void topBar();
        void statusBar(ImVec2 origin, ImVec2 size);
        void popups();
        Context contextUnderMouse() const;
        void unsavedPopup();
        void interpolationPopup();
        void searchPopup();
        void exportPopup();
        void renderPopup();
        void gettingStartedPopup();
        void preferencesPopup();
        void registerOperators();
        void registerPlaybackOperators();
        void registerFileOperators();
        void registerViewportOperators();
        void registerKeyOperators();
        void loadSettings();
        bool restyle = false;
        void advance(float seconds);
        // --- editors
        void drawView3D(Area& area, ImVec2 origin, ImVec2 size);
        struct ViewFrame;
        void navigateView(ViewFrame& frame);
        void wantPictures(ViewFrame& frame);
        void drawPicture(ViewFrame& frame);
        void drawBones(ViewFrame& frame);
        void drawNameTags(ViewFrame& frame);
        void drawShapeIcons(ViewFrame& frame);
        void pickShape(ViewFrame& frame);
        void findPivot(ViewFrame& frame);
        void drawModelBounds(ViewFrame& frame);
        void drawGizmo(ViewFrame& frame);
        void drawTransformGuides(ViewFrame& frame);
        void clickInView(ViewFrame& frame);
        void dragInView(ViewFrame& frame);
        void drawPointedBone(ViewFrame& frame);
        void viewMenu(ViewFrame& frame);
        void drawViewText(ViewFrame& frame);
        void drawCompass(ViewFrame& frame);
        void drawToolShelf(ViewFrame& frame);
        void drawKeysEditor(Area& area, ImVec2 origin, ImVec2 size);   // Timeline and Dope Sheet
        void zoomBar(KeysState& keys, ImVec2 origin, ImVec2 size);
        void drawRowName(TimelineFrame& frame, const std::string& id, const std::string& label, const RowLook& look);
        void drawMarks(TimelineFrame& frame, const std::vector<RowMark>& list, ImU32 color, size_t rowIndex);
        void drawKeysRow(TimelineFrame& frame, std::vector<FCurve*> curves);
        void drawAllKeys(TimelineFrame& frame);
        void drawCameraRow(TimelineFrame& frame);
        void drawMarkerRows(TimelineFrame& frame);
        void sortSpeakers(std::vector<RowFamily>& kinds, std::set<std::string>& silent, bool everybody);
        void drawStrips(
            TimelineFrame& frame,
            const RowSection& section,
            const std::vector<size_t>& list,
            int lines,
            bool inside
        );
        void drawNoSounds(TimelineFrame& frame);
        void drawSection(
            TimelineFrame& frame,
            RowSection section,
            const char* title,
            size_t total,
            const std::function<std::string(const RowStrip&)>& kindOf
        );
        void drawLastingRows(TimelineFrame& frame);
        void readTimelineMouse(TimelineFrame& frame);
        void turnPage(TimelineFrame& frame);
        void drawTimelineFrame(TimelineFrame& frame);
        void dragVolume(TimelineFrame& frame);
        void grabVolume(KeysState& keys, const std::string& of);
        void clickRowName(TimelineFrame& frame);
        void chooseHit(TimelineFrame& frame, TimelineHit& hit, bool on);
        void findEnd(TimelineFrame& frame);
        void outlineHit(TimelineFrame& frame);
        void describeHit(TimelineFrame& frame);
        void showTimelineTip(TimelineFrame& frame);
        void timelineMenu(TimelineFrame& frame);
        void doubleClickHit(TimelineFrame& frame);
        void pressInTimeline(TimelineFrame& frame);
        void dragInTimeline(TimelineFrame& frame);
        void boxInTimeline(TimelineFrame& frame);
        void showKeyModal(TimelineFrame& frame);
        void eachSound(const std::string& row, const std::function<void(SoundCue&)>& action);
        std::string speakerOf(const std::string& row, bool& mixed);
        void speakerItems(const std::string& row);   // everyone who could say it, for a menu
        void speakerCombo(const std::string& row);
        ImU32 speakerColor(const std::string& name) const;
        void eachInRow(const std::string& row, const std::function<void(bool& selected, bool& muted)>& action);
        float caughtBy(float moved, float reach);   // the same movement, or one that lines up with something
        void drawGraph(Area& area, ImVec2 origin, ImVec2 size);
        void drawOutliner();
        void drawProperties();
        void drawRecordButton();
        void drawTransform(int bone, int shape);
        void drawShapeProperties(size_t shape);
        void drawCameraKeyProperties();
        void drawMarkerProperties();
        void drawEffectProperties();
        void drawKeyProperties();
        void drawClipProperties();
        void drawSky();
        bool filmIsElsewhere() const;
        void travelTo(const Place& destination);
        void tripPopup();
        void noteWhoIsMissing();
        Place cameFrom;   // before the first trip
        bool offerTrip = false;
        void weatherPicker(const char* label, Marker* marker);
        std::string weatherFilter;
        std::vector<GameAsset> weathers;
        void drawLibrary();
        void drawFace();
        struct FaceGrab {
            const Area* area = nullptr;
            bool byKey = false, moved = false, seen = false, fresh = false;
            ImVec2 start{};
            Pull pull;
            HeadTurn turn;
            Document before;
        } faceGrab;
        std::map<std::string, FaceMarks> faceMarks;
        const FaceMarks* marksOf(bool again = false);
        Transform faceFrame(const Pose& world) const;
        bool faceInView(
            Area& area,
            ImVec2 origin,
            const Projector& projector,
            const Pose& world,
            bool hot,
            bool pressed
        );
        void grabFace(Area& area, bool byKey);
        void endFaceGrab(bool keep);
        bool movesWithFace(const Track& track) const;
        void loadLines(const std::string& ref, bool fresh);
        void saveLines(const std::string& ref);
        void drawHead();
        void requestStage();
        Camera filmCamera(float frame) const;
        void moments(float from, float to, bool wrapped);
        void viewHeader(Area& area);
        void keysHeader(Area& area);
        void transport();
        // --- edits
        void edit(const std::string& label) {
            history.push(document, label);
            dirty = true;
            ++revision;
        }

        void changed() {
            dirty = true;
            ++revision;
        }

        void commitPending(unsigned channels, const std::string& label);
        template <class F>
        void eachKey(F&& action);   // every key, marker, effect and camera key
        bool anyKeySelected();
        void deleteSelectedKeys();
        void setInterpolation(Interpolation interpolation);
        void jumpKey(int direction);
        void applyLoaded(const std::string& what);
        Skeleton* skeletonForGame(std::string& error);
        void drawTimeAxis(KeysState& keys, ImVec2 origin, ImVec2 size, float rulerHeight);
        bool navigate(KeysState& keys, ImVec2 size, bool hot, bool held, bool vertical);
        void updateKeyModal(KeysState& keys, ImVec2 size, bool vertical);

        // A G/R/S operation in progress.
        struct Modal {
            enum Kind { None,
                        Move,
                        Rotate,
                        Scale,
                        Slide,
                        KeyMove,
                        KeyScale,
                        KeyExtend,
                        TrimStart,
                        TrimEnd } kind = None;
            enum Between { Breakdown,
                           Push,
                           Relax,
                           Blend } between = Breakdown;   // what a Slide does
            Pose earlier, later;   // Slide: the keyed poses on either side
            float along = 0;   // Slide: how far this frame lies between them
            const Area* area = nullptr;
            int axis = -1;   // 0..2, or -1 for free
            bool local = false, plane = false;
            std::string typed;   // numbers typed during the operation
            ImVec2 start{};
            bool onRelease = false;   // started by dragging, so it ends with the button
            Pose basePose, pose;   // at the start, and now
            std::string shape;   // set when a shape is being moved instead of bones
            Transform baseShape;
            Vec3 pivot;
            Document before, base;   // key edits: the undo state, and what each update starts from
            std::vector<float> anchors;   // key edits: frames of what was grabbed, which catch on things nearby
            float caught = -1e9f;   // the frame one of them is caught on
            bool lines = false;   // a sound was grabbed, so it can be dragged to someone else
            bool gives = false;   // and it is over someone else now
            std::string speaker;   // who that is, or nobody
            bool curves = true;   // key edits: some of what moves is on a curve, not just notes and effects
            std::string header;
        } modal;
        bool modalSeen = false;   // its area was drawn this frame
        void cancelModal();
        // The button went down in a viewport on something a tool can drag. Moving the mouse starts the tool.
        struct Grab {
            const Area* area = nullptr;
            std::string bone;
            bool empty = false, box = false;
        } grab;
        void beginTransform(Modal::Kind kind, int axis = -1, bool drag = false);
        void beginKeyModal(Modal::Kind kind, bool drag = false);
        void updateTransform(const Projector& projector, ImVec2 origin);
        struct TransformStep;
        bool leadsSelection(size_t bone) const;
        void readTransformKeys();
        void moveSelection(TransformStep& step);
        void rotateSelection(TransformStep& step);
        void slidePose(TransformStep& step);
        void scaleSelection(TransformStep& step);
        void confirmTransform(const TransformStep& step);
        void clearTransform(unsigned channels);
        void beginSlide(Modal::Between between);
        // --- right-click menus and Blender's key tools (menus.cpp)
        void addMenu();
        void menuItem(const char* operation, Area* over = nullptr);
        void poseMenu(Area* over);
        void shapeMenu(const std::string& name);
        void keysMenu(Area& area);
        void rowMenu();
        void contextPopups();
        void retime(const std::string& label, const std::function<float(float)>& change);
        void selectKeys(const std::function<bool(float, bool)>& wanted);
        void selectRow(const std::string& row, bool extend);
        void copyKeys();
        void pasteKeys();
        void duplicateShape();
        void renameActor(size_t i, const std::string& name);
        // --- sound (audio.cpp)
        SharedClip clipOf(const std::string& file);
        std::string loadSoundFile(const std::string& path);
        void updateSounds();
        void scanSounds(const std::string& folder, bool useIndex = false);
        void drawSoundLibrary();
        void drawSoundProperties();
        void drawSoundStrip(
            ImDrawList* drawList,
            const SoundCue& cue,
            ImVec2 a,
            ImVec2 b,
            float pixelsPerFrame,
            float left,
            float right
        );
        void drawSubtitle(ImDrawList* drawList, ImVec2 origin, ImVec2 size);
        void burnSubtitle(Image& picture, float frame);
        void startRename();
        void renameTo(const std::string& name);
        struct KeyClip {
            struct Item {
                std::string target;
                bool shape;
                int channel;
                Key key;
            };
            float from = 0;
            std::vector<Item> keys;
            std::vector<Marker> markers;
            std::vector<VfxEvent> vfx;
            std::vector<CameraKey> camera;
            std::vector<SoundCue> sounds;
            bool empty() const {
                return keys.empty() && markers.empty() && vfx.empty() && camera.empty() && sounds.empty();
            }
        } keyClip;
        std::string menuRow, renameText;
        int renameMarker = -1, renameSound = -1, renameCast = -1;   // or the active shape
        bool openAdd = false, openRow = false, openRename = false, openSpeaker = false;
        // --- effects while time stands still (direct.cpp)
        float previewEffects();
        void dropEffects();
        bool effectsNear(float frame) const;
        uint64_t effectsFor = 0;   // what the effects in the world were made for
        float effectsWait = 0, effectsRoll = 0, frameTime = 0;
        bool effectsShown = false;

        Host& host;
        SoundBank bank;
        SoundPlayer player;
        SoundFile toHear;   // from the Library, played as soon as it is loaded
        float heardAt = -1e9f, toldFrame = 0;   // toldFrame, toldPlaying: what add-ons last heard
        bool toldPlaying = false;
        std::string configFolder, path;
        std::unique_ptr<Logo> logo, mark;   // with the name, and without
        History history;
        std::map<std::string, Transform> pending, pendingShapes;
        unsigned pendingMask = 0;
        std::map<std::string, Transform> clipboard;
        uint64_t revision = 1;
        bool dirty = false, playing = false, reverse = false, recording = false;
        int tool = 0;   // 0 select, 1 move, 2 rotate, 3 scale
        float playClock = 0, autosaveClock = 0;
        Area* hovered = nullptr;
        Area* maximized = nullptr;
        Area* lastView = nullptr;
        struct Fly {
            Area* area = nullptr;
            ViewState before;
            Vec3 speed;
            float movedX = 0, movedY = 0;
            bool seen = false, fresh = true;
        } fly;
        float flySpeed = 300;   // units per second, about four meters
        void updateFly(Area& area);
        bool overMarkers = false;
        std::string workspace;
        struct Note {
            std::string text;
            bool error;
            float age;
        };
        std::vector<Note> notes;
        // Library
        std::vector<AnimationEntry> library;
        std::vector<std::string> libraryText;   // lower case, one per entry, to search in
        std::vector<int> libraryHits;   // entries that match the filter
        std::string libraryFilter, libraryHitsFor, libraryTried;
        bool libraryStale = true;
        std::vector<std::string> soundFiles, soundFound;   // below settings.soundRoot
        std::vector<int> soundHits;
        std::string soundFilter, soundHitsFor, soundsTried;
        // What people say, by who says it. A search runs while its list is on screen.
        struct Lines {
            std::vector<SpokenLine> all;
            float done = 0;
            bool complete = false, begun = false, sorted = false;
        };
        std::map<std::string, Lines> linesOf;
        std::string lineHitsFor;
        bool dialogueTab = false;
        void drawDialogue();
        std::thread soundScanner;
        ScanProgress soundScan;
        std::atomic<bool> soundScanDone{false};
        bool soundForSelected = false;   // the file dialog is for the selected line
        std::vector<std::string> folderScenes, folderReplays;
        std::string freshReplay;
        // Slow work happens beside the game, never in its frame.
        std::thread scanner, saver;
        std::atomic<bool> scanDone{false}, saveDone{true};
        ScanProgress scan;
        std::vector<AnimationEntry> scanFound;
        std::vector<std::string> scanText;
        bool scanFresh = true;   // read from disk just now, not from last time's index
        void startScan(const std::string& folder, bool useIndex = false);
        void stopScan();
        void finishWork();
        void autosave();
        // Popups
        enum class FileMode { None,
                              Open,
                              Save,
                              Obj,
                              Skeleton,
                              LibraryRoot,
                              Sound,
                              SoundRoot,
                              Share } fileMode = FileMode::None;
        std::string fileFolder, fileName, search, rebinding;
        std::vector<std::pair<std::string, bool>> fileList;   // name, and whether it is a folder
        std::string fileListFor;
        std::string pendingOpen;
        bool openSearch = false, openExport = false, openBake = false, openPreferences = false, openConfirm = false,
             openInterpolation = false, openSplash = false;
        int preferencesTab = -1;   // the tab to open Preferences on
        ExportOptions exportOption;
        struct Film {
            std::unique_ptr<FilmPlan> plan;
            FilmPlan::Step step;
            bool shown = false, png = false;
            int done = 0;
            std::chrono::steady_clock::time_point began;
            float last = 0;
            std::string base, out, sound;   // as asked for, the file, and its sound
            FilmSettings settings;   // to start over
            bool subtitles = false;
            VideoWriter video;
            Accumulator sum;
            Image image, probe;
            int width = 0, height = 0;   // of the film
            int gameWidth = 0, gameHeight = 0;
            float scale = 0, shiftX = 0, shiftY = 0;   // Projector::scale of the current picture, and what it is shifted by
        } film;
        void finishFilm(const std::string& error);
        // `asked`: the height, or 0 for as large as the game.
        static void sizeOfFilm(int asked, int gameWidth, int gameHeight, int& width, int& height);
        FilmSettings filmFor(const FilmSettings& asked) const;   // with what the size needs
        void probeShift();
        void sizePicker();
        void videoEnded(const std::string& error);   // starts over when ffmpeg broke down
        void framesInstead();   // of a video, when nothing else works
        FilmSettings filmOption;
        bool isHoldChosen = false;   // by the user, for this session
        bool filmPng = false;
        std::pair<std::string, bool> renderCheck;   // the file a film would become, and whether there is one already
        static std::string fullPath(const std::string& path);
        struct {
            std::string key;
            int y = 0, height = 0;
            std::vector<uint8_t> white, black;
        } burnt;   // the line in the picture now
        ViewScheduler scheduler;
        bool wasReady = true;   // the game, in the last frame
        int nextView = 1;
        void filePopup();
        void doExport();
        Skeleton gameSkeleton;
        std::string gameSkeletonFrom;
        std::vector<ActorInfo> nearby;
        // Copies of people on their way into the film. `role`: the part they are to play, or empty for a new one.
        struct Arrival {
            std::string ref, name, role;
        };
        std::vector<Arrival> arriving;
        std::vector<GameAsset> people;   // found by the search in Add > Actor
        std::string peopleFilter;
        void personPicker(const std::string& role);
        void updateCopies();
        void changeRole(size_t i, const ActorInfo& to);
        std::shared_ptr<const AssetIndex> assets;   // of the open Library tab
        int assetsTab = 0;   // the one they are for
        int assetPlugin = -1;   // only from this one
        std::vector<uint32_t> assetsFound;
        std::string assetPluginFilter;
        void assetPluginPicker();
        std::string assetFilter;
        int libraryTab = 0;
        bool assetsStale = true;   // search again
        std::vector<std::function<void()>> deferred;   // layout changes, applied after drawing
        void areaMenu(Area& area);
        void splitArea(Area& area, bool sideBySide);
        static void leaveCamera(ViewState& view);
        void setView(const char* label, float yaw, float pitch, bool ortho);
        void frameSelection(bool all);
    };

    void applyTheme(float scale);
    std::string friendlyTarget(const std::string& target);   // the same for face and world tracks
    const char* channelName(const Track& track, int channel);
    std::string friendlyBone(const std::string& bone);   // "NPC R Hand [RHnd]" -> "Hand.R"
}   // namespace bb
