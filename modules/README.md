# modules

Everything that is compiled into the mod. Each folder is one CMake target with its own `CMakeLists.txt`, and may only use those above it.

| Module | Target | What it is |
|---|---|---|
| [core](core/README.md) | `bb_core` | Actors, curves, keys, IK, cameras, undo |
| [io](io/README.md) | `bb_io` | Every file format |
| [stage](stage/README.md) | `bb_stage` | The contract with the game, camera sharing, filming, sound, replays |
| [editor](editor/README.md) | `bb_editor` | The interface, and the loop that tells the game what to draw next |
| [addon](addon/README.md) | `bb_addon_*` | The add-on interface, and the add-ons that come with the mod |
| [skse](skse/README.md) | `BlenderbornSKSE` | The mod's DLL: Skyrim's camera, actors, scene graph, clock and finished frames |

A module looks like this:

```
core/
  CMakeLists.txt
  include/blenderborn/core/   headers other modules use:  #include "blenderborn/core/document.h"
  src/                        everything else
```

`skse` and the add-ons are what others load, so they have no public headers, apart from `addon/include/blenderborn_addon.h`.
