cmake_minimum_required(VERSION 3.16)
set(PROJECT_VER "1.6.6")
set(EXTRA_COMPONENT_DIRS "../shared_components")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(freslest_os_s3)
# Keep all three OS images within the original ESP32-S3 OTA slots.
target_link_options(${CMAKE_PROJECT_NAME}.elf PRIVATE -flto -Oz -fno-inline-functions-called-once -mno-target-align)
target_compile_options(__idf_arduino PRIVATE -flto=auto)
target_compile_options(__idf_LovyanGFX PRIVATE -flto=auto)
foreach(lib __idf_arduino __idf_LovyanGFX __idf_nofrendo __idf_freslest_video __idf_freslest_hid __idf_lwip __idf_wpa_supplicant
        __idf_bt __idf_esp_hid __idf_esp_http_client __idf_esp_http_server
        __idf_fatfs __idf_joltwallet__littlefs __idf_nvs_flash __idf_vfs
        __idf_usb __idf_arduino_tinyusb __idf_usb_host_msc __idf_json)
    target_compile_options(${lib} PRIVATE -mno-target-align -Oz)
endforeach()
target_compile_options(__idf_TJpgDecoder PRIVATE -O2 -mno-target-align)
target_compile_options(__idf_nofrendo PRIVATE -flto)

# N16R8 headers and Arduino's implementation must agree on String capacity.
target_compile_definitions(__idf_arduino PUBLIC BOARD_HAS_PSRAM=1)
# Newlib tzset uses the integer-only siscanf. Full sscanf is already needed by
# cJSON and the viewer. Its integer conversions have the same ABI and semantics.
target_link_options(${CMAKE_PROJECT_NAME}.elf PRIVATE "-Wl,--wrap=siscanf,--defsym=__wrap_siscanf=sscanf")
# Use the same LovyanGFX base in library and application translation units.
# File decoding is owned by the OS, no include-order-dependent FS extension.
target_compile_definitions(__idf_main PRIVATE FRESLEST_LGFX_CORE_ONLY=1)
target_compile_definitions(__idf_LovyanGFX PRIVATE FRESLEST_LGFX_CORE_ONLY=1)
# strftime's integer-only sniprintf has snprintf's ABI. Share the existing
# formatter so storage diagnostics and UTF-8 paths fit the same A/B slots.
target_link_options(${CMAKE_PROJECT_NAME}.elf PRIVATE "-Wl,--wrap=sniprintf,--defsym=__wrap_sniprintf=snprintf")
# Let the linker discard unreferenced filesystem and HTTP helpers across
# component boundaries. Keep the RGB driver, radio and DMA code unchanged.
foreach(service_lib __idf_usb_host_msc __idf_fatfs __idf_esp_http_client __idf_json
        __idf_esp_http_server __idf_nvs_flash __idf_joltwallet__littlefs __idf_vfs
        __idf_http_parser __idf_esp-tls __idf_esp_netif __idf_esp_hid)
    target_compile_options(${service_lib} PRIVATE -flto=auto)
endforeach()
foreach(net_lib __idf_http_parser __idf_esp-tls __idf_esp_netif mbedtls mbedx509 mbedcrypto)
    target_compile_options(${net_lib} PRIVATE -Oz -mno-target-align)
endforeach()
target_compile_definitions(__idf_usb_host_msc PRIVATE FRESLEST_MSC_NO_AUTOFMT=1)
# Count completed regular-file I/O, including stdio, for Storage Manager.
target_link_options(${CMAKE_PROJECT_NAME}.elf PRIVATE "-Wl,--wrap=_open_r,--wrap=_close_r,--wrap=_read_r,--wrap=_write_r")
