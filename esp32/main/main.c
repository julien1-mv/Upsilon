// Calculatrice IA — démarrage : pilotes de la carte puis Upsilon dans une tâche dédiée.
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include <stdlib.h>

void calc_hal_init(void);
void hal_backlight_set(unsigned char);
unsigned char hal_backlight_get(void);
void upsilon_main(void);   // ion/src/simulator/esp32/main.cpp

static void upsilon_task(void *arg)
{
    ESP_LOGI("main", "tâche Upsilon lancée");
    upsilon_main();
    ESP_LOGW("main", "Upsilon s'est terminé");
    vTaskDelete(NULL);
}

/* Test d'endurance de la PSRAM : écrit puis relit 2 Mo en boucle pendant ~3 s */

void app_main(void)
{
    ESP_LOGI("main", "Calculatrice IA : démarrage d'Upsilon");
    calc_hal_init();
    // Pile de 256 Ko en PSRAM (la RAM interne est trop juste pour la récursivité de Poincaré)
    static StaticTask_t tcb;
    const uint32_t STACK = 256 * 1024;
    StackType_t *stack = heap_caps_malloc(STACK, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    TaskHandle_t h = stack ? xTaskCreateStaticPinnedToCore(upsilon_task, "upsilon", STACK, NULL, 5, stack, &tcb, 1) : NULL;
    ESP_LOGI("main", "création tâche Upsilon : %s", h ? "OK" : "ÉCHEC");
    vTaskDelete(NULL);
}
