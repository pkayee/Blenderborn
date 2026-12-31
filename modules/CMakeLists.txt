# In the order they build on each other.
add_subdirectory(core)
add_subdirectory(io)
add_subdirectory(stage)
add_subdirectory(editor)
add_subdirectory(addon)
if(BLENDERBORN_SKSE)
  add_subdirectory(skse)
endif()
