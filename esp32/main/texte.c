/* Adaptation du texte UTF-8 aux polices de la NumWorks.
 * Les polices ne contiennent pas les lettres accentuées toutes faites (é, à, ç...) mais
 * des accents « combinants » qui se posent sur la lettre précédente : « é » s'écrit
 * donc « e » + U+0301. On convertit aussi quelques signes absents des polices. */
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "hal.h"

typedef struct { uint16_t cp; char base; uint16_t mark; } decomp_t;
static const decomp_t k_decomp[] = {
    {0xC0,'A',0x300},{0xC1,'A',0x301},{0xC2,'A',0x302},{0xC3,'A',0x303},{0xC4,'A',0x308},{0xC5,'A',0x30A},
    {0xC7,'C',0x327},{0xC8,'E',0x300},{0xC9,'E',0x301},{0xCA,'E',0x302},{0xCB,'E',0x308},
    {0xCC,'I',0x300},{0xCD,'I',0x301},{0xCE,'I',0x302},{0xCF,'I',0x308},{0xD1,'N',0x303},
    {0xD2,'O',0x300},{0xD3,'O',0x301},{0xD4,'O',0x302},{0xD5,'O',0x303},{0xD6,'O',0x308},
    {0xD9,'U',0x300},{0xDA,'U',0x301},{0xDB,'U',0x302},{0xDC,'U',0x308},{0xDD,'Y',0x301},
    {0xE0,'a',0x300},{0xE1,'a',0x301},{0xE2,'a',0x302},{0xE3,'a',0x303},{0xE4,'a',0x308},{0xE5,'a',0x30A},
    {0xE7,'c',0x327},{0xE8,'e',0x300},{0xE9,'e',0x301},{0xEA,'e',0x302},{0xEB,'e',0x308},
    {0xEC,'i',0x300},{0xED,'i',0x301},{0xEE,'i',0x302},{0xEF,'i',0x308},{0xF1,'n',0x303},
    {0xF2,'o',0x300},{0xF3,'o',0x301},{0xF4,'o',0x302},{0xF5,'o',0x303},{0xF6,'o',0x308},
    {0xF9,'u',0x300},{0xFA,'u',0x301},{0xFB,'u',0x302},{0xFC,'u',0x308},{0xFD,'y',0x301},{0xFF,'y',0x308},
    {0x150,'O',0x30B},{0x151,'o',0x30B},{0x170,'U',0x30B},{0x171,'u',0x30B},
};
typedef struct { uint32_t cp; const char *ascii; } subst_t;
static const subst_t k_subst[] = {
    {0xA0, " "}, {0x202F, " "}, {0x2009, " "}, {0x2002, " "}, {0x2003, " "},
    {0xB2, "^2"}, {0xB3, "^3"}, {0xB9, "^1"}, {0x2074, "^4"}, {0x207F, "^n"},
    {0x2212, "-"}, {0x2013, "-"}, {0x2014, "-"}, {0x2022, "-"}, {0xB7, "*"}, {0x22C5, "*"},
    {0x2018, "'"}, {0x2019, "'"}, {0x201C, "\""}, {0x201D, "\""}, {0xAB, "\""}, {0xBB, "\""},
    {0x153, "oe"}, {0x152, "OE"}, {0xF7, "/"}, {0x2032, "'"}, {0x2033, "''"},
    {0x2080, "0"}, {0x2081, "1"}, {0x2082, "2"}, {0x2083, "3"},
};

static int encode(uint32_t cp, char *o)
{
    if (cp < 0x80) { o[0] = cp; return 1; }
    if (cp < 0x800) { o[0] = 0xC0 | (cp >> 6); o[1] = 0x80 | (cp & 0x3F); return 2; }
    if (cp < 0x10000) { o[0] = 0xE0 | (cp >> 12); o[1] = 0x80 | ((cp >> 6) & 0x3F); o[2] = 0x80 | (cp & 0x3F); return 3; }
    o[0] = 0xF0 | (cp >> 18); o[1] = 0x80 | ((cp >> 12) & 0x3F); o[2] = 0x80 | ((cp >> 6) & 0x3F); o[3] = 0x80 | (cp & 0x3F); return 4;
}

size_t hal_text_for_display(const char *in, char *out, size_t size)
{
    size_t o = 0;
    const uint8_t *p = (const uint8_t *)in;
    while (*p && o + 8 < size) {
        uint32_t cp; int n;
        if (*p < 0x80) { cp = *p; n = 1; }
        else if ((*p >> 5) == 6 && p[1]) { cp = ((p[0] & 0x1F) << 6) | (p[1] & 0x3F); n = 2; }
        else if ((*p >> 4) == 14 && p[1] && p[2]) { cp = ((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F); n = 3; }
        else if ((*p >> 3) == 30 && p[1] && p[2] && p[3]) { cp = ((p[0] & 0x07) << 18) | ((p[1] & 0x3F) << 12) | ((p[2] & 0x3F) << 6) | (p[3] & 0x3F); n = 4; }
        else { p++; continue; }   // octet invalide : ignoré
        p += n;
        bool done = false;
        for (size_t i = 0; i < sizeof k_decomp / sizeof *k_decomp && !done; i++) {
            if (k_decomp[i].cp == cp) { out[o++] = k_decomp[i].base; o += encode(k_decomp[i].mark, out + o); done = true; }
        }
        for (size_t i = 0; i < sizeof k_subst / sizeof *k_subst && !done; i++) {
            if (k_subst[i].cp == cp) {
                size_t l = strlen(k_subst[i].ascii);
                memcpy(out + o, k_subst[i].ascii, l); o += l; done = true;
            }
        }
        if (!done) {
            if (cp == '\r') continue;
            o += encode(cp, out + o);
        }
    }
    out[o] = 0;
    return o;
}

/* Version pratique pour les textes fixes de l'interface (8 tampons tournants). */
const char *hal_ui(const char *in)
{
    static char bufs[8][160];
    static int next = 0;
    char *b = bufs[next];
    next = (next + 1) % 8;
    hal_text_for_display(in, b, sizeof bufs[0]);
    return b;
}
