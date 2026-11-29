add_executable(openpu-cli main.cpp)
target_link_libraries(openpu-cli PRIVATE openpu_core openpu_warnings)
include(GNUInstallDirs)
install(TARGETS openpu-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
