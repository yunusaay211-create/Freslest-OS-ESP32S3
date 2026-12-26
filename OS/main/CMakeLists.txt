# Includes the Files USB storage service alongside the other OS apps.
file(GLOB_RECURSE ui_srcs "../freslest/*.cpp")
# Ignore a removed Touch app if a previous package was extracted over this one.
list(FILTER ui_srcs EXCLUDE REGEX "/app_touch\\.cpp$")
set(doom_save_dir "../../Doom/components/prboom-esp32-compat")
idf_component_register(SRCS "entry.cpp" ${ui_srcs} "../../common/usb_update/freslest_update.c" "../../common/usb_update/freslest_update_package.c" "${doom_save_dir}/freslest_save.c" INCLUDE_DIRS "../../common/usb_update" "../freslest" "../freslest/src/freslest" "${doom_save_dir}/include" EMBED_FILES "../freslest/data/games/nes/PUT_NES_ROMS_HERE.txt" REQUIRES arduino arduino_tinyusb LovyanGFX TJpgDecoder nofrendo joltwallet__littlefs app_update esp_http_client bt esp_hid esp_timer esp_driver_ledc esp_driver_gptimer freslest_ota freslest_hid freslest_video usb_host_msc json mbedtls bootloader_support)
target_compile_definitions(${COMPONENT_LIB} PUBLIC BOARD_HAS_PSRAM=1)
include("${CMAKE_CURRENT_LIST_DIR}/../../common/lcd_profile.cmake")
if(FRESLEST_VGA_PROFILE STREQUAL "vga")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE FRESLEST_UPDATE_VGA_PROFILE=1)
endif()

# Keep per-function stack budgets for the OS main-task audit.
target_compile_options(${COMPONENT_LIB} PRIVATE -fstack-usage)

# UI sources use return/status based error handling, without throw/catch.
# Keep their code compact in the fixed A/B slots by avoiding excess branch-target
# padding and retaining single-use helpers as callable functions when appropriate.
foreach(ui_source IN LISTS ui_srcs)
    set_property(SOURCE "${ui_source}" APPEND PROPERTY COMPILE_OPTIONS -fno-exceptions -fno-inline-functions-called-once -mno-target-align)
endforeach()
set_property(SOURCE "entry.cpp" APPEND PROPERTY COMPILE_OPTIONS -fno-exceptions -fno-inline-functions-called-once -mno-target-align)

# Optimize the UI translation units together within the existing A/B application slots.
target_compile_options(${COMPONENT_LIB} PRIVATE -flto=auto -Oz)
