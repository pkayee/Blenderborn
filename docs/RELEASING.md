

## Each release

1. Set the version in the top [CMakeLists.txt](../CMakeLists.txt). Search the documentation for the old one.
2. Finish the entry in [CHANGELOG.md](../CHANGELOG.md).
3. Run the checks: `docker build .`
4. Build from an empty folder: `cmake --fresh --preset windows-skse -DAUTO_DEPS=ON`, then `cmake --build --preset windows-skse`.
5. Install the zip in Mod Organizer 2 and try the first ten rows of [TESTING.md](TESTING.md).
6. Tag the commit `v<version>`. The workflow builds the zips and puts them in a draft release.
7. Read the draft, then publish.

## What is published

| File | For |
|---|---|
| `Blenderborn-<version>.zip` | Players. Every Skyrim version |
| Source code | Added by GitHub. The GPL asks for it, see [THIRD_PARTY.md](THIRD_PARTY.md#if-you-share-the-dll) |

The zip contains `ffmpeg.exe`, which is a separate program under the GPL. Its source has to be offered too: link to the release it comes from.

On a mod page, list as required: SKSE and Address Library. As optional: SKSE Menu Framework, Modex for the Wardrobe add-on.
