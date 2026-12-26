/* Choix du thème : deux programmes complets en flash (clair = ota_0, sombre = ota_1).
 * Les lectures et écritures de la flash se font hors de la tâche d'Upsilon (pile en PSRAM) :
 * état lu au démarrage, changement exécuté par la tâche réseau. */
#include <stdbool.h>
#include "hal.h"
#include "theme.h"
#include "net.h"
#include "sauvegarde.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "esp_log.h"

static const char *TAG = "theme";
static bool s_dark;
static bool s_available[2];

void theme_init(void)
{
    const esp_partition_t *run = esp_ota_get_running_partition();
    s_dark = run && run->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_1;
    for (int i = 0; i < 2; i++) {
        const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0 + i, NULL);
        esp_app_desc_t d;
        s_available[i] = p && esp_ota_get_partition_description(p, &d) == ESP_OK;
    }
    ESP_LOGI(TAG, "thème %s (clair %s, sombre %s)", s_dark ? "sombre" : "clair",
             s_available[0] ? "installé" : "absent", s_available[1] ? "installé" : "absent");
}

bool hal_theme_is_dark(void) { return s_dark; }
bool hal_theme_available(bool dark) { return s_available[dark ? 1 : 0]; }

void hal_theme_set_dark(bool dark)
{
    if (dark == s_dark || !s_available[dark ? 1 : 0]) return;
    sauvegarde_forcer();            // copie du stockage (dans la tâche d'Upsilon), écrite avant le redémarrage
    net_post_theme(dark);
}

/* Exécuté dans la tâche réseau, après l'écriture de la sauvegarde. */
void theme_appliquer(bool dark)
{
    const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_APP,
        dark ? ESP_PARTITION_SUBTYPE_APP_OTA_1 : ESP_PARTITION_SUBTYPE_APP_OTA_0, NULL);
    if (!p || esp_ota_set_boot_partition(p) != ESP_OK) { ESP_LOGE(TAG, "changement de thème impossible"); return; }
    ESP_LOGI(TAG, "redémarrage en thème %s", dark ? "sombre" : "clair");
    esp_restart();
}
