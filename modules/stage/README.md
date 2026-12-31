# modules/stage

Everything between the editor and a game that can draw. This is where the rule "Skyrim renders, Blenderborn directs" lives, free of any Skyrim code so it can be tested.

- [include/blenderborn/stage](include/blenderborn/stage/README.md): public headers. Start here.
- [src](src/README.md): implementation.

## How viewports work

Skyrim draws one camera per frame. The viewport you work in stays live. The others are stills, retaken whenever something they show has changed. After the camera jumps, a few frames pass before a still is kept, so TAA, DLSS and ENB adaptation can settle. Onion skins are stills from other moments, laid over the current picture.

## How filming works

For each video frame the plan asks for one or more pictures at exact moments and says how far the world's clock should move. The game may take as long as it needs, because film time and real time are unrelated.
