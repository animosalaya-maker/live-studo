# Cross-compile for 64-bit Windows from Linux with clang-cl + lld-link.
#
# The MSVC CRT and Windows SDK come from `xwin splat` (https://github.com/Jake-Shadle/xwin):
#   xwin --accept-license --arch x86_64 splat --output /opt/xwin
#   cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/windows-x64-clang-cl.cmake -DXWIN_DIR=/opt/xwin ...

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_VERSION 10.0)
set(CMAKE_SYSTEM_PROCESSOR AMD64)

if(NOT XWIN_DIR)
  set(XWIN_DIR "$ENV{XWIN_DIR}")
endif()
if(NOT XWIN_DIR)
  message(FATAL_ERROR "Set XWIN_DIR to the output of `xwin splat`")
endif()
# Pass it on to try_compile projects.
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES XWIN_DIR LLVM_SUFFIX)

if(NOT DEFINED LLVM_SUFFIX)
  set(LLVM_SUFFIX "$ENV{LLVM_SUFFIX}")
endif()
# Ubuntu installs versioned names (clang-cl-18) and keeps the plain ones in /usr/lib/llvm-N/bin.
file(GLOB _llvm_bins /usr/lib/llvm-*/bin)
list(REVERSE _llvm_bins)
find_program(CMAKE_C_COMPILER NAMES clang-cl${LLVM_SUFFIX} clang-cl HINTS ${_llvm_bins} REQUIRED)
set(CMAKE_CXX_COMPILER "${CMAKE_C_COMPILER}")
find_program(CMAKE_LINKER NAMES lld-link${LLVM_SUFFIX} lld-link HINTS ${_llvm_bins} REQUIRED)
find_program(CMAKE_RC_COMPILER NAMES llvm-rc${LLVM_SUFFIX} llvm-rc HINTS ${_llvm_bins} REQUIRED)
find_program(CMAKE_MT NAMES llvm-mt${LLVM_SUFFIX} llvm-mt HINTS ${_llvm_bins} REQUIRED)
find_program(CMAKE_AR NAMES llvm-lib${LLVM_SUFFIX} llvm-lib HINTS ${_llvm_bins} REQUIRED)
set(CMAKE_C_COMPILER_TARGET x86_64-pc-windows-msvc)
set(CMAKE_CXX_COMPILER_TARGET x86_64-pc-windows-msvc)

set(_inc
  "${XWIN_DIR}/crt/include"
  "${XWIN_DIR}/sdk/include/ucrt"
  "${XWIN_DIR}/sdk/include/um"
  "${XWIN_DIR}/sdk/include/shared"
  "${XWIN_DIR}/sdk/include/winrt"
  "${XWIN_DIR}/sdk/include/cppwinrt")
set(_flags "--target=x86_64-pc-windows-msvc -fms-compatibility-version=19.40 -Wno-unused-command-line-argument -Wno-error=incompatible-function-pointer-types")
foreach(dir IN LISTS _inc)
  string(APPEND _flags " /imsvc \"${dir}\"")
endforeach()
# MSVC merges tentative definitions of the same global across C files; clang needs -fcommon.
set(CMAKE_C_FLAGS_INIT "${_flags} /clang:-fcommon")
set(CMAKE_CXX_FLAGS_INIT "${_flags}")
set(CMAKE_RC_FLAGS_INIT "")
foreach(dir IN LISTS _inc)
  string(APPEND CMAKE_RC_FLAGS_INIT " -I \"${dir}\"")
endforeach()

set(_link "/manifest:no -libpath:\"${XWIN_DIR}/crt/lib/x86_64\" -libpath:\"${XWIN_DIR}/sdk/lib/um/x86_64\" -libpath:\"${XWIN_DIR}/sdk/lib/ucrt/x86_64\"")
set(CMAKE_EXE_LINKER_FLAGS_INIT "${_link}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${_link}")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "${_link}")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# xwin ships only the release CRT.
set(CMAKE_TRY_COMPILE_CONFIGURATION Release)
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreadedDLL)
