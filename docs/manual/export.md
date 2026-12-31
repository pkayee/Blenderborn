# Exporting animations for mods

Only needed if the *game* should play your animation, in a fight for example. A film does not need it.

[Export the active actor's animation](run:export)

## What to choose

| You want | Package |
|---|---|
| To replace or add an attack, idle or walk | *Open Animation Replacer* |
| A new animation another mod can start by name | *FNIS list*. Nemesis and Pandora read it too |
| Only the file | *HKX file only* |

The name decides what is replaced. `mco_attack1` is the first light attack with MCO.

## Events

A fight needs to know when the blow lands. Press **M** at that frame, and in Properties set the type to *Event* and choose one from *Preset*:

| Event | Put it |
|---|---|
| preHitFrame, weaponSwing | Where the swing begins |
| HitFrame | Where the blow lands |
| MCO_WinOpen, MCO_WinClose | Around the time when the next attack may start |
| MCO_Recovery | Where the player can walk again |

Properties warns you if one is missing.

## Walking forward

Move the bone called *Root*, not *COM*, and tick **Write root movement** when you export. It needs Animation Motion Revolution or MCO.

## Test it

Install the exported folder as a mod. With OAR, set the conditions in its own menu in the game. FNIS, Nemesis and Pandora have to be run once.

**Left out:** faces, props, lights, sounds, and bones marked *(extra)*. An animation file only holds a body.
