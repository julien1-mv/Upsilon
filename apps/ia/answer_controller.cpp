#include "answer_controller.h"
#include <apps/global_preferences.h>
#include <apps/i18n.h>
#include "ion/src/simulator/esp32/hal.h"
#include "templates.h"
#include <escher/palette.h>
#include <escher/timer_manager.h>
#include <ion/unicode/utf8_decoder.h>
#include <ion/timing.h>
#include <string.h>
#include <escher/clipboard.h>
#include <poincare/expression.h>
#include <poincare/preferences.h>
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
  m_waitingDots(-1),
  m_finished(false),
  m_copyMessage(I18n::Message::IaCopyHint)
{
}

static constexpr KDCoordinate k_actionsHeight = 30;
static constexpr KDCoordinate k_maxResultHeight = 64;

void AnswerController::ContentView::setFinished(bool finished, Poincare::Layout result, I18n::Message copyMessage) {
  m_finished = finished;
  m_result = result;
  m_copyMessage = copyMessage;
  wrap();
  markRectAsDirty(bounds());
}

KDCoordinate AnswerController::ContentView::bottomHeight() const {
  if (!m_finished) return 0;
  KDCoordinate h = k_actionsHeight;
  if (!m_result.isUninitialized()) {
    KDCoordinate rh = m_result.layoutSize().height() + 10;
    h += rh > k_maxResultHeight ? k_maxResultHeight : rh;
  }
  return h;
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
  return (bounds().height() - k_headerHeight - 4 - bottomHeight()) / k_font->glyphSize().height();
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
  // Bas : joli résultat puis actions rapides
  if (m_finished) {
    KDCoordinate h = bounds().height();
    KDCoordinate top = h - bottomHeight();
    ctx->fillRect(KDRect(0, top, w, h - top), Palette::BackgroundApps);
    ctx->fillRect(KDRect(0, top, w, 1), Palette::ListCellBorder);
    KDCoordinate y = top + 1;
    if (!m_result.isUninitialized()) {
      KDSize rs = m_result.layoutSize();
      KDCoordinate rh = bottomHeight() - k_actionsHeight;
      KDCoordinate rx = rs.width() < w - 2 * Metric::CommonLeftMargin ? (w - rs.width()) / 2 : Metric::CommonLeftMargin;
      ctx->fillRect(KDRect(0, y, w, rh - 1), Palette::BackgroundHard);
      Poincare::Layout r = m_result;
      r.draw(ctx, KDPoint(rx, y + (rh - rs.height()) / 2), Palette::AccentText, Palette::BackgroundHard);
      y += rh - 1;
      ctx->fillRect(KDRect(0, y, w, 1), Palette::ListCellBorder);
    }
    ctx->drawString(I18n::translate(I18n::Message::IaQuickActions), KDPoint(Metric::CommonLeftMargin, y + 2), KDFont::SmallFont, Palette::SecondaryText, Palette::BackgroundApps);
    ctx->drawString(I18n::translate(m_copyMessage), KDPoint(Metric::CommonLeftMargin, y + 15), KDFont::SmallFont,
                    m_copyMessage == I18n::Message::IaCopied ? Palette::AccentText : Palette::SecondaryText, Palette::BackgroundApps);
  }
  // Indicateur de défilement
  if (m_numberOfLines > n) {
    KDCoordinate trackTop = k_headerHeight + 4, trackH = bounds().height() - trackTop - 4 - bottomHeight();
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
  m_resultText[0] = 0;
  m_view.setFinished(false, Poincare::Layout(), I18n::Message::IaCopyHint);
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
    if (s == HAL_AI_DONE) finish();
  } else if (hal_ai_partial_length() > m_shownLength) {
    // La réponse arrive : on l'affiche au fur et à mesure (la vue garde sa position de défilement)
    m_shownLength = hal_ai_partial_length();
    m_view.setText(hal_ai_result(), true);
  } else if (m_shownLength == 0) {
    int seconds = (int)((Ion::Timing::millis() - m_start) / 1000);
    if (seconds != m_dots) { m_dots = seconds; m_view.setWaiting(seconds); }
  }
}

/* ---------- Résultat final ---------- */

static bool isLetter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

// Notations de l'IA (sqrt, pi, inf, exp) -> notations NumWorks
static void toNumWorks(const char * in, char * out, int size) {
  int o = 0;
  for (int i = 0; in[i] && o < size - 4; ) {
    bool before = i == 0 || !isLetter(in[i - 1]);
    if (strncmp(in + i, "sqrt(", 5) == 0) { memcpy(out + o, "\xE2\x88\x9A(", 4); o += 4; i += 5; continue; }
    if (strncmp(in + i, "exp(", 4) == 0 && before) { memcpy(out + o, "e^(", 3); o += 3; i += 4; continue; }
    if (strncmp(in + i, "pi", 2) == 0 && before && !isLetter(in[i + 2])) { memcpy(out + o, "\xCF\x80", 2); o += 2; i += 2; continue; }
    if (strncmp(in + i, "inf", 3) == 0 && before && !isLetter(in[i + 3])) { memcpy(out + o, "\xE2\x88\x9E", 3); o += 3; i += 3; continue; }
    out[o++] = in[i++];
  }
  out[o] = 0;
  // point final, espaces de fin
  while (o > 0 && (out[o - 1] == '.' || out[o - 1] == ' ')) out[--o] = 0;
}

void AnswerController::finish(I18n::Message copyMessage) {
  m_resultText[0] = 0;
  Poincare::Layout pretty;
  const char * text = hal_ai_result();
  const char * word = I18n::translate(I18n::Message::IaResultWord);
  size_t wl = strlen(word);
  // Dernière ligne qui commence par « Résultat »
  const char * found = nullptr;
  for (const char * p = text; *p; ) {
    const char * e = strchr(p, '\n');
    if (strncmp(p, word, wl) == 0) found = p;
    if (!e) break;
    p = e + 1;
  }
  if (found) {
    const char * v = found + wl;
    while (*v == ' ' || *v == ':') v++;
    const char * e = strchr(v, '\n');
    int len = e ? (int)(e - v) : (int)strlen(v);
    char line[200];
    if (len > (int)sizeof(line) - 1) len = sizeof(line) - 1;
    memcpy(line, v, len); line[len] = 0;
    // Une seule égalité : on garde le membre de droite (y(x) = ... -> ...)
    const char * eq = strchr(line, '=');
    const char * value = (eq && !strchr(eq + 1, '=') && !strchr(line, ',') && !strchr(line, ';')) ? eq + 1 : line;
    while (*value == ' ') value++;
    toNumWorks(value, m_resultText, sizeof(m_resultText));
    char shown[sizeof(m_resultText)];
    strlcpy(shown, m_resultText, sizeof(shown));
    hidePowerParentheses(shown);
    Poincare::Expression x = Poincare::Expression::Parse(shown, nullptr, false);
    if (!x.isUninitialized()) {
      pretty = x.createLayout(Poincare::Preferences::PrintFloatMode::Decimal, Poincare::Preferences::sharedPreferences()->numberOfSignificantDigits());
    }
  }
  m_view.setFinished(true, pretty, m_resultText[0] ? copyMessage : I18n::Message::IaNoResultToCopy);
}

void AnswerController::copyResult() {
  if (!m_resultText[0]) return;
  Clipboard::sharedClipboard()->store(m_resultText);
  finish(I18n::Message::IaCopied);
}

void AnswerController::followUp(int action) {
  static const char * const k_instructions[] = {
    "Explain your solution again in more detail, step by step, justifying each step.",
    "Give only the final result, on one line starting with the result word. No steps.",
    "Check your answer carefully (for example by substituting it back). Say whether it is correct and correct it if needed.",
    "Solve the same problem again with a different method.",
  };
  if (action < 0 || action > 3 || m_waiting) return;
  hal_ai_set_language(I18n::LanguageISO6391Codes[(int)GlobalPreferences::sharedGlobalPreferences()->language()],
                      I18n::translate(I18n::Message::IaResultWord));
  int r = hal_ai_followup(k_instructions[action]);
  if (r < 0) {
    I18n::Message m = r == HAL_AI_ERR_NOKEY ? I18n::Message::IaNoKey
                    : r == HAL_AI_ERR_NOWIFI ? I18n::Message::IaNoWifi : I18n::Message::IaBusy;
    m_view.setText(I18n::translate(m));
    m_view.setFinished(false, Poincare::Layout(), I18n::Message::IaCopyHint);
    return;
  }
  m_dots = 0;
  m_shownLength = 0;
  m_start = Ion::Timing::millis();
  m_waiting = true;
  m_resultText[0] = 0;
  m_view.setFinished(false, Poincare::Layout(), I18n::Message::IaCopyHint);
  m_view.setWaiting(0);
}

bool AnswerController::handleEvent(Ion::Events::Event event) {
  if (!m_waiting) {
    if (event == Ion::Events::One) { followUp(0); return true; }
    if (event == Ion::Events::Two) { followUp(1); return true; }
    if (event == Ion::Events::Three) { followUp(2); return true; }
    if (event == Ion::Events::Four) { followUp(3); return true; }
    if (event == Ion::Events::Five || event == Ion::Events::Copy) { copyResult(); return true; }
  }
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
