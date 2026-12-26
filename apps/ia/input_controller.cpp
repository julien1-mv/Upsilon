#include "input_controller.h"
#include "ion/src/simulator/esp32/hal.h"
#include "families.h"
#include "history.h"
#include "templates.h"
#include <apps/i18n.h>
#include <escher/palette.h>
#include <string.h>
#include <stdio.h>
#include "../shared/expression_field_delegate_app.h"

namespace Ia {

static constexpr KDCoordinate k_fieldTop = 44;
static constexpr KDCoordinate k_fieldHeight = 70;

InputController::ContentView::ContentView(Responder * parentResponder, InputEventHandlerDelegate * inputEventHandlerDelegate, LayoutFieldDelegate * delegate) :
  View(),
  m_layoutField(parentResponder, inputEventHandlerDelegate, delegate),
  m_request((I18n::Message)0)
{
}

void InputController::ContentView::drawRect(KDContext * ctx, KDRect rect) const {
  KDCoordinate w = bounds().width();
  ctx->fillRect(bounds(), Palette::BackgroundApps);
  ctx->drawString(I18n::translate(m_request), KDPoint(Metric::CommonLeftMargin, 14), KDFont::LargeFont, Palette::PrimaryText, Palette::BackgroundApps);
  // Cadre de saisie
  ctx->fillRect(KDRect(Metric::CommonLeftMargin - 1, k_fieldTop - 1, w - 2 * Metric::CommonLeftMargin + 2, k_fieldHeight + 2), Palette::ListCellBorder);
  ctx->fillRect(KDRect(Metric::CommonLeftMargin, k_fieldTop, w - 2 * Metric::CommonLeftMargin, k_fieldHeight), Palette::BackgroundHard);
  ctx->drawString(I18n::translate(I18n::Message::IaHintSend), KDPoint(Metric::CommonLeftMargin, k_fieldTop + k_fieldHeight + 12), KDFont::SmallFont, Palette::SecondaryText, Palette::BackgroundApps);
  ctx->drawString(I18n::translate(I18n::Message::IaHintToolbox), KDPoint(Metric::CommonLeftMargin, k_fieldTop + k_fieldHeight + 30), KDFont::SmallFont, Palette::SecondaryText, Palette::BackgroundApps);
}

void InputController::ContentView::layoutSubviews(bool force) {
  KDCoordinate w = bounds().width();
  m_layoutField.setFrame(KDRect(Metric::CommonLeftMargin + 4, k_fieldTop + 4, w - 2 * Metric::CommonLeftMargin - 8, k_fieldHeight - 8), force);
}

InputController::InputController(Responder * parentResponder, InputEventHandlerDelegate * inputEventHandlerDelegate, LayoutFieldDelegate * appDelegate, AnswerController * answerController) :
  ViewController(parentResponder),
  m_view(this, inputEventHandlerDelegate, this),
  m_appDelegate(appDelegate),
  m_answerController(answerController),
  m_prefill{0},
  m_family(0),
  m_option(-1)
{
}

Poincare::Context * InputController::context() const {
  return static_cast<Shared::ExpressionFieldDelegateApp *>(Container::activeApp())->localContext();
}

void InputController::setRequest(int family, int option, const char * prefill) {
  m_family = family;
  m_option = option;
  const Family & f = familyAtIndex(family);
  m_view.setRequest(option >= 0 ? f.options[option] : f.name);
  m_view.layoutField()->clearLayout();
  strlcpy(m_prefill, prefill ? prefill : "", sizeof(m_prefill));
}

const char * InputController::title() {
  return I18n::translate(familyAtIndex(m_family).name);
}

void InputController::didBecomeFirstResponder() {
  m_view.layoutField()->setEditing(true);
  if (m_prefill[0]) {
    // Question rouverte depuis l'historique ou envoyée depuis Calculs
    m_view.layoutField()->handleEventWithText(m_prefill, false, true);
    m_prefill[0] = 0;
  }
  Container::activeApp()->setFirstResponder(m_view.layoutField());
}

bool InputController::handleEvent(Ion::Events::Event event) {
  if (event == Ion::Events::Back) {
    stack()->pop();
    return true;
  }
  return false;
}

bool InputController::layoutFieldShouldFinishEditing(LayoutField * layoutField, Ion::Events::Event event) {
  return m_appDelegate->layoutFieldShouldFinishEditing(layoutField, event);
}

bool InputController::layoutFieldDidReceiveEvent(LayoutField * layoutField, Ion::Events::Event event) {
  // x,n,t tape toujours « x » (pas de cycle x -> n -> t -> θ comme dans les autres apps)
  if (event == Ion::Events::XNT) {
    if (!layoutField->isEditing()) { layoutField->setEditing(true); }
    return layoutField->handleEventWithText("x");
  }
  return m_appDelegate->layoutFieldDidReceiveEvent(layoutField, event);
}

bool InputController::layoutFieldDidFinishEditing(LayoutField * layoutField, Poincare::Layout layout, Ion::Events::Event event) {
  // L'expression a déjà été vérifiée (analysable) par l'application.
  char expression[512];
  int n = layout.serializeParsedExpression(expression, sizeof(expression), context());
  if (n <= 0) {
    layout.serializeForParsing(expression, sizeof(expression));
  }
  cleanSerialization(expression);
  const Family & f = familyAtIndex(m_family);
  char prompt[1024];
  snprintf(prompt, sizeof(prompt),
           "Here is a maths question typed on the calculator (NumWorks syntax): %s\n"
           "Work out what is asked (solve, simplify, compute...) step by step.",
           expression);
  historyAdd(k_freeInputId, expression, nullptr, 0);
  m_answerController->ask(I18n::translate(f.name), expression, prompt);
  stack()->push(m_answerController);
  return true;
}

bool InputController::layoutFieldDidAbortEditing(LayoutField * layoutField) {
  stack()->pop();
  return true;
}

void InputController::layoutFieldDidChangeSize(LayoutField * layoutField) {
}

}
