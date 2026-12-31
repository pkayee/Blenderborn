# cmake

| File | Purpose |
|---|---|
| [Dependencies.cmake](Dependencies.cmake) | Downloads ImGui and ufbx at pinned commits, and explains offline builds |
| [AutoDeps.cmake](AutoDeps.cmake) | `AUTO_DEPS`: downloads a compiler and the Windows libraries, see [building](../modules/skse/README.md#build) |
| [ask_license.py](ask_license.py) | The license question that `AUTO_DEPS` stops for |
| [clang-cl.toolchain.cmake.in](clang-cl.toolchain.cmake.in) | The compiler settings that go with it |
| [SkseLibraries.cmake](SkseLibraries.cmake) | The libraries CommonLibSSE-NG needs |
| [BuildSpeed.cmake](BuildSpeed.cmake) | Merged compiling, a compiler cache, and a limit on jobs that fits in memory |
| [ModPackage.cmake](ModPackage.cmake) | Packs the finished mod for Mod Organizer 2 and Vortex |
| [Ffmpeg.cmake](Ffmpeg.cmake) | Downloads `ffmpeg.exe` for the mod's zip |
| [Format.cmake](Format.cmake) | Gets Uncrustify and formats the source with it |
| [CheckDocs.cmake](CheckDocs.cmake) | Checks links, README files and the add-on guide |
| [SkyrimTarget.cmake](SkyrimTarget.cmake) | Reads `BLENDERBORN_SKYRIM`, the [Skyrim version to build for](../modules/skse/README.md#skyrim-versions) |
| [EmbedFile.cmake](EmbedFile.cmake) | Turns the font into a C++ source file |

Options are in the root [CMakeLists.txt](../CMakeLists.txt), ready-made combinations in [CMakePresets.json](../CMakePresets.json).
