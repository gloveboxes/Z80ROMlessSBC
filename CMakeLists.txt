cmake_minimum_required(VERSION 3.13)

if(NOT DEFINED PICO_SDK_PATH)
  set(PICO_SDK_PATH "/Users/dave/GitHub/pico/pico-sdk" CACHE PATH
    "Path to the Raspberry Pi Pico SDK")
endif()

set(PICO_BOARD pico2_w CACHE STRING "Pico board type")
include(${PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(z80_romless_sbc C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

# Configure PLL_SYS at SDK startup; PLL_USB retains its independent 48 MHz clock.
add_compile_definitions(
  SYS_CLK_HZ=144000000
  PLL_SYS_REFDIV=1
  PLL_SYS_VCO_FREQ_HZ=1440000000
  PLL_SYS_POSTDIV1=5
  PLL_SYS_POSTDIV2=2
)

set(Z80_WIFI_COUNTRY "XX" CACHE STRING
  "Two-letter Wi-Fi regulatory country code; XX is worldwide")
if(NOT Z80_WIFI_COUNTRY MATCHES "^[A-Z][A-Z]$")
  message(FATAL_ERROR "Z80_WIFI_COUNTRY must be two capital letters")
endif()
string(REGEX REPLACE "(.)(.)" "CYW43_COUNTRY('\\1','\\2',0)"
  wifi_country "${Z80_WIFI_COUNTRY}")
add_compile_definitions(PICO_CYW43_ARCH_DEFAULT_COUNTRY_CODE=${wifi_country})

pico_sdk_init()

# Keep every firmware image below the journal/storage partition. This changes
# the linker region only; PICO_FLASH_SIZE_BYTES remains the board's physical
# 4 MiB value for hardware bounds checks and layout assertions.
file(WRITE "${CMAKE_BINARY_DIR}/pico_flash_region.ld"
  "FLASH(rx) : ORIGIN = 0x10000000, LENGTH = 0x1D0000\n")

add_subdirectory(src)