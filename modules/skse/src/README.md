# modules/skse/src

| File | Responsibility |
|---|---|
| [plugin.cpp](plugin.cpp) | SKSE entry point, and cleaning up around saves and loads |
| [overlay.cpp](overlay.cpp), [.h](overlay.h) | The hook on `Present`, the order of work in a frame, and input |
| [game_host.cpp](game_host.cpp), [.h](game_host.h) | Actors, faces, clock, effects, recording, the load order as a library |
| [camera.cpp](camera.cpp), [.h](camera.h) | Flying the free camera, and reading back the lens really used |
| [mixed_frames.cpp](mixed_frames.cpp), [.h](mixed_frames.h) | Whether TAA, DLSS or FSR is on, which need several frames for a sharp picture |
| [frames.cpp](frames.cpp), [.h](frames.h) | Copying the finished frame to textures and to memory |
| [set.cpp](set.cpp), [.h](set.h) | Props and lights |
| [menu_framework.cpp](menu_framework.cpp), [.h](menu_framework.h) | The optional settings page in SKSE Menu Framework |
| [rig.h](rig.h) | Posing the live 3D, and keeping hair and cloth with the body. No engine types, so it is tested |
| [lines.cpp](lines.cpp), [who_speaks.h](who_speaks.h) | Everything a character can say, and its recordings |
| [replay.cpp](replay.cpp), [.h](replay.h) | Recording what happens while the player plays |
| [sound_names.cpp](sound_names.cpp) | Finds the file behind a playing sound |
| [forms.h](forms.h) | Names for records that survive a changed load order |
| [wardrobe.cpp](wardrobe.cpp) | Changing clothes, and giving everyone their own back |
| [input_gate.h](input_gate.h) | Which key events are ours and which go on to the game |
| [input_sync.h](input_sync.h) | Lets go of keys whose release was lost to Alt+Tab |
| [input.h](input.h) | Game key events to presses of the keys that work during the game |
| [engine.h](engine.h) | Every engine field whose place depends on the Skyrim version |
| [target.h](target.h) | Which Skyrim versions this DLL accepts |
| [convert.h](convert.h) | Between our math and the engine's |
| [scancodes.h](scancodes.h) | Key codes |
| [pch.h](pch.h) | CommonLibSSE-NG, which must come first |

## Things to know before changing this

- **Overlays use the camera the frame was drawn with,** read back from the engine, not the one we asked for. They stay aligned even if the game answers a frame late or changes the lens.
- **Poses are applied twice:** at once, because a paused game does not update actors, and again after `Actor::Update` when it runs.
- **Physics mods write world positions, on every frame, also while time stands still.** Those bones are given the place they had when time stopped, relative to the body, and are put back after the camera has moved, just before drawing.
- **Input is taken out where the devices are read** (`PollHook`), because other mods hook every later step. While Blenderborn is open nothing reaches the game or other mods, except the release of keys that were already held.
- **Replays read the game's own lists** of effects, projectiles and subtitles once per finished frame, instead of hooking whatever adds to them. That covers other mods and needs no addresses. Sounds have no list that is safe to read from another thread, so `BSXAudio2GameSound::PlayImpl` is hooked, in its table of virtual functions.
- **Films larger than the game turn the camera by parts of a pixel.** Moving the picture itself, through the matrices, did nothing together with Community Shaders. A camera that turns works with any renderer.
- **No hard-coded offsets of our own.** `Present` is replaced through the swap chain's table, actor updates through a virtual function, everything else through CommonLib.
- **Check changes with the `universal` target.** There, CommonLib hides fields that move between versions, so using one directly does not compile. Go through [engine.h](engine.h). A single-target build would let the mistake through.
