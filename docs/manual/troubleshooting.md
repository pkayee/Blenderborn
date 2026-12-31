# Troubleshooting

Look for what you see.

## It does not open

- Was the game started through **SKSE**? Is **Address Library** installed for your game version?
- Load a save first. It does not open in the main menu or while loading.
- Another mod may use the key. Change it in SKSE Menu Framework.
- Read the log: `Documents/My Games/Skyrim Special Edition/SKSE/Blenderborn.log`.

## The viewport is black or empty

- *Waiting for the game to draw this view* goes away after a moment. If not, turn the view.
- You may be inside a wall or below the ground. Press **Home**.

## My pose disappears

You moved the playhead with Auto Key off. Switch on the round button, or press **I** before you move on.

## Nothing moves when I play

- There is only one key. A movement needs two.
- The keys belong to somebody else. Check who is active.
- *Start* and *End* above the timeline do not include them.

## I cannot move something

- Look at the status bar. A move may still be waiting for your click. **Esc** ends it.
- A dialog may be open.
- Another actor is active. Click the name tag of the one you want.

## Somebody is missing

- *Is not loaded right now*: they are too far away. Bring them near you in the game, or add them through the search.
- A copy did not come: try again outdoors, and give it some seconds.

## An actor is stretched or broken

- Close Blenderborn and open it again.
- Make sure you did not open an animation made for another kind of creature.
- If it stays, send the log. It says which skeleton was used.

## Hair, cloth or a tail behaves oddly

Physics keeps going while time stands still, or starts late. Go back a few frames and play into the moment. In a video, start 15 frames early.

## A replay does not start, or something is missing in it

- Nothing happens on **Shift F10**: another mod may use it. Choose a different key in SKSE Menu Framework, under **Blenderborn > Replays**.
- *Not here right now*: those people are not loaded. Go to where it was recorded, or right-click their name and choose **Give this role to**.
- Nothing but sky or ground: the film is still where it was recorded. Choose **File > Go to where the film was set up**, or **File > Move the film to where I stand**. Then give the parts of people who are not here to somebody else, or bring them in with **Give this role to**.
- Only the nearest 12 people are recorded. **Preferences > General** changes that.
- In first person, your own body may have moved less than you expect. Record in third person if it matters.
- No sounds: the first replay after starting the game first has to read the names of all sounds, so give it a few seconds. The log says how many were found.

## An effect does not show

- Effects need time to run. Press **Space**.
- Some spells show nothing on the caster. Try another one of the same school.

## A prop is invisible

- Its *Visible* may be off on this frame.
- It may be tiny, huge, or behind something. Click it in the Outliner and press **Numpad Decimal** over a 3D view. The box shows where it is, even if you cannot see the model.
- Fire, smoke and mist are made of particles, which need time to run. Press **Space**.
- Props from films made before 0.7.1 have no box until you add them again. They still show.
- Still nothing? The log says what was found in the model, how big it is and where it went.
- Generated shapes may need the game to be started once more.

## A light does nothing

Raise *Brightness* and *Reach*. Lighting mods and ENB differ a lot. At noon, hardly any light shows.

## No sound, or no voice

- FUZ, XWM and MP4 need `ffmpeg.exe`, which comes with the mod. If it is missing, install the mod again.
- Is *Volume* at 0? Is the speaker far from the camera?

## Sounds are too loud

Drag the number beside *Sounds* in [the timeline](timeline.md) to the left. For new replays, set the volume of recorded sounds in SKSE Menu Framework, **Blenderborn > Replays**.

## The mouth does not move

- The line needs a **Speaker**, and *Move the mouth* ticked.
- Type what is said under *Says*.

## The face handles are beside the face

Properties, **Head and face > Fit the handles**.

## The video has ghosts or smears

Raise *Hold frames* to 4 or more. Or switch off TAA, DLSS or frame generation while you render.

## The video could not be written

A film is never lost: if ffmpeg, the program that writes videos, breaks down, Blenderborn tries it in other ways, and in the end saves PNG frames. `Blenderborn.log` says what happened, in the lines that start with *Video:*.

**Many lines with "crashed"?** Something on the computer disturbs ffmpeg. The first such line names the file it crashed in.

- With Mod Organizer 2, add `ffmpeg.exe` and `Blenderborn-ffmpeg.exe` to its *executables blacklist*, under *Settings > Workarounds*. Videos do not need Mod Organizer.
- Programs that change other programs, such as Windhawk, can do the same. Exclude `ffmpeg.exe` there.
- An overlay or a virus scanner can do the same. Turn it off to try.

Other things to know:

- The video is made in Windows' temporary folder, usually on drive C, and then moved. It needs room in both places.
- *could not be moved*: the folder is read-only, or the old video is open in a player. The message says where the finished video is.
- If the sound is beside the video as a WAV file, ffmpeg only worked without it.

## The video is not where I expect it

Give a full path under *Folder*. With Mod Organizer 2, also look in *Overwrite*.

## The game crashed

1. Your film is in `autosave.bborn`, at most two minutes old. See [Projects](projects.md).
2. If an add-on was starting, it is switched off now.
3. Send `Blenderborn.log` and the crash log when you report it.

## I cannot right-click in Windows after playing

Look in Task Manager for a **SkyrimSE.exe** that is still running, and end it.

## My shortcuts do something else

**Preferences > Shortcuts** has a button to reset all of them.
