#pragma once
void net_init(void);
/* Ligne de réglage reçue du PC : « CLE=... », « MODELE=... » ou « WIFI=nom<TAB>mot de passe ». */
void net_config_line(const char *line);
/* Demande à la tâche réseau d'écrire la sauvegarde du stockage en flash. */
void net_post_storage_save(void);
#include <stdbool.h>
/* Demande à la tâche réseau de changer de thème (puis de redémarrer). */
void net_post_theme(bool dark);
