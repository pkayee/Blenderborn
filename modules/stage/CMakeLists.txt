add_library(bb_stage STATIC src/stage_state.cpp src/view_scheduler.cpp src/film.cpp src/face.cpp src/face_rig.cpp src/image.cpp src/video.cpp src/asset_index.cpp src/sound.cpp src/lips.cpp src/replay.cpp)
target_include_directories(bb_stage PUBLIC include)
target_link_libraries(bb_stage PUBLIC bb_core bb_io PRIVATE miniaudio bb_warnings)
blenderborn_unity(bb_stage 0 src/video.cpp)
