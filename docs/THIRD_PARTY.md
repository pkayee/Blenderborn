# Third-party code

Downloaded at build time, at the commits pinned in [cmake/Dependencies.cmake](../cmake/Dependencies.cmake), [cmake/SkseLibraries.cmake](../cmake/SkseLibraries.cmake) and [modules/skse/CMakeLists.txt](../modules/skse/CMakeLists.txt).

| Library | Used for | License |
|---|---|---|
| [Dear ImGui](https://github.com/ocornut/imgui) | Interface | MIT |
| Roboto, shipped with Dear ImGui | Interface font | Apache 2.0 |
| [ufbx](https://github.com/ufbx/ufbx) | FBX import | MIT or public domain |
| [miniaudio](https://github.com/mackron/miniaudio), with [stb_vorbis](https://github.com/nothings/stb) | Reading and playing sound | MIT-0 / MIT, or public domain |
| [Modex](https://github.com/patchulidev/ModExplorerMenu): the declarations of its interface, in `modules/addon/wardrobe/modex_api.h` | The Wardrobe add-on | MIT, [below](#modex) |
| [CommonLibSSE-NG](https://github.com/alandtse/CommonLibVR/tree/ng), the maintained branch | Skyrim plugin | **GPL 3.0 or later**, with exceptions for modding |
| [spdlog](https://github.com/gabime/spdlog), [rapidcsv](https://github.com/d99kris/rapidcsv), [DirectXTK](https://github.com/microsoft/DirectXTK), [DirectXMath](https://github.com/microsoft/DirectXMath), [OpenVR](https://github.com/ValveSoftware/openvr), [commonlib-shared](https://github.com/libxse/commonlib-shared) | Needed by CommonLibSSE-NG | See each project |

## If you share the DLL

Blenderborn's own source is MIT. `Blenderborn.dll` contains CommonLibSSE-NG, so the DLL as a whole is under the GPL: anyone you give it to must also be able to get the source it was built from. A link to a public repository on the download page does that. Everything outside `modules/skse/` is unaffected.

Build tools fetched by `AUTO_DEPS`, and not part of the source: [Ninja](https://github.com/ninja-build/ninja), [LLVM](https://github.com/llvm/llvm-project), [xwin](https://github.com/Jake-Shadle/xwin), and Microsoft's C++ libraries and Windows SDK, which are under [Microsoft's license](https://go.microsoft.com/fwlink/?LinkId=2086102).

SKSE Menu Framework is optional and separate. Blenderborn finds it at run time by the names of its public functions and includes none of its code.

The mod's zip contains [FFmpeg](https://ffmpeg.org) 9.0.2 under the **GPL 3.0**, as packaged by [imageio-ffmpeg](https://pypi.org/project/imageio-ffmpeg/). It is run as a separate program for MP4 output and to read some sound files, and is not linked. If you publish the zip, the GPL asks you to offer FFmpeg's source as well.

The build can download [Uncrustify](https://github.com/uncrustify/uncrustify) 0.78.1 (GPL 2.0 or later) to format the source. It is a tool, and no part of it is in the mod.

References: Blender's source was read to match its default shortcuts and behavior, and no code was copied. Havok class layouts were taken from [serde-hkx](https://github.com/SARDONYX-sard/serde-hkx) and the spline encoding from [PyNifly's format notes](https://github.com/BadDogSkyrim/PyNifly/wiki). Generated meshes were checked with [nifly](https://github.com/ousnius/nifly), which is not included.

## Modex

```
MIT License

Copyright (c) 2026 Patchuli

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```
