#include "theme_controller.h"
#include <apps/i18n.h>
#include "ion/src/simulator/esp32/hal.h"

namespace Settings {

ThemeController::ThemeController(Responder * parentResponder) :
  ViewController(parentResponder),
  m_cell(I18n::Message::DarkThemeSwitch, KDFont::LargeFont),
  m_selectableTableView(this, this, this)
{
}

const char * ThemeController::title() { return I18n::translate(I18n::Message::ThemeSettings); }

void ThemeController::didBecomeFirstResponder() {
  if (selectedRow() < 0) { selectCellAtLocation(0, 0); }
  m_selectableTableView.reloadData();
  Container::activeApp()->setFirstResponder(&m_selectableTableView);
}

bool ThemeController::handleEvent(Ion::Events::Event event) {
  if (event == Ion::Events::OK || event == Ion::Events::EXE || event == Ion::Events::Right) {
    bool dark = !hal_theme_is_dark();
    if (!hal_theme_available(dark)) {
      Container::activeApp()->displayWarning(I18n::Message::ThemeMissing1, I18n::Message::ThemeMissing2);
      return true;
    }
    // L'interrupteur bascule tout de suite, puis la calculatrice redémarre sur l'autre thème
    static_cast<SwitchView *>(m_cell.accessoryView())->setState(dark);
    hal_theme_set_dark(dark);
    return true;
  }
  if (event == Ion::Events::Left) {
    static_cast<StackViewController *>(parentResponder())->pop();
    return true;
  }
  return false;
}

void ThemeController::willDisplayCellForIndex(HighlightCell * cell, int index) {
  static_cast<SwitchView *>(m_cell.accessoryView())->setState(hal_theme_is_dark());
}

}
