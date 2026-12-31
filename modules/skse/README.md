# The mod

This folder is what runs in Skyrim. It implements [`Host`](../stage/include/blenderborn/stage/host.h) with the live game and draws the [editor](../editor/README.md) over it. Source: [src](src/README.md).

> Used in Skyrim 1.6.1170 with a large modlist and Community Shaders. Other versions have only been compiled. Keep a save from before you installed it, and see [TESTING.md](../../docs/TESTING.md) for what has been tried.

## Build

### With only CMake and Python

On Windows, in any terminal:

```sh
cmake --fresh --preset windows-skse -DAUTO_DEPS=ON
cmake --build --preset windows-skse
```

The first command stops to ask whether you accept [Microsoft's license](https://go.microsoft.com/fwlink/?LinkId=2086102). It then downloads Ninja, the LLVM compiler, and Microsoft's C++ libraries and Windows SDK through [xwin](https://github.com/Jake-Shadle/xwin). No Visual Studio, vcpkg or Git.

**After that**, for a new version or your own changes, the second command is enough. It notices changed build files by itself. Add `--fresh` only when something is broken, because it throws finished work away.

LLVM alone is an 860 MB download, so the first run takes a while. Everything is kept in `.cache` in the top folder for later builds, and deleting that folder removes it. To use it in a newer copy of the project, move it there. To share one between copies, add `-DBLENDERBORN_DEPS_DIR=D:/somewhere`.

Python is only used to ask the question. To skip it, add `-DBLENDERBORN_ACCEPT_MICROSOFT_LICENSE=ON`.

On Linux it cross-compiles, using the system's `clang-cl` and Ninja.

### Build time

Nearly all of it is CommonLibSSE, which only has to be built once. Several source files are compiled together, which cuts its work to about a fourteenth.

| Option | |
|---|---|
| `-DBLENDERBORN_UNITY=OFF` | Compile every file on its own. Try this if a build fails after changing code, or if you edit the same file over and over |
| `-DBLENDERBORN_CACHE=OFF` | Do not use `sccache` or `ccache`, which are used if installed |

The number of files compiled at once is limited to what fits in memory. To choose it yourself, use `cmake --build --preset windows-skse -j 4`.

### With Visual Studio

Visual Studio 2022 with C++. In the **x64 Native Tools Command Prompt**:

```sh
cmake --preset windows-skse
cmake --build --preset windows-skse
```

### Install

The build ends by packing `build/windows-skse/Blenderborn-1.0.0.zip`. Install it like any other mod:

- **Mod Organizer 2:** *Install a new mod from an archive*, pick the zip, tick the mod. Files the mod creates, such as its settings, go to *Overwrite*.
- **Vortex:** drop the zip on the *Mods* page, then install, enable and deploy.
- **By hand:** unpack it into Skyrim's `Data` folder.

Start the game through SKSE. It needs the SKSE and [Address Library](https://www.nexusmods.com/skyrimspecialedition/mods/32444) made for your Skyrim version. VR has [its own](https://www.nexusmods.com/skyrimspecialedition/mods/58101). `ffmpeg.exe`, for MP4 films and Skyrim's voice files, is in the zip already. To leave it out, add `-DBLENDERBORN_FFMPEG=OFF`.

### Skyrim versions

By default **one DLL covers every version**: 1.5.97, 1.6.x, 1.7.x up to 1.7.104, and VR. It detects the game when it starts. To build for one target instead, set `BLENDERBORN_SKYRIM`:

```sh
cmake --preset windows-skse -DAUTO_DEPS=ON "-DBLENDERBORN_SKYRIM=1.6.1170"
```

PowerShell needs those quotes, because of the dots.

| Value | Runs on |
|---|---|
| `universal` (default) | All of the below |
| `se` | 1.5.x |
| `ae` | 1.6 and later |
| `vr` | VR 1.4.15 |
| A version, such as `1.6.1170` | That version only, Steam or GOG |

On any other version the DLL writes the reason to its log and stays off, before touching the game. On a Skyrim newer than 1.7.104 it runs with a warning in the log.

VR is there so that the DLL loads and finds the right addresses. The interface is drawn on the desktop window, and nothing has been designed for use in a headset.

## Use

Press **F10**. The world pauses and you are the first actor. The same key returns you to the game.

### Changing the key

- **With [SKSE Menu Framework](https://github.com/QTR-Modding/SKSE-Menu-Framework-3) installed:** open its menu, choose **Blenderborn > Settings**, click the key and press a new one. Ctrl, Shift and Alt combinations work. The page also sets the interface size and can open Blenderborn.
- **Without it:** in Blenderborn, **Edit > Preferences > Shortcuts**, first row.

Both change the same setting, saved in `Data/SKSE/Plugins/Blenderborn/settings.json`. The framework is optional. Its own open key is switched off while Blenderborn is open, so the two never overlap.

## How Skyrim is used

| Feature | What draws it |
|---|---|
| Viewports | The finished back buffer, copied just before our interface is drawn |
| Camera | The game's own free camera, so culling and shader mods follow it |
| Actors | The live actor. Bones and position are set after the game has animated it |
| Shapes and OBJ | Generated NIF meshes, attached to the cell's scene graph |
| Models | Any mesh in the load order, attached the same way |
| Lights | Real lights, given straight to the renderer |
| Effects | The spell's own art. Nothing is cast, nobody is hurt |
| Faces | The game's expression, modifier and phoneme values |

## Your save stays clean

Actors only *look* moved: their real position never changes. The one exception is *Go to where the film was set up*, which moves you like fast travel does, and only when you choose it. Props and lights are never references, so none can end up in a save, and the time of day is put back before one is made. Loading a save closes Blenderborn.

## Limits

- One live camera. The other viewports are stills that refresh when something changes.
- Front, side and top views use a long lens from about 13 meters away, because the engine has no flat projection. In tight rooms a wall can get in the way.
- Props have no collision, and stretching cannot be animated: only uniform scale can.
- Events are really sent to the actor, so `HitFrame` can deal damage. Remove events you do not need in a film.
- HDR output is not supported.
- ENB hooks the same moment as Blenderborn. The picture should include it, but the order needs checking with real presets. Frame generation should be off while filming.
- Typing assumes a US keyboard.
