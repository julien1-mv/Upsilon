#include "history_controller.h"
#include "form_controller.h"
#include "input_controller.h"
#include "families.h"
#include "ion/src/simulator/esp32/hal.h"
#include <apps/i18n.h>
#include <escher/palette.h>
#include <string.h>

namespace Ia {

static constexpr KDCoordinate k_rowHeight = 38;

HistoryController::HistoryController(Responder * parentResponder, FormController * form, InputController * input) :
  ViewController(parentResponder),
  m_view(this),
  m_form(form),
  m_input(input),
  m_count(0),
  m_selected(0),
  m_first(0)
{
}

const char * HistoryController::title() {
  return I18n::translate(I18n::Message::IaHistory);
}

void HistoryController::reload() {
  m_count = historyCount();
  for (int i = 0; i < m_count; i++) {
    historyEntry(i, m_ids[i], sizeof(m_ids[i]), m_equations[i], sizeof(m_equations[i]), nullptr);
  }
  if (m_selected >= m_count) m_selected = m_count > 0 ? m_count - 1 : 0;
  m_view.reload();
}

void HistoryController::viewWillAppear() {
  ViewController::viewWillAppear();
  reload();
}

int HistoryController::visibleRows() const {
  int n = m_view.bounds().height() / k_rowHeight;
  return n > 0 ? n : 1;
}

void HistoryController::ContentView::drawRect(KDContext * ctx, KDRect rect) const {
  HistoryController * c = m_controller;
  KDCoordinate w = bounds().width();
  ctx->fillRect(bounds(), Palette::BackgroundApps);
  if (c->m_count == 0) {
    ctx->drawString(I18n::translate(I18n::Message::IaHistoryEmpty), KDPoint(Metric::CommonLeftMargin, 20), KDFont::SmallFont, Palette::SecondaryText, Palette::BackgroundApps);
    return;
  }
  int n = c->visibleRows();
  for (int i = 0; i < n && c->m_first + i < c->m_count; i++) {
    int k = c->m_first + i;
    bool sel = k == c->m_selected;
    KDColor bg = sel ? Palette::ListCellBackgroundSelected : Palette::ListCellBackground;
    KDCoordinate y = i * k_rowHeight;
    ctx->fillRect(KDRect(0, y, w, k_rowHeight), bg);
    ctx->fillRect(KDRect(0, y + k_rowHeight - 1, w, 1), Palette::ListCellBorder);
    // Type de calcul (petit) puis l'équation
    const TemplateDef * t = templateWithId(c->m_ids[k]);
    I18n::Message m = t ? t->title : I18n::Message::IaFreeInput;
    ctx->drawString(I18n::translate(m), KDPoint(Metric::CommonLeftMargin, y + 3), KDFont::SmallFont, Palette::SecondaryText, bg);
    char line[80];
    hal_text_for_display(c->m_equations[k], line, sizeof(line));
    int maxChars = (w - 2 * Metric::CommonLeftMargin) / KDFont::LargeFont->glyphSize().width();
    ctx->drawString(line, KDPoint(Metric::CommonLeftMargin, y + 17), KDFont::LargeFont, sel ? Palette::AccentText : Palette::PrimaryText, bg, maxChars);
  }
}

bool HistoryController::handleEvent(Ion::Events::Event event) {
  if (event == Ion::Events::Up || event == Ion::Events::Down) {
    if (m_count == 0) return true;
    m_selected += event == Ion::Events::Down ? 1 : -1;
    if (m_selected < 0) m_selected = 0;
    if (m_selected >= m_count) m_selected = m_count - 1;
    if (m_selected < m_first) m_first = m_selected;
    if (m_selected >= m_first + visibleRows()) m_first = m_selected - visibleRows() + 1;
    m_view.reload();
    return true;
  }
  if ((event == Ion::Events::OK || event == Ion::Events::EXE || event == Ion::Events::Right) && m_count > 0) {
    static FormValues values;
    char id[8], equation[160];
    if (!historyEntry(m_selected, id, sizeof(id), equation, sizeof(equation), &values)) return true;
    const TemplateDef * t = templateWithId(id);
    if (t) {
      m_form->setTemplate(t, familyNameForTemplate(t), &values);
      stack()->push(m_form);
    } else {
      m_input->setRequest(k_freeInputFamily, -1, equation);
      stack()->push(m_input);
    }
    return true;
  }
  if ((event == Ion::Events::Backspace || event == Ion::Events::Clear) && m_count > 0) {
    historyRemove(m_selected);
    reload();
    return true;
  }
  if (event == Ion::Events::Left || event == Ion::Events::Back) {
    stack()->pop();
    return true;
  }
  return false;
}

}
