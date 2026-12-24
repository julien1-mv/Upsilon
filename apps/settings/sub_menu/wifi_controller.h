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

class WifiPasswordController : public ViewController, public TextFieldDelegate {
public:
  WifiPasswordController(Responder * parentResponder, InputEventHandlerDelegate * inputEventHandlerDelegate);
  const char * title() override;
  View * view() override { return &m_view; }
  void setNetwork(const char * ssid);
  void didBecomeFirstResponder() override;
  bool handleEvent(Ion::Events::Event event) override;
  bool textFieldShouldFinishEditing(TextField * textField, Ion::Events::Event event) override;
  bool textFieldDidReceiveEvent(TextField * textField, Ion::Events::Event event) override;
  bool textFieldDidFinishEditing(TextField * textField, const char * text, Ion::Events::Event event) override;
  bool textFieldDidAbortEditing(TextField * textField) override;
private:
  class ContentView : public View {
  public:
    ContentView(WifiPasswordController * controller, InputEventHandlerDelegate * inputEventHandlerDelegate);
    void drawRect(KDContext * ctx, KDRect rect) const override;
    TextField * textField() { return &m_textField; }
    void setSsid(const char * ssid);
    void setLetters(bool letters) { m_letters = letters; markRectAsDirty(KDRect(0, 0, bounds().width(), 58)); }
  private:
    int numberOfSubviews() const override { return 1; }
    View * subviewAtIndex(int index) override { return &m_textField; }
    void layoutSubviews(bool force = false) override;
    TextField m_textField;
    char m_buffer[65];
    char m_ssid[33];
    bool m_letters;
  };
  void setLetters(bool letters);
  ContentView m_view;
  bool m_letters;
  char m_ssid[33];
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
