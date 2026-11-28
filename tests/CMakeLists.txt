find_package(doctest QUIET)

add_executable(openpu_tests
  main.cpp
  test_vin.cpp
  test_models.cpp
  test_http.cpp
  test_api_client.cpp
)
target_link_libraries(openpu_tests PRIVATE openpu_core openpu_warnings)
if(TARGET doctest::doctest)
  target_link_libraries(openpu_tests PRIVATE doctest::doctest)
endif()
target_compile_definitions(openpu_tests PRIVATE OPENPU_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

add_test(NAME openpu_tests COMMAND openpu_tests)
