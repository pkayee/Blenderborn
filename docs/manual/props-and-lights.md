# Props, lights and ropes

## Add something

- **From the game:** **Film** tab, **Library > Props**. Your mods come first. Search by name or plugin, or pick one plugin from the list. Double-click adds it beside the active actor, on the ground.
- **Your own mesh:** **File > Import OBJ as a shape**.
- **Simple shapes and lights:** the **Add** menu.

Move it with **G**, turn it with **R**, size it with **S**.

## Put it in a hand

Click the prop, then in Properties set **Attach to** to a bone, such as the right hand. It moves along from then on. Adjust it with **G** and **R**.

## Let it move

1. Click it, and go to the frame where it should start.
2. Press **Animate** in Properties, or **I**.
3. Go to a later frame and move it. It travels between the two.

## Let it appear or vanish

Click the small diamond beside **Visible** in Properties. Go to another frame and untick it. It is gone from there on.

## Throw or hand over something

A prop is attached to one bone for the whole film. So use two that look the same:

1. One attached to the hand. Key *Visible* off at the frame of the throw.
2. One on the stage. Key *Visible* on at that frame, and animate its flight.

## Lights

[Add a light](run:add_light). It really lights the scene.

- **Brightness**, **Color** and **Reach** are in Properties.
- The diamonds beside them key them, so a light can flicker, fade, or change color.
- **Attach to** a hand makes a torch.

**Three lights for a face:** a bright one from the front and one side. A weak one from the other side. A colored one from behind, for a bright edge around the hair.

## Ropes

Select a hand and [add a rope](run:add_rope). Move its upper end like any prop. It sags if it is longer than the gap. *Length* and *Thickness* are in Properties.

## Hide, copy, delete

**H** hides, **Alt H** shows all, **Shift D** copies, **X** deletes.
