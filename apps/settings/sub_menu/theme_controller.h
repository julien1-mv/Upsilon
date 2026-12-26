#ifndef SETTINGS_THEME_CONTROLLER_H
#define SETTINGS_THEME_CONTROLLER_H

/* Paramètres > Thème (calculatrice IA) : interrupteur « Thème sombre ».
 * Les deux thèmes sont deux programmes complets rangés côte à côte dans la flash ;
 * l'interrupteur choisit celui qui démarre puis redémarre la calculatrice (≈ 2 s).
 * Scripts, Wi-Fi et clé IA sont communs aux deux. */
#include <escher.h>

namespace Settings {

class ThemeController : public ViewController, public SimpleListViewDataSource, public SelectableTableViewDataSource {
public:
  ThemeController(Responder * parentResponder);
  const char * title() override;
  View * view() override { return &m_selectableTableView; }
  void didBecomeFirstResponder() override;
  bool handleEvent(Ion::Events::Event event) override;
  int numberOfRows() const override { return 1; }
  KDCoordinate cellHeight() override { return Metric::ParameterCellHeight; }
  HighlightCell * reusableCell(int index) override { return &m_cell; }
  int reusableCellCount() const override { return 1; }
  void willDisplayCellForIndex(HighlightCell * cell, int index) override;
private:
  MessageTableCellWithSwitch m_cell;
  SelectableTableView m_selectableTableView;
};

}

#endif
