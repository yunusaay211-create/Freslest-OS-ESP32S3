idf_component_register(SRCS "freslest_ota.c" INCLUDE_DIRS "include" REQUIRES app_update esp_partition nvs_flash esp_timer esp_system)
# The USB reader and installer inspect this field without starting the app.
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--undefined=freslest_layout_id")
