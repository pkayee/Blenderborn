# Wardrobe add-on

Changes what the actors in your film wear.

1. Install [Modex](https://www.nexusmods.com/skyrimspecialedition/mods/137877) 3 or newer. It lists every outfit and piece of clothing in your load order.
2. Switch **Wardrobe** on in **Edit > Add-ons**.
3. Open it with **Window > Wardrobe**, or the button under *Clothes* in Properties.
4. Choose the actor, then click an outfit, or single pieces. A piece takes the place of whatever covers the same part.

*Saved looks* keeps a set of clothes under a name, for any actor and any film.

What people wear belongs to the film: undo works, and a film dresses its actors when you open it. Everyone gets their own clothes back when you close Blenderborn or the game saves. Nothing stays in their pockets. Weapons and shields are left alone.

**Children keep their own clothes.** Blenderborn refuses to change them, for this and every other add-on.

After a change the world runs for under a second, so the game can load the new clothes. Clothing with physics or body morphs looks as it does in the game.

Modex only provides the list. Its own way of dressing someone gives them the items for good, so Blenderborn does that part. Kits made in Modex are not offered, because its interface does not say what is in them.

| File | |
|---|---|
| [wardrobe.cpp](wardrobe.cpp) | The add-on |
| [modex_api.h](modex_api.h) | The part of Modex's interface it uses |
