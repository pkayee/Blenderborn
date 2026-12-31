set(font ${CMAKE_CURRENT_BINARY_DIR}/font_data.cpp)
add_custom_command(OUTPUT ${font}
  COMMAND ${CMAKE_COMMAND} -DIN=${imgui_SOURCE_DIR}/misc/fonts/Roboto-Medium.ttf -DOUT=${font} -DNAME=kFont -P ${PROJECT_SOURCE_DIR}/cmake/EmbedFile.cmake
  DEPENDS ${PROJECT_SOURCE_DIR}/cmake/EmbedFile.cmake VERBATIM)
add_library(bb_editor STATIC src/editor.cpp src/operators.cpp src/layout.cpp src/files.cpp src/popups.cpp src/view3d.cpp src/viewport.cpp src/keys.cpp src/timeline.cpp src/timeline_rows.cpp src/rows.cpp src/menus.cpp src/audio.cpp src/scenes.cpp src/addons.cpp src/panels.cpp src/properties.cpp src/face_panel.cpp src/face_view.cpp src/direct.cpp src/keymap.cpp src/open_key.cpp src/ui.cpp src/logo.cpp src/manual.cpp src/font.cpp ${font})
target_include_directories(bb_editor PUBLIC include ${CMAKE_CURRENT_SOURCE_DIR}/../addon/include PRIVATE src)
target_link_libraries(bb_editor PUBLIC bb_core bb_io bb_stage imgui PRIVATE bb_warnings ${CMAKE_DL_LIBS})
blenderborn_unity(bb_editor 5 src/addons.cpp ${font})
