# Replays

Play the game, and film it afterwards. A replay records the people around you and what they do. You then watch it from any side, with your own camera, and change what you like.

## Record one

1. While playing, press **Shift F10**. This is the start point.
2. Play: fight, talk, walk through a market.
3. Press **Shift F10** again. After a moment it says *Replay saved*.
4. Press **F10**. The replay opens, ready to play with **Space**.

In a hurry? Press **F10** while recording. It stops, saves, and opens by itself.

To remember a good moment, press **Ctrl F10** while recording. It becomes a note on the timeline.

> Change the replay keys in SKSE Menu Framework, under **Blenderborn > Replays**. Without that mod, they are under **Edit > Preferences > Shortcuts**.

## Film it

- The film camera starts out as what you saw while playing. To use your own, [remove all camera keys](run:clear_camera), and then [key new ones](cameras.md). To replace only a part, drag a box around its keys in the *Camera* row and press **X**.
- Everything else is keys too. Fix a hand, move a blow, or [change a face](faces.md).
- Too many small effects, or too loud? Switch off whole rows, or turn them down, in [the timeline](timeline.md).
- To use only a part, set *Start* and *End* above the timeline.

## Where they are

Each replay is a normal project in `Data/SKSE/Plugins/Blenderborn/replays`, named after the time and the place. **File > Replays** lists them, newest first. With Mod Organizer 2 the files are in *Overwrite*.

## What it records

| | |
|---|---|
| Weather | What it was at the start |
| People and creatures | The nearest 12, with body, face, and whether their weapon is out |
| Camera | What you saw |
| Effects | Fire, magic in the hands, sparks, from any mod |
| Arrows and spells in the air | As props that fly the same way |
| Voices and sounds | With subtitles, on the right person |
| Time of day | And how it passes |

## What it does not

- **Doors, chests and loose things.** They stay as they are now.
- **Blood on the ground, weather, and changes of clothes.** Everyone wears what they wear when you play it back.
- **Beams**, such as lightning between two people.
- **Another place.** A replay stays where it was recorded. Open it somewhere else, even in another save, and Blenderborn asks: **Take me there** moves you, with a loading screen, and opens the film again. **Bring the film here** plays it where you stand. *File > Go back to where I was* returns you. Going there is real travel, so save first.
- **Loading screens.** If you go through a door, the replay ends there and is saved.

## Playing it back later

It plays where it was recorded, with the same people. If somebody is gone, right-click their name in the Outliner and choose **Give this role to**. To play it elsewhere, use **File > Move the film to where I stand**.

Someone who died is still a body on the ground when you open the replay. If they look wrong, give their role to somebody alive.

## Longer, or more people

SKSE Menu Framework, **Blenderborn > Replays**, has the longest time, the most people, and how loud sounds are recorded. So does **Edit > Preferences > General**. Five minutes with twelve people is a file of about 40 MB, and more with sounds.
