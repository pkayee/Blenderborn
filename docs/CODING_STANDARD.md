# Coding standard

Three parts: what the formatter does for you, how things are named, and how code is written. The first two are checked by tools. Where the code and this page disagree, the page is right and the code is a mistake.

## Formatting

[uncrustify.cfg](../uncrustify.cfg) decides. Nobody formats by hand, and nobody argues about it in a review.

```sh
cmake -P cmake/Format.cmake               # rewrites what is not formatted
cmake -DCHECK=ON -P cmake/Format.cmake    # only says what is not
```

It gets the right version of Uncrustify by itself. In short:

- Four spaces, lines up to 120 characters. The inside of a namespace is indented.
- `{` stays on the line, and `if`, `for` and `while` always have braces.
- A call or parameter list that does not fit is split with one item on each line.
- The body of a lambda is indented one level from the line it starts on.

Blank lines are yours to place, because only you know where one step ends. Put one after an early exit or a loop, before a comment that opens a new step, and before the final `return` of a longer function. Keep a declaration with the lines that use it. Short functions need none.

If a line comes out ugly, the line usually does too much. Give a part of it a name and use that. Only if that does not help, change the configuration, and format everything in the same commit.

Two things the formatter gets wrong. Write them like this:

| Instead of | Write | Because |
|---|---|---|
| `if (x) return {};` | `if (x) { return {}; }` | It would break the code. The script notices and stops |
| `a < b && c > d` with plain names on both sides | `(a < b) && c > d` | It takes `<b && c>` for a template |

## Names

**Write the word.** `document`, not `doc`. `rotation`, not `rot`. Code is read far more often than it is typed, and an abbreviation only saves time for the person who invented it.

**Say what it is for, not only what type it has.** `Transform` as `transform` is fine when there is one. With two, `before` and `after` say more than `transform1` and `transform2`.

| What | How | Example |
|---|---|---|
| Types, enum values | `UpperCamel` | `ReplayTake`, `Interpolation::Linear` |
| Functions, variables, members | `lowerCamel` | `evaluatePose`, `stageOrigin` |
| Private members of a class | with `_` at the end | `scheduler_` |
| Constants | `k` in front | `kLoadedDistance` |
| Macros | `BB_` in front, capitals | `BB_LIVE` |
| The add-on interface, which is C | `BB_Type`, `snake_case` | `BB_Actor`, `bone_count` |
| Files and folders | `snake_case` | `view_scheduler.cpp` |
| CMake targets | `bb_` in front | `bb_stage` |

- **Functions** begin with a verb if they do something (`travelTo`), and read like a statement if they answer something (`filmIsElsewhere`).
- **Yes or no** reads as such: `isOver`, `wantsQuit`, `loading`.
- **Units** that are not obvious go into the name or a comment: `secondsPerFrame`. Angles are radians, lengths are game units, unless it says otherwise.
- **Pairs** match: `low` and `high`, `first` and `last`, `before` and `after`.

### Short names that are allowed

Each one is here for a reason. Anything else is spelled out.

| Name | Where | Why |
|---|---|---|
| `x` `y` `z` `w`, `r` `g` `b` `a` | Coordinates, colors | That is what they are called |
| `i` `j` `k` | Counting loops | Every programmer reads them without thinking |
| `a` `b` | Two parameters of the same kind, when neither is special | `left` and `right` would claim a difference |
| One or two letters | All uses within **five lines** | You see the whole life of the name at once. `[](auto& c) { return c.selected; }` |
| `T`, `F` | Template parameters | Convention |
| `id`, `ui`, `ik`, `fps`, `io` | Anywhere | More common than the words |
| `ref` | A person in the game | Modders call it that, and so does the game |
| `Vec3`, `Quat`, `lerp`, `slerp`, `kPi` | Math | The names used in every engine and book |
| `hkx`, `nif`, `obj`, `fbx`, `png`, `vfx` | File formats and effects | The format is called that |

`tools/style/check_names.py` checks this, and knows the common abbreviations with the word to use instead.

## Code

- **One statement on each line.** No `a = 1, b = 2;`. In new code, also one variable for each declaration.
- **`const` by default.** Leave it out when the value changes.
- **`auto`** when the type is on the same line anyway or nobody cares, as for iterators. Not to avoid finding out.
- **No clever conditions.** Two `?:` in one expression are the limit, and an `if` is usually better.
- **Early return** instead of deep nesting.
- **Errors are values.** A function that can fail returns `false` and explains it in a `std::string& error`, in words a player understands. No exceptions across modules.
- **Say what to do next.** A message for the user is a full sentence without jargon, and names the menu to use.
- **No globals** outside `modules/skse`, where the game itself is one.

### Comments

Say why, not what. A comment earns its place if it saves the next person from a mistake: a fact about the engine, a reason for an odd order, a trap. Every file begins with a line about what it is for. Every folder has a `README.md`.

### Modules

Each may only use those above it: `core`, `io`, `stage`, `editor`, then `skse` and the add-ons. Nothing outside `modules/skse` knows about Skyrim's code. [More](../modules/README.md).

Files that include `windows.h` are compiled on their own, because it turns common words such as `near` and `small` into macros. Several other files are compiled together, so names in an unnamed namespace have to be unique within a module. Try `-DBLENDERBORN_UNITY=OFF` before you send a change: it finds missing includes.

### Talking to Skyrim

- **Leave no trace.** Whatever is changed is put back in `releaseStage()`, and before a save in `beforeSave()`.
- **The game's own functions run in its own time.** Use `SKSE::GetTaskInterface()->AddTask`, and never delete something the game may still have a task for.
- **Pointers go stale.** Keep handles, and look them up again on every frame.
- **Check for 3D.** Somebody who is far away has none.
- **Addresses** only through CommonLibSSE, so that every version of Skyrim works.
- **Log what a bug report needs,** once: what was tried, with which name and number.
