#ifndef APPS_PREFERENCES_PERSIST_H
#define APPS_PREFERENCES_PERSIST_H

/* Calculatrice IA : les réglages (langue, pays, angle, affichage, luminosité...) sont
 * gardés dans le fichier « parametres.prf » de la mémoire, sauvegardée en flash avec
 * les scripts. Ils survivent donc à un redémarrage et au changement de thème. */
namespace PreferencesPersist {
void load();          // au démarrage, avant la première appli
void saveIfChanged(); // après chaque événement (écrit seulement si quelque chose a changé)
}

#endif
