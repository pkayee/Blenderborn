# Testing in game

Opening, viewports, posing, replays, brought-in actors, effects and videos have been used in Skyrim 1.6.1170 with a large modlist. The rest has not been confirmed. Work down the list: each step relies on the ones before it. Use a throwaway save, and start without ENB. The log is in `Documents/My Games/Skyrim Special Edition/SKSE/Blenderborn.log`.

| | Try | Should happen | If not, look in |
|---|---|---|---|
| 1 | [Build it](../modules/skse/README.md#build) | `Blenderborn.dll` | Compiler output |
| 1b | Start the game and open the log | `Skyrim 1.6.1170.0, built for universal.` or your version | `plugin.cpp` |
| 2 | Load a save, press F10 | The interface appears, the world pauses | `overlay.cpp` |
| 3 | Look at the viewport | Your game, not black | `frames.cpp` |
| 4 | Drag with the middle mouse button | The view orbits, bones stay on the body | `camera.cpp` |
| 5 | Rotate the head | It turns in the picture | `game_host.cpp`, `perform` |
| 6 | Press F10, walk, save, reload | Everything is normal | `releaseStage` |
| 6b | Close, walk a few steps, open again, with physics hair and cloth | They stay on the body | `rig.h` |
| 6c | Press keys of other mods, such as a wheel menu, while Blenderborn is open | Nothing happens | `overlay.cpp`, `PollHook` |
| 7 | Change the open key, in SKSE Menu Framework and in Preferences | The new key works at once and after a restart, and choosing it does not open Blenderborn | `menu_framework.cpp` |
| 8 | Posing workspace, without moving the mouse over the other views | All four fill in, and again a few seconds later | `view_scheduler.cpp` |
| 8b | Preferences > *Play in every view*, then play | All views move, in turn | `view_scheduler.cpp` |
| 9 | Add a nearby actor and move their ring | They move, and return after F10 | `perform` |
| 9b | Add your follower | They join the cast | `game_host.cpp`, `formName` |
| 9c | Add a wolf, then open one of its own animations | Bones from head to paws, and it moves. Tails and ears with physics still swing | `body.cpp`, `rig.h` |
| 9d | Open an animation on an orc | It plays | `body.cpp`, `findAnimationSkeleton` |
| 9e | Add > Actor, search for someone far away | A copy appears in view within a few seconds. The real one has not moved | `game_host.cpp`, `make` and `keepCopies` |
| 9f | Close Blenderborn, save, load | No copy is left | `beforeSave` |
| 9g | Fly somewhere with F, then Shift F | The actor stands on the ground in front of you | `hit`, `bringIntoView` |
| 9h | Head and face: choose *Shouting*, then two moods at once | Both show | `perform` |
| 9i | Library > Sounds > Game dialogue, with Lydia active | Her lines appear within a minute, some in gold. A click plays one | `lines.cpp` |
| 9j | Wardrobe add-on, with Modex 3: give Lydia another outfit | She wears it within a second, and nothing of the old one shows | `modules/skse/src/wardrobe.cpp` |
| 9ja | The same with your own tempered or enchanted armor: another outfit, then *Undress* | It comes off. If not, the log says what stayed on | `wardrobe.cpp`, `check` |
| 9k | Close Blenderborn, look in her inventory | Her own clothes are on, and nothing was added | `giveBack` |
| 9l | Ctrl F with your character active, then with an orc and a Khajiit | Handles sit on eyes, brows, mouth and jaw. The log says where they were found | `GameHost::faceMarks`, `face_rig.cpp` |
| 9m | Drag the jaw at frame 0 and at 20, play | The mouth opens over time | `face_view.cpp` |
| 9n | Game dialogue, close and open Blenderborn, open it again | The list is there at once | `loadLines` |
| 9o | Press F1 over a viewport, then over the timeline | The manual opens at *Posing*, then at *The timeline* | `manual.cpp` |
| 9p | Close Blenderborn. Press Shift F10, fight somebody with magic and a bow for 20 seconds, press Shift F10, wait for *Replay saved*, press F10, play | Everybody repeats what they did, with the camera, effects, arrows, voices and sounds of the time. The log has a line beginning with *Replay:* that counts them | `replay.cpp` |
| 9q | Record again and go through a door | The replay ends and is saved | `replay.cpp` |
| 9r | Record with a sword drawn, sheathe it, open the replay, then close Blenderborn | The sword is in the hand in the film, and sheathed again afterwards | `game_host.cpp` |
| 9s | Open a replay, drag the number beside *Sounds* to 30%, play | Everything but voices is quieter | `timeline.cpp` |
| 9t | Record a new replay | Sounds are about as loud against each other as in the game, and not louder | `replay.cpp` |
| 9u | Open SKSE Menu Framework, Blenderborn > Replays, change a key and a slider, restart the game | Both are kept | `menu_framework.cpp` |
| 9z | Properties, nothing selected: tick Control the time of day and drag Hour with *Moves* on *Nothing by itself* | The sky and light follow while everybody stands still | `game_host.cpp` |
| 9za | Choose a rainy weather, then a clear one, then *As in the game*. Close Blenderborn. Do it again and save the game while it is open | Each shows within a second or two, and afterwards the old weather is back, also in the save | `game_host.cpp` |
| 9w | Bring in Ulfric with Add > Actor, then open another film, undo, close Blenderborn, and open and close it quickly, several times | No crash. He is gone at once, and the log says "has left" a second or two after time runs again | `game_host.cpp` |
| 9x | Save the game while a brought-in person is in the film, then load that save | They are not in it | `game_host.cpp` |
| 9y | Record a replay outdoors, load another save in Whiterun, open the replay and choose *Take me there* | Blenderborn closes, a loading screen, then it opens again with the film where it was recorded | `game_host.cpp`, `continueTrip` |
| 9ya | Then File > Go back to where I was | You are back in Whiterun | `game_host.cpp` |
| 9yb | The same with a replay from inside a house, and with one from before 0.8 | The same | `findArea` |
| 9yc | Open it again and choose *Bring the film here* | No crash, and you play your own part there | `game_host.cpp`, `scenes.cpp` |
| 9v | Library > Props: add a sword, a bucket, a chest and a chair, with the actor away from the middle of the stage | All stand on the ground beside the actor, and stay there while you scrub | `set.cpp` |
| 10 | Add > Box, then a prop, then a light | Each appears and is lit | `set.cpp` |
| 10b | Key a light's place and brightness on two frames, play | It travels and fades | `set.cpp` |
| 10c | Quit the game after using sounds, look in Task Manager | No SkyrimSE.exe is left | `overlay.cpp` |
| 11 | Add an effect, play | The spell's visuals | `playEffect` |
| 12 | Render 30 frames as PNG, then MP4 | Right length, nothing of the interface in shot | `direct.cpp`, `image.cpp` |
| 12a | Render at 1440p with *More detail* | The log says about `2.5 1.5` for what it saw, and the film is sharper than an enlarged one | `film.cpp`, `viewTurn` |
| 12aa | Render, open the film in a player, and render again | The second film is saved beside it, with a 2 | `video.cpp`, `close` |
| 12b | Add > Add a sound or voice file, then play and drag the playhead | You hear it in step, and it stops when you pause | `sound.cpp` |
| 12c | Select it, type what is said, play | The speaker's mouth moves | `lips.cpp`, `perform` |
| 12d | Click a camera key and set Roll to 30 | The picture tilts, and bones stay on the body | `camera.cpp`, `lean` |
| 12e | Add > Add rope | A rope from above to the hand, without gaps | `set.cpp` |
| 12f | File > Save a copy to share, walk away, open the copy | The film starts where you stand | `scenes.cpp` |
| 12g | Press the spark button above the viewport | Grass and water move, people stand still. After F10 they carry on | `letPeopleLive` |
| 12h | Edit > Add-ons, switch on *Hello Skyrim*, open the Hello tab | A tab, a menu and a panel appear, and go when you switch it off | `addons.cpp` |
| 13 | Repeat 3, 4 and 12 with ENB, then Community Shaders | Their look is in the picture | `overlay.cpp`, `draw` |
| 14 | Export an animation and play it through OAR | The same motion | `hkx.cpp` |

## Most likely to need work

- **ENB order.** ENB wraps the graphics device. If its effects are missing from the picture, the copy has to happen later.
- **Generated meshes.** If shapes do not appear, the game may not see files created while it runs. Restarting once would confirm that.
- **Lights.** Their brightness depends on the lighting mod in use.
- **Stepping the clock.** Cloth and particles may move slightly fast or slow while filming. Actors and cameras cannot: they come from the timeline.
