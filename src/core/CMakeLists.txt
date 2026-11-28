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
)
target_include_directories(openpu_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(openpu_core
  PUBLIC CURL::libcurl Threads::Threads
  PRIVATE nlohmann_json::nlohmann_json LibArchive::LibArchive openpu_warnings)
target_compile_definitions(openpu_core PRIVATE OPENPU_VERSION="${PROJECT_VERSION}")

# USB backend
if(HAIKU)
  target_sources(openpu_core PRIVATE usb_haiku.cpp)
  target_link_libraries(openpu_core PUBLIC be)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0)
  target_sources(openpu_core PRIVATE usb_udisks.cpp)
  target_link_libraries(openpu_core PRIVATE PkgConfig::GIO)
else()
  target_sources(openpu_core PRIVATE usb_none.cpp)
endif()
