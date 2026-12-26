#ifndef SETTINGS_DATE_WHEEL_CONTROLLER_H
#define SETTINGS_DATE_WHEEL_CONTROLLER_H

/* Réglage de la date ou de l'heure avec trois roues (calculatrice IA) :
 * gauche/droite pour changer de roue, haut/bas pour faire défiler,
 * chiffres pour taper directement, OK/EXE pour valider, retour pour annuler. */
#include <escher.h>

namespace Settings {

class DateWheelController : public ViewController {
public:
  DateWheelController(Responder * parentResponder);
  void setMode(bool date) { m_date = date; }
  const char * title() override;
  View * view() override { return &m_view; }
  DisplayParameter displayParameter() override { return DisplayParameter::DoNotShowOwnTitle; }
  void viewWillAppear() override;
  bool handleEvent(Ion::Events::Event event) override;
private:
  class ContentView : public View {
  public:
    ContentView(DateWheelController * c) : View(), m_controller(c) {}
    void drawRect(KDContext * ctx, KDRect rect) const override;
    void reload() { markRectAsDirty(bounds()); }
  private:
    DateWheelController * m_controller;
  };
  friend class ContentView;
  int minOf(int wheel) const;
  int maxOf(int wheel) const;
  void clampDay();
  void change(int delta);
  ContentView m_view;
  bool m_date;          // vrai : jour / mois / année, faux : heure / minute / seconde
  int m_values[3];
  int m_selected;
  int m_typed;          // chiffres tapés sur la roue sélectionnée (-1 : aucun)
};

}

#endif
