#pragma once
void net_init(void);
/* Ligne de réglage reçue du PC : « CLE=... », « MODELE=... » ou « WIFI=nom<TAB>mot de passe ». */
void net_config_line(const char *line);
