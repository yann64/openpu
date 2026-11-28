cmake_minimum_required(VERSION 3.20)
project(openpu VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(OPENPU_BUILD_CLI      "Build openpu-cli"                    ON)
option(OPENPU_BUILD_TESTS    "Build unit tests"                    ON)
option(OPENPU_UI_GTK         "Build the GTK4 user interface"       OFF)
option(OPENPU_UI_HAIKU       "Build the Haiku user interface"      OFF)
option(OPENPU_WERROR         "Treat warnings as errors"            OFF)
option(OPENPU_CLANG_TIDY     "Run clang-tidy while compiling"      OFF)
option(OPENPU_SANITIZE       "Build with ASan + UBSan"             OFF)

if(CMAKE_SYSTEM_NAME STREQUAL "Haiku")
  set(OPENPU_UI_HAIKU_DEFAULT ON)
endif()

add_library(openpu_warnings INTERFACE)
target_compile_options(openpu_warnings INTERFACE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion)
if(OPENPU_WERROR)
  target_compile_options(openpu_warnings INTERFACE -Werror)
endif()

if(OPENPU_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

if(OPENPU_CLANG_TIDY)
  find_program(CLANG_TIDY_EXE NAMES clang-tidy REQUIRED)
  set(CMAKE_CXX_CLANG_TIDY ${CLANG_TIDY_EXE})
endif()

add_subdirectory(src/core)

if(OPENPU_BUILD_CLI)
  add_subdirectory(src/cli)
endif()

if(OPENPU_UI_GTK)
  add_subdirectory(src/ui-gtk)
  add_subdirectory(po)
endif()

if(OPENPU_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
