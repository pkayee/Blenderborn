# modules/io/src

Implementation of the [public headers](../include/blenderborn/io/README.md).

| File | Responsibility |
|---|---|
| [project.cpp](project.cpp) | The project container. Spec: [FILE_FORMAT.md](../../../docs/FILE_FORMAT.md) |
| [import.cpp](import.cpp) | OBJ, FBX and Blender JSON, plus turning baked poses into editable keys |
| [hkx.cpp](hkx.cpp) | Havok packfiles and spline compression. Notes: [HKX.md](../../../docs/HKX.md) |
| [body.cpp](body.cpp) | Which nodes of a creature are bones, and which file its animations are made for |
| [nif.cpp](nif.cpp) | NIF meshes and their plain textures |
| [frameworks.cpp](frameworks.cpp) | Folder scanning, event checks and export packages |
| [bsa.cpp](bsa.cpp) | Lists what the game's archives hold |
| [png.cpp](png.cpp) | PNG reader |
| [json.cpp](json.cpp) | JSON parser and writer |
