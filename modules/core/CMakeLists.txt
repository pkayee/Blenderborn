add_library(bb_core STATIC src/skeleton.cpp src/document.cpp src/view.cpp src/head.cpp)
target_include_directories(bb_core PUBLIC include)
target_link_libraries(bb_core PRIVATE bb_warnings)
blenderborn_unity(bb_core 0)
