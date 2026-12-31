# How it works

A few ideas that make everything else easier.

## Frames and keys

A film is a row of still pictures, called *frames*. 30 of them make one second, unless you change the frame rate.

You do not pose every frame. You set a pose on some of them, and Blenderborn fills in what lies between. A pose you set is a *key*, shown as a diamond on the timeline.

- **Two keys** make a movement. The further apart they are, the slower it is.
- **One key** alone means the pose never changes.
- To **hold still** for a moment, key the same pose twice.

## The playhead decides

Everything you change happens at the blue playhead. If a change shows up at the wrong time, the playhead was in the wrong place. So: first go to the frame, then change the pose.

## Auto Key

The round button beside the play controls. While it is lit, every change is keyed. While it is off, a pose is only tried out, and is lost when you move the playhead. Press **I** to keep it.

## Every actor has their own keys

You work on one actor at a time, the *active* one. Their name is highlighted in the Outliner. Click a name, or the name tag above somebody's head, to work on them instead. The others keep playing what they have.

## The game does the drawing

What you see is Skyrim, with your ENB, shaders, armor and body mods. Blenderborn only tells it where everybody is and where the camera stands. Three things follow:

- Only one viewport is live. The others show stills that are renewed when something changes.
- A video looks like your game does. Better lighting mods make better films.
- What the game cannot do, a film cannot do. Faces, for example, can only make the shapes Skyrim has.

## Nothing stays in your save

When you close Blenderborn, everybody goes back to where and how they were. Copies of people, props, lights, borrowed clothes and the time of day are taken away. Your film is a file of its own.
