# Your first scene

In about ten minutes: your character raises a hand while the camera moves in, and you get a video of it.

> Use a save you can afford to lose while you learn. Blenderborn keeps nothing in it, but it is still early days.

## 1. Open Blenderborn

Go somewhere good looking and press **F10**, or the key you chose. The world stops, and the interface appears around the game. Your character is in the film already, in the pose they had.

## 2. Look around

Point at the big picture, which is a *viewport*.

- **Hold the middle mouse button** and move to turn around your character.
- **Shift and the middle button** slides sideways.
- **The wheel** goes closer and further away.
- No middle button? Hold **Alt** and drag with the left one.

Lost? Press **Home** to see everybody.

## 3. Raise a hand

1. Look at the timeline at the bottom. The blue number is the *playhead*. It should be at 0.
2. Drag the playhead to **30**. That is one second later.
3. Click your character's right hand.
4. Press **G**, move the mouse up, and click. The whole arm follows.

The hand is *keyed* at frame 30. You did not have to save it: every change is keyed while the round button beside the play controls is lit.

## 4. Watch it

Press **Shift Left** to go to the start, and **Space** to play. The hand goes up over one second. **Space** stops.

Not right? Go back to frame 30 and move the hand again, or press **Ctrl Z** to undo.

## 5. Move the camera

1. Go to frame 0. Turn the view until you like it, not too close.
2. [Key the camera to this view](run:camera_key)
3. Go to frame 60 and move closer to the face.
4. [Key the camera to this view](run:camera_key)

Two marks appear in the *Camera* row. The camera glides from one to the other. To see through it, choose **Camera** in the list above the viewport, and play.

## 6. Make the video

1. [Open Render film](run:bake), also under **File**.
2. Leave the settings as they are, and press **Render**.

The game draws one frame after another, so it takes longer than the film. The video is in the folder named *export* in your Skyrim folder.

## 7. Save and leave

Press **Ctrl S** and give it a name. Then press **F10**. Everybody is back where they were.

## Where to go next

- [Give them a face](faces.md) and [something to say](sound.md)
- [Bring in somebody else](actors.md), from anywhere in the game
- [Record while you play](replay.md), and film it afterwards
- [Use an animation from a mod](existing-animations.md) in place of posing by hand
- [See what others do](recipes.md): a conversation, a duel, a spell, a night scene
