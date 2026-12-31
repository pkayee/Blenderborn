# Making a video

[Open Render film](run:bake), also under **File**.

## For most films

Leave everything as it is and press **Render**. Every frame is drawn at full quality, however long it takes. A heavy ENB makes it slower, not worse.

## Settings

| Setting | |
|---|---|
| First and last frame | Render a small part first, to check |
| Motion blur | *Good* is fine. *Off* is fastest |
| Shutter | How long the blur is. 180 is like cinema. Less is crisper, for fights |
| Hold frames | How often the game draws a moment again before the picture is taken. With DLSS, FSR or TAA it starts at 8, because they need several frames for a sharp picture. Raise it if you see ghosts or smears |
| Format | MP4 to watch and share. PNG frames if you edit it further |
| Made by | *Processor* makes the smallest files. *Graphics card* is quicker and leaves the game more memory, and its files are larger |
| Subtitles in the picture | Writes what is said into the video |
| Folder | Where it goes. A full path such as `W:\Videos` is safest |

## Processor or graphics card

Both look the same to the eye. The game needs much longer to draw a frame than either needs to compress it, so the whole render is hardly faster with the card.

Choose the **graphics card** if memory is short, as with large modlists. Choose the **processor** if the graphics card's own memory is nearly full, or for the smallest file.

Before each film, Blenderborn tries your choice on a few made-up pictures. If it does not work, it uses another.

## When memory is short

Big modlists fill the memory by themselves. Then the game stutters, and making the video can fail. The render window warns when less than 1.5 GB is free.

- Close other programs, a browser above all.
- Choose the graphics card.
- Let Windows manage the size of the page file, and leave room for it on the drive.
- Render a long film in two parts, with *First* and *Last frame*.

## How long it takes

Every picture is drawn several times for motion blur. With *Good*, that is 8. If your game runs at 60, one second of film at 30 takes at least four seconds.

**In a hurry?** Motion blur off, for a look at the timing.

## Resolution

Choose it under **Resolution**. It does not depend on your screen or on the size of the game.

When it is larger than the game, **Larger by** has two ways:

| | What you get | How long |
|---|---|---|
| **More detail** | Edges, hair, leaves and thin things show what is between the game's pixels. Textures gain less | The game draws 4 frames for each one, or 16 with motion blur. 16 is no more than *High* blur needs anyway |
| **Enlarging** | The same picture, larger. Good enough to upload | As before |

**Turn off TAA, DLSS and FSR** for *More detail*. They blur just what it adds, and each picture has to wait for them, which takes 13 times as long. In Community Shaders, open its menu, then **Upscaling**, and set the method to *None*. The render window tells you if one of them is still on. An ENB has its own TAA, which Blenderborn cannot see: set *Hold frames* yourself.

Without them the game looks jagged. The film does not: motion blur of *Good* or more makes its edges smooth.

For *More detail*, the camera turns by less than a pixel between pictures. At the start of each film, Blenderborn looks whether the picture follows. If it does not, for example in the dark, it says so and enlarges.

4K needs about 3 GB of free memory. The graphics card makes films up to 4096 pixels wide. Wider ones are made by the processor.

## Softer than the game?

- **Hold frames** at 8 or more, if you use DLSS, FSR or TAA.
- In Community Shaders, choose **DLAA** or the *Quality* setting while you render. Speed does not matter then, though DLAA needs more video memory.
- Render a moment as *PNG frames* to see whether the video format is to blame.

## The old film is still open

If a player has the last film open, it cannot be replaced. The new one is then saved beside it, with a number: `My film 2.mp4`.

## A single picture

Set the first and last frame to the same number, and the format to *PNG frames*.

## Sound

Everything on the timeline is in the video. The game's own sounds are not. For birds and wind, add a recording, with *Nobody* as the speaker.
