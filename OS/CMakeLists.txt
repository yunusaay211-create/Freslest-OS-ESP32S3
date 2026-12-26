cmake_minimum_required(VERSION 3.16)
set(PROJECT_VER "1.5.8")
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
