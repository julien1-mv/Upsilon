#include "date_wheel_controller.h"
#include "../../apps_container.h"
#include "ion/src/simulator/esp32/hal.h"
#include <ion/rtc.h>
#include <stdio.h>

namespace Settings {

static constexpr KDCoordinate k_wheelWidth = 76;
static constexpr KDCoordinate k_wheelGap = 18;
static constexpr KDCoordinate k_rowHeight = 30;

static int daysInMonth(int month, int year) {
  static const int d[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
  return month == 2 && leap ? 29 : d[month - 1];
}

DateWheelController::DateWheelController(Responder * parentResponder) :
  ViewController(parentResponder),
  m_view(this),
  m_date(true),
  m_values{1, 1, 2027},
  m_selected(0),
  m_typed(-1)
{
}

const char * DateWheelController::title() {
  return m_date ? hal_ui("Régler la date") : hal_ui("Régler l'heure");
}

int DateWheelController::minOf(int wheel) const {
  if (m_date) { return wheel == 2 ? 2000 : 1; }
  return 0;
}

int DateWheelController::maxOf(int wheel) const {
  if (m_date) {
    if (wheel == 0) { return daysInMonth(m_values[1], m_values[2]); }
    return wheel == 1 ? 12 : 2099;
  }
  return wheel == 0 ? 23 : 59;
}

void DateWheelController::clampDay() {
  if (m_date && m_values[0] > maxOf(0)) { m_values[0] = maxOf(0); }
}

void DateWheelController::change(int delta) {
  int lo = minOf(m_selected), hi = maxOf(m_selected), n = hi - lo + 1;
  m_values[m_selected] = lo + ((m_values[m_selected] - lo + delta) % n + n) % n;   // la roue boucle
  clampDay();
}

void DateWheelController::viewWillAppear() {
  ViewController::viewWillAppear();
  Ion::RTC::DateTime t = Ion::RTC::dateTime();
  if (m_date) {
    m_values[0] = t.tm_mday; m_values[1] = t.tm_mon; m_values[2] = t.tm_year < 2000 ? 2027 : t.tm_year;
  } else {
    m_values[0] = t.tm_hour; m_values[1] = t.tm_min; m_values[2] = t.tm_sec;
  }
  m_selected = 0;
  m_typed = -1;
  m_view.reload();
}

bool DateWheelController::handleEvent(Ion::Events::Event event) {
  if (event == Ion::Events::Left || event == Ion::Events::Right) {
    m_selected = (m_selected + (event == Ion::Events::Right ? 1 : 2)) % 3;
    m_typed = -1;
  } else if (event == Ion::Events::Up || event == Ion::Events::Down) {
    change(event == Ion::Events::Up ? 1 : -1);
    m_typed = -1;
  } else if (event == Ion::Events::OK || event == Ion::Events::EXE) {
    Ion::RTC::DateTime t = Ion::RTC::dateTime();
    if (m_date) {
      t.tm_mday = m_values[0]; t.tm_mon = m_values[1]; t.tm_year = m_values[2];
    } else {
      t.tm_hour = m_values[0]; t.tm_min = m_values[1]; t.tm_sec = m_values[2];
    }
    Ion::RTC::setDateTime(t);
    AppsContainer::sharedAppsContainer()->redrawWindow();
    static_cast<StackViewController *>(parentResponder())->pop();
    return true;
  } else if (event == Ion::Events::Back) {
    static_cast<StackViewController *>(parentResponder())->pop();
    return true;
  } else if (event.text() && event.text()[0] >= '0' && event.text()[0] <= '9' && event.text()[1] == 0) {
    // Saisie directe : les chiffres s'accumulent dans la roue, puis on passe à la suivante
    int digit = event.text()[0] - '0';
    int width = (m_date && m_selected == 2) ? 4 : 2;
    m_typed = (m_typed < 0 ? 0 : m_typed) * 10 + digit;
    int typedDigits = 1;
    for (int v = m_typed; v >= 10; v /= 10) { typedDigits++; }
    m_values[m_selected] = m_typed;
    if (typedDigits >= width) {
      if (m_values[m_selected] < minOf(m_selected)) { m_values[m_selected] = minOf(m_selected); }
      if (m_values[m_selected] > maxOf(m_selected)) { m_values[m_selected] = maxOf(m_selected); }
      clampDay();
      m_selected = (m_selected + 1) % 3;
      m_typed = -1;
    }
  } else {
    return false;
  }
  m_view.reload();
  return true;
}

void DateWheelController::ContentView::drawRect(KDContext * ctx, KDRect rect) const {
  const DateWheelController * c = m_controller;
  KDCoordinate w = bounds().width();
  KDColor bg = Palette::BackgroundApps;
  ctx->fillRect(bounds(), bg);
  const char * labels[3];
  if (c->m_date) { labels[0] = "Jour"; labels[1] = "Mois"; labels[2] = hal_ui("Année"); }
  else { labels[0] = "Heure"; labels[1] = "Minute"; labels[2] = "Seconde"; }
  KDCoordinate x0 = (w - 3 * k_wheelWidth - 2 * k_wheelGap) / 2;
  KDCoordinate centerY = 88;
  const KDFont * big = KDFont::LargeFont;
  const KDFont * small = KDFont::SmallFont;
  for (int i = 0; i < 3; i++) {
    KDCoordinate x = x0 + i * (k_wheelWidth + k_wheelGap);
    bool sel = c->m_selected == i;
    KDSize ls = small->stringSize(labels[i]);
    ctx->drawString(labels[i], KDPoint(x + (k_wheelWidth - ls.width()) / 2, 12), small, Palette::SecondaryText, bg);
    // Roue : valeur précédente, valeur choisie (encadrée), valeur suivante
    ctx->fillRect(KDRect(x, centerY - 2 * k_rowHeight + 10, k_wheelWidth, 4 * k_rowHeight - 20), Palette::BackgroundHard);
    for (int d = -1; d <= 1; d++) {
      int lo = c->minOf(i), hi = c->maxOf(i), n = hi - lo + 1;
      int v = lo + ((c->m_values[i] - lo + d) % n + n) % n;
      char s[8];
      snprintf(s, sizeof(s), (c->m_date && i == 2) ? "%04d" : "%02d", v);
      KDCoordinate y = centerY + d * k_rowHeight - k_rowHeight / 2;
      KDColor cellBg = Palette::BackgroundHard;
      KDColor fg = Palette::SecondaryText;
      if (d == 0) {
        cellBg = sel ? Palette::AccentText : Palette::ListCellBorder;
        fg = sel ? KDColorWhite : Palette::PrimaryText;
        ctx->fillRect(KDRect(x, y, k_wheelWidth, k_rowHeight), cellBg);
      }
      KDSize vs = big->stringSize(s);
      ctx->drawString(s, KDPoint(x + (k_wheelWidth - vs.width()) / 2, y + (k_rowHeight - vs.height()) / 2), big, fg, cellBg);
    }
    if (i < 2) {
      const char * sep = c->m_date ? "/" : ":";
      ctx->drawString(sep, KDPoint(x + k_wheelWidth + (k_wheelGap - big->glyphSize().width()) / 2, centerY - big->glyphSize().height() / 2), big, Palette::PrimaryText, bg);
    }
  }
  const char * aide1 = hal_ui("haut/bas : faire défiler   gauche/droite : roue");
  const char * aide2 = hal_ui("chiffres : saisie directe   OK : valider");
  ctx->drawString(aide1, KDPoint((w - small->stringSize(aide1).width()) / 2, 144), small, Palette::SecondaryText, bg);
  ctx->drawString(aide2, KDPoint((w - small->stringSize(aide2).width()) / 2, 159), small, Palette::SecondaryText, bg);
  const char * aide3 = hal_ui("Avec le Wi-Fi, l'heure se règle toute seule.");
  ctx->drawString(aide3, KDPoint((w - small->stringSize(aide3).width()) / 2, 176), small, Palette::AccentText, bg);
}

}
