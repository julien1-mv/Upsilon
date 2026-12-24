/* Écran miroir : envoie par l'USB ce que la calculatrice affiche, et reçoit les touches du PC.
 *
 * Trame carte -> PC (zone d'écran modifiée) :
 *   'A5 5A 55 50' | x y w h (u16 LE) | données RLE | somme de contrôle (u16 LE)
 *   Données RLE : suite de (n : u8 de 1 à 255, couleur : u16 LE RGB565), w*h pixels ligne par ligne.
 *   Somme de contrôle : somme des octets des données RLE, modulo 65536.
 * Commandes PC -> carte (1 ou 2 octets) :
 *   'P'        : présence (envoyé chaque seconde par le programme du PC)
 *   'R'        : renvoyer l'écran complet
 *   0x01 ... '\n' : ligne de réglage (clé IA, modèle, Wi-Fi), voir net.c
 *   'T', n, n octets : texte UTF-8 tapé sur le PC (n de 1 à 255)
 *   'K', index : touche NumWorks enfoncée     'U', index : touche relâchée
 * Le texte du journal passe sur la même liaison : le programme du PC le reconnaît
 * parce qu'il ne commence pas par l'en-tête A5 5A 55 50. */
#include <string.h>
#include "mirror.h"
#include "freertos/FreeRTOS.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "net.h"

static bool ready = false;
static volatile bool want_full = true;
static uint64_t pc_keys = 0;
static int64_t viewer_until = 0;   // le programme du PC envoie 'P' chaque seconde : on ne lui envoie l'écran que s'il écoute

static uint8_t text_q[512];        // file du texte tapé sur le PC
static int text_head = 0, text_tail = 0;
static uint8_t out[2048];
static size_t out_len;
static bool out_failed;
static uint16_t checksum;

void mirror_init(void)
{
    usb_serial_jtag_driver_config_t cfg = { .tx_buffer_size = 16384, .rx_buffer_size = 512 };
    if (usb_serial_jtag_driver_install(&cfg) != ESP_OK) return;
    usb_serial_jtag_vfs_use_driver();   // le journal passe aussi par le pilote (pas de mélange d'octets)
    ready = true;
}

static void flush(void)
{
    if (out_len && !out_failed) {
        if (usb_serial_jtag_write_bytes(out, out_len, pdMS_TO_TICKS(100)) != (int)out_len) out_failed = true;
    }
    out_len = 0;
}
static inline void put(uint8_t b, bool sum)
{
    if (sum) checksum += b;
    out[out_len++] = b;
    if (out_len == sizeof(out)) flush();
}
static inline void put16(uint16_t v, bool sum) { put(v & 0xFF, sum); put(v >> 8, sum); }

void mirror_send(int x, int y, int w, int h, const uint16_t *first, int stride)
{
    if (!ready || esp_timer_get_time() > viewer_until) return;
    out_len = 0; out_failed = false; checksum = 0;
    put(0xA5, false); put(0x5A, false); put(0x55, false); put(0x50, false);
    put16(x, false); put16(y, false); put16(w, false); put16(h, false);
    uint16_t run_color = 0; int run = 0;
    for (int j = 0; j < h && !out_failed; j++) {
        const uint16_t *row = first + (size_t)j * stride;
        for (int i = 0; i < w; i++) {
            uint16_t c = row[i];
            if (run && (c != run_color || run == 255)) { put(run, true); put16(run_color, true); run = 0; }
            if (!run) run_color = c;
            run++;
        }
    }
    if (run) { put(run, true); put16(run_color, true); }
    put16(checksum, false);
    flush();
    if (out_failed) { want_full = true; viewer_until = 0; }   // trame perdue : le PC n'écoute plus
}

bool mirror_take_full_request(void)
{
    if (!ready) return false;
    bool r = want_full;
    want_full = false;
    return r;
}

uint64_t mirror_keys(void)
{
    if (!ready) return 0;
    static int pending = 0;   // commande 'K' ou 'U' qui attend son index
    static char line[200]; static int line_len = -1;   // -1 : pas de ligne de réglage en cours
    static int text_left = -1;                         // 'T' : -1 pas de texte, 0 attend la longueur, >0 octets restants
    uint8_t buf[64];
    int n;
    while ((n = usb_serial_jtag_read_bytes(buf, sizeof(buf), 0)) > 0) {
        for (int i = 0; i < n; i++) {
            uint8_t b = buf[i];
            if (line_len >= 0) {
                if (b == '\n') { line[line_len] = 0; net_config_line(line); line_len = -1; }
                else if (b != '\r' && line_len < (int)sizeof(line) - 1) line[line_len++] = b;
                continue;
            }
            if (text_left == 0) { text_left = b ? b : -1; continue; }
            if (text_left > 0) {
                int next = (text_head + 1) % (int)sizeof(text_q);
                if (next != text_tail) { text_q[text_head] = b; text_head = next; }
                text_left--; if (text_left == 0) text_left = -1;
                continue;
            }
            if (b == 0x01) { line_len = 0; continue; }
            if (!pending && b == 'T') { text_left = 0; continue; }
            if (pending) {
                if (b < 64) {
                    if (pending == 'K') pc_keys |= 1ULL << b; else pc_keys &= ~(1ULL << b);
                }
                pending = 0;
            } else if (b == 'K' || b == 'U') {
                pending = b;
            } else if (b == 'R' || b == 'P') {
                // Seul l'écran miroir envoie 'P'/'R' : c'est lui qui active l'envoi de l'écran
                int64_t now = esp_timer_get_time();
                if (now > viewer_until || b == 'R') want_full = true;
                viewer_until = now + 3000000;
            }
        }
    }
    return pc_keys;
}

bool mirror_text_input(char *buffer, int size)
{
    mirror_keys();   // lit ce qui est arrivé du PC
    if (text_tail == text_head) return false;
    // Un caractère UTF-8 complet (1 à 4 octets)
    uint8_t c = text_q[text_tail];
    int n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
    int avail = (text_head - text_tail + (int)sizeof(text_q)) % (int)sizeof(text_q);
    if (avail < n) return false;
    if (n >= size) n = size - 1;
    for (int i = 0; i < n; i++) { buffer[i] = text_q[text_tail]; text_tail = (text_tail + 1) % (int)sizeof(text_q); }
    buffer[n] = 0;
    return true;
}
