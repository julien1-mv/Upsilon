#include "family_list_controller.h"
#include <apps/i18n.h>
#include "templates.h"
#include "history.h"

namespace Ia {

FamilyListController::FamilyListController(Responder * parentResponder, InputEventHandlerDelegate * inputEventHandlerDelegate, LayoutFieldDelegate * layoutFieldDelegate) :
  ViewController(parentResponder),
  m_tableView(this, this, this),
  m_answerController(this),
  m_inputController(this, inputEventHandlerDelegate, layoutFieldDelegate, &m_answerController),
  m_formController(this, inputEventHandlerDelegate, layoutFieldDelegate, &m_answerController),
  m_optionsController(this, &m_formController),
  m_historyController(this, &m_formController, &m_inputController)
{
}

const char * FamilyListController::title() {
  return I18n::translate(I18n::Message::IaChooseFamily);
}

StackViewController * FamilyListController::stack() {
  return static_cast<StackViewController *>(parentResponder());
}

void FamilyListController::didBecomeFirstResponder() {
  if (selectedRow() < 0) {
    selectCellAtLocation(0, 0);
  }
  Container::activeApp()->setFirstResponder(&m_tableView);
  if (pendingQuestion()[0]) {
    // Ouverte depuis Calculs (shift + EXE) : saisie libre déjà remplie
    selectCellAtLocation(0, k_freeInputFamily);
    m_inputController.setRequest(k_freeInputFamily, -1, pendingQuestion());
    clearPendingQuestion();
    stack()->push(&m_inputController);
  }
}

void FamilyListController::willDisplayCellForIndex(HighlightCell * cell, int index) {
  static_cast<MessageTableCellWithChevron<> *>(cell)->setMessage(familyAtIndex(index).name);
}

bool FamilyListController::handleEvent(Ion::Events::Event event) {
  if (event == Ion::Events::OK || event == Ion::Events::EXE || event == Ion::Events::Right) {
    int family = selectedRow();
    if (family == k_historyFamily) {
      stack()->push(&m_historyController);
    } else if (family == k_freeInputFamily) {
      m_inputController.setRequest(family, -1);
      stack()->push(&m_inputController);
    } else if (familyAtIndex(family).numberOfOptions > 0) {
      m_optionsController.setFamily(family);
      stack()->push(&m_optionsController);
    } else {
      m_formController.setTemplate(templateFor(family, -1), familyAtIndex(family).name);
      stack()->push(&m_formController);
    }
    return true;
  }
  return false;
}

}
