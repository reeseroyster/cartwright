cmake_minimum_required(VERSION 3.21)
project(cartwright VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

find_package(ZLIB REQUIRED)
if(ANDROID)
  include(android/dependencies.cmake)
else()
  find_package(LibLZMA REQUIRED)
endif()

# The patch engine: no Qt, so every platform shares it.
add_library(patchcore STATIC src/core/patch.cpp src/core/rom.cpp src/core/xdelta_bridge.c third_party/xdelta3/xdelta3.c)
target_include_directories(patchcore PUBLIC src/core PRIVATE third_party/xdelta3)
target_link_libraries(patchcore PUBLIC ZLIB::ZLIB PRIVATE LibLZMA::LibLZMA)
set(XDELTA_DEFS XD3_ENCODER=0 XD3_USE_LARGEFILE64=1 SECONDARY_DJW=1 SECONDARY_FGK=0 SECONDARY_LZMA=1
  HAVE_LZMA_H=1 SIZEOF_SIZE_T=8 SIZEOF_UNSIGNED_INT=4 SIZEOF_UNSIGNED_LONG=8 SIZEOF_UNSIGNED_LONG_LONG=8
  static_assert=_Static_assert)
set_source_files_properties(third_party/xdelta3/xdelta3.c PROPERTIES COMPILE_DEFINITIONS "${XDELTA_DEFS}" COMPILE_OPTIONS "-w")
set_source_files_properties(src/core/xdelta_bridge.c PROPERTIES COMPILE_DEFINITIONS "${XDELTA_DEFS}")
target_compile_options(patchcore PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra>)

include(app.cmake OPTIONAL)

if(ANDROID)
  return()
endif()
enable_testing()
add_executable(core_tests tests/core_tests.cpp)
target_link_libraries(core_tests PRIVATE patchcore)
add_test(NAME core COMMAND core_tests)
