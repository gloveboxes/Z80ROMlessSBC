find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(stage10_generated_dir ${CMAKE_CURRENT_BINARY_DIR}/generated)
file(MAKE_DIRECTORY ${stage10_generated_dir})
file(READ ${CMAKE_CURRENT_LIST_DIR}/weather_ca.pem weather_ca)
configure_file(weather_ca.h.in ${stage10_generated_dir}/weather_ca.h @ONLY)
set(Z80_HTTP_CA_FILE "${CMAKE_CURRENT_LIST_DIR}/http_ca.pem" CACHE FILEPATH
  "PEM trust bundle for HTTPS file transfer (include private server roots here)")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${Z80_HTTP_CA_FILE}")
file(READ "${Z80_HTTP_CA_FILE}" http_ca)
configure_file(http_ca.h.in ${stage10_generated_dir}/http_ca.h @ONLY)
target_compile_definitions(pico_mbedtls_headers INTERFACE
  MBEDTLS_USER_CONFIG_FILE="weather_tls_config.h")
add_custom_command(
  OUTPUT ${stage10_generated_dir}/static_html_hex.h
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_LIST_DIR}/embed_html.py
          ${CMAKE_CURRENT_LIST_DIR}/Terminal/index.html
          ${stage10_generated_dir}/static_html_hex.h
  DEPENDS Terminal/index.html embed_html.py
  VERBATIM
)
add_custom_target(z80_terminal_html
  DEPENDS ${stage10_generated_dir}/static_html_hex.h)

add_custom_command(
  OUTPUT ${stage10_generated_dir}/setup_html.h
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_LIST_DIR}/embed_html.py --portal
          ${CMAKE_CURRENT_LIST_DIR}/Terminal/setup.html
          ${stage10_generated_dir}/setup_html.h
  DEPENDS Terminal/setup.html embed_html.py
  VERBATIM)

set(ws_source ${CMAKE_CURRENT_LIST_DIR}/lib/pico-ws-server)
if(NOT EXISTS ${ws_source}/include/pico_ws_server/web_socket_server.h)
  message(FATAL_ERROR "Initialize submodules: git submodule update --init --recursive")
endif()
add_library(lwipopts_provider INTERFACE)
target_include_directories(lwipopts_provider INTERFACE
  ${CMAKE_CURRENT_LIST_DIR} ${CMAKE_CURRENT_LIST_DIR}/../common/include)

add_library(z80_pico_ws_server STATIC
  ${ws_source}/src/client_connection.cpp
  ${ws_source}/src/http_handler.cpp
  ${ws_source}/src/web_socket_handler.cpp
  ${ws_source}/src/web_socket_server.cpp
  ${ws_source}/src/web_socket_server_internal.cpp)
add_dependencies(z80_pico_ws_server z80_terminal_html)
target_include_directories(z80_pico_ws_server
  PUBLIC ${ws_source}/include
  PRIVATE ${ws_source}/src ${stage10_generated_dir})
target_compile_definitions(z80_pico_ws_server PRIVATE DEBUG_PRINT=0)
target_link_libraries(z80_pico_ws_server PUBLIC
  pico_stdlib pico_cyw43_arch_lwip_poll pico_mbedtls lwipopts_provider)

add_subdirectory(lib/lz4)
target_compile_definitions(z80_lz4 PRIVATE Z80_LZ4_RUN_FROM_RAM=1)

add_library(z80_terminal STATIC
  ${stage10_generated_dir}/setup_html.h
  network_services.c network_runtime.cpp network_portal.c network_portal_http.c
  display_i2c.cpp
  speaker_io.cpp
  led_display.cpp
  oled_display.cpp
  web_terminal.cpp
  ../common/weather_http.c
  weather_network.cpp
  chat_network.cpp
  http_network.cpp
  network_setup.c)
option(Z80_WEB_ADAPTIVE "Adapt terminal output batching to sustained traffic" ON)
target_compile_definitions(z80_terminal PRIVATE Z80_ENV_FLASH=1)
set_property(SOURCE web_terminal.cpp APPEND PROPERTY COMPILE_DEFINITIONS
  Z80_WEB_ADAPTIVE=$<BOOL:${Z80_WEB_ADAPTIVE}>)
pico_generate_pio_header(z80_terminal ${CMAKE_CURRENT_LIST_DIR}/display_i2c.pio)
target_include_directories(z80_terminal PUBLIC
  ${CMAKE_CURRENT_LIST_DIR}
  ${stage10_generated_dir}
  ${CMAKE_CURRENT_LIST_DIR}/../common
  ${CMAKE_CURRENT_LIST_DIR}/../common/include)
set_source_files_properties(
  network_services.c network_runtime.cpp network_portal.c network_portal_http.c
  display_i2c.cpp speaker_io.cpp led_display.cpp oled_display.cpp web_terminal.cpp
  ../common/weather_http.c weather_network.cpp chat_network.cpp http_network.cpp network_setup.c
  PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Werror")
target_link_libraries(z80_terminal PUBLIC
  z80_terminal_queue z80_io_services z80_pico_ws_server z80_lz4 pico_lwip_sntp
  pico_lwip_mbedtls hardware_clocks hardware_pio hardware_dma)

# Compile the tested automatic-loader application, not a parallel implementation.
set_source_files_properties(
  ../stage09_flash_storage/core0.c ../stage09_flash_storage/core1.c
  ../stage09_flash_storage/core_coordination.c
  ../stage09_flash_storage/status_report.c
  PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Werror")
include(../stage09_flash_storage/disk_diagnostic_build.cmake)
foreach(stage10_target IN ITEMS
    z80_stage10_websocket_terminal
    z80_stage10_websocket_terminal_10mhz
    z80_stage10_websocket_terminal_30mhz)
  add_z80_stage(${stage10_target} ../stage09_flash_storage/main.c
    z80_io_services z80_flash_disk_pio z80_terminal pico_multicore)
  target_sources(${stage10_target} PRIVATE
    ../stage09_flash_storage/core0.c ../stage09_flash_storage/core1.c
    ../stage09_flash_storage/core_coordination.c
    ../stage09_flash_storage/status_report.c
    ../stage09_flash_storage/ansi_input.c ../stage09_flash_storage/usb_console.c
    ../common/wireless.c
    "${diagnostic_header}")
  target_include_directories(${stage10_target} PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR})
  target_compile_definitions(${stage10_target} PRIVATE
    Z80_STAGE09_AUTOBOOT=1 Z80_STAGE10_NETWORK=1
    PICO_RUNTIME_SKIP_INIT_DEFAULT_ALARM_POOL=1
    PICO_STDOUT_MUTEX=0
    PICO_STDIO_USB_CONNECT_WAIT_TIMEOUT_MS=0
    PICO_STDIO_USB_STDOUT_TIMEOUT_US=1000)
endforeach()
target_compile_definitions(z80_stage10_websocket_terminal_10mhz PRIVATE
  Z80_STAGE10_10MHZ=1)
target_compile_definitions(z80_stage10_websocket_terminal_30mhz PRIVATE
  Z80_STAGE10_30MHZ=1 CYW43_PIO_CLOCK_DIV_INT=4 PICO_EMBED_XIP_SETUP=1)

# Match the 120 MHz build's flash and wireless bus rates at 240 MHz.
# Boot2 also restores the flash timing after each erase/program operation.
pico_clone_default_boot_stage2(z80_boot2_240mhz)
target_compile_definitions(z80_boot2_240mhz PRIVATE
  PICO_FLASH_SPI_CLKDIV=4 PICO_FLASH_SPI_RXDELAY=4)
pico_set_boot_stage2(z80_stage10_websocket_terminal_30mhz z80_boot2_240mhz)
