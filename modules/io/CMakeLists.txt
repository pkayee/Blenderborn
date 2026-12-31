add_library(bb_io STATIC src/json.cpp src/project.cpp src/import.cpp src/hkx.cpp src/frameworks.cpp src/nif.cpp src/body.cpp src/png.cpp src/bsa.cpp)
target_include_directories(bb_io PUBLIC include)
target_link_libraries(bb_io PUBLIC bb_core PRIVATE ufbx bb_warnings)
blenderborn_unity(bb_io 0)
