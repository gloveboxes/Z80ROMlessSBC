find_package(Python3 REQUIRED COMPONENTS Interpreter)
get_filename_component(Z80_PROJECT_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(Z80_CONTAINER_LAUNCHER "${Z80_PROJECT_ROOT}/scripts/z80_docker.py")

set(Z80_ASSEMBLER_AVAILABLE TRUE)
# Inside the test container z80asm is native; elsewhere assemble in the container.
find_program(Z80_NATIVE_ASSEMBLER z80asm)
if(Z80_NATIVE_ASSEMBLER)
  set(Z80_ASSEMBLER "${Z80_NATIVE_ASSEMBLER}")
  set(Z80_ASSEMBLER_DEPENDENCIES)
else()
  set(Z80_ASSEMBLER "${Python3_EXECUTABLE}" "${Z80_CONTAINER_LAUNCHER}" assemble)
  if(NOT TARGET z80_container_image)
    add_custom_target(z80_container_image
      COMMAND "${Python3_EXECUTABLE}" "${Z80_CONTAINER_LAUNCHER}" image
      VERBATIM)
  endif()
  set(Z80_ASSEMBLER_DEPENDENCIES z80_container_image "${Z80_CONTAINER_LAUNCHER}")
endif()
