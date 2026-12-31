# modules/editor

The complete interface, and the loop that directs the game. It draws no 3D itself: a viewport is a picture from the host with bones, handles and names on top.

- [include/blenderborn/editor](include/blenderborn/editor/README.md): public headers. Start here.
- [src](src/README.md): implementation.

## One game frame

1. The game finishes a picture. `gameFrameFinished()` stores it for a viewport, or films it.
2. `frame()` draws the interface. Each viewport asks for the picture it wants next.
3. `requestStage()` picks one request and calls `Host::showStage`.
4. The game draws it, and the loop repeats.

## Adding a command

Add one line to `Editor::registerOperators`. It then works as a shortcut, shows up in F3 search and can be remapped. A test fails if its default clashes with another.
