/* Blenderborn add-ons. This one header is all an add-on needs. Plain C, so any compiler and language can use it.
 *
 * An add-on is a folder in Data/SKSE/Plugins/Blenderborn/addons with an addon.json and a DLL that exports
 *     int  blenderborn_register(const BB_Api* api, BB_Addon* self);     0 = could not start, see api->notify
 *     void blenderborn_unregister(const BB_Api* api, BB_Addon* self);   optional
 * As in Blender, register() adds panels, editors, windows, workspaces, menus, operators and handlers. Whatever an
 * add-on added is removed when it is switched off, so unregister() only has to stop what it started itself.
 *
 * Everything is called on one thread, and may only be used on that thread. Text is UTF-8. Text you pass in is
 * copied. Structs begin with their size, and new fields and functions are only ever added at the end. */
#ifndef BLENDERBORN_ADDON_H
#define BLENDERBORN_ADDON_H
#include <stddef.h>
#include <stdint.h>

#define BB_ADDON_API 1
#ifdef _WIN32
    #define BB_EXPORT __declspec(dllexport)
#else
    #define BB_EXPORT __attribute__((visibility("default")))
#endif
#ifdef __cplusplus
    #define BB_ADDON extern "C" BB_EXPORT
#else
    #define BB_ADDON BB_EXPORT
#endif

#ifdef __cplusplus
extern "C" {
#endif
typedef struct BB_Addon BB_Addon;   /* this add-on, for Blenderborn to know whose things are whose */
typedef struct BB_Ui BB_Ui;
typedef void (*BB_Draw)(const BB_Ui* ui, void* user);
typedef void (*BB_Run)(void* user);
typedef int (*BB_Poll)(void* user);   /* 0 = not available right now. May be NULL, meaning always */

/* What a draw function builds its interface with. Values are changed in place, and the return value is 1 when the
 * user just did something. Only valid inside the draw function it was given to. */
struct BB_Ui {
    uint32_t size;
    void (*label)(const char* text);
    void (*text)(const char* text);   /* wraps */
    void (*heading)(const char* text);
    void (*tooltip)(const char* text);   /* for the control before it */
    void (*separator)(void);
    void (*same_line)(void);
    int (*button)(const char* label);
    int (*wide_button)(const char* label);
    int (*checkbox)(const char* label, int* value);
    int (*slider_int)(const char* label, int* value, int from, int to);
    int (*slider_float)(const char* label, float* value, float from, float to);
    int (*drag_float)(const char* label, float* value, float speed);
    int (*color)(const char* label, float rgb[3]);
    int (*input_text)(const char* label, char* buffer, int buffer_size, const char* hint);
    int (*combo)(const char* label, int* index, const char* const* items, int count);
    int (*selectable)(const char* label, int selected);   /* 2 = double click */
    int (*menu_item)(const char* label, const char* shortcut, int enabled);
    int (*begin_menu)(const char* label);   /* end_menu only if it returned 1 */
    void (*end_menu)(void);
    int (*section)(const char* label, int open);   /* a header that folds. Draw what is inside if it returns 1 */
    void (*begin_list)(const char* id, float height);   /* a scrolling box. 0 = all that is left, negative = leave that much */
    void (*end_list)(void);
    void (*begin_disabled)(int disabled);
    void (*end_disabled)(void);
    void (*push_id)(int id);   /* tells equal labels in a loop apart */
    void (*pop_id)(void);
    void (*progress)(float part, const char* text);
    void (*operator_button)(const char* operator_id);
    float (*width)(void);   /* left on this line */
    int (*input_done)(void);   /* the control before it was just let go of */
};

typedef enum { BB_SPACE_PROPERTIES = 0,
               BB_SPACE_OUTLINER = 1,
               BB_SPACE_PREFERENCES = 2 } BB_Space;
typedef enum { BB_CONTEXT_GLOBAL = 0,
               BB_CONTEXT_VIEW3D = 1,
               BB_CONTEXT_KEYS = 2 } BB_Context;
typedef enum {
    BB_ON_UPDATE = 0,   /* every frame while the interface is open */
    BB_ON_FRAME_CHANGE = 1,   /* the playhead moved */
    BB_ON_PLAY = 2,
    BB_ON_PAUSE = 3,
    BB_ON_PROJECT_OPENED = 4,
    BB_ON_PROJECT_SAVING = 5,   /* last chance for set_project_data */
    BB_ON_STAGE_OPENED = 6,   /* the user opened Blenderborn */
    BB_ON_STAGE_CLOSED = 7,
    BB_EVENT_COUNT = 8
} BB_Event;
typedef enum {
    BB_WORLD_AS_SET = 0,   /* what the user chose */
    BB_WORLD_STILL = 1,
    BB_WORLD_LIVING = 2,   /* grass, wind and water move, characters wait */
    BB_WORLD_RUNNING = 3
} BB_World;
enum { BB_KEY_LOCATION = 1,
       BB_KEY_ROTATION = 2,
       BB_KEY_SCALE = 4 };

typedef struct {
    uint32_t size;
    char name[128];   /* the role */
    char person[128];   /* whoever plays it */
    char ref[128];   /* "player" or "Plugin.esp|0xFormID" */
    int active;   /* the one being posed */
    int child;   /* a child, by the game's own rules */
    int loaded;   /* present in the game world right now */
    uint32_t form_id;
    float distance;   /* from the player, for nearby() */
} BB_Actor;
/* Something to wear. An outfit is a set the game knows by one name. */
typedef struct {
    uint32_t size;
    uint32_t form_id;   /* changes with the load order, so do not save it */
    char ref[128];   /* "Plugin.esp|0xFormID", which does not. Use this to remember an item */
    char name[128];
    char plugin[128];
    uint32_t slots;   /* the parts of the body it covers, as the game's bits: 1 << (slot - 30). 0 for an outfit */
    int is_outfit;
} BB_Item;
typedef struct {
    float location[3], rotation[4] /* w x y z */, scale[3];
} BB_Transform;
typedef struct {
    uint32_t size;
    float target[3], yaw, pitch, roll, distance, fov, shake;
    int cut;
} BB_Camera;

typedef struct BB_Api {
    uint32_t size;
    uint32_t version;

    /* ---- adding things */
    /* `id` is yours to choose, for example "myaddon.do_it". It shows up in F3 search and in Preferences > Shortcuts.
     * `shortcut` is written like "Ctrl Shift K", or NULL. */
    int (*add_operator)(
        BB_Addon*,
        const char* id,
        const char* label,
        BB_Context context,
        const char* shortcut,
        BB_Run run,
        BB_Poll poll,
        void* user
    );
    int (*add_panel)(
        BB_Addon*,
        const char* id,
        const char* label,
        BB_Space space,
        BB_Draw draw,
        BB_Poll poll,
        void* user
    );
    /* A new kind of editor, which any area of the screen can show. */
    int (*add_editor)(BB_Addon*, const char* id, const char* label, BB_Draw draw, void* user);
    int (*add_window)(
        BB_Addon*,
        const char* id,
        const char* title,
        float width,
        float height,
        BB_Draw draw,
        void* user
    );
    /* A tab at the top. The layout names editors and divides the screen:
     *     "columns 0.75 (rows 0.7 Camera Timeline) (rows 0.5 my.editor Properties)"
     * Editors: Camera, View, Timeline, DopeSheet, Graph, Outliner, Properties, Library, or the id of one you added. */
    int (*add_workspace)(BB_Addon*, const char* name, const char* layout);
    /* `menu`: File, Edit, Add, Window, Help, or a name of your own for a new menu. */
    int (*add_menu)(BB_Addon*, const char* menu, BB_Draw draw, void* user);
    int (*add_handler)(BB_Addon*, BB_Event event, BB_Run run, void* user);

    /* ---- the interface */
    void (*show_window)(BB_Addon*, const char* id, int open);
    int (*window_shown)(BB_Addon*, const char* id);
    void (*show_workspace)(BB_Addon*, const char* name);
    void (*notify)(BB_Addon*, const char* text, int is_error);
    int (*run_operator)(BB_Addon*, const char* id);   /* any command, also Blenderborn's own */

    /* ---- time */
    float (*frame)(BB_Addon*);
    void (*set_frame)(BB_Addon*, float frame);
    void (*range)(BB_Addon*, int* start, int* end, float* fps);
    void (*set_range)(BB_Addon*, int start, int end);
    int (*playing)(BB_Addon*);
    void (*play)(BB_Addon*, int on);

    /* ---- the film. Call begin_edit once before a change, or a group of them: it makes one undo step. */
    void (*begin_edit)(BB_Addon*, const char* label);
    int (*actor_count)(BB_Addon*);
    int (*actor)(BB_Addon*, int index, BB_Actor* out);
    int (*nearby)(BB_Addon*, BB_Actor* out, int max);   /* who could be added. Returns how many were filled in */
    int (*add_actor)(BB_Addon*, const char* ref, const char* name);   /* its index, or -1 */
    void (*activate_actor)(BB_Addon*, int index);
    int (*bone_count)(BB_Addon*, int actor);
    int (*bone)(BB_Addon*, int actor, int bone, char* name, int name_size, int* parent);
    /* `world` 1: on stage. 0: relative to the parent bone, which is what keys hold. */
    int (*bone_at)(BB_Addon*, int actor, int bone, float frame, int world, BB_Transform* out);
    int (*key_bone)(BB_Addon*, int actor, const char* bone, float frame, const BB_Transform* local, int channels);
    int (*key_face)(BB_Addon*, int actor, const char* slider, float frame, float value);
    void (*add_note)(BB_Addon*, float frame, const char* text, int is_event);
    int (*add_line)(BB_Addon*, float frame, int actor, const char* text, const char* sound_file);   /* text or file may be NULL */
    void (*key_camera)(BB_Addon*, float frame, const BB_Camera* camera);
    void (*camera_at)(BB_Addon*, float frame, BB_Camera* out);

    /* ---- remembering */
    void (*set_setting)(BB_Addon*, const char* key, const char* value);   /* on this computer */
    int (*setting)(BB_Addon*, const char* key, char* out, int out_size);   /* 0 if there is none */
    void (*set_project_data)(BB_Addon*, const char* key, const char* value);   /* in the open project */
    int (*project_data)(BB_Addon*, const char* key, char* out, int out_size);

    /* ---- the game */
    /* Overrides how much of the world moves, until you set BB_WORLD_AS_SET or are switched off. */
    void (*set_world)(BB_Addon*, BB_World world);
    /* 1: Blenderborn stops posing this actor, so the game or another mod can animate it. */
    void (*release_actor)(BB_Addon*, int actor, int released);
    /* Captures what the game plays on these actors. stop_recording turns it into keys and returns the frames. */
    int (*start_recording)(BB_Addon*, const int* actors, int count);
    int (*recording)(BB_Addon*);   /* frames so far, or -1 */
    int (*stop_recording)(BB_Addon*, int keep);
    /* RE::Actor*, for add-ons that talk to other mods. NULL if not loaded. Look it up again each time. */
    void* (*game_actor)(BB_Addon*, const char* ref);
    /* Runs on the game's own thread, a moment later. For anything that changes the game world. */
    void (*later)(BB_Addon*, BB_Run run, void* user);

    /* ---- added in Blenderborn 0.5.1. Check api->size before use, see BB_HAS */
    /* Sends an SKSE message to another plugin, which is how many offer their interface. 0 if nobody took it. */
    int (*send_message)(BB_Addon*, const char* plugin, uint32_t type, void* data, uint32_t size);
    /* Looks up clothing or an outfit, by `ref`, or by `form_id` if ref is NULL. 0 if it is neither. */
    int (*item)(BB_Addon*, const char* ref, uint32_t form_id, BB_Item* out);
    /* What an actor wears right now, without weapons and shields. Returns how many were filled in. */
    int (*worn)(BB_Addon*, const char* actor_ref, BB_Item* out, int max);
    /* Puts exactly these on, by ref, and takes the rest off. An outfit stands for what is in it. count -1: back to
     * their own clothes. It lasts until Blenderborn closes, and is never saved: dress them again on
     * BB_ON_STAGE_OPENED. 0 if the actor is not loaded, or is a child, whose clothes cannot be changed. */
    int (*dress)(BB_Addon*, const char* actor_ref, const char* const* item_refs, int count);
} BB_Api;

/* 1 if this Blenderborn has the function, for the ones added later:  if (BB_HAS(api, dress)) ... */
#define BB_HAS(api, function) ((api)->size >= offsetof(BB_Api, function) + sizeof((api)->function))

typedef int (*BB_Register)(const BB_Api* api, BB_Addon* self);
typedef void (*BB_Unregister)(const BB_Api* api, BB_Addon* self);
#ifdef __cplusplus
}
#endif
#endif
