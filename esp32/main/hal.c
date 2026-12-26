// Pilotes matériels de la carte Calculatrice IA, appelés par Upsilon (voir hal.h).
#include <string.h>
#include "hal.h"
#include "mirror.h"
#include "net.h"
#include "sauvegarde.h"
#include "theme.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "driver/ledc.h"
#include "driver/i2c_master.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_lcd_panel_ops.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"
#include "esp_log.h"

// Brochage (docs/carte.md)
#define PIN_SCLK 4
#define PIN_MOSI 5
#define PIN_CS   6
#define PIN_DC   7
#define PIN_RST  15
#define PIN_BL   16
#define PIN_SDA  8
#define PIN_SCL  9
#define PIN_CHG  12   // BQ24075 /CHG : bas = en charge
#define PIN_PGOOD 13  // BQ24075 /PGOOD : bas = USB présent
#define PIN_BOOT 0
#define PIN_KEY_INT 10   // TCA8418 INT# : bas = événement clavier en attente
#define PIN_KBD_RST 11   // TCA8418 RESET# : actif bas
#define TCA8418_ADDR 0x34

#define LCD_W 320
#define LCD_H 240
#define LINES 40
#define MAX17048_ADDR 0x36

static const char *TAG = "hal";
static esp_lcd_panel_handle_t panel;
static uint16_t *dmabuf[2];
static SemaphoreHandle_t buf_free[2];
static int cur, done_idx;
static uint8_t backlight = 200;
static i2c_master_dev_handle_t fuel = NULL;
static i2c_master_dev_handle_t kbd = NULL;

static bool IRAM_ATTR on_trans_done(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *d, void *ctx)
{
    BaseType_t hp = pdFALSE;
    xSemaphoreGiveFromISR(buf_free[done_idx], &hp);
    done_idx ^= 1;
    return hp == pdTRUE;
}

static void lcd_init(void)
{
    spi_bus_config_t bus = {
        .sclk_io_num = PIN_SCLK, .mosi_io_num = PIN_MOSI, .miso_io_num = -1,
        .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = LCD_W * LINES * 2 };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));
    esp_lcd_panel_io_handle_t io;
    esp_lcd_panel_io_spi_config_t ioc = {
        .dc_gpio_num = PIN_DC, .cs_gpio_num = PIN_CS, .pclk_hz = 40 * 1000 * 1000,
        .lcd_cmd_bits = 8, .lcd_param_bits = 8, .spi_mode = 0, .trans_queue_depth = 10,
        .on_color_trans_done = on_trans_done };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &ioc, &io));
    esp_lcd_panel_dev_config_t pc = {
        .reset_gpio_num = PIN_RST, .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB, .bits_per_pixel = 16 };
    ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(io, &pc, &panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
    // Orientation et couleurs validées le 23/12 sur la carte
    esp_lcd_panel_swap_xy(panel, true);
    esp_lcd_panel_mirror(panel, false, true);
    esp_lcd_panel_invert_color(panel, false);
    for (int i = 0; i < 2; i++) {
        dmabuf[i] = heap_caps_malloc(LCD_W * LINES * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        buf_free[i] = xSemaphoreCreateBinary();
        xSemaphoreGive(buf_free[i]);
    }
    // Écran noir avant le démarrage d'Upsilon
    for (int y = 0; y < LCD_H; y += LINES) {
        xSemaphoreTake(buf_free[cur], portMAX_DELAY);
        memset(dmabuf[cur], 0, LCD_W * LINES * 2);
        esp_lcd_panel_draw_bitmap(panel, 0, y, LCD_W, y + LINES, dmabuf[cur]);
        cur ^= 1;
    }
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel, true));
}

static int push_count;
void hal_lcd_push(int x, int y, int w, int h, const uint16_t *first, int stride)
{
    if (w <= 0 || h <= 0) return;
    if (!panel) { ESP_LOGW(TAG, "push avant init écran (%d,%d %dx%d) ignoré", x, y, w, h); return; }
    if (push_count++ < 5) ESP_LOGI(TAG, "affichage zone %d,%d %dx%d", x, y, w, h);
    int lines_per_chunk = (LCD_W * LINES) / w;
    for (int row = 0; row < h; row += lines_per_chunk) {
        int n = h - row < lines_per_chunk ? h - row : lines_per_chunk;
        xSemaphoreTake(buf_free[cur], portMAX_DELAY);
        uint16_t *dst = dmabuf[cur];
        for (int j = 0; j < n; j++) {
            const uint16_t *src = first + (size_t)(row + j) * stride;
            for (int i = 0; i < w; i++) {
                uint16_t p = src[i];
                *dst++ = (uint16_t)((p >> 8) | (p << 8));   // le ST7789 attend l'octet fort en premier
            }
        }
        esp_lcd_panel_draw_bitmap(panel, x, y + row, x + w, y + row + n, dmabuf[cur]);
        cur ^= 1;
    }
    mirror_send(x, y, w, h, first, stride);   // écran miroir sur le PC
}

bool hal_display_full_request(void) { return mirror_take_full_request(); }
bool hal_text_input(char *buffer, int size) { return mirror_text_input(buffer, size); }

uint64_t hal_millis(void) { return (uint64_t)(esp_timer_get_time() / 1000); }

void hal_delay_us(uint32_t us)
{
    if (us >= 1000) vTaskDelay(pdMS_TO_TICKS(us / 1000));
    else esp_rom_delay_us(us);
}

/* Clavier provisoire : bouton BOOT (IO0) en attendant le TCA8418.
 * Appui court = flèche droite, appui long (> 0,6 s) = OK. */
static int scan_count;
static uint64_t boot_button_state(void)
{
    static int64_t pressed_at = -1;
    static int pulse = 0;          // nombre de lectures pendant lesquelles on maintient la touche simulée
    static uint64_t pulse_key = 0;
    const uint64_t KEY_RIGHT = 1ULL << 3, KEY_OK = 1ULL << 4;
    int64_t now = esp_timer_get_time();
    bool down = gpio_get_level(PIN_BOOT) == 0;
    if (down && pressed_at < 0) pressed_at = now;
    if (!down && pressed_at >= 0) {
        int64_t held = now - pressed_at;
        pressed_at = -1;
        pulse_key = held > 600000 ? KEY_OK : KEY_RIGHT;
        pulse = 3;
    }
    if (pulse > 0) { pulse--; return pulse_key; }
    return 0;
}

static void backlight_apply(void)
{
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, (uint32_t)backlight * 1023 / 255);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}
void hal_backlight_set(uint8_t level) { backlight = level; backlight_apply(); }
uint8_t hal_backlight_get(void) { return backlight; }

/* ---- Clavier TCA8418 (schéma P2) ----
 * Touche SW_<lettre><chiffre> : lettre A..I = COL0..COL8, chiffre 1..6 = ROW0..ROW5.
 * C'est exactement la matrice NumWorks : index Ion = colonne*6 + ligne
 * (A1 = gauche = 0, B1 = maison = 6, B3 = marche/arrêt = 8, I5 = EXE = 52). */
static esp_err_t tca_write(uint8_t reg, uint8_t val)
{
    uint8_t b[2] = { reg, val };
    return i2c_master_transmit(kbd, b, 2, 20);
}
static esp_err_t tca_read(uint8_t reg, uint8_t *val)
{
    return i2c_master_transmit_receive(kbd, &reg, 1, val, 1, 20);
}
static void tca_init(i2c_master_bus_handle_t bus)
{
    gpio_config_t rst = { .pin_bit_mask = 1ULL << PIN_KBD_RST, .mode = GPIO_MODE_OUTPUT };
    gpio_config(&rst);
    gpio_set_level(PIN_KBD_RST, 0); esp_rom_delay_us(100);
    gpio_set_level(PIN_KBD_RST, 1); esp_rom_delay_us(1000);
    if (i2c_master_probe(bus, TCA8418_ADDR, 50) != ESP_OK) { ESP_LOGW(TAG, "TCA8418 absent !"); return; }
    i2c_device_config_t dc = { .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = TCA8418_ADDR,
                               .scl_speed_hz = 400000 };
    if (i2c_master_bus_add_device(bus, &dc, &kbd) != ESP_OK) { kbd = NULL; return; }
    tca_write(0x1D, 0x3F);   // KP_GPIO1 : ROW0..ROW5 en matrice
    tca_write(0x1E, 0xFF);   // KP_GPIO2 : COL0..COL7 en matrice
    tca_write(0x1F, 0x01);   // KP_GPIO3 : COL8 en matrice
    tca_write(0x01, 0x01);   // CFG : interruption sur événement touche (KE_IEN)
    uint8_t ev; for (int i = 0; i < 10 && tca_read(0x04, &ev) == ESP_OK && ev; i++) {}   // vide la FIFO
    tca_write(0x02, 0x1F);   // efface INT_STAT
    gpio_config_t in = { .pin_bit_mask = 1ULL << PIN_KEY_INT, .mode = GPIO_MODE_INPUT, .pull_up_en = 1 };
    gpio_config(&in);
    ESP_LOGI(TAG, "TCA8418 détecté, clavier prêt");
}
static uint64_t tca_state(void)
{
    static uint64_t state = 0;
    if (!kbd || gpio_get_level(PIN_KEY_INT) != 0) return state;
    uint8_t ev;
    for (int i = 0; i < 10 && tca_read(0x04, &ev) == ESP_OK && ev; i++) {
        int code = (ev & 0x7F) - 1;          // code = ligne*10 + colonne
        int row = code / 10, col = code % 10;
        if (row > 5 || col > 8) continue;
        int idx = col * 6 + row;
        bool press = ev & 0x80;
        if (press) state |= 1ULL << idx; else state &= ~(1ULL << idx);
        ESP_LOGI(TAG, "touche %c%d (index %d) %s", 'A' + col, row + 1, idx, press ? "appuyée" : "relâchée");
    }
    tca_write(0x02, 0x01);                   // acquitte l'interruption
    return state;
}

uint64_t hal_keyboard_state(void)
{
    if (scan_count++ == 0) ESP_LOGI(TAG, "premier scan clavier : Upsilon tourne");
    sauvegarde_tick();
    return tca_state() | boot_button_state() | mirror_keys();   // BOOT reste un secours (court = droite, long = OK)
}

int hal_battery_millivolts(void)
{
    // Upsilon interroge la batterie très souvent : on garde la dernière mesure 1 s,
    // et si la jauge ne répond pas (pas de batterie), on ne réessaie que toutes les 10 s.
    static int64_t next_ms = 0;
    static int last_mv = 0;
    int64_t now = esp_timer_get_time() / 1000;
    if (!fuel || now < next_ms) return last_mv;
    uint8_t reg = 0x02, v[2];
    if (i2c_master_transmit_receive(fuel, &reg, 1, v, 2, 20) != ESP_OK) {
        last_mv = 0; next_ms = now + 10000;
        return 0;
    }
    uint16_t raw = (v[0] << 8) | v[1];
    last_mv = (int)(raw * 78125ULL / 1000000ULL);   // 78,125 µV par bit
    next_ms = now + 1000;
    return last_mv;
}

bool hal_battery_charging(void) { return gpio_get_level(PIN_CHG) == 0; }
bool hal_usb_plugged(void) { return gpio_get_level(PIN_PGOOD) == 0; }
void hal_power_suspend(void) { }

void calc_hal_init(void)
{
    mirror_init();
    ESP_LOGI(TAG, "calc_hal_init : début");
    gpio_config_t in = { .pin_bit_mask = (1ULL << PIN_BOOT) | (1ULL << PIN_CHG) | (1ULL << PIN_PGOOD),
                         .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE };
    gpio_config(&in);
    ledc_timer_config_t t = { .speed_mode = LEDC_LOW_SPEED_MODE, .timer_num = LEDC_TIMER_0,
        .duty_resolution = LEDC_TIMER_10_BIT, .freq_hz = 20000, .clk_cfg = LEDC_AUTO_CLK };
    ledc_timer_config(&t);
    ledc_channel_config_t c = { .gpio_num = PIN_BL, .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0, .timer_sel = LEDC_TIMER_0, .duty = 0 };
    ledc_channel_config(&c);
    lcd_init();
    backlight_apply();

    esp_log_level_set("i2c.master", ESP_LOG_NONE);   // pas de batterie = NACK normal, inutile d'inonder le journal
    i2c_master_bus_handle_t bus;
    i2c_master_bus_config_t bc = { .i2c_port = I2C_NUM_0, .sda_io_num = PIN_SDA, .scl_io_num = PIN_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7, .flags.enable_internal_pullup = true };
    if (i2c_new_master_bus(&bc, &bus) == ESP_OK) {
        i2c_device_config_t dc = { .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = MAX17048_ADDR,
                                   .scl_speed_hz = 100000 };
        if (i2c_master_probe(bus, MAX17048_ADDR, 50) == ESP_OK) {
            i2c_master_bus_add_device(bus, &dc, &fuel);
            ESP_LOGI(TAG, "MAX17048 détecté");
        } else {
            ESP_LOGW(TAG, "MAX17048 absent (batterie non branchée ?)");
        }
        tca_init(bus);
    }
    sauvegarde_init();
    theme_init();
    net_init();
    ESP_LOGI(TAG, "calc_hal_init : fin (USB %s, charge %s)", hal_usb_plugged() ? "oui" : "non", hal_battery_charging() ? "oui" : "non");
}
