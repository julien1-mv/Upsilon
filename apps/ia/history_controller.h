#ifndef IA_HISTORY_CONTROLLER_H
#define IA_HISTORY_CONTROLLER_H

#include <escher.h>
#include "history.h"

namespace Ia {

class FormController;
class InputController;

/* Historique : les dernières questions. OK rouvre la question sur son formulaire
 * (déjà rempli) pour la modifier et la renvoyer ; ⌫ l'efface. */
class HistoryController : public ViewController {
public:
  HistoryController(Responder * parentResponder, FormController * form, InputController * input);
  const char * title() override;
  View * view() override { return &m_view; }
  void viewWillAppear() override;
  bool handleEvent(Ion::Events::Event event) override;
private:
  class ContentView : public View {
  public:
    ContentView(HistoryController * c) : View(), m_controller(c) {}
    void drawRect(KDContext * ctx, KDRect rect) const override;
    void reload() { markRectAsDirty(bounds()); }
  private:
    HistoryController * m_controller;
  };
  StackViewController * stack() { return static_cast<StackViewController *>(parentResponder()); }
  void reload();
  int visibleRows() const;
  ContentView m_view;
  FormController * m_form;
  InputController * m_input;
  int m_count;
  int m_selected;
  int m_first;
  // Copie des entrées affichées
  char m_ids[k_maxHistory][8];
  char m_equations[k_maxHistory][80];
};

}

#endif
