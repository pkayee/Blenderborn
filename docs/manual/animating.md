# Animating

## The usual way

1. Set the main poses first: beginning, extreme, end.
2. Play. Drag keys closer together or further apart until the timing works.
3. Only then add poses in between.

Do not polish a pose before the timing is right. You will throw it away.

## Work with keys

How to find and take the one you want: [The timeline](timeline.md).

| To | Do |
|---|---|
| Go to the next or previous key | **Up**, **Down** |
| Move keys in time | Drag them, or **G** |
| Slow down or speed up a part | Put the playhead where it begins, select the keys, **S** |
| Make room | **E** pushes all keys after the playhead |
| Copy | **Ctrl C**, then **Ctrl V** at the playhead. Or **Shift D** |
| Delete | **X** |
| Delete the key on this frame | **Alt I** |
| See only one bone's keys | Select the bone. The *Animation* tab shows every bone on its own row |

The numbers *Start* and *End* above the timeline set the length.

## How it moves between keys

Select keys and press **T**:

- **Bezier** starts and stops softly. Good for nearly everything alive.
- **Linear** keeps one speed. For machines, and things that spin.
- **Constant** holds, and then jumps. For things that switch.

The *Graph Editor* in the *Animation* tab shows this as curves. Drag a handle to change how something speeds up. Steep is fast, flat is still.

## Onion skins

**Shift O** shows the moments before and after as ghosts. Right-click the button above the viewport to choose how many.

## Record from the game

Properties, **Record from the game**. The game runs, and everything the actor does is captured: walking, fighting, sitting down, any mod's animation. Press it again to stop. The keys are yours to edit.

For a whole scene with everyone in it, record a [replay](replay.md).

**Edit > Reduce keys** then removes the ones that make no difference.

## Make it feel alive

- **Before** a big move, go a little the other way.
- **Let parts arrive at different times.** Hips, then chest, then arm, then hand. Move the keys of the hand a few frames later.
- **Nobody freezes.** In a hold, move the last key slightly further along.
- **Blink**, mostly when a head turns.
- **Uneven is good.** Both hands doing the same looks like a puppet.
