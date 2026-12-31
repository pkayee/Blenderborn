# Recipes

Short instructions for common situations. Each one stands alone.

## Two people talk

1. Add both. **Shift F** puts each where you look. Turn them towards each other with **R**, **Z** on the ring at their feet.
2. For each line: make the speaker active, go to the frame, and [find it in the game](run:find_lines) or [type it](run:add_line).
3. Leave 5 to 10 frames between one line and the next. Let people interrupt each other now and then.
4. Cameras: one over the shoulder of A at B, one over B at A. **Cut** to whoever speaks, a little late.
5. The one who listens needs life too: a blink, a nod, eyes that move.

## A duel

1. Find attack animations in the **Library** for the first fighter, and a stagger or block for the second.
2. Select the second one's keys and drag them, so that the reaction starts 1 or 2 frames after the blow.
3. At the hit, hold both for 2 frames. It feels heavier.
4. Camera close, with *Handheld* at about 1.5, and a cut on every blow.

## A real fight, filmed properly

1. Press **Shift F10**, fight, and press it again. See [Replays](replay.md).
2. Open it, and set *Start* and *End* around the best part.
3. [Remove all camera keys](run:clear_camera), and place your own.
4. Move single blows, or hold them for 2 frames, where they need more weight.

## Somebody walks by

1. **Record from the game** while they walk. That gives real steps.
2. Keep one step to the left and one to the right, and copy them as often as needed.
3. A still camera at hip height, and let them pass it.

## A portrait or screenshot

1. Pose them. Turn the hips a little away from the camera, and the face back to it.
2. [Take hold of the face](run:face_handles). Less is more.
3. Field of view 20, camera at eye height.
4. Time of day 18, and one light from behind.
5. Render one frame as PNG.

## A music video

1. Add the song, with *Nobody* as the speaker.
2. Play, and press **M** on every strong beat.
3. Put camera cuts and big moves on the notes. Not on all of them.

## Night by a fire

1. Hour 23.
2. A light at the fire, orange, *Reach* about 400.
3. Key its *Brightness* every 3 to 6 frames between 1.0 and 1.6, unevenly. Copy that stretch along the timeline.
4. A weak blue light from the other side, for the moon.

## Casting a spell

See [Magic and effects](effects.md).

## Somebody picks something up

1. The object as a prop on the table. Key *Visible* off at the frame when the fingers close.
2. A second one, attached to the hand. Key *Visible* on at that frame.
3. A camera cut on the grab hides whatever does not match.

## A crowd in the background

*Moves* on *Everything, people too*. Stand in a city, and film your actors in front. For a blurred background, use the depth of field of your ENB or shaders.

## A dragon, or a wolf

Add one from the search. **Library > Animations** with its name finds what it can do. For a dragon, step far back, and use *Handheld*.

## Fix a hand that goes through the body

1. Go to the frame where it is worst.
2. Move the hand out, and see how far around it the change reaches.
3. If it now pops, delete keys of that arm next to it, or add one a few frames before and after.

## A loop without a jump

1. Copy the first pose to the last frame.
2. Tick **Looping clip**.
3. In the Graph Editor, make the curves leave the end as they entered the beginning.

## An attack for MCO

1. Open an existing `mco_attack1` from the **Library**. Its events come along.
2. Change poses and timing. Keep *HitFrame* on the blow.
3. [Export](run:export) for Open Animation Replacer, under the same name.

## Use my scene with another character

Right-click the role in the Outliner, **Give this role to**, and search for them.
