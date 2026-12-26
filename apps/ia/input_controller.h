#ifndef IA_INPUT_CONTROLLER_H
#define IA_INPUT_CONTROLLER_H

#include <escher.h>
#include "answer_controller.h"

namespace Ia {

/* Troisième écran : saisie de l'expression avec l'éditeur NumWorks (fractions,
 * puissances, racines, boîte à outils), puis envoi à l'IA avec EXE. */
class InputController : public ViewController, public LayoutFieldDelegate {
public:
  InputController(Responder * parentResponder, InputEventHandlerDelegate * inputEventHandlerDelegate, LayoutFieldDelegate * appDelegate, AnswerController * answerController);
  void setRequest(int family, int option, const char * prefill = nullptr);
  const char * title() override;
  DisplayParameter displayParameter() override { return DisplayParameter::DoNotShowOwnTitle; }
  View * view() override { return &m_view; }
  void didBecomeFirstResponder() override;
  bool handleEvent(Ion::Events::Event event) override;
  // LayoutFieldDelegate
  bool layoutFieldShouldFinishEditing(LayoutField * layoutField, Ion::Events::Event event) override;
  bool layoutFieldDidReceiveEvent(LayoutField * layoutField, Ion::Events::Event event) override;
  bool layoutFieldDidFinishEditing(LayoutField * layoutField, Poincare::Layout layout, Ion::Events::Event event) override;
  bool layoutFieldDidAbortEditing(LayoutField * layoutField) override;
  void layoutFieldDidChangeSize(LayoutField * layoutField) override;
  Poincare::Context * context() const override;
private:
  class ContentView : public View {
  public:
    ContentView(Responder * parentResponder, InputEventHandlerDelegate * inputEventHandlerDelegate, LayoutFieldDelegate * delegate);
    void setRequest(I18n::Message message) { m_request = message; markRectAsDirty(bounds()); }
    LayoutField * layoutField() { return &m_layoutField; }
    void drawRect(KDContext * ctx, KDRect rect) const override;
  private:
    int numberOfSubviews() const override { return 1; }
    View * subviewAtIndex(int index) override { return &m_layoutField; }
    void layoutSubviews(bool force = false) override;
    LayoutField m_layoutField;
    I18n::Message m_request;
  };
  StackViewController * stack() { return static_cast<StackViewController *>(parentResponder()); }
  ContentView m_view;
  LayoutFieldDelegate * m_appDelegate;
  AnswerController * m_answerController;
  char m_prefill[160];
  int m_family;
  int m_option;
};

}

#endif
