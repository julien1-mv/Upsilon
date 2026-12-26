#ifndef IA_ANSWER_CONTROLLER_H
#define IA_ANSWER_CONTROLLER_H

#include <escher.h>
#include <poincare/layout.h>
#include <apps/i18n.h>

namespace Ia {

/* Quatrième écran : attente puis affichage de la réponse de l'IA,
 * coupée en lignes et défilable avec les flèches haut/bas. */
class AnswerController : public ViewController {
public:
  AnswerController(Responder * parentResponder);
  void ask(const char * title, const char * expression, const char * prompt);
  // Actions rapides (touches 1 à 4) : suite de la même question
  void followUp(int action);
  void copyResult();
  const char * title() override { return m_title; }
  DisplayParameter displayParameter() override { return DisplayParameter::WantsMaximumSpace; }
  View * view() override { return &m_view; }
  void viewWillAppear() override;
  void viewDidDisappear() override;
  bool handleEvent(Ion::Events::Event event) override;
  void tick();
private:
  class PollTimer : public Timer {
  public:
    PollTimer(AnswerController * c) : Timer(1), m_controller(c) {}
  private:
    bool fire() override { m_controller->tick(); return true; }
    AnswerController * m_controller;
  };
  class ContentView : public View {
  public:
    ContentView();
    void setHeader(const char * expression);
    void setText(const char * text, bool keepScroll = false);   // le texte doit rester valide (tampon de la couche réseau)
    void setWaiting(int dots) { m_waitingDots = dots; markRectAsDirty(bounds()); }
    // Bas de l'écran une fois la réponse arrivée : joli résultat + actions rapides
    void setFinished(bool finished, Poincare::Layout result, I18n::Message copyMessage);
    bool scroll(int delta);
    void drawRect(KDContext * ctx, KDRect rect) const override;
  private:
    void wrap();
    int visibleLines() const;
    constexpr static int k_maxLines = 400;
    char m_header[128];
    const char * m_text;
    const char * m_lineStart[k_maxLines];
    const char * m_lineEnd[k_maxLines];
    int m_numberOfLines;
    int m_firstLine;
    int m_waitingDots;
    bool m_finished;
    Poincare::Layout m_result;
    I18n::Message m_copyMessage;
    KDCoordinate bottomHeight() const;
  };
  void finish(I18n::Message copyMessage = I18n::Message::IaCopyHint);
  ContentView m_view;
  PollTimer m_timer;
  char m_title[40];
  bool m_waiting;
  int m_dots;
  uint64_t m_start;
  int m_shownLength;
  char m_resultText[200];   // résultat final (pour copier)
};

}

#endif
