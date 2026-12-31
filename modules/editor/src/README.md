# modules/editor/src

Implementation of the [public headers](../include/blenderborn/editor/README.md).

| File | Responsibility |
|---|---|
| [direct.cpp](direct.cpp) | Casting, choosing the next picture, filming. Start here to see how the game is driven |
| [editor.cpp](editor.cpp) | The main loop, the bars at the top and bottom, playback, inserting keys |
| [operators.cpp](operators.cpp) | Every command, with its name and default shortcut |
| [layout.cpp](layout.cpp) | Splitting the screen into areas, and the workspaces |
| [files.cpp](files.cpp) | Opening and saving films, and the settings |
| [popups.cpp](popups.cpp) | The windows that ask something: files, export, rendering, preferences |
| [viewport.cpp](viewport.cpp) | One viewport: the picture, what is drawn over it, and what a click does |
| [view3d.cpp](view3d.cpp) | G, R, S and the in-between tools, flying, and framing the selection |
| [keys.cpp](keys.cpp) | Selecting and moving keys, and the Graph Editor |
| [menus.cpp](menus.cpp) | Right-click menus, copying keys, breakdowns and the other pose tools |
| [audio.cpp](audio.cpp) | Lines and sounds: adding, playing in step, the Sounds library, subtitles |
| [addons.cpp](addons.cpp) | Finds, loads and hosts add-ons, and the functions they can call |
| [scenes.cpp](scenes.cpp) | Moving a film to the player, giving roles to other actors, copies to share |
| [panels.cpp](panels.cpp) | Outliner and Library |
| [properties.cpp](properties.cpp) | The Properties panel |
| [face_panel.cpp](face_panel.cpp) | Head, eyes, brows, mouth and mood |
| [face_view.cpp](face_view.cpp) | Handles on a face, dragged in the viewport |
| [keymap.cpp](keymap.cpp) | Shortcut lookup, names and clash detection |
| [open_key.cpp](open_key.cpp) | Capturing and matching the open key |
| [logo.cpp](logo.cpp) | The logo, read from the mod folder and sized to fit |
| [manual.cpp](manual.cpp) | The manual window: pages, search, links that run commands |
| [timeline.cpp](timeline.cpp) | The Timeline and Dope Sheet, and the mouse in them |
| [timeline_rows.cpp](timeline_rows.cpp), [timeline_frame.h](timeline_frame.h) | What each of their rows shows |
| [rows.cpp](rows.cpp) | How what is on the timeline is sorted into rows |
| [ui.cpp](ui.cpp) | Theme, icons and small widgets |
| [ui.h](ui.h) | Colors and helpers shared by these files |
| [each_key.h](each_key.h) | One visitor over everything on the time axis |
| [font.cpp](font.cpp) | Loads the font generated at build time |
