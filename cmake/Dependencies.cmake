# Third-party code, pinned to exact commits. To build offline, point CMake at local copies:
#   -DFETCHCONTENT_SOURCE_DIR_IMGUI=/path/to/imgui  (also _UFBX, _MINIAUDIO, _COMMONLIB)
include(FetchContent)
set(FETCHCONTENT_QUIET OFF)
function(bb_source name repo commit)
  FetchContent_Declare(${name} URL https://github.com/${repo}/archive/${commit}.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP TRUE SOURCE_SUBDIR do-not-configure)
  FetchContent_MakeAvailable(${name})
  set(${name}_SOURCE_DIR ${${name}_SOURCE_DIR} PARENT_SCOPE)
endfunction()

# ufbx reads FBX (MIT)
bb_source(ufbx ufbx/ufbx 29903ab594e6c569e41ec1bf683aff23a5356116)
add_library(ufbx STATIC ${ufbx_SOURCE_DIR}/ufbx.c)
target_include_directories(ufbx SYSTEM PUBLIC ${ufbx_SOURCE_DIR})
target_compile_definitions(ufbx PRIVATE UFBX_UBSAN=1)  # its faster decompression relies on undefined shifts

# Dear ImGui draws the interface (MIT)
bb_source(imgui ocornut/imgui 34e18a4b854a19f7fe8bb4e1185d3e332ab0950f)
add_library(imgui STATIC ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp)
target_include_directories(imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_compile_features(imgui PUBLIC cxx_std_20)

# miniaudio reads sound files and plays them (MIT-0 or public domain), with stb_vorbis for OGG
bb_source(miniaudio mackron/miniaudio 9634bedb5b5a2ca38c1ee7108a9358a4e233f14d)
add_library(miniaudio STATIC ${PROJECT_SOURCE_DIR}/modules/stage/src/miniaudio.cpp)
target_include_directories(miniaudio SYSTEM PUBLIC ${miniaudio_SOURCE_DIR})
if(NOT WIN32)
  find_package(Threads REQUIRED)
  target_link_libraries(miniaudio PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
endif()
