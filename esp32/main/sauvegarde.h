#pragma once
#include <stddef.h>
/* Sauvegarde du stockage d'Upsilon en flash (voir sauvegarde.c). */
void sauvegarde_init(void);      // tâche principale, avant le lancement d'Upsilon
void sauvegarde_tick(void);      // boucle d'Upsilon
void sauvegarde_ecrire(void);
void sauvegarde_forcer(void);    // boucle d'Upsilon : sauvegarde tout de suite    // tâche réseau
void hal_storage_attach(char *buffer, size_t size);
