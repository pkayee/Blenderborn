# Changelog


## 1.0.0

The first release.

### Fixed
- **The Wardrobe left armor on**, so that new armor went over the old. Tempered and enchanted pieces come off now, the body is refreshed at once, and what another mod keeps on is named.
- **Films looked softer than the game with DLSS, FSR or TAA.** They need several frames for a sharp picture and got one. *Hold frames* now starts at 8 when one of them is on, and fire and hair wait too.
- **Other views stayed empty or old until the mouse was over them.** A view whose picture was lost gets a new one, and pictures are taken again a few seconds later, when textures and people have arrived.
- **More detail** did nothing together with Community Shaders. The camera now turns by parts of a pixel instead, which does not depend on the renderer.
- A film whose old version is open in a player was left in the temporary folder. It is now saved beside the old one, with a number.

### Added
- **Play in every view**, in Preferences: the views take turns while you play.

### Changed
- Blenderborn no longer patches any game code.
- Opening and saving a film no longer changes the last digit of its rotations.
- The source is easier to read: the longest functions are split into steps, and those have room between them.

# EVERYTHING PRIOR TO THIS IS PRE RELEASE
## 0.11.0

### Added
- **The resolution of a film is chosen when you render it**: as the game, 720p, 1080p, 1440p, 4K or any height, whatever the size of your screen.
- Films larger than the game can show **more detail** than the game's own picture: each frame is woven from several, taken with the view shifted by parts of a pixel. Made with Community Shaders in mind. Each film first checks that the shift works, and is enlarged if it does not.

## 0.10.1

### Fixed
- **A crash when opening *Props* in the Library.**
- **Videos made by the processor need half the memory**: about 0.5 GB at 1080p instead of 1. When little is free, the graphics card goes first.
- A film that ffmpeg cut short because it ran out of memory was called complete. It now starts over in another way.

### Added
- The render window says when memory is nearly full, and the log how much was free.

## 0.10.0

### Added
- **Videos can be made by the graphics card** (NVIDIA, AMD or Intel): *Made by* in the render window.
- **A film is not lost when ffmpeg crashes.** Each way of making the video is tried on a few pictures before filming. If one breaks down later, the film starts over with the next. If none works, it becomes PNG frames with a WAV file.
- The Library shows effects and props of **every plugin**, mods first, with a list to pick one plugin. Before, it stopped after 400, and Skyrim itself filled those.
- More kinds of props: activators, movable objects, doors, plants, trees, books, food, potions, ammunition and lights. More effects: scrolls, enchantments and effect shaders.
- `Blenderborn.log` says which way was used, and in which file ffmpeg crashed.

### Changed
- A video that was complete before ffmpeg crashed is kept.
- ffmpeg no longer runs in the game's folder.
- Videos say which color standard they use, so players show the colors of the game.

### Fixed
- Empty models in replays from before 0.8.1 are no longer loaded.
- **A crash after closing Blenderborn with somebody in the film who was brought in.** They were removed before the game had set up their movement again.
- **Somebody who was brought in could freeze**, and leave a body behind that nothing removed. If the game or a mod takes them away, their body goes too and they come back by themselves.
- A model with the same file as one of another plugin can be found by its own name.

## 0.9.0

### Added
- **Lines can be given to somebody else** by dragging them to another person's row, with **W** and a number, or by right-clicking. Also several at once, or everything somebody says.
- The render window shows how long the film is, where it is saved, whether it replaces another, and how much time is left.
- *Listen* when right-clicking a sound on the timeline.
- Undo says what was undone.

### Changed
- The corner shows the logo without its name. Clicking it opens *Getting started*.
- *Voices*: each person has a color and keeps the order of the cast. Closed, the row shows who says what.
- Messages appear over the picture and no longer cover the timeline, and the same message is not shown twice.

### Fixed
- A black line around the logo.
- Two texts on top of each other in the timeline of an empty project.

## 0.8.1

### Fixed
- **Videos failed with "ffmpeg reported an error"** when ffmpeg could not write to the video's folder, which can happen with Mod Organizer. The video is now made in the temporary folder and moved when it is complete.
- A film whose name has a character that Windows does not allow in file names, such as `?` or `:`, can be rendered.
- When a video fails, the message says why. Errors are also in `Blenderborn.log`.
- The empty model that Skyrim uses for spells (`FXEmptyObject`) is no longer offered as a prop, and no longer recorded as one.

## 0.8.0

### Added
- **Go to where a film was recorded.** Opening one that was set up elsewhere offers to take you there, or to bring the film to you. *File > Go back to where I was* returns you.
- A coding standard, a contribution guide, and tools that check formatting and names.

### Changed
- The source is easier to read: words instead of abbreviations, one statement on each line, and consistent indentation. Nothing about how the mod behaves was changed by this.
- The stand-in game and its tests are no longer part of the source package.

## 0.7.2

### Added
- Weather for a film, and changes of weather on the timeline.

### Fixed
- A crash when a person who had been brought in was removed, for example by opening another film.
- The time of day changes while the world stands still, and applies to the whole film until you key it.
- In another save, a recorded bandit or guard is no longer mistaken for somebody else.

## 0.7.1

### Fixed
- Many props were invisible: physics moved them away, they were added where nobody was looking, or they stood still in the moment before they fade in.

### Added
- A box around the selected prop. Placeholders for level designers are no longer listed.

## 0.7.0

### Added
- A readable timeline: rows for body parts, bones, and each kind of effect and sound.
- Drag the ends of effects and sounds, snapping, splitting, muting, and the volume of a whole row.
- A page for replays in SKSE Menu Framework.

### Fixed
- Replays follow the game's volume settings.

## 0.6.0

### Added
- Replays: record what happens in the game, and film it afterwards.
