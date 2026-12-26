/* Réseau de la calculatrice IA : Wi-Fi, réglages enregistrés (NVS) et requêtes à Gemini.
 * Tout ce qui prend du temps (connexion, requête HTTPS) tourne dans des tâches de fond :
 * Upsilon ne fait que lancer une action puis consulter son état. */
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include "hal.h"
#include "net.h"
#include "sauvegarde.h"
#include "theme.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "cJSON.h"
#include "esp_sntp.h"
#include <time.h>
#include <sys/time.h>

static const char *TAG = "net";

/* ---------- Réglages enregistrés ----------
 * Jusqu'à 5 réseaux Wi-Fi (le plus récent en premier), la clé API et le modèle Gemini. */
#define MAX_NETS 5
typedef struct { char ssid[33]; char pass[65]; } saved_net_t;
static saved_net_t s_nets[MAX_NETS];
static char s_ssid[33];              // réseau en cours d'utilisation
static char s_pass[65];
static char s_key[128], s_model[64] = "gemini-flash-lite-latest";   // Lite : réponses quasi instantanées
static char s_ip[16];

static void nvs_get(nvs_handle_t h, const char *k, char *dst, size_t n)
{
    size_t len = n;
    if (nvs_get_str(h, k, dst, &len) != ESP_OK) { /* garde la valeur par défaut */ }
}
static int find_net(const char *ssid)
{
    for (int i = 0; i < MAX_NETS; i++) if (s_nets[i].ssid[0] && !strcmp(s_nets[i].ssid, ssid)) return i;
    return -1;
}
static void load_settings(void)
{
    nvs_handle_t h;
    if (nvs_open("calc_ia", NVS_READONLY, &h) != ESP_OK) return;
    size_t len = sizeof s_nets;
    if (nvs_get_blob(h, "nets", s_nets, &len) != ESP_OK || len != sizeof s_nets) {
        memset(s_nets, 0, sizeof s_nets);
        nvs_get(h, "ssid", s_nets[0].ssid, sizeof s_nets[0].ssid);   // ancien format : un seul réseau
        nvs_get(h, "pass", s_nets[0].pass, sizeof s_nets[0].pass);
    }
    nvs_get(h, "key", s_key, sizeof s_key);
    nvs_get(h, "model", s_model, sizeof s_model);
    nvs_close(h);
}
static void save_setting(const char *k, const char *v)
{
    nvs_handle_t h;
    if (nvs_open("calc_ia", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_str(h, k, v);
    nvs_commit(h);
    nvs_close(h);
}
static void save_nets(void)
{
    nvs_handle_t h;
    if (nvs_open("calc_ia", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_blob(h, "nets", s_nets, sizeof s_nets);
    nvs_commit(h);
    nvs_close(h);
}
/* Ajoute (ou met à jour) un réseau, en tête de liste. */
static void upsert_net(const char *ssid, const char *pass)
{
    saved_net_t n = { 0 };
    strncpy(n.ssid, ssid, sizeof n.ssid - 1);
    strncpy(n.pass, pass ? pass : "", sizeof n.pass - 1);
    int i = find_net(ssid);
    int last = i >= 0 ? i : MAX_NETS - 1;
    memmove(&s_nets[1], &s_nets[0], last * sizeof(saved_net_t));
    s_nets[0] = n;
}
static void remove_net(const char *ssid)
{
    int i = find_net(ssid);
    if (i < 0) return;
    memmove(&s_nets[i], &s_nets[i + 1], (MAX_NETS - 1 - i) * sizeof(saved_net_t));
    memset(&s_nets[MAX_NETS - 1], 0, sizeof(saved_net_t));
}

/* ---------- Tâche réseau ----------
 * La tâche d'Upsilon a sa pile en PSRAM : elle ne doit jamais toucher la flash (NVS,
 * initialisation du Wi-Fi...), car la PSRAM devient inaccessible pendant ces opérations.
 * Tout passe donc par cette tâche, dont la pile est en RAM interne. */
enum { CMD_SCAN, CMD_CONNECT, CMD_SAVE, CMD_ADD_NET, CMD_DEL_NET, CMD_AUTO, CMD_PCSCAN, CMD_AI, CMD_STORAGE, CMD_THEME };
static void ai_run(void);
typedef struct { int cmd; char k[8]; char v[128]; char v2[65]; } net_cmd_t;
static void net_task(void *arg);
static QueueHandle_t s_queue;
static SemaphoreHandle_t s_scan_done;
static hal_wifi_network_t *s_scan_out;
static int s_scan_max, s_scan_count;

/* ---------- Wi-Fi ---------- */
static bool s_wifi_started = false;
static volatile int s_status = HAL_WIFI_OFF;
static int s_retries = 0;

static void on_wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t *d = data;
        s_ip[0] = 0;
        if (s_status == HAL_WIFI_OFF) return;
        if (s_retries++ < 5) {
            s_status = HAL_WIFI_CONNECTING;
            esp_wifi_connect();
        } else {
            ESP_LOGW(TAG, "connexion à « %s » impossible (raison %d)", s_ssid, d->reason);
            s_status = HAL_WIFI_FAILED;
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = data;
        snprintf(s_ip, sizeof s_ip, IPSTR, IP2STR(&e->ip_info.ip));
        s_retries = 0;
        s_status = HAL_WIFI_CONNECTED;
        ESP_LOGI(TAG, "connecté à « %s »", s_ssid);
        // Mise à l'heure automatique par Internet (une fois connecté)
        if (!esp_sntp_enabled()) {
            esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
            esp_sntp_setservername(0, "pool.ntp.org");
            esp_sntp_setservername(1, "time.google.com");
            esp_sntp_init();
        }
    }
}

static void wifi_start(void)
{
    if (s_wifi_started) return;
    static bool s_netif_ready = false;   // à ne créer qu'une fois, même si le Wi-Fi échoue
    if (!s_netif_ready) {
        esp_netif_init();
        esp_event_loop_create_default();
        esp_netif_create_default_wifi_sta();
        esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, NULL);
        esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi_event, NULL);
        s_netif_ready = true;
    }
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t err = esp_wifi_init(&cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_wifi_init a échoué (%s), RAM interne libre : %u octets", esp_err_to_name(err),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
        return;
    }
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_start();
    // Pas d'économie d'énergie Wi-Fi : avec un partage de connexion de téléphone, la carte
    // ratait la réponse du serveur arrivée pendant qu'elle « dormait ».
    esp_wifi_set_ps(WIFI_PS_NONE);
    s_wifi_started = true;
}

static void wifi_connect_to(const saved_net_t *n)
{
    wifi_start();
    if (!s_wifi_started || !n->ssid[0]) return;
    strncpy(s_ssid, n->ssid, sizeof s_ssid);
    strncpy(s_pass, n->pass, sizeof s_pass);
    wifi_config_t wc = { 0 };
    strncpy((char *)wc.sta.ssid, s_ssid, sizeof wc.sta.ssid);
    strncpy((char *)wc.sta.password, s_pass, sizeof wc.sta.password);
    wc.sta.threshold.authmode = s_pass[0] ? WIFI_AUTH_WEP : WIFI_AUTH_OPEN;
    esp_wifi_disconnect();
    esp_wifi_set_config(WIFI_IF_STA, &wc);
    s_retries = 0;
    s_status = HAL_WIFI_CONNECTING;
    esp_wifi_connect();
}

void net_init(void)
{
    esp_err_t e = nvs_flash_init();
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) { nvs_flash_erase(); nvs_flash_init(); }
    load_settings();
    int n = 0; for (int i = 0; i < MAX_NETS; i++) if (s_nets[i].ssid[0]) n++;
    ESP_LOGI(TAG, "réglages : %d réseau(x) Wi-Fi, clé IA %s, modèle %s", n, s_key[0] ? "présente" : "absente", s_model);
    s_queue = xQueueCreate(8, sizeof(net_cmd_t));
    s_scan_done = xSemaphoreCreateBinary();
    xTaskCreatePinnedToCore(net_task, "net", 12288, NULL, 5, NULL, 0);   // assez pour le HTTPS
}

/* Recherche brute (dans la tâche réseau). Les doublons sont retirés, l'ordre est par puissance. */
static int raw_scan(hal_wifi_network_t *out, int max)
{
    wifi_start();
    if (!s_wifi_started) return 0;
    if (s_status == HAL_WIFI_CONNECTING) { esp_wifi_disconnect(); s_status = HAL_WIFI_OFF; }
    wifi_scan_config_t sc = { .show_hidden = false };
    if (esp_wifi_scan_start(&sc, true) != ESP_OK) return 0;
    uint16_t n = 0;
    esp_wifi_scan_get_ap_num(&n);
    wifi_ap_record_t *recs = heap_caps_calloc(n ? n : 1, sizeof *recs, MALLOC_CAP_SPIRAM);
    if (!recs) return 0;
    esp_wifi_scan_get_ap_records(&n, recs);
    int count = 0;
    for (int i = 0; i < n && count < max; i++) {
        if (!recs[i].ssid[0]) continue;
        bool dup = false;
        for (int j = 0; j < count; j++) if (!strcmp(out[j].ssid, (char *)recs[i].ssid)) dup = true;
        if (dup) continue;
        strncpy(out[count].ssid, (char *)recs[i].ssid, sizeof out[count].ssid - 1);
        out[count].ssid[sizeof out[count].ssid - 1] = 0;
        out[count].rssi = recs[i].rssi;
        out[count].secure = recs[i].authmode != WIFI_AUTH_OPEN;
        count++;
    }
    heap_caps_free(recs);
    return count;
}

/* Se connecte au réseau enregistré le plus puissant parmi ceux qui sont à portée. */
static void auto_connect(void)
{
    if (s_status == HAL_WIFI_CONNECTED) return;
    bool any = false; for (int i = 0; i < MAX_NETS; i++) if (s_nets[i].ssid[0]) any = true;
    if (!any) { wifi_start(); return; }
    static hal_wifi_network_t seen[20];
    int n = raw_scan(seen, 20);
    for (int i = 0; i < n; i++) {
        int k = find_net(seen[i].ssid);
        if (k >= 0) { wifi_connect_to(&s_nets[k]); return; }
    }
    ESP_LOGI(TAG, "aucun réseau enregistré à portée");
    s_status = HAL_WIFI_OFF;
}

static int do_scan(hal_wifi_network_t *out, int max)
{
    int count = raw_scan(out, max);
    if (s_status != HAL_WIFI_CONNECTED) {
        for (int i = 0; i < count; i++) {
            int k = find_net(out[i].ssid);
            if (k >= 0) { wifi_connect_to(&s_nets[k]); break; }
        }
    }
    return count;
}

static void net_task(void *arg)
{
    auto_connect();   // reconnexion automatique au démarrage
    net_cmd_t c;
    while (true) {
        if (!xQueueReceive(s_queue, &c, pdMS_TO_TICKS(60000))) {
            // Toutes les minutes sans Wi-Fi : on retente les réseaux enregistrés
            if (s_status == HAL_WIFI_OFF || s_status == HAL_WIFI_FAILED) auto_connect();
            continue;
        }
        if (c.cmd == CMD_SCAN) {
            s_scan_count = do_scan(s_scan_out, s_scan_max);
            xSemaphoreGive(s_scan_done);
        } else if (c.cmd == CMD_ADD_NET) {
            int k = find_net(c.v);
            upsert_net(c.v, (!strcmp(c.k, "keep") && k >= 0) ? s_nets[k].pass : c.v2);
            save_nets();
            wifi_connect_to(&s_nets[0]);
        } else if (c.cmd == CMD_DEL_NET) {
            remove_net(c.v);
            save_nets();
            if (!strcmp(c.v, s_ssid)) { s_status = HAL_WIFI_OFF; esp_wifi_disconnect(); s_ssid[0] = 0; auto_connect(); }
        } else if (c.cmd == CMD_PCSCAN) {
            // Recherche demandée par l'atelier PC : une ligne par réseau, puis SCANFIN
            static hal_wifi_network_t found[20];
            int n = do_scan(found, 20);
            for (int i = 0; i < n; i++)
                ESP_LOGI(TAG, "SCAN %d|%d|%d|%s", found[i].rssi, found[i].secure ? 1 : 0, find_net(found[i].ssid) >= 0 ? 1 : 0, found[i].ssid);
            ESP_LOGI(TAG, "SCANFIN");
        } else if (c.cmd == CMD_THEME) {
            theme_appliquer(c.v[0] == '1');
        } else if (c.cmd == CMD_STORAGE) {
            sauvegarde_ecrire();
        } else if (c.cmd == CMD_AI) {
            ai_run();
        } else if (c.cmd == CMD_AUTO) {
            auto_connect();
        } else if (c.cmd == CMD_SAVE) {
            save_setting(c.k, c.v);
        }
    }
}

static void post2(int cmd, const char *k, const char *v, const char *v2)
{
    net_cmd_t c = { .cmd = cmd };
    if (k) strncpy(c.k, k, sizeof c.k - 1);
    if (v) strncpy(c.v, v, sizeof c.v - 1);
    if (v2) strncpy(c.v2, v2, sizeof c.v2 - 1);
    if (s_queue) xQueueSend(s_queue, &c, pdMS_TO_TICKS(100));
}
static void post(int cmd, const char *k, const char *v) { post2(cmd, k, v, NULL); }

void net_post_storage_save(void) { post(CMD_STORAGE, NULL, NULL); }
void net_post_theme(bool dark) { post(CMD_THEME, NULL, dark ? "1" : "0"); }

int hal_wifi_scan(hal_wifi_network_t *out, int max)
{
    if (!s_queue) return 0;
    s_scan_out = out; s_scan_max = max; s_scan_count = 0;
    post(CMD_SCAN, NULL, NULL);
    if (xSemaphoreTake(s_scan_done, pdMS_TO_TICKS(15000)) != pdTRUE) return 0;
    return s_scan_count;
}

void hal_wifi_connect(const char *ssid, const char *password)
{
    s_status = HAL_WIFI_CONNECTING;
    // password == NULL : réseau déjà enregistré, on garde son mot de passe
    post2(CMD_ADD_NET, password ? NULL : "keep", ssid, password ? password : "");
}

int hal_wifi_status(void) { return s_status; }
const char *hal_wifi_ssid(void) { return s_ssid; }
bool hal_wifi_is_saved(const char *ssid) { return find_net(ssid) >= 0; }

/* ---------- Réglages envoyés par le PC (ligne « NOM=valeur ») ----------
 * Les réponses commencent par « net: » dans le journal : l'atelier PC les lit. */
static const char *status_name(int s)
{
    return s == HAL_WIFI_CONNECTED ? "connecte" : s == HAL_WIFI_CONNECTING ? "connexion" : s == HAL_WIFI_FAILED ? "echec" : "deconnecte";
}
void net_config_line(const char *line)
{
    if (!strncmp(line, "CLE=", 4)) {
        strncpy(s_key, line + 4, sizeof s_key - 1); post(CMD_SAVE, "key", s_key);
        ESP_LOGI(TAG, "OK cle enregistree (%d caracteres)", (int)strlen(s_key));
    } else if (!strncmp(line, "MODELE=", 7)) {
        strncpy(s_model, line + 7, sizeof s_model - 1); post(CMD_SAVE, "model", s_model);
        ESP_LOGI(TAG, "OK modele %s", s_model);
    } else if (!strncmp(line, "WIFI=", 5)) {   // WIFI=nom<TAB>mot de passe
        char ssid[33] = { 0 }; const char *tab = strchr(line + 5, '\t');
        size_t n = tab ? (size_t)(tab - (line + 5)) : strlen(line + 5);
        memcpy(ssid, line + 5, n < 32 ? n : 32);
        hal_wifi_connect(ssid, tab ? tab + 1 : "");
        ESP_LOGI(TAG, "OK reseau ajoute %s", ssid);
    } else if (!strncmp(line, "WIFIDEL=", 8)) {
        post(CMD_DEL_NET, NULL, line + 8);
        ESP_LOGI(TAG, "OK reseau supprime %s", line + 8);
    } else if (!strcmp(line, "SCAN?")) {
        post(CMD_PCSCAN, NULL, NULL);
    } else if (!strncmp(line, "CONNECTER=", 10)) {   // réseau déjà enregistré
        hal_wifi_connect(line + 10, NULL);
        ESP_LOGI(TAG, "OK connexion %s", line + 10);
    } else if (!strcmp(line, "ETAT?")) {
        ESP_LOGI(TAG, "ETAT wifi=%s|actif=%s|ip=%s|cle=%s|modele=%s", status_name(s_status), s_ssid, s_ip,
                 s_key[0] ? "oui" : "non", s_model);
        for (int i = 0; i < MAX_NETS; i++)
            if (s_nets[i].ssid[0]) ESP_LOGI(TAG, "RESEAU %s", s_nets[i].ssid);
        ESP_LOGI(TAG, "FIN");
    }
}

bool hal_ai_has_key(void) { return s_key[0] != 0; }

/* ---------- Requête à Gemini ---------- */
#define RESP_MAX (48 * 1024)
#define RESULT_MAX (16 * 1024)
static volatile int s_ai_state = HAL_AI_IDLE;
static char *s_prompt;     // en PSRAM
static char *s_prev_answer;   // suite de conversation : réponse précédente (PSRAM)
static char *s_followup;      // suite de conversation : nouvelle consigne, NULL pour une question neuve
static char *s_result;     // en PSRAM : texte de la réponse ou message d'erreur
static char *s_resp;
static int s_resp_len;

/* Langue choisie dans Paramètres : la réponse et les messages d'erreur suivent. */
static char s_lang[4] = "fr";
static char s_result_word[48] = "Résultat";
static char s_system_prompt[900];

static const char *lang_name(void)
{
    static const char *const k[][2] = {
        {"fr", "French"}, {"en", "English"}, {"de", "German"}, {"es", "Spanish"},
        {"it", "Italian"}, {"nl", "Dutch"}, {"pt", "Portuguese"}, {"hu", "Hungarian"},
    };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) if (!strcmp(s_lang, k[i][0])) return k[i][1];
    return "English";
}
static bool fr(void) { return !strcmp(s_lang, "fr"); }

void hal_ai_set_language(const char *iso, const char *result_word)
{
    if (s_ai_state == HAL_AI_RUNNING) return;
    if (iso) strlcpy(s_lang, iso, sizeof s_lang);
    if (result_word) strlcpy(s_result_word, result_word, sizeof s_result_word);
}

static const char *system_prompt(void)
{
    snprintf(s_system_prompt, sizeof s_system_prompt,
        "You are the assistant of a scientific calculator (320x240 pixel screen, very little room). "
        "Always answer in %s. Solve the requested exercise step by step, concisely: "
        "one step per line, about fifteen lines at most, then a last line that starts with \"%s:\". "
        "Use no LaTeX, no Markdown and no asterisks. Write maths as plain text with these notations: "
        "x^2, sqrt(x), exp(x), ln(x), int(f(x),x,a,b), d/dx, pi, inf, *, /, ( ).",
        lang_name(), s_result_word);
    return s_system_prompt;
}

static int s_res_len;            // longueur du texte déjà affichable dans s_result
static int64_t s_t0;
static bool s_first_text;

/* Réponse en flux (SSE) : chaque ligne « data: {...} » apporte un morceau de texte,
 * ajouté aussitôt au résultat pour que la calculatrice l'affiche au fur et à mesure. */
static void stream_line(char *line)
{
    if (strncmp(line, "data:", 5)) return;
    cJSON *r = cJSON_Parse(line + 5);
    if (!r) return;
    const cJSON *cand = cJSON_GetArrayItem(cJSON_GetObjectItem(r, "candidates"), 0);
    const cJSON *ps = cand ? cJSON_GetObjectItem(cJSON_GetObjectItem(cand, "content"), "parts") : NULL;
    const cJSON *p;
    cJSON_ArrayForEach(p, ps) {
        if (cJSON_IsTrue(cJSON_GetObjectItem(p, "thought"))) continue;   // réflexion interne du modèle
        const cJSON *t = cJSON_GetObjectItem(p, "text");
        if (!cJSON_IsString(t) || s_res_len >= RESULT_MAX - 16) continue;
        if (!s_first_text) {
            s_first_text = true;
            ESP_LOGI(TAG, "HTTP : premier texte après %d s", (int)((esp_timer_get_time() - s_t0) / 1000000));
        }
        // Écrit après la fin actuelle puis avance : le tampon est rempli de zéros, la lecture reste sûre
        s_res_len += hal_text_for_display(t->valuestring, s_result + s_res_len, RESULT_MAX - s_res_len);
    }
    cJSON_Delete(r);
}

static esp_err_t on_http(esp_http_client_event_t *ev)
{
    switch (ev->event_id) {   // étapes de l'échange, pour le journal
        case HTTP_EVENT_ON_CONNECTED: ESP_LOGI(TAG, "HTTP : connecté au serveur"); break;
        case HTTP_EVENT_HEADERS_SENT: ESP_LOGI(TAG, "HTTP : question envoyée, attente de la réponse"); break;
        case HTTP_EVENT_ON_HEADER:
            if (!strcasecmp(ev->header_key, "content-type"))
                ESP_LOGI(TAG, "HTTP : en-têtes reçus après %d s", (int)((esp_timer_get_time() - s_t0) / 1000000));
            break;
        default: break;
    }
    if (ev->event_id == HTTP_EVENT_ON_DATA && s_resp) {
        int n = ev->data_len;
        if (s_resp_len + n > RESP_MAX - 1) n = RESP_MAX - 1 - s_resp_len;
        if (n > 0) { memcpy(s_resp + s_resp_len, ev->data, n); s_resp_len += n; }
        s_resp[s_resp_len] = 0;
        if (esp_http_client_get_status_code(ev->client) == 200) {
            // Traite les lignes complètes et garde le reste pour le morceau suivant
            char *start = s_resp, *nl;
            while ((nl = strchr(start, '\n'))) {
                *nl = 0;
                if (nl > start && nl[-1] == '\r') nl[-1] = 0;
                stream_line(start);
                start = nl + 1;
            }
            s_resp_len = strlen(start);
            memmove(s_resp, start, s_resp_len + 1);
        }
    }
    return ESP_OK;
}

static void set_result(const char *txt)
{
    hal_text_for_display(txt, s_result, RESULT_MAX);
}

static void ai_run(void)
{
    s_resp = heap_caps_malloc(RESP_MAX, MALLOC_CAP_SPIRAM);
    s_resp_len = 0;
    memset(s_result, 0, RESULT_MAX);
    s_res_len = 0;
    s_first_text = false;
    char *body = NULL;
    int state = HAL_AI_ERROR;
    if (!s_resp) { set_result(fr() ? "Mémoire insuffisante." : "Not enough memory."); goto end; }

    cJSON *root = cJSON_CreateObject();
    cJSON *sys = cJSON_AddObjectToObject(root, "systemInstruction");
    cJSON *sp = cJSON_AddArrayToObject(sys, "parts");
    cJSON *spt = cJSON_CreateObject(); cJSON_AddStringToObject(spt, "text", system_prompt()); cJSON_AddItemToArray(sp, spt);
    cJSON *contents = cJSON_AddArrayToObject(root, "contents");
    cJSON *msg = cJSON_CreateObject(); cJSON_AddStringToObject(msg, "role", "user");
    cJSON *parts = cJSON_AddArrayToObject(msg, "parts");
    cJSON *pt = cJSON_CreateObject(); cJSON_AddStringToObject(pt, "text", s_prompt); cJSON_AddItemToArray(parts, pt);
    cJSON_AddItemToArray(contents, msg);
    if (s_followup && s_followup[0] && s_prev_answer) {
        // Action rapide : on renvoie la question, la réponse donnée et la nouvelle consigne
        cJSON *m2 = cJSON_CreateObject(); cJSON_AddStringToObject(m2, "role", "model");
        cJSON *p2 = cJSON_AddArrayToObject(m2, "parts");
        cJSON *t2 = cJSON_CreateObject(); cJSON_AddStringToObject(t2, "text", s_prev_answer); cJSON_AddItemToArray(p2, t2);
        cJSON_AddItemToArray(contents, m2);
        cJSON *m3 = cJSON_CreateObject(); cJSON_AddStringToObject(m3, "role", "user");
        cJSON *p3 = cJSON_AddArrayToObject(m3, "parts");
        cJSON *t3 = cJSON_CreateObject(); cJSON_AddStringToObject(t3, "text", s_followup); cJSON_AddItemToArray(p3, t3);
        cJSON_AddItemToArray(contents, m3);
    }
    cJSON *gen = cJSON_AddObjectToObject(root, "generationConfig");
    cJSON_AddNumberToObject(gen, "maxOutputTokens", 8192);
    // Réflexion courte : une question de calculatrice n'a pas besoin d'une longue réflexion
    cJSON *think = cJSON_AddObjectToObject(gen, "thinkingConfig");
    cJSON_AddStringToObject(think, "thinkingLevel", "low");
    body = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);

    char url[192];
    snprintf(url, sizeof url, "https://generativelanguage.googleapis.com/v1beta/models/%s:streamGenerateContent?alt=sse", s_model);
    esp_http_client_config_t cfg = { .url = url, .method = HTTP_METHOD_POST, .event_handler = on_http,
                                     .crt_bundle_attach = esp_crt_bundle_attach, .timeout_ms = 180000,
                                     .buffer_size = 4096, .buffer_size_tx = 2048,
                                     .keep_alive_enable = true, .keep_alive_idle = 5, .keep_alive_interval = 5, .keep_alive_count = 6 };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    esp_http_client_set_header(c, "Content-Type", "application/json");
    esp_http_client_set_header(c, "x-goog-api-key", s_key);
    esp_http_client_set_post_field(c, body, strlen(body));
    ESP_LOGI(TAG, "requête IA (%d octets) vers %s", (int)strlen(body), s_model);
    s_t0 = esp_timer_get_time();
    esp_err_t err = esp_http_client_perform(c);
    int secondes = (int)((esp_timer_get_time() - s_t0) / 1000000);
    int code = esp_http_client_get_status_code(c);
    esp_http_client_cleanup(c);
    s_resp[s_resp_len] = 0;
    ESP_LOGI(TAG, "réponse HTTP %d, %d octets en %d s (%s), RAM interne libre %u", code, s_resp_len, secondes,
             esp_err_to_name(err), (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));

    if (err != ESP_OK && s_res_len > 0) {
        // Coupure en cours de route : on garde ce qui est arrivé
        strncat(s_result, fr() ? "\n(réponse interrompue)" : "\n(answer interrupted)", RESULT_MAX - 1 - s_res_len);
        state = HAL_AI_DONE;
        goto end;
    }
    if (err != ESP_OK) {
        char tmp[160];
        snprintf(tmp, sizeof tmp, fr() ? "Pas de réponse du serveur après %d s (%s)." : "No answer from the server after %d s (%s).", secondes, esp_err_to_name(err));
        set_result(tmp);
        goto end;
    }
    if (code == 200 && s_resp_len > 0) stream_line(s_resp);   // dernière ligne sans retour à la ligne
    cJSON *r = cJSON_Parse(s_resp);
    if (code != 200) {
        const cJSON *e = cJSON_IsArray(r) ? cJSON_GetArrayItem(r, 0) : r;   // le flux renvoie parfois [ {...} ]
        const cJSON *m = e ? cJSON_GetObjectItem(cJSON_GetObjectItem(e, "error"), "message") : NULL;
        char tmp[300];
        snprintf(tmp, sizeof tmp, fr() ? "Erreur %d du service IA%s%s" : "AI service error %d%s%s", code, cJSON_IsString(m) ? " : " : ".",
                 cJSON_IsString(m) ? m->valuestring : "");
        set_result(tmp);
        cJSON_Delete(r);
        goto end;
    }
    cJSON_Delete(r);
    if (s_res_len == 0) set_result(fr() ? "Réponse vide du service IA." : "Empty answer from the AI service.");
    else state = HAL_AI_DONE;

end:
    if (body) cJSON_free(body);
    heap_caps_free(s_resp); s_resp = NULL;
    s_ai_state = state;
}

int hal_ai_request(const char *prompt)
{
    if (s_ai_state == HAL_AI_RUNNING) return HAL_AI_ERR_BUSY;
    if (!s_prompt) s_prompt = heap_caps_malloc(4096, MALLOC_CAP_SPIRAM);
    if (!s_result) s_result = heap_caps_malloc(RESULT_MAX, MALLOC_CAP_SPIRAM);
    if (!s_prompt || !s_result) return -1;
    if (!s_key[0]) return HAL_AI_ERR_NOKEY;
    if (s_status != HAL_WIFI_CONNECTED) return HAL_AI_ERR_NOWIFI;
    strncpy(s_prompt, prompt, 4095); s_prompt[4095] = 0;
    if (s_followup) s_followup[0] = 0;
    s_ai_state = HAL_AI_RUNNING;
    post(CMD_AI, NULL, NULL);
    return 0;
}

int hal_ai_followup(const char *instruction)
{
    if (s_ai_state == HAL_AI_RUNNING) return HAL_AI_ERR_BUSY;
    if (!s_prompt || !s_result || !s_prompt[0] || !s_result[0]) return HAL_AI_ERR_BUSY;
    if (!s_key[0]) return HAL_AI_ERR_NOKEY;
    if (s_status != HAL_WIFI_CONNECTED) return HAL_AI_ERR_NOWIFI;
    if (!s_prev_answer) s_prev_answer = heap_caps_malloc(RESULT_MAX, MALLOC_CAP_SPIRAM);
    if (!s_followup) s_followup = heap_caps_malloc(512, MALLOC_CAP_SPIRAM);
    if (!s_prev_answer || !s_followup) return HAL_AI_ERR_BUSY;
    memcpy(s_prev_answer, s_result, RESULT_MAX);
    s_prev_answer[RESULT_MAX - 1] = 0;
    strlcpy(s_followup, instruction, 512);
    s_ai_state = HAL_AI_RUNNING;
    post(CMD_AI, NULL, NULL);
    return 0;
}

int hal_ai_state(void) { return s_ai_state; }
int hal_ai_partial_length(void) { return s_res_len; }
const char *hal_ai_result(void) { return s_result ? s_result : ""; }
