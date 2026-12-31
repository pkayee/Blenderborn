if(NOT MSVC)
  message(FATAL_ERROR "The mod needs cl or clang-cl. To download one, use: cmake --fresh --preset windows-skse -DAUTO_DEPS=ON")
endif()
include(${PROJECT_SOURCE_DIR}/cmake/SkyrimTarget.cmake)
blenderborn_skyrim_target("${BLENDERBORN_SKYRIM}")
message(STATUS "Blenderborn for Skyrim: ${BLENDERBORN_SKYRIM}")

# CommonLibSSE-NG, the maintained branch: knows the layout of every version from 1.5.97 to 1.7.104, and VR.
set(ENABLE_SKYRIM_SE ${BB_SE} CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_AE ${BB_AE} CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_VR ${BB_VR} CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(SKSE_SUPPORT_PATCH_SAFETY OFF CACHE BOOL "" FORCE)  # nothing here patches code
set(COMMONLIB_ENABLE_IPO OFF CACHE BOOL "" FORCE)  # much slower to build, for no difference we would notice
include(${PROJECT_SOURCE_DIR}/cmake/SkseLibraries.cmake)
FetchContent_Declare(commonlib URL https://github.com/alandtse/CommonLibVR/archive/b02c8d9d95bcf854d2a36f6a6d2f46147364d5aa.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(commonlib)
# OpenVR is a Git submodule there, which archives leave out. These are the two files used, at the same commit.
function(bb_openvr path sha256)
  set(to ${commonlib_SOURCE_DIR}/extern/openvr/${path})
  if(NOT EXISTS ${to})
    file(DOWNLOAD https://raw.githubusercontent.com/ValveSoftware/openvr/60eb187801956ad277f1cae6680e3a410ee0873b/${path} ${to} EXPECTED_HASH SHA256=${sha256})
  endif()
endfunction()
bb_openvr(headers/openvr.h 0ffc25d09ddb50c78a56f15cc48fc724c55d1f4d06fd2ca009c9f985158e7f8c)
bb_openvr(lib/win64/openvr_api.lib b92394fb290d9a99cae64af5ef5a71bf723dea4640f513acb9e43eeaa86cbcf5)
# 525 small files, most of the time a build takes. Merged, about a fourteenth of it. Left out: files that include
# Windows.h or change its macros, and one that defines the same helper as its neighbour.
blenderborn_unity(CommonLibSSE 32
  ${commonlib_SOURCE_DIR}/src/SKSE/Interfaces.cpp ${commonlib_SOURCE_DIR}/src/SKSE/Trampoline.cpp ${commonlib_SOURCE_DIR}/src/REL/Module.cpp
  ${commonlib_SOURCE_DIR}/src/RE/T/TESDataHandler.cpp ${commonlib_SOURCE_DIR}/src/RE/A/AutoPropSetFunction.cpp
  # These get Windows.h through RE/S/State.h, SimpleMath.h and dxgi1_2.h.
  ${commonlib_SOURCE_DIR}/src/RE/Skyrim.cpp ${commonlib_SOURCE_DIR}/src/RE/B/BSScaleformManager.cpp ${commonlib_SOURCE_DIR}/src/RE/N/NiAVObject.cpp
  ${commonlib_SOURCE_DIR}/src/RE/R/Renderer.cpp ${commonlib_SOURCE_DIR}/src/RE/R/RenderTargetManager.cpp
  # These use functions that CommonLib declares but nobody wrote. On their own, the linker leaves them out.
  ${commonlib_SOURCE_DIR}/src/RE/H/hkpRigidBody.cpp ${commonlib_SOURCE_DIR}/src/RE/B/bhkRigidBody.cpp ${commonlib_SOURCE_DIR}/src/RE/C/CombatBehaviorTreeNodeObject.cpp)
include(${commonlib_SOURCE_DIR}/cmake/CommonLibSSE.cmake)

add_commonlibsse_plugin(BlenderbornSKSE NAME "Blenderborn" AUTHOR "Blenderborn contributors" VERSION ${PROJECT_VERSION} USE_ADDRESS_LIBRARY
  SOURCES src/plugin.cpp src/game_host.cpp src/camera.cpp src/mixed_frames.cpp src/frames.cpp src/set.cpp src/lines.cpp src/wardrobe.cpp src/replay.cpp src/sound_names.cpp src/menu_framework.cpp src/overlay.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp)
set_target_properties(BlenderbornSKSE PROPERTIES OUTPUT_NAME Blenderborn)
target_compile_definitions(BlenderbornSKSE PRIVATE BB_SKYRIM_SE=${BB_SE} BB_SKYRIM_AE=${BB_AE} BB_SKYRIM_VR=${BB_VR} "BB_SKYRIM_EXACT=${BB_EXACT}" "BB_SKYRIM_NAME=\"${BLENDERBORN_SKYRIM}\"")
target_precompile_headers(BlenderbornSKSE PRIVATE $<$<COMPILE_LANGUAGE:CXX>:${CMAKE_CURRENT_SOURCE_DIR}/src/pch.h>)
set_source_files_properties(${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
target_link_libraries(BlenderbornSKSE PRIVATE CommonLibSSE::CommonLibSSE bb_editor d3d11 d3dcompiler dxgi)

blenderborn_unity(BlenderbornSKSE 0 ${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp)

set(package Blenderborn-${PROJECT_VERSION})
if(NOT BLENDERBORN_SKYRIM STREQUAL "universal")
  string(APPEND package "-for-${BLENDERBORN_SKYRIM}")
endif()
include(${PROJECT_SOURCE_DIR}/cmake/Ffmpeg.cmake)
blenderborn_ffmpeg(ffmpeg)
set_property(GLOBAL PROPERTY BLENDERBORN_FFMPEG_FILES ${ffmpeg})
include(${PROJECT_SOURCE_DIR}/cmake/ModPackage.cmake)
blenderborn_mod_package(BlenderbornSKSE ${package} ${PROJECT_SOURCE_DIR}/LICENSE ${PROJECT_SOURCE_DIR}/docs/THIRD_PARTY.md
  ${commonlib_SOURCE_DIR}/COPYING.txt ${commonlib_SOURCE_DIR}/EXCEPTIONS.md)
