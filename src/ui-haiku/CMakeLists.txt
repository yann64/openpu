include(GNUInstallDirs)

add_executable(OpenPU
  main.cpp
  main_window.cpp
)
find_library(INTL_LIBRARY intl)
target_link_libraries(OpenPU PRIVATE openpu_core openpu_warnings be tracker shared
  $<$<BOOL:${INTL_LIBRARY}>:${INTL_LIBRARY}>)
target_compile_definitions(OpenPU PRIVATE
  GETTEXT_PACKAGE="openpu"
  OPENPU_LOCALEDIR="${CMAKE_INSTALL_FULL_LOCALEDIR}")
# BeAPI headers trigger -Wshadow/-Wconversion noise we cannot fix.
target_compile_options(OpenPU PRIVATE -Wno-shadow -Wno-conversion)

# Application resources: signature, version, flags (Haiku rc + xres).
configure_file(OpenPU.rdef.in ${CMAKE_CURRENT_BINARY_DIR}/OpenPU.rdef @ONLY)
find_program(HAIKU_RC rc)
find_program(HAIKU_XRES xres)
find_program(HAIKU_MIMESET mimeset)
if(HAIKU_RC AND HAIKU_XRES)
  add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/OpenPU.rsrc
    COMMAND ${HAIKU_RC} -o ${CMAKE_CURRENT_BINARY_DIR}/OpenPU.rsrc ${CMAKE_CURRENT_BINARY_DIR}/OpenPU.rdef
    DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/OpenPU.rdef)
  add_custom_target(OpenPU_rsrc DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/OpenPU.rsrc)
  add_dependencies(OpenPU OpenPU_rsrc)
  add_custom_command(TARGET OpenPU POST_BUILD
    COMMAND ${HAIKU_XRES} -o $<TARGET_FILE:OpenPU> ${CMAKE_CURRENT_BINARY_DIR}/OpenPU.rsrc
    COMMAND ${HAIKU_MIMESET} -f $<TARGET_FILE:OpenPU>)
endif()

install(TARGETS OpenPU RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
