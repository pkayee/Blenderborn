# Using animations you have

You rarely have to start from nothing.

## Find one from your mods

1. Open the **Film** tab, then **Library > Animations**.
2. The first time, choose your mod manager's *mods* folder. In Mod Organizer 2 that is the folder with one folder per mod.
3. Search. Several words narrow it down: `oar sword attack`.
4. Double-click one. The active actor gets it, as keys you can change.

It begins at frame 0 and **replaces the body keys** this actor had. Their face, their place, and everybody else stay. To start it later, select its keys and drag them.

The list is remembered. Press **Rescan** after you install mods.

> Animations packed in the game's archives are not listed. For those, record them.

## Record what the game plays

For anything you can make happen in the game. See [Animating](animating.md). This works with every framework, since it captures the result.

## Bring files in

**File > Open** takes `.hkx`, `.fbx`, and actions exported from Blender.

## Put two together

Do this before you add cameras and sounds, because **A** in the timeline selects those too.

1. Open the *second* one first. Over the timeline, press **A** and then **Ctrl C**.
2. Open the *first* one. It takes the place of the other.
3. Go about 10 frames past its end, and press **Ctrl V**. The second one follows.
4. Those 10 empty frames become a smooth change. Move the second part closer or further away until it looks right.
5. Set *End* above the timeline to the new last frame.

If they jump to another spot, the two animations ended and began in different places. Move the actor with the ring at their feet at that moment.

## It does not fit the actor

Animations are made for a skeleton. People of all races share theirs, so they swap freely. A wolf only takes wolf animations.
