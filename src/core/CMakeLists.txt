find_package(CURL REQUIRED)
find_package(nlohmann_json 3.2 REQUIRED)
find_package(LibArchive REQUIRED)

add_library(openpu_core STATIC
  vin.cpp
  models.cpp
  http.cpp
  curl_transport.cpp
  api_client.cpp
  download.cpp
  archive.cpp
  storage.cpp
)
target_include_directories(openpu_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(openpu_core
  PUBLIC CURL::libcurl
  PRIVATE nlohmann_json::nlohmann_json LibArchive::LibArchive openpu_warnings)
if(HAIKU)
  target_link_libraries(openpu_core PUBLIC be)
endif()
find_package(Threads REQUIRED)
target_link_libraries(openpu_core PUBLIC Threads::Threads)
target_compile_definitions(openpu_core PRIVATE OPENPU_VERSION="${PROJECT_VERSION}")
