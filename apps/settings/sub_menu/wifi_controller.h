#ifndef SETTINGS_WIFI_CONTROLLER_H
#define SETTINGS_WIFI_CONTROLLER_H

/* Paramètres > Wi-Fi (calculatrice IA, carte ESP32-S3) :
 * liste des réseaux, saisie du mot de passe, état de la connexion. */
#include <escher.h>
#include "ion/src/simulator/esp32/hal.h"

namespace Settings {

/* Ligne de liste avec un texte à gauche et un texte plus petit à droite. */
class WifiTextCell : public HighlightCell {
public:
  WifiTextCell() : HighlightCell(), m_left{0}, m_right{0} {}
  void setTexts(const char * left, const char * right);
  void drawRect(KDContext * ctx, KDRect rect) const override;
private:
  char m_left[40];
  char m_right[40];
};

/* Saisie du mot de passe avec un clavier à l'écran : flèches pour choisir un caractère,
 * OK pour le taper, EXE pour se connecter. Les chiffres du clavier et le texte tapé sur le PC
 * (écran miroir, touche Inser) s'ajoutent aussi directement. */
class WifiPasswordController : public ViewController {
public:
  WifiPasswordController(Responder * parentResponder);
  const char * title() override;
  View * view() override { return &m_view; }
  void setNetwork(const char * ssid);
  void viewWillAppear() override;
  bool handleEvent(Ion::Events::Event event) override;
  constexpr static int k_columns = 10;
  constexpr static int k_charRows = 4;
  constexpr static int k_actions = 4;   // page, espace, effacer, valider
  constexpr static int k_pages = 3;
  static const char * charsOfRow(int page, int row);
private:
  class ContentView : public View {
  public:
    ContentView(WifiPasswordController * controller) : View(), m_controller(controller) {}
    void drawRect(KDContext * ctx, KDRect rect) const override;
    void reload() { markRectAsDirty(bounds()); }
  private:
    WifiPasswordController * m_controller;
  };
  friend class ContentView;
  void append(const char * text);
  void backspace();
  void connect();
  void leave();
  ContentView m_view;
  char m_ssid[33];
  char m_password[64];
  int m_page;      // 0 : minuscules, 1 : majuscules, 2 : symboles
  int m_row;       // 0..3 caractères, 4 : actions
  int m_column;
};

class WifiController : public ViewController, public SimpleListViewDataSource, public SelectableTableViewDataSource {
public:
  WifiController(Responder * parentResponder, InputEventHandlerDelegate * inputEventHandlerDelegate);
  const char * title() override;
  View * view() override { return &m_selectableTableView; }
  void didBecomeFirstResponder() override;
  void viewWillAppear() override;
  void viewDidDisappear() override;
  bool handleEvent(Ion::Events::Event event) override;
  int numberOfRows() const override { return 1 + m_numberOfNetworks; }
  KDCoordinate cellHeight() override { return Metric::ParameterCellHeight; }
  HighlightCell * reusableCell(int index) override { return &m_cells[index]; }
  int reusableCellCount() const override { return k_numberOfCells; }
  void willDisplayCellForIndex(HighlightCell * cell, int index) override;
  void tick();
private:
  class RefreshTimer : public Timer {
  public:
    RefreshTimer(WifiController * c) : Timer(1), m_controller(c) {}
  private:
    bool fire() override { m_controller->tick(); return true; }
    WifiController * m_controller;
  };
  StackViewController * stackController() const { return static_cast<StackViewController *>(parentResponder()); }
  constexpr static int k_numberOfCells = 8;
  constexpr static int k_maxNetworks = 16;
  WifiTextCell m_cells[k_numberOfCells];
  SelectableTableView m_selectableTableView;
  WifiPasswordController m_passwordController;
  RefreshTimer m_timer;
  hal_wifi_network_t m_networks[k_maxNetworks];
  int m_numberOfNetworks;
  bool m_scanPending;
  bool m_scanning;
  int m_lastStatus;
};

}

#endif
