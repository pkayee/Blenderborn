# Add-ons that come with Blenderborn. Each becomes a folder with its DLL and its addon.json.
function(blenderborn_addon id)
  set(target bb_addon_${id})
  set(to ${CMAKE_BINARY_DIR}/addons/${id})
  add_library(${target} MODULE ${ARGN})
  target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_LIST_DIR}/include)
  target_link_libraries(${target} PRIVATE bb_warnings ${CMAKE_DL_LIBS})
  set_target_properties(${target} PROPERTIES PREFIX "" OUTPUT_NAME ${id} CXX_VISIBILITY_PRESET hidden
    LIBRARY_OUTPUT_DIRECTORY ${to} RUNTIME_OUTPUT_DIRECTORY ${to} ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
  add_custom_command(TARGET ${target} POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_SOURCE_DIR}/${id}/addon.json ${to} VERBATIM)
  set_property(GLOBAL APPEND PROPERTY BLENDERBORN_ADDONS ${target})
endfunction()
blenderborn_addon(hello hello/hello.cpp)
blenderborn_addon(wardrobe wardrobe/wardrobe.cpp)
