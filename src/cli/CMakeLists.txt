add_executable(openpu-cli main.cpp)
target_link_libraries(openpu-cli PRIVATE openpu_core openpu_warnings)
install(TARGETS openpu-cli RUNTIME DESTINATION bin)
