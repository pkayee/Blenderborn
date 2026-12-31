<div align="center">
<br>
  <br>
  <img src="docs/images/logo.png" alt="logo" width="300" height="auto" />

  <p>
    A blender inspired in engine animator for skyrim!
  </p>
</div>





![Film workspace](docs/images/film.jpg)

| Posing in four views                        | Curves and dope sheet                             |
|---------------------------------------------|---------------------------------------------------|
| ![Posing workspace](docs/images/posing.jpg) | ![Animation workspace](docs/images/animation.jpg) |

> These pictures show screenshots taken with the mod in my personal modlist.

## What you can do

- **Cast** yourself and anyone nearby. Each actor gets a timeline.
- **Pose** with G, R, S, axis locks, typed values and automatic IK. Animate faces with the game's expressions, eyes and mouth shapes.
- **Start from existing motion:** open animations from OAR, DAR, MCO, FNIS and Nemesis mods, import from Blender or FBX, or record whatever the game plays.
- **Dress the set** with any model or spell effect in your load order, your own OBJ files, and lights that really light the scene.
- **Speak:** voice lines, sounds and music on the timeline. Choose who says what. Mouths move, subtitles show, and the film gets the sound.
- **Direct** with camera moves, cuts, roll, lens changes, handheld shake and the time of day.
- **Film** frame by frame, so heavy ENB presets never drop frames. Motion blur averages up to 64 real pictures per frame.
- **Share** a scene as one file that opens wherever the other player stands, with people nearby in its roles.
- **Extend** it with [add-ons](modules/addon/README.md) that bring their own windows, tabs and tools. 
- **Export** a performance as an animation other mods can play.

Nothing you do is kept in your save.

The [manual](docs/manual/README.md) explains all of it, with recipes for common scenes. In the game, press **F1**.

## Build

The mod builds on Windows with CMake: `-DAUTO_DEPS=ON` [downloads the compiler and everything else](modules/skse/README.md#build). Visual Studio works too. One DLL covers every Skyrim version, or [build it for just one](modules/skse/README.md#skyrim-versions).

The parts that do not need Skyrim are plain C++20 and compile anywhere: `cmake --preset portable`, then `cmake --build --preset portable`.

## Where things are

| Folder | |
|---|---|
| [modules](modules/README.md) | The source, one folder for each part: `core`, `io`, `stage`, `editor`, `addon` and `skse` |
| [docs](docs/README.md) | Guides, and the manual that is also in the game |
| [tools](tools/README.md) | The Blender exporter, and a checker for names |
| [cmake](cmake/README.md) | Build helpers |

## Take part

[CONTRIBUTING.md](docs/CONTRIBUTING.md) explains how to report a bug, test a feature or change the code. The code follows a [coding standard](docs/CODING_STANDARD.md). What is new: [CHANGELOG.md](CHANGELOG.md).

## License

The source is MIT, see [LICENSE](LICENSE). A built `Blenderborn.dll` falls under the GPL because of a library in it: [what that means if you share it](docs/THIRD_PARTY.md#if-you-share-the-dll). Third-party code: [THIRD_PARTY.md](docs/THIRD_PARTY.md). Contains no Blender code and no Bethesda assets, and is not affiliated with either.
