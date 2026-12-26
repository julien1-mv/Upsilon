idf_component_register(SRCS "main.c" "hal.c" "mirror.c" "net.c" "texte.c" "sauvegarde.c" "theme.c"
                       INCLUDE_DIRS "." "../../ion/src/simulator/esp32"
                       REQUIRES esp_lcd driver esp_timer esp_psram esp_driver_usb_serial_jtag vfs esp_wifi esp_netif esp_event nvs_flash esp_http_client esp-tls json mbedtls lwip esp_partition app_update
                       LDFRAGMENTS "linker.lf")
# Variante de thème : EPSILON_LIB_DIR permet de lier la version sombre (output/sombre/...)
if(DEFINED ENV{EPSILON_LIB_DIR})
  set(EPSILON_LIB "$ENV{EPSILON_LIB_DIR}/libepsilon.a")
else()
  set(EPSILON_LIB "${CMAKE_CURRENT_LIST_DIR}/../../output/release/simulator/esp32/libepsilon.a")
endif()
add_prebuilt_library(epsilon "${EPSILON_LIB}" REQUIRES esp_lcd)
target_link_libraries(${COMPONENT_LIB} PRIVATE epsilon)
# libepsilon dépend de hal_* (défini ici) : on relie dans les deux sens
target_link_libraries(epsilon INTERFACE ${COMPONENT_LIB})
# Pour que le fragment linker.lf s'applique à libepsilon.a (placement en PSRAM)
idf_build_set_property(__LDGEN_LIBRARIES "${EPSILON_LIB}" APPEND)
