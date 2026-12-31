# Blender exporter

Blenderborn cannot open `.blend` files itself, because only Blender can evaluate their constraints and drivers. [export_blenderborn.py](export_blenderborn.py) has Blender do that and writes a `.bbjson` file. In game, open it with **File > Open** and it becomes keys on the active actor.

**Inside Blender:** open the script in the Scripting tab, select the armature, press Run. The file appears next to your `.blend`.

**From a terminal:**

```sh
blender -b scene.blend -P export_blenderborn.py -- --all --out exported
```

IK and constraints are baked in. Pose markers become events. Bones are matched by name: Skyrim names, Blender's `.L` and `.R`, and Mixamo names all work. FBX is an alternative that needs no script.

This script has not been run in Blender yet. It was checked against Blender's current Python API.
