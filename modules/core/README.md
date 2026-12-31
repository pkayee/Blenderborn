# modules/core

What a film is, and how it evaluates: actors, keys, props, cameras. Plain C++20 with no dependencies, no file access and no graphics.

- [include/blenderborn/core](include/blenderborn/core/README.md): public headers. Start here.
- [src](src/README.md): implementation.

## Decisions worth knowing

- **Bones are stored by name,** so projects survive a skeleton with a different bone order.
- **Where an actor stands is bone 0,** `@Actor`. Walking someone across the set uses the same keys and gizmos as bending an elbow. Exporters leave it out.
- **Positions are relative to a stage origin,** set where the first actor stood.
- **The active actor lives in the `Document` itself** and is swapped with `cast` by `activate()`, so editing code never asks whose bones it has.
- **A `Document` is a value.** Undo stores copies.
