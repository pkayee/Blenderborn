# What CommonLibSSE-NG needs, handed to its find_package calls so that no package manager is involved.
# The versions are the ones it asks for in its own vcpkg.json. IMPORTED, because its install rules expect that.
function(bb_package package target)
  add_library(${target} INTERFACE IMPORTED GLOBAL)
  file(WRITE ${CMAKE_FIND_PACKAGE_REDIRECTS_DIR}/${package}-config.cmake "# ${target} is defined in cmake/SkseLibraries.cmake\n")
endfunction()

bb_source(rapidcsv d99kris/rapidcsv 03133b59e17ca92ecf886b611d87a03ad2bb2a8f)
set(RAPIDCSV_INCLUDE_DIRS ${rapidcsv_SOURCE_DIR}/src CACHE PATH "" FORCE)

bb_source(spdlog gabime/spdlog 486b55554f11c9cccc913e11a87085b2a91f706f)
# Compiled, because the header-only form includes Windows.h, which CommonLib does not allow before itself.
set(spdlog_files async bundled_fmtlib_format cfg color_sinks file_sinks spdlog stdout_sinks)
list(TRANSFORM spdlog_files REPLACE "(.+)" "${spdlog_SOURCE_DIR}/src/\\1.cpp")
add_library(bb_spdlog STATIC ${spdlog_files})
target_include_directories(bb_spdlog SYSTEM PUBLIC ${spdlog_SOURCE_DIR}/include)
target_compile_definitions(bb_spdlog PUBLIC SPDLOG_COMPILED_LIB SPDLOG_WCHAR_TO_UTF8_SUPPORT)
target_compile_options(bb_spdlog PUBLIC /utf-8)  # cl needs it here and in everything that uses this. clang always does it
bb_package(spdlog spdlog::spdlog)
target_link_libraries(spdlog::spdlog INTERFACE bb_spdlog)

# Only the vector types of DirectXTK are used. The rest needs a shader compiler that clang does not come with.
bb_source(directxmath microsoft/DirectXMath 56206b1916646b29b37e1eac56e96e2008d6c71f)
bb_source(directxtk microsoft/DirectXTK 273e95b4ac48478f8af1698db9f17cd525f0ede8)
add_library(bb_simplemath STATIC ${directxtk_SOURCE_DIR}/Src/SimpleMath.cpp)
target_include_directories(bb_simplemath SYSTEM PUBLIC ${directxtk_SOURCE_DIR}/Inc ${directxmath_SOURCE_DIR}/Inc PRIVATE ${directxtk_SOURCE_DIR}/Src)
bb_package(directxtk Microsoft::DirectXTK)
target_link_libraries(Microsoft::DirectXTK INTERFACE bb_simplemath)
target_compile_definitions(Microsoft::DirectXTK INTERFACE NOMINMAX)  # it includes Windows headers, whose min and max are macros
