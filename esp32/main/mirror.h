#pragma once
#include <stdint.h>
#include <stdbool.h>

void mirror_init(void);
/* Envoie au PC la zone (x, y, w, h) de l'image en RAM (même format que hal_lcd_push). */
void mirror_send(int x, int y, int w, int h, const uint16_t *first, int stride);
/* Vrai si le PC (ou une trame perdue) demande de renvoyer tout l'écran. */
bool mirror_take_full_request(void);
/* Touches NumWorks pressées sur le clavier du PC (même format que hal_keyboard_state). */
uint64_t mirror_keys(void);
/* Prochain caractère tapé en mode texte sur le PC (voir hal_text_input). */
bool mirror_text_input(char *buffer, int size);
