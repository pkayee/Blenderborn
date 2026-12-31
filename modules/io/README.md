# modules/io

Reads and writes every file. Nothing here throws: loaders return `false` with a message meant for the user, and damaged files must never crash.

- [include/blenderborn/io](include/blenderborn/io/README.md): public headers. Start here.
- [src](src/README.md): implementation.

## Adding an animation format

Fill a `SampledClip` with the source's own skeleton and one pose per frame, then call it from `Editor::openAny`. `applyClip` does the retargeting and key reduction.
