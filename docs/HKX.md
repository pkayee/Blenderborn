# Skyrim HKX files

Blenderborn reads and writes Havok 2010.2 packfiles itself, without the Havok SDK or a converter.

| | SE, AE, VR | LE |
|---|---|---|
| Pointer size | 8 bytes | 4 bytes |
| Skeletons | Read | Read |
| Spline-compressed animations | Read and write | Read and write |
| Uncompressed animations | Read | Read |

## What is written

One `hkaSplineCompressedAnimation` with a binding and an annotation track per bone, the structure the game's own clips use. Rotations use 48-bit quaternions, positions 16-bit values in a per-track range. There is one linear control point per frame. Clips longer than 256 frames are split into blocks. In the tests every joint comes back within 0.05 game units.

## Not supported

- 24, 32 and 16-bit rotation packing. Such files are refused with a message, never misread.
- Float tracks, which are skipped on import, and additive or paired animations, which open as ordinary clips.
- LE animations open and export, but bone order depends on the skeleton you load.

## How far this is verified

Skeleton reading was compared with a real Skyrim file and its known contents, in both pointer sizes. Animation reading and writing are checked against each other. No game animation was available during development, so **test your first export in game before relying on it**, and please report files that fail to open.
