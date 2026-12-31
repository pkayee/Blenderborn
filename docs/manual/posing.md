# Posing

## Select

- **Click** a bone. **Shift click** adds another.
- **Drag** over empty space to select everything in the box.
- **A** selects all, **Alt A** nothing.
- **Shift ]** selects everything below a bone, such as a whole arm from the shoulder.
- **Ctrl Shift M** goes to the same bone on the other side.

Fingers show up when you zoom in.

## Move and turn

| Key | Does |
|---|---|
| **G** | Moves. Hands and feet take the whole limb along |
| **R** | Turns |
| **X**, **Y**, **Z** during either | Only along that axis. Press it again for the bone's own axis |
| Numbers during either | An exact amount. For example **R X 45 Enter** |
| **Shift** | Slowly, for small changes |
| **Ctrl** | In steps |
| **Click** or **Enter** | Done |
| **Esc** or right click | Never mind |

Or choose a tool at the left of the viewport and drag.

## Good order for a pose

1. **Hips** first: the bone called *COM*. Everything hangs from it.
2. **Feet**, so that they stand.
3. **Spine** and chest.
4. **Hands**.
5. **Head**: easiest by the nose, with [the face handles](faces.md).
6. **Fingers**.

## Copy and mirror

- **Ctrl C** and **Ctrl V** copy a pose to another frame, or another actor.
- **Ctrl Shift V** pastes it mirrored. For a walk, make one step, and paste it mirrored for the other.
- With bones selected, only those are copied.

## Limbs that bend by themselves

*Auto IK* in Properties, with a hand or foot selected. Switch it off to move a hand without the arm.

## Make poses better

With the playhead between two keys:

- **Shift E** finds a pose between them. Drag to choose how much of each.
- **Ctrl E** exaggerates, **Alt E** calms down.

## Start over

**Alt R** clears the turn of the selected bones, **Alt G** the movement.
