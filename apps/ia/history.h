#ifndef IA_HISTORY_H
#define IA_HISTORY_H

#include "templates.h"

namespace Ia {

/* Historique des questions, gardé dans la mémoire de la calculatrice (fichier
 * « ia_historique.iah », sauvegardé avec les scripts) : on peut rouvrir une
 * question sur son formulaire déjà rempli, la modifier et la renvoyer. */
constexpr int k_maxHistory = 12;
constexpr const char * k_freeInputId = "free";

void historyAdd(const char * templateId, const char * equation, const FormValues * values, int numberOfCells);
int historyCount();
// Lit l'entrée n (0 = la plus récente). values peut être nul.
bool historyEntry(int index, char * id, int idSize, char * equation, int equationSize, FormValues * values);
void historyRemove(int index);

/* Question envoyée depuis une autre appli (Calculs : shift + EXE) : l'appli IA
 * s'ouvre sur la saisie libre déjà remplie. */
void setPendingQuestion(const char * text);
const char * pendingQuestion();
void clearPendingQuestion();
// Demande d'ouverture de l'appli IA, faite par le conteneur après l'événement en cours
void requestOpenIa();
bool takeOpenIaRequest();

}

#endif
