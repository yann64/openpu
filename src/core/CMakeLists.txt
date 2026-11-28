find_package(CURL REQUIRED)
find_package(nlohmann_json 3.2 REQUIRED)
find_package(LibArchive REQUIRED)
find_package(Threads REQUIRED)

add_library(openpu_core STATIC
  vin.cpp
  models.cpp
  http.cpp
  curl_transport.cpp
  api_client.cpp
  download.cpp
  archive.cpp
  storage.cpp
  usb.cpp
  job.cpp
  app_update.cpp
)
target_include_directories(openpu_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(openpu_core
  PUBLIC CURL::libcurl Threads::Threads
  PRIVATE nlohmann_json::nlohmann_json LibArchive::LibArchive openpu_warnings)

# USB backend
if(HAIKU)
  target_sources(openpu_core PRIVATE usb_haiku.cpp)
  # The disk device API (BDiskDevice, BPartition) lives in the private Storage Kit headers.
  find_path(HAIKU_PRIVATE_STORAGE DiskDevice.h PATHS /boot/system/develop/headers/private/storage REQUIRED)
  target_include_directories(openpu_core SYSTEM PRIVATE ${HAIKU_PRIVATE_STORAGE}
    /boot/system/develop/headers/private/shared)
  target_link_libraries(openpu_core PUBLIC be)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0)
  target_sources(openpu_core PRIVATE usb_udisks.cpp)
  target_link_libraries(openpu_core PRIVATE PkgConfig::GIO)
else()
  target_sources(openpu_core PRIVATE usb_none.cpp)
endif()

# Version (regenerated at every build from `git describe`, rewritten only when it changes)
find_package(Git QUIET)
set(OPENPU_VERSION_CPP ${CMAKE_CURRENT_BINARY_DIR}/generated/version.cpp)
add_custom_target(openpu_version
  COMMAND ${CMAKE_COMMAND}
          -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
          -DOUTPUT=${OPENPU_VERSION_CPP}
          -DVERSION=${PROJECT_VERSION}
          -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
          -P ${PROJECT_SOURCE_DIR}/cmake/GitVersion.cmake
  BYPRODUCTS ${OPENPU_VERSION_CPP}
  COMMENT "Computing the build version")
target_sources(openpu_core PRIVATE ${OPENPU_VERSION_CPP})
add_dependencies(openpu_core openpu_version)
