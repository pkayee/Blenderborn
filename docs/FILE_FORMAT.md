# The .bborn project format

Designed so that a file saved today still opens after Skyrim, a mod or Blenderborn itself has changed.

## Container

All numbers are little endian.

| Bytes | Content |
|---|---|
| 8 | `BBORN` then `0D 0A 1A`, which exposes damage from text-mode transfers |
| 4 | Container version, currently 1 |
| rest | Chunks |

Each chunk is a 4-character tag, a 4-byte length, the content, and a CRC-32 of the content.

| Tag | Content (UTF-8 JSON) |
|---|---|
| `INFO` | Name, author, frame rate, range |
| `CAST` | The other actors with their bones and tracks, who each one is in the game, and where the stage is: the name of the place, its record in the game (`area`), and the position |
| `SKEL` | The active actor's bones, by name |
| `ANIM` | Tracks and keys of the active actor, props and world. A key is `[frame, value, interpolation, handle type, handles...]` |
| `KEYS` | Only in projects with more than 50,000 keys, not JSON. See below |
| `SHAP` | Props, lights and imported meshes |
| `TIME` | Notes, events, changes of weather, effects and camera keys |
| `SOND` | Voice lines and sounds: when, which file, what is said and by whom |
| `ADDN` | What add-ons keep in this film, by add-on |
| `SNDF` | One sound file, not JSON: the length of its name (4 bytes), the name, then the file as it was. One chunk per file |

Tracks are named after what they drive: a bone, a prop, `face:<slider>`, `world:hour` or `look:<prop or light>`, whose first five curves are brightness, red, green, blue and visible. Bones marked `extra` belong to physics until they have keys. An actor is identified as `player` or `Plugin.esp\|0xFormID`.

## Packed keys

Replays have so many keys that text would be far too large. Then a track in `CAST` or `ANIM` has `"packed": n` instead of its curves, and its keys are block *n* of `KEYS`. A block is its length (4 bytes) and ten curves: location X Y Z, rotation W X Y Z, scale X Y Z. A curve is:

| Bytes | Content |
|---|---|
| 4 | Number of keys. If it is 0, nothing else follows |
| 1 | Layout: 0 full, 1 straight, 2 smooth. Plus 16 if the frames are those of the curve before, and left out |
| 4 each | Frames, as 32-bit floats |
| per key | Value. Smooth adds the slope per frame: its handles are a third of the way to the next key. Full adds the interpolation (0 constant, 1 linear, 2 Bezier) and handle type (0 automatic, 1 free) in a byte each, then the four handle offsets |

## Compatibility rules

1. **Bones by name, never by number,** and the skeleton travels with the project.
2. **Options are words, never numbers.** `"bezier"` cannot change meaning.
3. **Missing fields have defaults,** so old files open in new versions.
4. **Unknown chunks are kept** and written back, so an old version does not destroy what a newer one added.
5. **New data goes in a new field or a new chunk.** Existing ones never change meaning. The container version changes only if the layout above does.

Rules 3 and 4 and the checksums are covered by tests. Saving goes through a temporary file, so a crash cannot truncate your work.

If Blenderborn ever disappears, the content is readable text.
