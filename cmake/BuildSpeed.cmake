# Everything that is only here to make building faster. None of it changes the result.
option(BLENDERBORN_UNITY "Compile several source files at a time (unity build). Much faster from scratch" ON)
option(BLENDERBORN_CACHE "Use sccache or ccache if one is installed" ON)

# A static library's files need not wait for the libraries it uses.
set(CMAKE_OPTIMIZE_DEPENDENCIES ON)
# Nothing here is a C++ module, so do not read every file an extra time to look for them.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

if(BLENDERBORN_CACHE AND NOT CMAKE_CXX_COMPILER_LAUNCHER)
  find_program(BLENDERBORN_CACHE_PROGRAM NAMES sccache ccache)
  mark_as_advanced(BLENDERBORN_CACHE_PROGRAM)
  if(BLENDERBORN_CACHE_PROGRAM)
    message(STATUS "Compiled files are kept by ${BLENDERBORN_CACHE_PROGRAM}")
    set(CMAKE_C_COMPILER_LAUNCHER ${BLENDERBORN_CACHE_PROGRAM})
    set(CMAKE_CXX_COMPILER_LAUNCHER ${BLENDERBORN_CACHE_PROGRAM})
  endif()
endif()

# Ninja starts one compiler per processor. The large files take up to 900 MB each, and a computer that runs out of
# memory is slower than one that does less at a time. 4 GB are left for everything else.
if(CMAKE_GENERATOR MATCHES "Ninja" AND NOT CMAKE_JOB_POOL_COMPILE)
  cmake_host_system_information(RESULT bb_cores QUERY NUMBER_OF_LOGICAL_CORES)
  cmake_host_system_information(RESULT bb_memory QUERY TOTAL_PHYSICAL_MEMORY)  # MB
  math(EXPR bb_jobs "(${bb_memory} - 4000) / 900")
  if(bb_jobs LESS 2)
    set(bb_jobs 2)
  endif()
  if(bb_jobs LESS bb_cores)
    message(STATUS "Compiling ${bb_jobs} files at a time, to fit in memory")
    set_property(GLOBAL APPEND PROPERTY JOB_POOLS compile=${bb_jobs})
    set(CMAKE_JOB_POOL_COMPILE compile)
  endif()
endif()

# blenderborn_unity(target batch [files to compile on their own...])
# Files that include Windows.h stay on their own, because it renames common words such as min, near and small.
function(blenderborn_unity target batch)
  if(NOT BLENDERBORN_UNITY)
    return()
  endif()
  set_target_properties(${target} PROPERTIES UNITY_BUILD ON UNITY_BUILD_BATCH_SIZE ${batch})
  if(ARGN)
    set_source_files_properties(${ARGN} TARGET_DIRECTORY ${target} PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
  endif()
  if(MSVC)
    target_compile_options(${target} PRIVATE /bigobj)
  endif()
endfunction()
