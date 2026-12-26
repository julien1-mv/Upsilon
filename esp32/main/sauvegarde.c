/* Sauvegarde du stockage d'Upsilon (scripts Python, variables, fonctions...) dans la
 * partition « storage » de la flash, pour qu'il survive au débranchement.
 *
 * - Au démarrage (tâche principale, pile en RAM interne), on lit la partition en PSRAM.
 * - Quand Upsilon crée son stockage, il appelle hal_storage_attach() : on y recopie la sauvegarde.
 * - Toutes les 3 s, depuis la boucle d'Upsilon, on compare une somme de contrôle ; si elle a
 *   changé, on copie le stockage et la tâche réseau (pile interne) l'écrit en flash.
 *   La tâche d'Upsilon ne touche jamais la flash elle-même (sa pile est en PSRAM). */
#include <string.h>
#include "sauvegarde.h"
#include "net.h"
#include "esp_partition.h"
#include "esp_heap_caps.h"
#include "esp_rom_crc.h"
#include "esp_timer.h"
#include "esp_log.h"

static const char *TAG = "sauvegarde";
#define MAGIC 0x43414C43u   // « CALC »

typedef struct { uint32_t magic, size, crc, version; } header_t;

static const esp_partition_t *s_part;
static uint8_t *s_preload;        // contenu lu au démarrage
static size_t s_preload_size;
static char *s_live;              // tampon d'Upsilon
static size_t s_live_size;
static uint8_t *s_snapshot;       // copie à écrire
static uint32_t s_saved_crc;
static int64_t s_next_check;
static volatile bool s_writing;

void sauvegarde_init(void)
{
    s_part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x81, "storage");
    if (!s_part) { ESP_LOGW(TAG, "partition storage introuvable"); return; }
    header_t h;
    if (esp_partition_read(s_part, 0, &h, sizeof h) != ESP_OK || h.magic != MAGIC || h.size == 0 || h.size > s_part->size - sizeof h) {
        ESP_LOGI(TAG, "aucune sauvegarde (première utilisation)");
        return;
    }
    s_preload = heap_caps_malloc(h.size, MALLOC_CAP_SPIRAM);
    if (!s_preload) return;
    esp_partition_read(s_part, sizeof h, s_preload, h.size);
    if (esp_rom_crc32_le(0, s_preload, h.size) != h.crc) {
        ESP_LOGW(TAG, "sauvegarde abîmée, ignorée");
        heap_caps_free(s_preload); s_preload = NULL;
        return;
    }
    s_preload_size = h.size;
    ESP_LOGI(TAG, "sauvegarde trouvée (%u octets)", (unsigned)h.size);
}

void hal_storage_attach(char *buffer, size_t size)
{
    s_live = buffer;
    s_live_size = size;
    if (s_preload && s_preload_size == size) {
        memcpy(buffer, s_preload, size);
        ESP_LOGI(TAG, "scripts et variables restaurés");
    } else if (s_preload) {
        ESP_LOGW(TAG, "taille différente (%u / %u) : sauvegarde ignorée", (unsigned)s_preload_size, (unsigned)size);
    }
    if (s_preload) { heap_caps_free(s_preload); s_preload = NULL; }
    s_saved_crc = esp_rom_crc32_le(0, (const uint8_t *)buffer, size);
    s_next_check = esp_timer_get_time() + 3000000;
}

/* Appelé depuis la boucle d'Upsilon (lecture du clavier) : jamais au milieu d'une modification. */
void sauvegarde_tick(void)
{
    if (!s_live || !s_part || s_writing) return;
    int64_t now = esp_timer_get_time();
    if (now < s_next_check) return;
    s_next_check = now + 3000000;
    uint32_t crc = esp_rom_crc32_le(0, (const uint8_t *)s_live, s_live_size);
    if (crc == s_saved_crc) return;
    if (!s_snapshot) s_snapshot = heap_caps_malloc(s_live_size, MALLOC_CAP_SPIRAM);
    if (!s_snapshot) return;
    memcpy(s_snapshot, s_live, s_live_size);
    s_saved_crc = crc;
    s_writing = true;
    net_post_storage_save();
}

/* Sauvegarde immédiate (avant un redémarrage) : copie faite ici, écriture par la tâche réseau. */
void sauvegarde_forcer(void)
{
    if (!s_live || !s_part || s_writing) return;   // une écriture est déjà en file, avant le thème
    if (!s_snapshot) s_snapshot = heap_caps_malloc(s_live_size, MALLOC_CAP_SPIRAM);
    if (!s_snapshot) return;
    memcpy(s_snapshot, s_live, s_live_size);
    s_saved_crc = esp_rom_crc32_le(0, (const uint8_t *)s_live, s_live_size);
    s_writing = true;
    net_post_storage_save();
}

/* Exécuté dans la tâche réseau. */
void sauvegarde_ecrire(void)
{
    header_t h = { MAGIC, (uint32_t)s_live_size, esp_rom_crc32_le(0, s_snapshot, s_live_size), 1 };
    size_t total = (sizeof h + s_live_size + 4095) & ~(size_t)4095;
    esp_err_t e = esp_partition_erase_range(s_part, 0, total);
    if (e == ESP_OK) e = esp_partition_write(s_part, sizeof h, s_snapshot, s_live_size);
    if (e == ESP_OK) e = esp_partition_write(s_part, 0, &h, sizeof h);   // en-tête en dernier : sauvegarde complète ou rien
    if (e == ESP_OK) ESP_LOGI(TAG, "stockage sauvé en flash (%u octets)", (unsigned)s_live_size);
    else ESP_LOGE(TAG, "échec de la sauvegarde : %s", esp_err_to_name(e));
    s_writing = false;
}
