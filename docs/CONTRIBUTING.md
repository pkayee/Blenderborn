# Contributing

Thank you for helping. Bug reports, tested features, documentation and code are all welcome.

## Report a bug

Open an issue with:

1. What you did, what you expected, and what happened.
2. Your Skyrim version, whether you use ENB or Community Shaders, and your modlist if it has a name.
3. `Documents/My Games/Skyrim Special Edition/SKSE/Blenderborn.log`.
4. For a crash, the crash log. Without one of the crash logger mods there is little to go by.

If a project file causes it, attach the `.bborn`.

## Try a feature in the game

Much has not been tried in Skyrim yet, and that is the most useful thing you can do. [TESTING.md](TESTING.md) lists what to try and what should happen. Say which rows worked, with your Skyrim version.

## Change the code

### Get it running

On Windows, with only CMake and Python:

```sh
cmake --fresh --preset windows-skse -DAUTO_DEPS=ON
cmake --build --preset windows-skse
```

The result is `build/windows-skse/Blenderborn-<version>.zip`. [More about building](../modules/skse/README.md#build).

Everything outside `modules/skse` also compiles on Linux and macOS, which is faster for work on the interface or the file formats:

```sh
cmake --preset portable
cmake --build --preset portable
```

### Find your way

[modules/README.md](../modules/README.md) explains the parts and which may use which. Every folder has a `README.md`, and every file begins with what it is for.

### Before you send it

1. Follow the [coding standard](CODING_STANDARD.md).
2. Run the checks. With Docker, `docker build .` runs all of them. Without:

   ```sh
   cmake -P cmake/Format.cmake       # formats the code
   cmake -P cmake/CheckDocs.cmake    # links, README files, the add-on guide
   cmake --preset portable -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
   cmake --build --preset portable
   python3 tools/style/check_names.py build/portable
   ```

3. Try it in the game, and say so. If you cannot, say that too.
4. Update what describes it: the [manual](manual/README.md), which is also in the game, and [CHANGELOG.md](../CHANGELOG.md).
5. Add a row to [TESTING.md](TESTING.md) if it touches the game.

### Pull requests

- One subject each. Formatting or renaming goes into a commit of its own.
- The title says what changes for the user: *Props land beside the actor*, not *Fix placement bug*.
- Explain why, and what you decided against.
- For something large, open an issue first, so that nobody works for nothing.

### Things that will not be merged

- Files from the game, from Blender or from other mods, unless their license allows it and [THIRD_PARTY.md](THIRD_PARTY.md) says so.
- Anything that stays in a save after Blenderborn is closed.
- Anything that undresses or sexualizes children. The limits in the Wardrobe add-on are there on purpose.
- Addresses for one Skyrim version only.

## Write an add-on

You need none of this. An add-on is a DLL of its own with a C interface that stays compatible: [ADDONS.md](ADDONS.md).

## License

Your contribution is under the project's [MIT license](../LICENSE).
