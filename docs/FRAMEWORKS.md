# Animation frameworks

| Framework | Opening | Exporting |
|---|---|---|
| OAR | Lists mods and submods with names and priorities from `config.json` | Mod folder with both `config.json` files |
| DAR | Lists numbered folders | Export as OAR, which replaced it |
| MCO | Recognizes `mco_*` clips, usually inside an OAR mod | Name the clip `mco_attack1` and so on, and export as OAR |
| FNIS | Reads `FNIS_*_List.txt` to show each clip's event | Writes the clip and its list |
| Nemesis, Pandora | Lists clips in `Nemesis_Engine` | Use the FNIS export, which both read |
| Plain HKX | Any animation | HKX file only |

## In a film

Frameworks decide *which* animation plays. In a film, the timeline does. So the simplest way to use any of them is **Record from the game**: it captures the result, whichever framework produced it.

## After exporting

This is optional: films need no export. Export when you want the game or another mod to play a performance.

- **OAR:** install the folder as a mod. Conditions are easiest to edit in OAR's own in-game menu.
- **FNIS, Nemesis, Pandora:** new events do not exist until the tool has run. For FNIS run *GenerateFNIS for Modders* on the list first, then the user tool. Nemesis and Pandora read the list directly.

## Behavior files

Blenderborn recognizes behavior graphs but does not edit them. They hold logic, not motion, and the tools above already patch them.

## Root motion

Skyrim ignores root movement stored in an animation. The export option turns movement of the root bone into `animmotion` events, which Animation Motion Revolution and MCO apply. Move the bone named *Root*, not *COM*, when the character should travel.
