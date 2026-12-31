# modules/stage/src

Implementation of the [public headers](../include/blenderborn/stage/README.md).

| File | Responsibility |
|---|---|
| [stage_state.cpp](stage_state.cpp) | Turns a document and a frame number into a `StageState` |
| [view_scheduler.cpp](view_scheduler.cpp) | Which viewport is drawn next, and when a picture has settled |
| [film.cpp](film.cpp) | The filming plan and the averaging of pictures |
| [face.cpp](face.cpp) | Slider names in the game's order |
| [face_rig.cpp](face_rig.cpp) | Handles on a face, and which shapes each one blends |
| [sound.cpp](sound.cpp) | Reads sound files, mixes them along the timeline, and plays them |
| [replay.cpp](replay.cpp) | Turns what was seen while playing into a project |
| [lips.cpp](lips.cpp) | Mouth shapes from the words of a line and the loudness of its recording |
| [miniaudio.cpp](miniaudio.cpp) | Compiles the audio library |
| [image.cpp](image.cpp) | PNG writer |
| [asset_index.cpp](asset_index.cpp) | All effects or models of a load order, to search and to show |
| [video.cpp](video.cpp) | Films: ffmpeg as a hidden process, its encoders, and what to do when it breaks down |
