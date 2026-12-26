#include "answer_controller.h"
#include <apps/global_preferences.h>
#include <apps/i18n.h>
#include "ion/src/simulator/esp32/hal.h"
#include <escher/palette.h>
#include <escher/timer_manager.h>
#include <ion/unicode/utf8_decoder.h>
#include <ion/timing.h>
#include <string.h>
#include <stdio.h>

namespace Ia {

static constexpr KDCoordinate k_headerHeight = 26;
static const KDFont * k_font = KDFont::SmallFont;

/* ---------- Vue ---------- */

AnswerController::ContentView::ContentView() :
  View(),
  m_header{0},
  m_text(nullptr),
  m_numberOfLines(0),
  m_firstLine(0),
  m_waitingDots(-1)
{
}

void AnswerController::ContentView::setHeader(const char * expression) {
  hal_text_for_display(expression, m_header, sizeof(m_header));
}

void AnswerController::ContentView::setText(const char * text, bool keepScroll) {
  m_text = text;
  m_waitingDots = -1;
  if (!keepScroll) { m_firstLine = 0; }
  wrap();
  markRectAsDirty(bounds());
}

/* Coupe le texte en lignes qui tiennent dans la largeur de l'écran,
 * de préférence entre deux mots. La police est à chasse fixe. */
void AnswerController::ContentView::wrap() {
  m_numberOfLines = 0;
  if (!m_text) return;
  KDCoordinate width = bounds().width() > 0 ? bounds().width() : Ion::Display::Width;
  int maxChars = (width - 2 * Metric::CommonLeftMargin) / k_font->glyphSize().width();
  const char * p = m_text;
  while (*p && m_numberOfLines < k_maxLines) {
    const char * start = p;
    const char * lastSpace = nullptr;
    int count = 0;
    UTF8Decoder dec(p);
    const char * cur = p;
    const char * end = nullptr;
    while (true) {
      CodePoint c = dec.nextCodePoint();
      const char * next = dec.stringPosition();
      if (c == UCodePointNull) { end = cur; p = cur; break; }
      if (c == '\n') { end = cur; p = next; break; }
      if (count == maxChars) {
        if (lastSpace) { end = lastSpace; p = lastSpace + 1; }
        else { end = cur; p = cur; }
        break;
      }
      if (c == ' ') lastSpace = cur;
      count++;
      cur = next;
    }
    m_lineStart[m_numberOfLines] = start;
    m_lineEnd[m_numberOfLines] = end;
    m_numberOfLines++;
  }
}

int AnswerController::ContentView::visibleLines() const {
  return (bounds().height() - k_headerHeight - 4) / k_font->glyphSize().height();
}

bool AnswerController::ContentView::scroll(int delta) {
  int maxFirst = m_numberOfLines - visibleLines();
  if (maxFirst < 0) maxFirst = 0;
  int f = m_firstLine + delta;
  if (f < 0) f = 0;
  if (f > maxFirst) f = maxFirst;
  if (f == m_firstLine) return false;
  m_firstLine = f;
  markRectAsDirty(bounds());
  return true;
}

void AnswerController::ContentView::drawRect(KDContext * ctx, KDRect rect) const {
  KDCoordinate w = bounds().width();
  ctx->fillRect(bounds(), Palette::BackgroundHard);
  // En-tête : l'expression envoyée
  ctx->fillRect(KDRect(0, 0, w, k_headerHeight), Palette::BackgroundApps);
  ctx->fillRect(KDRect(0, k_headerHeight - 1, w, 1), Palette::ListCellBorder);
  ctx->drawString(m_header, KDPoint(Metric::CommonLeftMargin, (k_headerHeight - k_font->glyphSize().height()) / 2), k_font, Palette::SecondaryText, Palette::BackgroundApps);
  KDCoordinate lh = k_font->glyphSize().height();
  if (m_waitingDots >= 0) {
    char msg[48];
    // Le minuteur tourne toutes les ~300 ms : on affiche aussi les secondes écoulées
    snprintf(msg, sizeof(msg), "%s%.*s  %d s", I18n::translate(I18n::Message::IaThinking), m_waitingDots % 4, "...", m_waitingDots);
    ctx->drawString(msg, KDPoint(Metric::CommonLeftMargin, k_headerHeight + 30), KDFont::LargeFont, Palette::PrimaryText, Palette::BackgroundHard);
    return;
  }
  int n = visibleLines();
  for (int i = 0; i < n && m_firstLine + i < m_numberOfLines; i++) {
    int l = m_firstLine + i;
    const char * s = m_lineStart[l];
    int len = m_lineEnd[l] - s;
    const char * resultat = I18n::translate(I18n::Message::IaResultWord);
    bool result = strncmp(s, resultat, strlen(resultat)) == 0;
    ctx->drawString(s, KDPoint(Metric::CommonLeftMargin, k_headerHeight + 4 + i * lh), k_font,
                    result ? Palette::AccentText : Palette::PrimaryText, Palette::BackgroundHard, len);
  }
  // Indicateur de défilement
  if (m_numberOfLines > n) {
    KDCoordinate trackTop = k_headerHeight + 4, trackH = bounds().height() - trackTop - 4;
    KDCoordinate barH = trackH * n / m_numberOfLines;
    KDCoordinate barY = trackTop + trackH * m_firstLine / m_numberOfLines;
    ctx->fillRect(KDRect(w - 4, trackTop, 2, trackH), Palette::ListCellBorder);
    ctx->fillRect(KDRect(w - 4, barY, 2, barH < 6 ? 6 : barH), Palette::AccentText);
  }
}

/* ---------- Contrôleur ---------- */

AnswerController::AnswerController(Responder * parentResponder) :
  ViewController(parentResponder),
  m_timer(this),
  m_title{0},
  m_waiting(false),
  m_dots(0)
{
}

void AnswerController::ask(const char * title, const char * expression, const char * prompt) {
  strlcpy(m_title, title, sizeof(m_title));
  char header[96];
  snprintf(header, sizeof(header), "%s : %s", title, expression);
  m_view.setHeader(header);
  m_dots = 0;
  m_shownLength = 0;
  m_start = Ion::Timing::millis();
  m_waiting = true;
  m_view.setWaiting(0);
  // Langue de la réponse = langue choisie dans Paramètres
  hal_ai_set_language(I18n::LanguageISO6391Codes[(int)GlobalPreferences::sharedGlobalPreferences()->language()],
                      I18n::translate(I18n::Message::IaResultWord));
  int r = hal_ai_request(prompt);
  if (r < 0) {
    m_waiting = false;
    I18n::Message m = r == HAL_AI_ERR_NOKEY ? I18n::Message::IaNoKey
                    : r == HAL_AI_ERR_NOWIFI ? I18n::Message::IaNoWifi : I18n::Message::IaBusy;
    m_view.setText(I18n::translate(m));
  }
}

void AnswerController::viewWillAppear() {
  ViewController::viewWillAppear();
  TimerManager::AddTimer(&m_timer);
}

void AnswerController::viewDidDisappear() {
  TimerManager::RemoveTimer(&m_timer);
  ViewController::viewDidDisappear();
}

void AnswerController::tick() {
  if (!m_waiting) return;
  int s = hal_ai_state();
  if (s == HAL_AI_DONE || s == HAL_AI_ERROR) {
    m_waiting = false;
    m_view.setText(hal_ai_result(), m_shownLength > 0);
  } else if (hal_ai_partial_length() > m_shownLength) {
    // La réponse arrive : on l'affiche au fur et à mesure (la vue garde sa position de défilement)
    m_shownLength = hal_ai_partial_length();
    m_view.setText(hal_ai_result(), true);
  } else if (m_shownLength == 0) {
    int seconds = (int)((Ion::Timing::millis() - m_start) / 1000);
    if (seconds != m_dots) { m_dots = seconds; m_view.setWaiting(seconds); }
  }
}

bool AnswerController::handleEvent(Ion::Events::Event event) {
  if (event == Ion::Events::Down) { m_view.scroll(1); return true; }
  if (event == Ion::Events::Up) { m_view.scroll(-1); return true; }
  if (event == Ion::Events::Right) { m_view.scroll(8); return true; }
  if (event == Ion::Events::Left || event == Ion::Events::Back || event == Ion::Events::OK || event == Ion::Events::EXE) {
    static_cast<StackViewController *>(parentResponder())->pop();
    return true;
  }
  return false;
}

}
