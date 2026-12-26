#ifndef ION_SIMULATOR_ESP32_HAL_H
#define ION_SIMULATOR_ESP32_HAL_H
/* Interface entre Upsilon (libepsilon.a) et les pilotes ESP-IDF de la carte.
 * Ces fonctions sont implémentées dans le projet ESP-IDF (esp32/main/hal.c). */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Écran : envoie la zone (x, y, w, h) lue dans l'image en RAM.
 * first = premier pixel de la zone, stride = largeur d'une ligne de l'image (en pixels). */
void hal_lcd_push(int x, int y, int w, int h, const uint16_t * first, int stride);
/* Prochain caractère UTF-8 tapé sur le PC (mode saisie texte de l'écran miroir).
 * Renvoie faux s'il n'y en a pas. */
bool hal_text_input(char * buffer, int size);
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

/* ---- Réseau (esp32/main/net.c) ---- */
enum { HAL_WIFI_OFF = 0, HAL_WIFI_CONNECTING = 1, HAL_WIFI_CONNECTED = 2, HAL_WIFI_FAILED = 3 };
typedef struct { char ssid[33]; int8_t rssi; bool secure; } hal_wifi_network_t;
/* Recherche des réseaux (bloquant, ~2 s). Renvoie le nombre de réseaux trouvés. */
int hal_wifi_scan(hal_wifi_network_t * out, int max);
/* Enregistre le réseau et lance la connexion en arrière-plan. */
void hal_wifi_connect(const char * ssid, const char * password);
int hal_wifi_status(void);
const char * hal_wifi_ssid(void);
/* Vrai si ce réseau est enregistré (mot de passe connu). */
bool hal_wifi_is_saved(const char * ssid);

/* ---- Thème (deux programmes en flash : clair = ota_0, sombre = ota_1) ---- */
bool hal_theme_is_dark(void);
/* Vrai si le programme de ce thème est bien installé. */
bool hal_theme_available(bool dark);
/* Sauve le stockage, choisit le programme à démarrer et redémarre. */
void hal_theme_set_dark(bool dark);

/* ---- Texte ----
 * Les polices NumWorks n'ont pas « é » tout fait mais « e » + accent combinant :
 * ces fonctions convertissent un texte UTF-8 ordinaire pour l'affichage. */
size_t hal_text_for_display(const char * in, char * out, size_t size);
/* Pour les textes fixes de l'interface : renvoie un tampon temporaire (8 tournants). */
const char * hal_ui(const char * in);

/* ---- IA (Gemini) ---- */
enum { HAL_AI_IDLE = 0, HAL_AI_RUNNING = 1, HAL_AI_DONE = 2, HAL_AI_ERROR = 3 };
bool hal_ai_has_key(void);
/* Lance la requête en arrière-plan (renvoie -1 si une requête est déjà en cours). */
#define HAL_AI_ERR_BUSY   (-1)
#define HAL_AI_ERR_NOKEY  (-2)
#define HAL_AI_ERR_NOWIFI (-3)
/* Langue de la réponse (code ISO 639-1 : "fr", "en"...) et mot qui ouvre la dernière ligne. */
void hal_ai_set_language(const char * iso, const char * result_word);
/* 0 si la question part ; sinon HAL_AI_ERR_* (le texte d'erreur est affiché par l'appli). */
int hal_ai_request(const char * prompt);
/* Suite de la dernière question (actions rapides) : la question, la réponse obtenue et cette consigne. */
int hal_ai_followup(const char * instruction);
int hal_ai_state(void);
/* Longueur du texte déjà reçu (la réponse arrive au fur et à mesure). */
int hal_ai_partial_length(void);
/* Texte de la réponse (HAL_AI_DONE) ou message d'erreur (HAL_AI_ERROR), en UTF-8. */
const char * hal_ai_result(void);
#ifdef __cplusplus
}
#endif
#endif
