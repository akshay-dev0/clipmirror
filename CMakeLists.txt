cmake_minimum_required(VERSION 3.20)
project(ClipMirror VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SODIUM REQUIRED IMPORTED_TARGET libsodium)
find_package(Threads REQUIRED)

set(COMMON_SOURCES
    src/main.c src/app.c src/network.c src/utf8.c)

if(APPLE)
  enable_language(OBJC)
  add_executable(clipmirror ${COMMON_SOURCES} src/platform_macos.m)
  # AppKit and macOS socket headers require Darwin/BSD declarations such as
  # u_int and SO_NOSIGPIPE. Do not define _POSIX_C_SOURCE on this target.
  target_compile_definitions(clipmirror PRIVATE _DARWIN_C_SOURCE)
  find_library(APPKIT AppKit REQUIRED)
  target_link_libraries(clipmirror PRIVATE PkgConfig::SODIUM Threads::Threads ${APPKIT})
elseif(UNIX)
  pkg_check_modules(X11 REQUIRED IMPORTED_TARGET x11)
  add_executable(clipmirror ${COMMON_SOURCES} src/platform_x11.c)
  target_compile_definitions(clipmirror PRIVATE _POSIX_C_SOURCE=200809L)
  target_link_libraries(clipmirror PRIVATE PkgConfig::SODIUM PkgConfig::X11 Threads::Threads)
else()
  message(FATAL_ERROR "Version 0.1 supports macOS and Linux/X11")
endif()

target_include_directories(clipmirror PRIVATE include)
target_compile_options(clipmirror PRIVATE -Wall -Wextra -Wpedantic)
install(TARGETS clipmirror RUNTIME DESTINATION bin)

include(CTest)
if(BUILD_TESTING)
  add_executable(test_utf8 tests/test_utf8.c src/utf8.c)
  target_include_directories(test_utf8 PRIVATE include)
  add_test(NAME utf8_validation COMMAND test_utf8)
endif()
