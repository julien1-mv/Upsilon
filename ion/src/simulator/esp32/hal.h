#ifndef ION_SIMULATOR_ESP32_HAL_H
#define ION_SIMULATOR_ESP32_HAL_H
/* Interface entre Upsilon (libepsilon.a) et les pilotes ESP-IDF de la carte.
 * Ces fonctions sont implémentées dans le projet ESP-IDF (esp32/main/hal.c). */
#include <stdint.h>
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Écran : envoie la zone (x, y, w, h) lue dans l'image en RAM.
 * first = premier pixel de la zone, stride = largeur d'une ligne de l'image (en pixels). */
void hal_lcd_push(int x, int y, int w, int h, const uint16_t * first, int stride);
/* Vrai si l'écran miroir du PC demande de renvoyer tout l'écran. */
bool hal_display_full_request(void);
uint64_t hal_millis(void);
void hal_delay_us(uint32_t us);
/* État du clavier au format Ion::Keyboard::State (1 bit par touche NumWorks). */
uint64_t hal_keyboard_state(void);
void hal_backlight_set(uint8_t level);
uint8_t hal_backlight_get(void);
int hal_battery_millivolts(void);
bool hal_battery_charging(void);
bool hal_usb_plugged(void);
void hal_power_suspend(void);
#ifdef __cplusplus
}
#endif
#endif
