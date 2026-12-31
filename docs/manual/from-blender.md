# Coming from Blender

Most of what your hands know works here.

## The same

**G**, **R**, **S** with **X Y Z** and typed numbers. **I** to key, **Alt I** to delete a key. **Alt G**, **Alt R**, **Alt S** to clear. **Shift D**, **Ctrl M**, **T**, **V** and **Ctrl G** in the key editors. **Numpad** views, **Numpad 0** for the camera, **Home**, **Ctrl Space**, **F2**, **F3**. **Shift A** adds. **Shift E** makes a breakdown.

The number row stands in for the numpad. Turn that off in Preferences if you have one.

## Different

| In Blender | Here |
|---|---|
| Object, Edit and Pose Mode | Always Pose Mode. Props are moved the same way |
| Front view, Numpad 1 | Shows the character's face |
| Several live viewports | One is live, the others are stills |
| Ctrl Alt Numpad 0 moves the camera | It also keys it on this frame |
| Walk navigation, Shift accent grave | **F** |
| Shape keys on a face | [Handles to drag](faces.md), Ctrl F |
| NLA | None. Bring clips together with **Library > Animations** |
| Modifiers, materials, modeling | None. Bring in an OBJ |
| Constraints | Two: limbs bend by themselves, and props attach to bones |

## Bring work over

- **An action from Blender:** use the exporter in the project's `tools/blender` folder, then **File > Open**.
- **FBX:** **File > Open**.
- **A mesh:** **File > Import OBJ as a shape**.
