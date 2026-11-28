find_package(PkgConfig REQUIRED)
pkg_check_modules(GTKMM REQUIRED IMPORTED_TARGET gtkmm-4.0>=4.10)
include(GNUInstallDirs)

add_executable(openpu
  main.cpp
  main_window.cpp
)
target_link_libraries(openpu PRIVATE openpu_core PkgConfig::GTKMM openpu_warnings)
target_compile_definitions(openpu PRIVATE
  GETTEXT_PACKAGE="openpu"
  OPENPU_LOCALEDIR="${CMAKE_INSTALL_FULL_LOCALEDIR}")
# gtkmm headers trigger -Wshadow/-Wconversion noise we cannot fix.
target_compile_options(openpu PRIVATE -Wno-shadow -Wno-conversion)

install(TARGETS openpu RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES io.github.openpu.OpenPU.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
