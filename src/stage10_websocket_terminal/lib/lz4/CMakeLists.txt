# Upstream LZ4 v1.10.0, BSD-2-Clause. See LICENSE.
add_library(z80_lz4 STATIC lz4.c)
target_include_directories(z80_lz4 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(z80_lz4 PUBLIC LZ4_MEMORY_USAGE=10
  LZ4_STATIC_LINKING_ONLY_DISABLE_MEMORY_ALLOCATION=1)
# The Pico linker can discard all codec functions unused by the encoder.
target_compile_options(z80_lz4 PRIVATE -ffunction-sections -fdata-sections)
