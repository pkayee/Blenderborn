#include "blenderborn/editor/addons.h"

#include <algorithm>
#include <cstring>
#include <filesystem>

#include <imgui_internal.h>
#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
#else
    #include <dlfcn.h>
#endif

#include "blenderborn/io/json.h"
#include "blenderborn/io/project.h"
#include "blenderborn/stage/face.h"
#include "blenderborn/core/text.h"
#include "each_key.h"
#include "ui.h"

namespace fs = std::filesystem;
namespace bb {
    using namespace ui;
    namespace {
        std::string text(const char* s) {
            return s ? s : "";
        }

        template <size_t N>
        void fill(char (& to)[N], const std::string& from) {
            std::snprintf(to, N, "%s", from.c_str());
        }

        int copyOut(const std::string& from, char* out, int size) {
            return out && size > 0 ? std::snprintf(out, size_t(size), "%s", from.c_str()), 1 : 0;
        }

        void* openLibrary(const std::string& path, std::string& error) {
#ifdef _WIN32
            // Its own folder is searched too, for DLLs it brings along.
            const HMODULE library = LoadLibraryExW(
                fs::absolute(toPath(path)).make_preferred().c_str(),
                nullptr,
                LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS
            );

            if (!library) {
                error = "Windows could not load it (error " + std::to_string(GetLastError()) + ").";
            }

            return reinterpret_cast<void*>(library);
#else
            void* library = dlopen(fs::absolute(toPath(path)).c_str(), RTLD_NOW | RTLD_LOCAL);
            if (!library) {
                error = text(dlerror());
            }

            return library;
#endif
        }

        template <class F>
        F symbol(void* library, const char* name) {
#ifdef _WIN32
            return reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(
                reinterpret_cast<HMODULE>(library),
                name
            )));
#else
            return reinterpret_cast<F>(dlsym(library, name));
#endif
        }

        void closeLibrary(void* library) {
            if (!library) {
                return;
            }
#ifdef _WIN32
            FreeLibrary(reinterpret_cast<HMODULE>(library));
#else
            dlclose(library);
#endif
        }

        // ---------------------------------------------------------------- what draw functions get
        Editor* drawingFor = nullptr;
        const BB_Ui kUi = {
            sizeof(BB_Ui),
            [](const char* t) { ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(t ? t : ""); },
            [](const char* t) {
                ImGui::PushTextWrapPos(0);
                ImGui::TextUnformatted(t ? t : "");
                ImGui::PopTextWrapPos();
            },
            [](const char* t) { heading(t ? t : ""); },
            [](const char* t) { tip(t ? t : ""); },
            [] { ImGui::Separator(); },
            [] { ImGui::SameLine(); },
            [](const char* l) { return int(ImGui::Button(l)); },
            [](const char* l) { return int(ImGui::Button(l, {-1, 0})); },
            [](const char* l, int* v) {
                bool b = *v != 0; const bool c = ImGui::Checkbox(l, &b); *v = b; return int(c);
            },
            [](const char* l, int* v, int a, int b) { return int(ImGui::SliderInt(l, v, a, b)); },
            [](const char* l, float* v, float a, float b) { return int(ImGui::SliderFloat(l, v, a, b, "%.2f")); },
            [](const char* l, float* v, float speed) { return int(ImGui::DragFloat(l, v, speed, 0, 0, "%.2f")); },
            [](const char* l, float c[3]) { return int(ImGui::ColorEdit3(l, c, ImGuiColorEditFlags_NoInputs)); },
            [](const char* l, char* b, int n, const char* hint) {
                return int(ImGui::InputTextWithHint(l, hint ? hint : "", b, size_t(std::max(1, n))));
            },
            [](const char* l, int* i, const char* const* items, int n) { return int(ImGui::Combo(l, i, items, n)); },
            [](const char* l, int on) {
                return ImGui::Selectable(
                    l,
                    on != 0,
                    ImGuiSelectableFlags_AllowDoubleClick
                ) ? ImGui::IsMouseDoubleClicked(0) ? 2 : 1 : 0;
            },
            [](const char* l, const char* k, int on) { return int(ImGui::MenuItem(l, k, false, on != 0)); },
            [](const char* l) { return int(ImGui::BeginMenu(l)); },
            [] { ImGui::EndMenu(); },
            [](const char* l, int open) {
                return int(ImGui::CollapsingHeader(l, open ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_None));
            },
            [](const char* id, float h) { ImGui::BeginChild(id, {0, scaled(h)}, ImGuiChildFlags_Borders); },
            [] { ImGui::EndChild(); },
            [](int off) { ImGui::BeginDisabled(off != 0); },
            [] { ImGui::EndDisabled(); },
            [](int i) { ImGui::PushID(i); },
            [] { ImGui::PopID(); },
            [](float f, const char* t) { ImGui::ProgressBar(f, {-1, 0}, t); },
            [](const char* id) {
                auto* operation = drawingFor ? drawingFor->keymap.find(text(id)) : nullptr;
                if (operation && ImGui::Button(operation->label.c_str())) {
                    drawingFor->run(operation->id);
                }
            },
            [] { return ImGui::GetContentRegionAvail().x / std::max(.1f, scaled(1)); },
            [] { return int(ImGui::IsItemDeactivatedAfterEdit()); },
        };
        void describe(Host& host, const std::string& ref, BB_Actor& actor) {
            fill(actor.ref, ref);
            const ActorFacts actorFacts = host.facts(ref);
            actor.child = actorFacts.child;
            actor.loaded = actorFacts.object != nullptr;
            actor.form_id = actorFacts.formId;
        }
    }   // namespace

    // ---------------------------------------------------------------- what an add-on can call
    // Reaches into the editor for it. A struct, so that the editor has to befriend one thing only.
    struct AddonBridge {
        static bool member(Editor& editor, int i) {
            return i >= 0 && i < int(editor.document.cast.size());
        }

        static const Skeleton& skeleton(Editor& editor, int i) {
            return i ==
                   editor.document.activeCast ? editor.document.skeleton : editor.document.cast[size_t(i)].skeleton;
        }

        // Runs `f` with actor `i` as the active one, which is where the editor keeps the tracks it works on.
        template <class F>
        static void with(Editor& editor, int i, F&& action) {
            const int was = editor.document.activeCast;
            if (i != was) {
                editor.pending.clear();
                editor.document.activate(i);
            }

            action();
            if (i != was) {
                editor.document.activate(was);
            }

            editor.changed();
        }

        static Transform in(const BB_Transform& transform) {
            return {{transform.location[0], transform.location[1], transform.location[2]},
                normalize(
                    Quat{transform.rotation[0], transform.rotation[1], transform.rotation[2],
                         transform.rotation[3]}
                ),
                {transform.scale[0], transform.scale[1], transform.scale[2]}};
        }

        static BB_Transform out(const Transform& transform) {
            return {{transform.translation.x, transform.translation.y, transform.translation.z},
                {transform.rotation.w, transform.rotation.x, transform.rotation.y, transform.rotation.z},
                {transform.scale.x, transform.scale.y, transform.scale.z}};
        }

        static bool taken(Editor& editor, const std::string& id) {
            for (auto& addon : editor.addons->all) {
                for (auto* list : {&addon->editors, &addon->windows}) {
                    for (auto& view : *list) {
                        if (view.id == id) {
                            return true;
                        }
                    }
                }

                for (auto& panel : addon->panels) {
                    if (panel.id == id) {
                        return true;
                    }
                }
            }

            return id.empty();
        }

        static int give(const Garment& garment, BB_Item* item) {
            fill(item->ref, garment.ref);
            fill(item->name, garment.name);
            fill(item->plugin, garment.plugin);
            item->form_id = garment.id;
            item->slots = garment.slots;
            item->is_outfit = garment.outfit;

            return 1;
        }

        static const BB_Api* api() {
            static const BB_Api api = [] {
                BB_Api table{};
                table.size = sizeof table;
                table.version = BB_ADDON_API;

                table.add_operator = [](BB_Addon* addon, const char* id, const char* label,
                                        BB_Context context, const char* key, BB_Run run,
                                        BB_Poll poll,
                                        void* user) {
                    Editor& editor = *addon->editor;
                    if (!run || text(id).empty()
                        || editor.keymap.find(id)) {
                        return 0;
                    }

                    auto chord = Keymap::parse(text(key));

                    // A shortcut somebody already uses stays theirs. The user can give this one another.
                    for (auto& operation : editor.keymap.operations) {
                        if (chord && operation.key == chord
                            && (int(operation.context) == int(context)
                                || operation.context ==
                                Context::Global
                                || context == BB_CONTEXT_GLOBAL)) {
                            chord = 0;
                            break;
                        }
                    }

                    editor.keymap.add(
                        id,
                        text(label),
                        context ==
                        BB_CONTEXT_VIEW3D ? Context::View3D
                        : context ==
                        BB_CONTEXT_KEYS ? Context::Keys
                        : Context::Global,
                        chord,
                        [&editor, run, poll, user,
                         name = text(label)] {
                            if (poll && !poll(user)) {
                                return editor.notify(
                                    name
                                    + " is not available right now."
                                );
                            }

                            run(user);
                        }
                    );

                    editor.keymap.operations.back().owner = addon->id;
                    if (auto k = editor.savedKeys.find(id);
                        k != editor.savedKeys.end()) {
                        editor.keymap.operations.back().key =
                            Keymap::parse(k->second);
                    }

                    return 1;
                };

                table.add_panel = [](BB_Addon* addon, const char* id, const char* label,
                                     BB_Space space,
                                     BB_Draw draw, BB_Poll poll, void* user) {
                    if (!draw || taken(
                        *addon->editor,
                        text(id)
                        )) {
                        return 0;
                    }

                    addon->panels.push_back(
                        {id, text(label), space, draw,
                         poll, user}
                    );

                    return 1;
                };

                table.add_editor = [](BB_Addon* addon, const char* id, const char* label,
                                      BB_Draw draw,
                                      void* user) {
                    if (!draw || taken(
                        *addon->editor,
                        text(id)
                    )
                        || text(id).find_first_of(" ()") !=
                        std::string::npos) {
                        return 0;
                    }

                    addon->editors.push_back(
                        {id, text(label), draw,
                         user}
                    );

                    return 1;
                };

                table.add_window = [](BB_Addon* addon, const char* id, const char* title,
                                      float w,
                                      float height, BB_Draw draw, void* user) {
                    if (!draw || taken(
                        *addon->editor,
                        text(id)
                        )) {
                        return 0;
                    }

                    addon->windows.push_back(
                        {id, text(title), draw, user,
                         w > 0 ? w : 360,
                         height > 0 ? height : 420}
                    );

                    return 1;
                };

                table.add_workspace = [](BB_Addon* addon, const char* name,
                                         const char* layout) {
                    const std::string wanted = text(name);
                    if (wanted.empty() || wanted == "Stage"
                        || wanted == "Posing"
                        || wanted == "Animation" || wanted == "Film"
                        || addon->editor->addons->tab(wanted)) {
                        return 0;
                    }

                    addon->tabs.push_back({wanted, text(layout)});
                    return 1;
                };

                table.add_menu = [](BB_Addon* addon, const char* menu, BB_Draw draw,
                                    void* user) {
                    return draw
                           && !text(menu).empty()
                           ? addon->menus.push_back(
                        {menu,
                         draw,
                         user}
                           ), 1 : 0;
                };

                table.add_handler = [](BB_Addon* addon, BB_Event event, BB_Run run,
                                       void* user) {
                    if (!run || event < 0 || event >= BB_EVENT_COUNT) {
                        return 0;
                    }

                    addon->handlers.push_back({event, run, user});
                    return 1;
                };

                table.show_window = [](BB_Addon* addon, const char* id, int open) {
                    for (auto& view : addon->windows) {
                        if (view.id == text(id)) {
                            view.shown = open != 0;
                            view.front = open != 0;
                        }
                    }
                };

                table.window_shown = [](BB_Addon* addon, const char* id) {
                    for (auto& view : addon->windows) {
                        if (view.id == text(id)) {
                            return int(view.shown);
                        }
                    }

                    return 0;
                };

                table.show_workspace = [](BB_Addon* addon, const char* n) {
                    addon->editor->deferred.push_back(
                        [e = addon->editor,
                         n = text(n)] {
                            e->openWorkspace(n);
                        }
                    );
                };

                table.notify = [](BB_Addon* addon, const char* t, int bad) {
                    addon->editor->notify(text(t), bad != 0);
                };

                table.run_operator = [](BB_Addon* addon, const char* id) {
                    if (!addon->editor->keymap.find(text(id))) {
                        return 0;
                    }
                    addon->editor->deferred.push_back(
                        [e = addon->editor,
                         id = text(id)] { e->run(id); });

                    return 1;
                };

                table.frame = [](BB_Addon* addon) { return addon->editor->current; };
                table.set_frame = [](BB_Addon* addon, float f) {
                    addon->editor->setFrame(f);
                };

                table.range = [](BB_Addon* addon, int* a, int* b, float* fps) {
                    auto& film = addon->editor->document; if (a) {
                        *a = film.start;
                    }
                    if (b) {
                        *b = film.end;
                    }
                    if (fps) {
                        *fps = film.fps;
                    }
                };

                table.set_range = [](BB_Addon* addon, int a, int b) {
                    auto& film = addon->editor->document;
                    film.start = std::clamp(
                        std::min(a, b),
                        -1000000,
                        1000000
                    );

                    film.end = std::clamp(
                        std::max(a, b),
                        film.start,
                        film.start + 1000000
                    );

                    addon->editor->changed();
                };

                table.playing = [](BB_Addon* addon) {
                    return int(addon->editor->playing);
                };

                table.play = [](BB_Addon* addon, int on) {
                    if (addon->editor->playing != (on != 0)) {
                        addon->editor->run("play");
                    }
                };

                table.begin_edit = [](BB_Addon* addon, const char* l) {
                    addon->editor->edit(text(l));
                };
                table.actor_count = [](BB_Addon* addon) {
                    return int(addon->editor->document.cast.size());
                };

                table.actor = [](BB_Addon* addon, int i, BB_Actor* actor) {
                    Editor& editor = *addon->editor;
                    if (!actor || actor->size < sizeof(BB_Actor)
                        || !member(
                            editor,
                            i
                        )) {
                        return 0;
                    }

                    auto& member = editor.document.cast[size_t(i)];
                    fill(actor->name, member.name);
                    fill(
                        actor->person,
                        member.person.empty() ? member.name : member.person
                    );

                    describe(editor.host, member.ref, *actor);

                    actor->active = i == editor.document.activeCast;
                    actor->distance = 0;
                    return 1;
                };

                table.nearby = [](BB_Addon* addon, BB_Actor* actor, int max) {
                    int count = 0;
                    for (auto& person :
                         addon->editor->host.nearbyActors()) {
                        if (!actor || count >= max) {
                            break;
                        }
                        if (actor[count].size < sizeof(BB_Actor)) {
                            return 0;
                        }

                        fill(actor[count].name, person.name);
                        fill(actor[count].person, person.name);

                        describe(
                            addon->editor->host,
                            person.ref,
                            actor[count]
                        );

                        actor[count].active = 0;
                        actor[count].distance = person.distance;
                        ++count;
                    }

                    return count;
                };

                table.add_actor = [](BB_Addon* addon, const char* ref, const char* name) {
                    auto& editor = *addon->editor;
                    for (size_t i = 0; i < editor.document.cast.size();
                         ++i) {
                        if (editor.document.cast[i].ref == text(ref)) {
                            return int(i);
                        }
                    }

                    return editor.addActor(
                        text(ref),
                        text(name)
                    ) ? int(editor.document.cast.size()) - 1 : -1;
                };

                table.activate_actor = [](BB_Addon* addon, int i) {
                    if (member(*addon->editor, i)) {
                        addon->editor->activateActor(i);
                    }
                };

                table.bone_count = [](BB_Addon* addon, int i) {
                    return member(
                        *addon->editor,
                        i
                    ) ? int(skeleton(
                        *addon->editor,
                        i
                    ).bones.size()) : 0;
                };

                table.bone = [](BB_Addon* addon, int i, int boneIndex, char* name,
                                int capacity, int* parent) {
                    if (!member(*addon->editor, i)) {
                        return 0;
                    }

                    auto& body = skeleton(*addon->editor, i);
                    if (boneIndex < 0
                        || boneIndex >= int(body.bones.size())) {
                        return 0;
                    }

                    if (parent) {
                        *parent = body.bones[size_t(boneIndex)].parent;
                    }

                    return name ? copyOut(
                        body.bones[size_t(boneIndex)].name,
                        name,
                        capacity
                    ) : 1;
                };

                table.bone_at = [](BB_Addon* addon, int i, int boneIndex, float frame,
                                   int world, BB_Transform* transform) {
                    Editor& editor = *addon->editor;
                    if (!transform || !member(editor, i)) {
                        return 0;
                    }

                    auto& body = skeleton(editor, i);
                    if (boneIndex < 0
                        || boneIndex >= int(body.bones.size())) {
                        return 0;
                    }

                    Pose pose = i == editor.document.activeCast
                        && frame ==
                        editor.current ? editor.currentPose()
                        : editor.document.actorPose(
                        editor.document.cast[size_t(i)].name,
                        frame
                        );

                    if (world) {
                        pose = body.toWorld(pose);
                    }

                    *transform = out(pose[size_t(boneIndex)]);
                    return 1;
                };

                table.key_bone = [](BB_Addon* addon, int i, const char* bone, float frame,
                                    const BB_Transform* transform, int channels) {
                    Editor& editor = *addon->editor;
                    if (!transform || !member(editor, i) || skeleton(
                        editor,
                        i
                    ).find(text(bone)) < 0 || !(channels & 7)) {
                        return 0;
                    }

                    with(
                        editor,
                        i,
                        [&] {
                            editor.document.insertKey(
                                bone,
                                false,
                                frame,
                                in(*transform),
                                unsigned(channels) & 7u
                            );
                        }
                    );

                    return 1;
                };

                table.key_face = [](BB_Addon* addon, int i, const char* slider,
                                    float frame, float value) {
                    Editor& editor = *addon->editor;
                    if (!member(
                        editor,
                        i
                        ) || !findFaceSlider(text(slider))) {
                        return 0;
                    }

                    with(
                        editor,
                        i,
                        [&] {
                            editor.document.ensureTrack(
                                "face:"
                                + text(slider)
                            ).curves[0].set(frame, clamp01(value));
                        }
                    );

                    return 1;
                };

                table.add_note = [](BB_Addon* addon, float f, const char* t, int event) {
                    addon->editor->document.markers.push_back(
                        {f, text(t),
                         event ? MarkerKind::Event
                         : MarkerKind::Note}
                    );

                    addon->editor->document.sortMarkers();
                    addon->editor->changed();
                };

                table.add_line = [](BB_Addon* addon, float f, int i, const char* t,
                                    const char* file) {
                    Editor& editor = *addon->editor;
                    SoundCue cue;
                    cue.frame = f;
                    cue.text = text(t);

                    cue.actor = member(
                        editor,
                        i
                        ) ? editor.document.cast[size_t(i)].name
                        : "";

                    if (!text(file).empty()
                        && (cue.file =
                                editor.loadSoundFile(file)).empty()) {
                        return 0;
                    }

                    editor.document.sounds.push_back(cue);
                    editor.document.sortMarkers();

                    editor.changed();
                    return 1;
                };

                table.key_camera = [](BB_Addon* addon, float frame,
                                      const BB_Camera* camera) {
                    if (!camera || camera->size < sizeof(BB_Camera)) {
                        return;
                    }

                    auto& film = addon->editor->document;
                    Camera shot;
                    shot.target = {camera->target[0], camera->target[1],
                                   camera->target[2]};

                    shot.yaw = camera->yaw;
                    shot.pitch = camera->pitch;
                    shot.roll = camera->roll;

                    shot.distance = std::max(1.f, camera->distance);

                    shot.fov = std::clamp(
                        camera->fov,
                        1.f,
                        170.f
                    );

                    shot.shake = camera->shake;
                    std::erase_if(
                        film.camera,
                        [&](auto& q) {
                            return std::fabs(q.frame - frame) < .01f;
                        }
                    );

                    film.camera.push_back(
                        {frame, shot,
                         camera->cut != 0}
                    );

                    film.sortMarkers();

                    addon->editor->changed();
                };

                table.camera_at = [](BB_Addon* addon, float f, BB_Camera* camera) {
                    if (!camera || camera->size < sizeof(BB_Camera)) {
                        return;
                    }

                    const Camera shot = addon->editor->filmCamera(f);
                    for (int i = 0; i < 3; ++i) {
                        camera->target[i] = shot.target[i];
                    }

                    camera->yaw = shot.yaw;
                    camera->pitch = shot.pitch;
                    camera->roll = shot.roll;

                    camera->distance = shot.distance;
                    camera->fov = shot.fov;
                    camera->shake = shot.shake;

                    camera->cut = 0;
                };

                table.set_setting = [](BB_Addon* addon, const char* key, const char* v) {
                    if (v) {
                        addon->editor->settings.addonData[addon->id][
                            text(key)] = v;
                    } else {
                        addon->editor->settings.addonData[addon->id].
                        erase(text(key));
                    }
                };

                table.setting = [](BB_Addon* addon, const char* k, char* out, int capacity) {
                    auto& mappedType =
                        addon->editor->settings.addonData[addon->id];
                    auto it = mappedType.find(text(k));
                    return it == mappedType.end() ? 0 : copyOut(
                        it->second,
                        out,
                        capacity
                    );
                };

                table.set_project_data = [](BB_Addon* addon, const char* key,
                                            const char* v) {
                    auto& mappedType =
                        addon->editor->document.addonData[addon->
                                                          id];
                    if (v) {
                        mappedType[text(key)] = v;
                    } else {
                        mappedType.erase(text(key));
                    } addon->editor->dirty = true;
                };

                table.project_data = [](BB_Addon* addon, const char* key, char* out,
                                        int capacity) {
                    auto& all = addon->editor->document.addonData;
                    auto a = all.find(addon->id);
                    if (a == all.end()) {
                        return 0;
                    }

                    auto it = a->second.find(text(key));
                    return it == a->second.end() ? 0 : copyOut(
                        it->second,
                        out,
                        capacity
                    );
                };

                table.set_world = [](BB_Addon* addon, BB_World world) {
                    addon->world = world;
                };

                table.release_actor = [](BB_Addon* addon, int i, int on) {
                    if (!member(*addon->editor, i)) {
                        return;
                    }

                    const auto& n =
                        addon->editor->document.cast[size_t(i)].name;
                    if (on) {
                        addon->released.insert(n);
                    } else {
                        addon->released.erase(n);
                    }
                };

                table.start_recording = [](BB_Addon* addon, const int* who, int count) {
                    addon->recording = who && count > 0
                        && addon->editor->
                        startCapture(
                        {who,
                         who
                         + count}
                        );

                    return int(addon->recording);
                };

                table.recording = [](BB_Addon* addon) {
                    return addon->recording
                           ? int(addon->editor->host.recordedFrames())
                           : -1;
                };

                table.stop_recording = [](BB_Addon* addon, int keep) {
                    return std::exchange(
                        addon->recording,
                        false
                    ) ? addon->editor->stopCapture(keep != 0) : 0;
                };

                table.game_actor = [](BB_Addon* addon, const char* ref) {
                    return addon->editor->host.facts(text(ref)).object;
                };

                table.later = [](BB_Addon* addon, BB_Run run, void* user) {
                    // By then it may have been switched off, and its code be gone.
                    if (run) {
                        addon->editor->host.later(
                            [e = addon->editor, id = addon->id, run, user] {
                                if (auto* self = e->addons->get(id);
                                    self && self->on) {
                                    run(user);
                                }
                            }
                        );
                    }
                };

                table.send_message = [](BB_Addon* addon, const char* plugin, uint32_t type,
                                        void* data,
                                        uint32_t size) {
                    return int(!text(plugin).empty()
                               && addon->editor->host.sendMessage(
                                   plugin,
                                   type,
                                   data,
                                   size
                    ));
                };

                table.item = [](BB_Addon* addon, const char* ref, uint32_t id,
                                BB_Item* item) {
                    Garment garment;
                    return item && item->size >= sizeof(BB_Item)
                           && addon->editor->host.garment(
                        text(ref),
                        id,
                        garment
                           ) ? give(garment, item) : 0;
                };

                table.worn = [](BB_Addon* addon, const char* ref, BB_Item* item, int max) {
                    int count = 0;
                    for (auto& garment :
                         addon->editor->host.worn(text(ref))) {
                        if (!item || count >= max) {
                            break;
                        }
                        if (item[count].size < sizeof(BB_Item)) {
                            return 0;
                        }

                        give(garment, &item[count++]);
                    }

                    return count;
                };

                table.dress = [](BB_Addon* addon, const char* ref,
                                 const char* const* items, int count) {
                    Host& host = addon->editor->host;
                    const ActorFacts actorFacts = host.facts(text(ref));
                    if (!actorFacts.object || actorFacts.child
                        || (count > 0 && !items)) {
                        return 0;
                    }

                    if (count < 0) {
                        return int(host.dress(text(ref), nullptr));
                    }

                    std::vector<std::string> list;
                    for (int i = 0; i < count; ++i) {
                        list.push_back(text(items[i]));
                    }

                    return int(host.dress(text(ref), &list));
                };

                return table;
            }();

            return &api;
        }
    };
    const BB_Api* addonApi() {
        return AddonBridge::api();
    }

    // ---------------------------------------------------------------- finding and switching
    Addons::~Addons() {
        for (auto& addon : all) {
            if (addon->on) {
                disable(addon->id, false);
            }
        }
    }

    BB_Addon* Addons::get(const std::string& id) {
        for (auto& addon : all) {
            if (addon->id == id) {
                return addon.get();
            }
        }

        return nullptr;
    }

    void Addons::find(const std::string& folder) {
        folder_ = folder;
        marker_ = folder + "/.starting";

        std::error_code problem;
        for (fs::directory_iterator it(toPath(folder), problem), end; !problem && it != end; it.increment(problem)) {
            std::string bytes, error;
            Json json;

            const std::string folder = fromPath(it->path());
            if (!readFile(folder + "/addon.json", bytes, error)) {
                continue;
            }

            const bool ok = Json::parse(bytes, json, error);
            auto a = std::make_unique<BB_Addon>();
            a->editor = &editor_;
            a->folder = folder;
            a->id = json["id"].asText(fromPath(it->path().filename()));
            a->name = json["name"].asText(a->id);

            a->version = json["version"].asText();
            a->author = json["author"].asText();
            a->description = json["description"].asText();
            a->category = json["category"].asText("Other");

            a->website = json["website"].asText();
            a->library = json["library"].asText(a->id);
            a->api = json["api"].asInteger(0);

            if (!ok) {
                a->problem = "addon.json cannot be read: " + error;
            }
            if (a->library.find_first_of("/\\:") != std::string::npos) {
                a->problem = "\"library\" must be a file name in the add-on's own folder.";
            }
            if (!get(a->id)) {
                all.push_back(std::move(a));
            }
        }

        std::sort(all.begin(), all.end(), [](auto& a, auto& b) { return a->name < b->name; });
    }

    void Addons::start(const std::vector<std::string>& enabled) {
        // If the last start never got past an add-on, the game went down with it. Leave that one off.
        std::string bad, error;
        std::error_code problem;
        if (fs::exists(toPath(marker_), problem)) {
            readFile(marker_, bad, error);
            fs::remove(toPath(marker_), problem);
        }

        for (auto& id : enabled) {
            if (id == bad) {
                if (auto* addon = get(id)) {
                    addon->problem = "The game closed while this was starting, so it was switched off.";
                }

                editor_.notify(
                    "The add-on \"" + id + "\" was switched off, because the game closed while it was starting.",
                    true
                );
            } else if (get(id)) {
                enable(id, false);
            }
        }
    }

    bool Addons::enable(const std::string& id, bool remember) {
        BB_Addon* addon = get(id);
        if (!addon || addon->on) {
            return addon != nullptr;
        }

        addon->problem.clear();
        auto fail = [&](const std::string& why) {
            addon->problem = why;
            editor_.notify(addon->name + ": " + why, true);
            clean(*addon);

            if (addon->handle) {
                closeLibrary(addon->handle);
                addon->handle = nullptr;
                addon->start = nullptr;
            }

            return false;
        };

        if (addon->api > BB_ADDON_API) {
            return fail("Needs a newer Blenderborn.");
        }

        std::string error;
        std::error_code problem;
        writeFile(marker_, id, error);

        if (!addon->start) {
#ifdef _WIN32
            const std::string file = addon->folder + "/" + addon->library + ".dll";
#else
            const std::string file = addon->folder + "/" + addon->library + ".so";
#endif
            error.clear();
            if (!(addon->handle = openLibrary(file, error))) {
                fs::remove(toPath(marker_), problem);
                return fail(error);
            }

            addon->start = symbol<BB_Register>(addon->handle, "blenderborn_register");

            addon->stop = symbol<BB_Unregister>(
                addon->handle,
                "blenderborn_unregister"
            );
        }

        if (!addon->start) {
            fs::remove(toPath(marker_), problem);
            return fail("It has no blenderborn_register function.");
        }

        addon->on = true;
        bool ok = false;
        try {
            ok = addon->start(addonApi(), addon) != 0;
        } catch (...) {}

        fs::remove(toPath(marker_), problem);
        if (!ok) {
            addon->on = false;
            return fail("It could not start.");
        }

        if (remember) {
            editor_.settings.addons.push_back(id);
            editor_.saveSettings();
        }

        return true;
    }

    void Addons::clean(BB_Addon& addon) {
        if (std::exchange(addon.recording, false)) {
            editor_.stopCapture(false);
        }

        for (auto& operation : editor_.keymap.operations) {
            if (operation.owner == addon.id && operation.key != operation.defaultKey) {
                editor_.savedKeys[operation.id] = Keymap::name(operation.key);
            }
        }

        std::erase_if(editor_.keymap.operations, [&](auto& o) { return o.owner == addon.id; });
        const bool inTab = std::any_of(
            addon.tabs.begin(),
            addon.tabs.end(),
            [&](auto& t) {
                return t.name == editor_.workspace;
            }
        );

        addon.panels.clear();
        addon.editors.clear();
        addon.windows.clear();
        addon.tabs.clear();
        addon.menus.clear();
        addon.handlers.clear();

        addon.released.clear();
        addon.world = BB_WORLD_AS_SET;
        if (inTab) {
            editor_.openWorkspace("Stage");
        }
    }

    void Addons::disable(const std::string& id, bool remember) {
        BB_Addon* addon = get(id);
        if (!addon || !addon->on) {
            return;
        }

        try {
            if (addon->stop) {
                addon->stop(addonApi(), addon);
            }
        } catch (...) {}

        addon->on = false;
        clean(*addon);
        if (addon->handle) {
            closeLibrary(addon->handle);
            addon->handle = nullptr;
            addon->start = nullptr;
            addon->stop = nullptr;
        }

        if (remember) {
            std::erase(editor_.settings.addons, id);
            editor_.saveSettings();
        }
    }

    // ---------------------------------------------------------------- running
    void Addons::emit(BB_Event event) {
        for (auto& addon : all) {
            if (addon->on) {
                for (size_t i = 0; i < addon->handlers.size(); ++i) {
                    if (addon->handlers[i].event == event) {
                        const auto h = addon->handlers[i];
                        try {
                            h.run(h.user);
                        } catch (...) {}
                    }
                }
            }
        }
    }

    void Addons::call(BB_Addon& addon, const std::string& id, BB_Draw draw, void* user) {
        ImGui::PushID(id.c_str());
        drawingFor = &editor_;

        // Whatever it opened and forgot to close is closed for it, so one add-on cannot break the whole screen.
        ImGuiErrorRecoveryState state;
        ImGui::ErrorRecoveryStoreState(&state);
        const bool loud = std::exchange(ImGui::GetIO().ConfigErrorRecoveryEnableAssert, false),
                   tips = std::exchange(
            ImGui::GetIO().ConfigErrorRecoveryEnableTooltip,
            false
            ), log = std::exchange(ImGui::GetIO().ConfigErrorRecoveryEnableDebugLog, false);

        try {
            draw(&kUi, user);
        } catch (...) {
            addon.problem = "Its interface stopped with an error.";
        }

        ImGui::ErrorRecoveryTryToRecoverState(&state);
        ImGui::GetIO().ConfigErrorRecoveryEnableAssert = loud;
        ImGui::GetIO().ConfigErrorRecoveryEnableTooltip = tips;

        ImGui::GetIO().ConfigErrorRecoveryEnableDebugLog = log;
        drawingFor = nullptr;
        ImGui::PopID();
    }

    void Addons::panels(BB_Space space) {
        for (auto& addon : all) {
            for (size_t i = 0; addon->on && i < addon->panels.size(); ++i) {
                const auto panel = addon->panels[i];
                if (panel.space != space || (panel.poll && !panel.poll(panel.user))) {
                    continue;
                }

                ImGui::PushID(panel.id.c_str());
                if (ImGui::CollapsingHeader(panel.label.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
                    call(*addon, panel.id, panel.draw, panel.user);
                }

                ImGui::PopID();
            }
        }
    }

    void Addons::menu(const std::string& name) {
        bool first = true;
        for (auto& addon : all) {
            for (size_t i = 0; addon->on && i < addon->menus.size(); ++i) {
                if (const auto m = addon->menus[i]; m.menu == name) {
                    if (std::exchange(first, false)) {
                        ImGui::Separator();
                    }
                    call(*addon, addon->id + std::to_string(i), m.draw, m.user);
                }
            }
        }
    }

    std::vector<std::string> Addons::ownMenus() const {
        std::vector<std::string> out;
        for (auto& addon : all) {
            for (auto& menu : addon->menus) {
                if (menu.menu != "File" && menu.menu != "Edit" && menu.menu != "Add" && menu.menu != "Window"
                    && menu.menu != "Help"
                    && std::find(out.begin(), out.end(), menu.menu) == out.end()) {
                    out.push_back(menu.menu);
                }
            }
        }

        return out;
    }

    BB_Addon::View* Addons::view(const std::string& id) {
        for (auto& addon : all) {
            for (auto& view : addon->editors) {
                if (view.id == id) {
                    return &view;
                }
            }
        }

        return nullptr;
    }

    const BB_Addon::Tab* Addons::tab(const std::string& name) const {
        for (auto& addon : all) {
            for (auto& tab : addon->tabs) {
                if (tab.name == name) {
                    return &tab;
                }
            }
        }

        return nullptr;
    }

    bool Addons::drawEditor(const std::string& id) {
        for (auto& addon : all) {
            for (size_t i = 0; i < addon->editors.size(); ++i) {
                if (const auto v = addon->editors[i]; v.id == id) {
                    call(*addon, v.id, v.draw, v.user);
                    return true;
                }
            }
        }

        return false;
    }

    void Addons::windows() {
        for (auto& addon : all) {
            for (size_t i = 0; i < addon->windows.size(); ++i) {
                if (!addon->windows[i].shown) {
                    continue;
                }

                const auto window = addon->windows[i];
                ImGui::SetNextWindowSize({scaled(window.width), scaled(window.height)}, ImGuiCond_FirstUseEver);
                ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, {.5f, .5f});

                if (window.front) {
                    ImGui::SetNextWindowFocus();
                }

                bool open = true;
                if (ImGui::Begin((window.label + "###" + window.id).c_str(), &open, ImGuiWindowFlags_NoSavedSettings)) {
                    call(*addon, window.id, window.draw, window.user);
                }

                ImGui::End();
                if (i < addon->windows.size()) {
                    addon->windows[i].front = false;
                    addon->windows[i].shown &= open;
                }
            }
        }
    }

    bool Addons::released(const std::string& actor) const {
        return std::any_of(all.begin(), all.end(), [&](auto& a) { return a->released.count(actor) > 0; });
    }

    BB_World Addons::world() const {
        BB_World world = BB_WORLD_AS_SET;
        for (auto& addon : all) {
            world = std::max(world, addon->world);
        }
        return world;
    }

    void Addons::preferences() {
        ImGui::SetNextItemWidth(-scaled(80));
        inputText("##addons", filter_, "Search add-ons");
        ImGui::SameLine();

        if (ImGui::Button("Refresh", {scaled(74), 0})) {
            std::erase_if(all, [](auto& a) { return !a->on; });
            find(folder_);
        }

        ImGui::BeginChild("addonlist");
        std::string toggle;

        for (auto& addon : all) {
            if (lowered(addon->name + addon->category + addon->description).find(lowered(filter_)) ==
                std::string::npos) {
                continue;
            }

            ImGui::PushID(addon->id.c_str());
            bool on = addon->on;
            if (ImGui::Checkbox("##on", &on)) {
                toggle = addon->id;
            }

            ImGui::SameLine();
            if (ImGui::Selectable((addon->category + ": " + addon->name).c_str(), open_ == addon->id)) {
                open_ = open_ == addon->id ? "" : addon->id;
            }

            if (open_ == addon->id) {
                ImGui::Indent(scaled(28));
                ImGui::PushTextWrapPos(0);
                if (!addon->description.empty()) {
                    ImGui::TextUnformatted(addon->description.c_str());
                }

                ImGui::TextDisabled(
                    "%s%s%s",
                    addon->version.empty() ? "" : ("Version " + addon->version).c_str(),
                    addon->author.empty() ? "" : ", by ",
                    addon->author.c_str()
                );

                if (!addon->website.empty()) {
                    ImGui::TextDisabled("%s", addon->website.c_str());
                }

                if (!addon->problem.empty()) {
                    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0xf0, 0x9a, 0x5a, 255));

                    ImGui::TextUnformatted(addon->problem.c_str());
                    ImGui::PopStyleColor();
                }

                ImGui::PopTextWrapPos();
                for (size_t i = 0; addon->on && i < addon->panels.size(); ++i) {
                    if (const auto p = addon->panels[i]; p.space == BB_SPACE_PREFERENCES) {
                        call(*addon, p.id, p.draw, p.user);
                    }
                }

                ImGui::Unindent(scaled(28));
            }

            ImGui::PopID();
        }

        if (all.empty()) {
            ImGui::TextWrapped(
                "No add-ons yet. Put each one in its own folder in Data/SKSE/Plugins/Blenderborn/addons, then press Refresh."
            );
        }

        ImGui::Spacing();
        ImGui::PushTextWrapPos(0);

        ImGui::TextDisabled(
            "An add-on runs inside the game with full access to your computer, like any SKSE plugin. Only switch on ones you trust."
        );

        ImGui::PopTextWrapPos();
        ImGui::EndChild();

        if (!toggle.empty()) {
            editor_.deferred.push_back(
                [this, toggle] {
                    auto* addon = get(toggle); if (addon && addon->on) {
                        disable(toggle);
                    } else {
                        enable(toggle);
                    }
                }
            );
        }
    }
}   // namespace bb
