# Packs the built DLL into a zip that Mod Organizer 2 and Vortex install as it is. Part of every build.
# Both expect the contents of Data at the top of the archive, so it starts with the SKSE folder.
function(blenderborn_mod_package target name)
  set(root ${CMAKE_CURRENT_BINARY_DIR}/package)
  set(plugins ${root}/SKSE/Plugins)
  get_property(addons GLOBAL PROPERTY BLENDERBORN_ADDONS)
  get_property(ffmpeg GLOBAL PROPERTY BLENDERBORN_FFMPEG_FILES)
  set(copy_ffmpeg "")
  if(ffmpeg)
    set(copy_ffmpeg COMMAND ${CMAKE_COMMAND} -E make_directory ${plugins}/Blenderborn/ffmpeg
                    COMMAND ${CMAKE_COMMAND} -E copy ${ffmpeg} ${plugins}/Blenderborn/ffmpeg)
  endif()
  set(zip ${CMAKE_BINARY_DIR}/${name}.zip)
  file(GLOB manual CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/docs/manual/*.md)
  add_custom_command(OUTPUT ${zip}
    COMMAND ${CMAKE_COMMAND} -E rm -rf ${root} ${zip}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${plugins}/Blenderborn/licenses
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:${target}> ${plugins}
    COMMAND ${CMAKE_COMMAND} -E copy ${ARGN} ${plugins}/Blenderborn/licenses
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_BINARY_DIR}/addons ${plugins}/Blenderborn/addons
    COMMAND ${CMAKE_COMMAND} -E copy ${PROJECT_SOURCE_DIR}/docs/images/logo.png ${PROJECT_SOURCE_DIR}/docs/images/mark.png ${plugins}/Blenderborn
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/docs/manual ${plugins}/Blenderborn/manual
    ${copy_ffmpeg}
    COMMAND ${CMAKE_COMMAND} -E chdir ${root} ${CMAKE_COMMAND} -E tar cf ${zip} --format=zip -- SKSE
    COMMAND ${CMAKE_COMMAND} -E echo "Mod ready to install: ${zip}"
    DEPENDS ${target} ${addons} ${ffmpeg} ${PROJECT_SOURCE_DIR}/docs/images/logo.png ${PROJECT_SOURCE_DIR}/docs/images/mark.png ${manual} ${ARGN}
    COMMENT "Packing ${name}.zip for Mod Organizer 2 and Vortex"
    VERBATIM)
  add_custom_target(${target}Package ALL DEPENDS ${zip})
endfunction()
