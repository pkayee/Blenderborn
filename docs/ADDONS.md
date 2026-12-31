# Add-on API

How to write an add-on for Blenderborn, and what every function does. The whole interface is one plain C header, [blenderborn_addon.h](../modules/addon/include/blenderborn_addon.h). You need nothing else: no CommonLib, no ImGui, no SKSE.

For using add-ons, see [addon](../modules/addon/README.md). The examples to read are [hello](../modules/addon/hello/hello.cpp), which uses each kind of thing once, [wardrobe](../modules/addon/wardrobe/wardrobe.cpp), which talks to another mod.

- [Your first add-on](#your-first-add-on)
- [Rules](#rules)
- [Adding things](#adding-things)
- [Drawing](#drawing)
- [Events](#events)
- [The interface](#the-interface)
- [Time](#time)
- [Actors and bones](#actors-and-bones)
- [Changing the film](#changing-the-film)
- [Remembering](#remembering)
- [The game](#the-game)
- [Clothes](#clothes)
- [Talking to other mods](#talking-to-other-mods)
- [Versions](#versions)
- [When something goes wrong](#when-something-goes-wrong)

## Your first add-on

An add-on is a folder with two files, in `Data/SKSE/Plugins/Blenderborn/addons`:

```
addons/wave/addon.json
addons/wave/wave.dll
```

`addon.json` is read without running anything, so the list in **Edit > Add-ons** can show it:

```json
{
  "id": "wave",
  "name": "Wave",
  "version": "1.0",
  "author": "You",
  "category": "Animation",
  "description": "Turns a head from side to side.",
  "library": "wave",
  "api": 1
}
```

| Field | |
|---|---|
| `id` | Short and unique. Your settings are stored under it, so do not change it later |
| `library` | The DLL's name without `.dll`. The same as `id` if left out. It must be in the add-on's own folder |
| `api` | `1` |
| `name`, `version`, `author`, `category`, `description`, `website` | Shown in the list |

`wave.cpp`, complete. It adds a command that keys a head turn at the playhead:

```cpp
#include "blenderborn_addon.h"
#include <cstring>

static const BB_Api* blenderborn;
static BB_Addon* self;

static void turn(void*) {
    int who = -1;
    for (int i = 0; i < blenderborn->actor_count(self); ++i) {
        BB_Actor a{};
        a.size = sizeof a;                       // always fill in the size first
        if (blenderborn->actor(self, i, &a) && a.active) who = i;
    }
    char name[128];
    for (int b = 0; b < blenderborn->bone_count(self, who); ++b) {
        if (!blenderborn->bone(self, who, b, name, sizeof name, nullptr) || !std::strstr(name, "[Head]")) continue;
        const float now = blenderborn->frame(self);
        BB_Transform t;
        blenderborn->bone_at(self, who, b, now, 0, &t);   // 0: relative to the parent, as keys are
        blenderborn->begin_edit(self, "Turn head");       // one undo step for all that follows
        blenderborn->key_bone(self, who, name, now, &t, BB_KEY_ROTATION);
        const float w = t.rotation[0], x = t.rotation[1], y = t.rotation[2], z = t.rotation[3];
        const float c = 0.966f, s = 0.259f;      // 30 degrees around the bone's own Z
        t.rotation[0] = w * c - z * s, t.rotation[1] = x * c + y * s;
        t.rotation[2] = y * c - x * s, t.rotation[3] = z * c + w * s;
        blenderborn->key_bone(self, who, name, now + 15, &t, BB_KEY_ROTATION);
        return;
    }
    blenderborn->notify(self, "This actor has no head.", 1);
}

BB_ADDON int blenderborn_register(const BB_Api* api, BB_Addon* me) {
    blenderborn = api, self = me;
    return blenderborn->add_operator(me, "wave.turn", "Turn the head", BB_CONTEXT_GLOBAL, "Ctrl Shift T", turn, nullptr, nullptr);
}
```

**Build it with this project:** put the folder in `modules/addon/`, add `blenderborn_addon(wave wave/wave.cpp)` to [addon/CMakeLists.txt](../modules/addon/CMakeLists.txt), and build. It ends up in the mod's zip.

**Build it on its own:** compile it into a 64-bit DLL with the header on the include path. With clang-cl or cl:

```sh
clang-cl /LD /O2 /EHsc /std:c++20 /I path\to\addon\include wave.cpp /Fe:wave.dll
```

To try a change, switch the add-on off, replace the DLL, and switch it on again. The game can keep running.

## Rules

- **One thread.** Every call into your code comes on the same thread, and you may only call Blenderborn from it. Work that takes long belongs on a thread of your own. Hand its result over in `BB_ON_UPDATE`.
- **Sizes first.** Structs with a `size` field want `sizeof` in it before you pass them, also when Blenderborn fills them in. Without it the call returns 0.
- **Text** is UTF-8. What you pass in is copied, so it may go away afterwards. What you get back is written to your own buffer and always ends in a zero.
- **Actors by index** are only good until the cast changes. To remember one, keep its `ref`.
- **1 is yes, 0 is no.** Functions that can fail return 0, and change nothing. A wrong index or name is safe to pass.
- **Units** are the game's: 70 to a meter, Z up, Y forward. Angles are degrees, rotations are quaternions as `w x y z`. Frames may lie between whole numbers.
- **C++ exceptions** may not leave your functions. If one does, that panel or handler stops, and the user is told.

## Adding things

Call these from `blenderborn_register`. All return 1, or 0 if the id or name is taken or something is missing. `user` is handed to your functions as it is. Everything you added disappears when the add-on is switched off, so `blenderborn_unregister` only has to stop what you started yourself. It is optional.

| Function | Adds |
|---|---|
| `add_operator(self, id, label, context, shortcut, run, poll, user)` | A command. It appears in F3 search, and in Preferences > Shortcuts, where users can change its key |
| `add_panel(self, id, label, space, draw, poll, user)` | A folding section in Properties, the Outliner or your own entry in Edit > Add-ons |
| `add_editor(self, id, label, draw, user)` | A new kind of editor, which any area of the screen can show. No spaces or brackets in the id |
| `add_window(self, id, title, width, height, draw, user)` | A floating window. Hidden until you call `show_window` |
| `add_workspace(self, name, layout)` | A tab at the top |
| `add_menu(self, menu, draw, user)` | Entries in File, Edit, Add, Window or Help. Any other name makes a new menu |
| `add_handler(self, event, run, user)` | A function to call when something happens. See [Events](#events) |

**`id`** starts with your add-on's name by custom: `wave.turn`.

**`context`** says where the mouse has to be for the shortcut: `BB_CONTEXT_GLOBAL`, `BB_CONTEXT_VIEW3D`, or `BB_CONTEXT_KEYS` for the timeline and its relatives.

**`shortcut`** is written as `"Ctrl Shift K"`, `"F5"` or `"Numpad 7"`, or NULL. If somebody already uses it, your command is added without one.

**`poll`** returns 0 while a command or panel makes no sense, such as with nobody in the film. NULL means always. A panel is hidden then, and a command says it is not available.

**`space`** is `BB_SPACE_PROPERTIES`, `BB_SPACE_OUTLINER` or `BB_SPACE_PREFERENCES`.

**`layout`** divides the screen with `columns` and `rows`, each followed by the share of its first half and then two halves:

```
columns 0.75 (rows 0.7 Camera Timeline) (rows 0.5 my.editor Properties)
```

The names are `Camera`, `View`, `Timeline`, `DopeSheet`, `Graph`, `Outliner`, `Properties`, `Library`, and the ids of editors you added, which must come first.

## Drawing

A draw function builds its interface anew every frame, with the functions of the `BB_Ui` it is given. There are no widgets to keep. `ui` is only valid inside that call.

```cpp
static float height = 20;
static void panel(const BB_Ui* ui, void*) {
    ui->text("How high?");
    if (ui->slider_float("Height", &height, 1, 100)) { /* just changed */ }
    if (ui->button("Jump")) jump();
}
```

Controls that change something take a pointer to your variable, change it in place, and return 1 when the user just did something.

| Function | |
|---|---|
| `label(text)`, `text(text)`, `heading(text)` | A line, a paragraph that wraps, a title with a rule |
| `tooltip(text)` | For the control before it |
| `button(label)`, `wide_button(label)` | 1 when clicked |
| `operator_button(id)` | A button for any command, with its own label |
| `checkbox(label, &value)` | `value` is 0 or 1 |
| `slider_int`, `slider_float(label, &value, from, to)` | |
| `drag_float(label, &value, speed)` | Without limits |
| `input_done()` | 1 when the control before it was just let go of. The moment to save, or to make an undo step |
| `color(label, rgb)` | Three floats from 0 to 1 |
| `input_text(label, buffer, size, hint)` | `hint` shows while it is empty |
| `combo(label, &index, items, count)` | A drop-down |
| `selectable(label, selected)` | A row to click. 1 for a click, 2 for a double click |
| `menu_item(label, shortcut, enabled)` | For menus. The shortcut is only shown |
| `begin_menu(label)`, `end_menu()` | A submenu. Call `end_menu` only if `begin_menu` returned 1 |
| `section(label, open)` | A header that folds. Draw what is inside if it returns 1. There is no end |
| `begin_list(id, height)`, `end_list()` | A box that scrolls. Height 0 takes all that is left, a negative one leaves that much |
| `begin_disabled(disabled)`, `end_disabled()` | Grays out what is between them |
| `push_id(number)`, `pop_id()` | Around each row of a loop, so that equal labels are told apart |
| `same_line()`, `separator()` | |
| `progress(part, text)` | A bar, from 0 to 1 |
| `width()` | What is left on this line, before the interface size is applied |

Two controls with the same label in one place are the same control to the interface, and only the first will work. Use `push_id`.

Draw a few hundred rows at most. For longer lists, offer a search.

## Events

| `add_handler` with | Called |
|---|---|
| `BB_ON_UPDATE` | Every frame while Blenderborn is open. Keep it short |
| `BB_ON_FRAME_CHANGE` | The playhead moved, by hand or playing |
| `BB_ON_PLAY`, `BB_ON_PAUSE` | |
| `BB_ON_PROJECT_OPENED` | A project was loaded, or a new one begun |
| `BB_ON_PROJECT_SAVING` | The last chance for `set_project_data` |
| `BB_ON_STAGE_OPENED`, `BB_ON_STAGE_CLOSED` | The user opened or closed Blenderborn. The game changes back to normal at the second |

Undo has no event. If you mirror something from the project, compare it in `BB_ON_UPDATE`, as the wardrobe does.

## The interface

| Function | |
|---|---|
| `notify(self, text, is_error)` | A message in the corner |
| `show_window(self, id, open)`, `window_shown(self, id)` | Your own windows |
| `show_workspace(self, name)` | Switches to a tab, also to `Stage`, `Posing`, `Animation` and `Film` |
| `run_operator(self, id)` | Runs any command a moment later. 0 if there is no such command. Blenderborn's own are in [SHORTCUTS.md](SHORTCUTS.md) and in F3 search. Their ids are in `Editor::registerOperators`, for example `play`, `undo`, `camera_key`, `bring_here` |

## Time

| Function | |
|---|---|
| `frame(self)`, `set_frame(self, frame)` | The playhead |
| `range(self, &start, &end, &fps)` | Any of the three may be NULL |
| `set_range(self, start, end)` | |
| `playing(self)`, `play(self, on)` | |

## Actors and bones

| Function | |
|---|---|
| `actor_count(self)`, `actor(self, index, &out)` | Who is in the film |
| `nearby(self, out, max)` | Who could be added: the player first, then by distance. Every element needs its `size` |
| `add_actor(self, ref, name)` | Someone who is loaded. Returns their index, also if they were in the film already, or -1 |
| `activate_actor(self, index)` | Makes this the one being posed |
| `bone_count(self, actor)`, `bone(self, actor, bone, name, name_size, &parent)` | Parents come before their children. Bone 0 is the actor's place on stage |
| `bone_at(self, actor, bone, frame, world, &out)` | `world` 0: relative to the parent, which is what keys hold. 1: on stage |

`BB_Actor`:

| Field | |
|---|---|
| `name`, `person` | The role, and who plays it |
| `ref` | `player`, `Plugin.esp\|0xFormID`, or `copy:...` for someone brought in from afar. Stays the same in every session |
| `active` | The one being posed |
| `child` | A child, by the game's own rules. If your add-on does anything meant for adults, leave them out, and ask again right before you act |
| `loaded` | Present in the game world. `form_id` is 0 if not |
| `form_id`, `distance` | |

Bone names are the skeleton's own, such as `NPC Head [Head]`. Creatures have other names, so look for what you need, and expect not to find it.

## Changing the film

Call `begin_edit(self, "What it does")` once, then change as much as you like. All of it is one undo step. Without it, your change becomes part of the step before.

| Function | |
|---|---|
| `key_bone(self, actor, bone, frame, &local, channels)` | `channels` adds up `BB_KEY_LOCATION`, `BB_KEY_ROTATION` and `BB_KEY_SCALE` |
| `key_face(self, actor, slider, frame, value)` | 0 to 1. The sliders are listed in [face.cpp](../modules/stage/src/face.cpp), for example `BlinkLeft`, `Aah`, `Expression: Happy` |
| `add_note(self, frame, text, is_event)` | An event is exported as an animation annotation. A note is only for people |
| `add_line(self, frame, actor, text, sound_file)` | Something said. Text or file may be NULL. A path that begins with `sound\` is read from the game, archives included. Actor -1 is for music and surroundings |
| `key_camera(self, frame, &camera)`, `camera_at(self, frame, &out)` | The film camera |

`BB_Camera` looks at `target` from `distance` away. `yaw` turns around it, and `pitch` is how far it looks down: 0 is level, 90 is straight down. `fov` is the vertical field of view, `shake` is handheld movement in degrees, and `cut` 1 jumps to this key instead of gliding.

## Remembering

| Function | Where |
|---|---|
| `set_setting(self, key, value)`, `setting(self, key, out, size)` | On this computer, for every film |
| `set_project_data(self, key, value)`, `project_data(self, key, out, size)` | In the open project. Part of undo if you call `begin_edit` first, and part of the file when it is saved |

Values are text. NULL deletes one. The getters return 0 if there is none. Longer text than your buffer is cut off. Every add-on has its own keys.

## The game

| Function | |
|---|---|
| `set_world(self, world)` | `BB_WORLD_STILL`, `BB_WORLD_LIVING` for grass, wind and water without people, or `BB_WORLD_RUNNING`. `BB_WORLD_AS_SET` gives the choice back to the user |
| `release_actor(self, actor, released)` | 1: Blenderborn stops posing this one, so the game or another mod can |
| `start_recording(self, actors, count)`, `recording(self)`, `stop_recording(self, keep)` | Captures what the game plays on them. `recording` is the number of frames so far, or -1. `stop_recording` turns it into keys and returns how many frames |
| `game_actor(self, ref)` | An `RE::Actor*`, for add-ons that use CommonLib or pass actors to other mods. NULL if not loaded. Ask again each time: it does not stay valid |
| `later(self, run, user)` | Runs a function on the game's own thread, a moment later. Anything that changes the game world belongs there. It is dropped if the add-on is switched off in between |

Whatever you override ends when the add-on is switched off.

**Leave no trace.** Blenderborn promises that nothing it does ends up in a save. If you change the game yourself, through `game_actor` or another mod, change it back at `BB_ON_STAGE_CLOSED` and in `blenderborn_unregister`.

## Clothes

Added in 0.5.1.

| Function | |
|---|---|
| `worn(self, actor_ref, out, max)` | What someone wears right now, without weapons and shields. Returns how many |
| `dress(self, actor_ref, item_refs, count)` | Puts exactly these on, and takes the rest off. An outfit's `ref` stands for all that is in it. `count` 0 takes everything off, and -1 gives them their own clothes back |
| `item(self, ref, form_id, &out)` | Looks up a piece of clothing or an outfit. By `form_id` if `ref` is NULL. 0 if it is something else |

```cpp
const char* robe = "Skyrim.esm|0x10F572";
if (BB_HAS(blenderborn, dress)) blenderborn->dress(self, "player", &robe, 1);
```

- Blenderborn lends actors what they do not own, and takes it back. When it closes, and before the game saves, everyone wears their own clothes again. Dress them anew at `BB_ON_STAGE_OPENED`, or do as the wardrobe does: keep what you want in the project, and compare it in `BB_ON_UPDATE`.
- `dress` returns 0 for **children**. Their clothes cannot be changed, by any add-on.
- The change takes effect a moment later, while the world runs briefly. Until then `worn` still tells the old state.
- `slots` in `BB_Item` are the game's body slots, `1 << (slot - 30)`: 32 is the body, 33 the hands, 37 the feet. Two pieces that share one cannot be worn together.
- Save `ref`, not `form_id`. Form IDs change with the load order.

## Talking to other mods

**With an SKSE message.** Many plugins hand out their interface this way. Their header shows the plugin's name, the message type and the struct. Send it with `send_message` in place of SKSE's `Dispatch`:

```cpp
struct Ask { void* (*get)(unsigned revision) = nullptr; } ask;
if (BB_HAS(blenderborn, send_message) && blenderborn->send_message(self, "Modex", 0x4D4F4458, &ask, sizeof(void*)) && ask.get)
    modex = ask.get(1);
```

The sender the other plugin sees is Blenderborn. Do not ask while the game is starting. Ask when you first need it, as the other mod may be missing or not ready.

**With exported functions.** Others export a function from their DLL: `GetProcAddress(GetModuleHandleA("Example.dll"), "RequestPluginAPI_Scene")`.

Either way, work without the other mod: say what is missing, and return.

## Versions

`BB_ADDON_API` and `"api"` stay at 1 as long as old add-ons keep working. New functions are only added at the end of `BB_Api` and `BB_Ui`. Check for one that was added later before you use it:

```cpp
if (!BB_HAS(api, dress)) return api->notify(me, "This needs Blenderborn 0.5.1 or newer.", 1), 0;
```

| Since | |
|---|---|
| 0.4.0 | Everything not listed below |
| 0.5.1 | `send_message`, `item`, `worn`, `dress`, `BB_Item`, `BB_HAS` |

## When something goes wrong

- The list in **Edit > Add-ons** says why an add-on could not start. `blenderborn_register` returning 0 counts as a failure: say why with `notify`.
- *Windows could not load it (error 126)* means that a DLL yours depends on is missing. Put it in the add-on's folder, or link the C++ library into yours with `/MT`.
- If the game closes while an add-on starts, that add-on is switched off the next time.
- Lists, menus and ids that you leave open are closed for you, but the rest of that panel may look odd.
- An access violation in your code takes the game down, like in any SKSE plugin. A crash logger will name your DLL.
