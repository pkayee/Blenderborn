# AUTO_DEPS=ON: downloads everything needed to build the mod, with no Visual Studio, vcpkg or Git.
# Included before project(), because it chooses the compiler.
#
#   Ninja   runs the build
#   LLVM    clang-cl and lld-link, which produce code compatible with Microsoft's compiler
#   xwin    fetches Microsoft's C++ headers and libraries and the Windows SDK, which any such compiler needs
#
# They are kept in .cache in the top folder, or in BLENDERBORN_DEPS_DIR. Delete that folder to undo all of this.
# On Linux, Ninja and LLVM come from the system instead, and the DLL is cross-compiled.

set(BLENDERBORN_DEPS_DIR "${CMAKE_SOURCE_DIR}/.cache" CACHE PATH "Where automatic dependencies are kept")
file(TO_CMAKE_PATH "${BLENDERBORN_DEPS_DIR}" bb_deps)
string(LENGTH "${bb_deps}" bb_length)
if(CMAKE_HOST_WIN32 AND bb_length GREATER 110)
  message(WARNING "${bb_deps} is a long path, and Windows may refuse files deep inside the SDK. If so, move the project to a shorter one.")
endif()
set(bb_llvm_version 22.1.8)
set(bb_llvm "${bb_deps}/llvm-${bb_llvm_version}")
set(bb_sdk "${bb_deps}/sdk")

if(NOT CMAKE_GENERATOR STREQUAL "Ninja")
  message(FATAL_ERROR "AUTO_DEPS needs the Ninja generator. Use: cmake --fresh --preset windows-skse -DAUTO_DEPS=ON")
endif()

# Microsoft's files have their own license, so ask first. Configuring waits here for the answer.
if(NOT EXISTS "${bb_sdk}/VC" AND NOT BLENDERBORN_ACCEPT_MICROSOFT_LICENSE)
  set(bb_license "https://go.microsoft.com/fwlink/?LinkId=2086102")
  set(bb_answer "no Python")
  foreach(python python3 python py)
    # Windows has a "python" that only opens its store, so check that it really runs.
    execute_process(COMMAND ${python} -c "import sys; sys.exit(sys.version_info < (3, 6))" RESULT_VARIABLE bb_code OUTPUT_QUIET ERROR_QUIET)
    if(bb_code STREQUAL "0")
      execute_process(COMMAND ${python} "${CMAKE_CURRENT_LIST_DIR}/ask_license.py" "${bb_license}" RESULT_VARIABLE bb_answer)
      break()
    endif()
  endforeach()
  if(bb_answer STREQUAL "0")
    set(BLENDERBORN_ACCEPT_MICROSOFT_LICENSE ON CACHE BOOL "" FORCE)
  elseif(bb_answer STREQUAL "3")
    message(FATAL_ERROR "License not accepted, so nothing was downloaded.")
  else()
    message(FATAL_ERROR
      "Could not ask whether you accept Microsoft's license terms (${bb_answer}):\n  ${bb_license}\n"
      "Install Python 3 to be asked, or accept them with  -DBLENDERBORN_ACCEPT_MICROSOFT_LICENSE=ON")
  endif()
endif()

# Downloads, checks and unpacks an archive, keeping only what matches the patterns after `sha256`. The result
# appears under its final name only when complete, so an interrupted run starts that piece again.
function(bb_unpack out url sha256)
  if(EXISTS "${out}")
    return()
  endif()
  message(STATUS "Downloading ${url}")
  get_filename_component(file "${url}" NAME)
  set(archive "${bb_deps}/${file}")
  file(DOWNLOAD "${url}" "${archive}" EXPECTED_HASH SHA256=${sha256} STATUS status SHOW_PROGRESS)
  list(GET status 0 code)
  if(NOT code EQUAL 0)
    file(REMOVE "${archive}")
    message(FATAL_ERROR "Could not download ${url}: ${status}")
  endif()
  message(STATUS "Unpacking ${file}")
  file(REMOVE_RECURSE "${out}.part")
  file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${out}.part" PATTERNS ${ARGN})
  file(REMOVE "${archive}")
  file(GLOB top "${out}.part/*")
  list(LENGTH top count)
  if(count EQUAL 1 AND IS_DIRECTORY "${top}")  # one folder holding everything
    file(RENAME "${top}" "${out}")
    file(REMOVE_RECURSE "${out}.part")
  else()
    file(RENAME "${out}.part" "${out}")
  endif()
endfunction()

if(CMAKE_HOST_WIN32)
  bb_unpack("${bb_deps}/ninja-1.13.2" https://github.com/ninja-build/ninja/releases/download/v1.13.2/ninja-win.zip
    07fc8261b42b20e71d1720b39068c2e14ffcee6396b76fb7a795fb460b78dc65)
  set(CMAKE_MAKE_PROGRAM "${bb_deps}/ninja-1.13.2/ninja.exe" CACHE FILEPATH "" FORCE)
  # About 860 MB. Only the tools and headers used here are kept.
  bb_unpack("${bb_llvm}" https://github.com/llvm/llvm-project/releases/download/llvmorg-${bb_llvm_version}/clang+llvm-${bb_llvm_version}-x86_64-pc-windows-msvc.tar.xz
    d96c2cc1736f4eb7fa43cb9bbdf56d93551a9ae0a9aadb9c99c3c3b2b712a234
    */bin/clang-cl.exe */bin/lld-link.exe */bin/llvm-lib.exe */bin/llvm-rc.exe */bin/llvm-mt.exe */lib/clang/*/include/* */lib/clang/*/lib/windows/clang_rt.builtins-x86_64.lib)
  bb_unpack("${bb_deps}/xwin-0.10.0" https://github.com/Jake-Shadle/xwin/releases/download/0.10.0/xwin-0.10.0-x86_64-pc-windows-msvc.tar.gz
    96e83665ef5c1406aabd0be603a8d08e67e604f36fda630b6807ee948a614e26)
  set(bb_bin "${bb_llvm}/bin/")
  set(bb_exe .exe)
  set(bb_xwin_flags --disable-symlinks)  # they only fix upper and lower case, which Windows ignores
else()
  bb_unpack("${bb_deps}/xwin-0.10.0" https://github.com/Jake-Shadle/xwin/releases/download/0.10.0/xwin-0.10.0-x86_64-unknown-linux-musl.tar.gz
    d870eb4b2f390878af6da1ccd3cf321d22fcb72720984853b4be732ae597fc88)
  find_program(BB_CLANG_CL clang-cl REQUIRED)
  file(REAL_PATH "${BB_CLANG_CL}" bb_real)
  get_filename_component(bb_bin "${bb_real}" DIRECTORY)
  string(APPEND bb_bin /)
  set(bb_exe "")
  set(bb_xwin_flags "")
endif()

if(NOT EXISTS "${bb_sdk}/VC")
  message(STATUS "Downloading Microsoft's C++ libraries and Windows SDK with xwin")
  file(REMOVE_RECURSE "${bb_sdk}.part")
  execute_process(COMMAND "${bb_deps}/xwin-0.10.0/xwin${bb_exe}" --accept-license --http-retry 10 --timeout 3600s --cache-dir "${bb_deps}/xwin-cache"
    splat --output "${bb_sdk}.part" --include-debug-libs --use-winsysroot-style --preserve-ms-arch-notation ${bb_xwin_flags} RESULT_VARIABLE bb_code)
  if(NOT bb_code EQUAL 0 OR NOT EXISTS "${bb_sdk}.part/VC")
    message(FATAL_ERROR "xwin failed (${bb_code}), see above. Running the same command again continues where it stopped.")
  endif()
  file(RENAME "${bb_sdk}.part" "${bb_sdk}")
  file(REMOVE_RECURSE "${bb_deps}/xwin-cache")
endif()

configure_file("${CMAKE_CURRENT_LIST_DIR}/clang-cl.toolchain.cmake.in" "${CMAKE_BINARY_DIR}/clang-cl.toolchain.cmake" @ONLY)
set(CMAKE_TOOLCHAIN_FILE "${CMAKE_BINARY_DIR}/clang-cl.toolchain.cmake" CACHE FILEPATH "" FORCE)
# CMake reads a toolchain file only the first time. If this build folder was configured without AUTO_DEPS before, or for
# a project folder that has moved, what it found out back then has to go, or it would quietly keep the wrong compiler.
set(bb_known "${CMAKE_BINARY_DIR}/CMakeFiles/${CMAKE_VERSION}")
if(EXISTS "${bb_known}/CMakeSystem.cmake")
  file(READ "${bb_known}/CMakeSystem.cmake" bb_system)
  string(FIND "${bb_system}" "${CMAKE_TOOLCHAIN_FILE}" bb_found)
  if(bb_found EQUAL -1)
    message(STATUS "This folder was set up for another compiler. Starting over with the downloaded one")
    file(REMOVE_RECURSE "${bb_known}")
    get_cmake_property(bb_cached CACHE_VARIABLES)
    foreach(name IN LISTS bb_cached)
      if(name MATCHES "^(CMAKE_(C|CXX|RC|AR|RANLIB|LINKER|MT|NM|ADDR2LINE|DLLTOOL|OBJCOPY|OBJDUMP|READELF|STRIP|TAPI|EXE|SHARED|MODULE|STATIC)|_CMAKE_.*)(_|$)")
        unset(${name} CACHE)
      endif()
    endforeach()
  endif()
endif()
unset(CMAKE_C_COMPILER CACHE)  # the toolchain file decides, not a preset
unset(CMAKE_CXX_COMPILER CACHE)
set(BLENDERBORN_SKSE ON CACHE BOOL "" FORCE)
if(NOT CMAKE_HOST_WIN32)
  set(BLENDERBORN_TESTS OFF CACHE BOOL "" FORCE)  # Windows programs, which cannot run here
endif()
