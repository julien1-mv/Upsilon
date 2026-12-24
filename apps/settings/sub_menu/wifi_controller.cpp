#include "wifi_controller.h"
#include <apps/i18n.h>
#include <escher/timer_manager.h>
#include <apps/apps_container.h>
#include <string.h>
#include <stdio.h>

namespace Settings {

/* ---------- Ligne de liste ---------- */

void WifiTextCell::setTexts(const char * left, const char * right) {
  strlcpy(m_left, left, sizeof(m_left));
  strlcpy(m_right, right, sizeof(m_right));
  markRectAsDirty(bounds());
}

void WifiTextCell::drawRect(KDContext * ctx, KDRect rect) const {
  KDColor bg = isHighlighted() ? Palette::ListCellBackgroundSelected : Palette::ListCellBackground;
  KDCoordinate w = bounds().width(), h = bounds().height();
  ctx->fillRect(KDRect(0, 0, w, h - 1), bg);
  ctx->fillRect(KDRect(0, h - 1, w, 1), Palette::ListCellBorder);
  const KDFont * big = KDFont::LargeFont;
  const KDFont * small = KDFont::SmallFont;
  ctx->drawString(m_left, KDPoint(Metric::CellMargin, (h - big->glyphSize().height()) / 2), big, Palette::PrimaryText, bg);
  KDSize rs = small->stringSize(m_right);
  ctx->drawString(m_right, KDPoint(w - Metric::CellMargin - rs.width(), (h - rs.height()) / 2), small, Palette::SecondaryText, bg);
}

/* ---------- Saisie du mot de passe ---------- */

WifiPasswordController::ContentView::ContentView(WifiPasswordController * controller, InputEventHandlerDelegate * inputEventHandlerDelegate) :
  View(),
  m_textField(controller, m_buffer, sizeof(m_buffer), sizeof(m_buffer), inputEventHandlerDelegate, controller),
  m_buffer{0},
  m_ssid{0},
  m_letters(true)
{
}

void WifiPasswordController::ContentView::setSsid(const char * ssid) {
  strlcpy(m_ssid, ssid, sizeof(m_ssid));
  markRectAsDirty(bounds());
}

void WifiPasswordController::ContentView::drawRect(KDContext * ctx, KDRect rect) const {
  ctx->fillRect(bounds(), Palette::BackgroundApps);
  char line[64];
  snprintf(line, sizeof(line), "Mot de passe de « %s »", m_ssid);
  ctx->drawString(line, KDPoint(Metric::CommonLeftMargin, 14), KDFont::SmallFont, Palette::PrimaryText, Palette::BackgroundApps);
  ctx->drawString(m_letters ? "Mode : LETTRES (abc)" : "Mode : CHIFFRES ET SYMBOLES (123)", KDPoint(Metric::CommonLeftMargin, 36),
                  KDFont::SmallFont, Palette::AccentText, Palette::BackgroundApps);
  ctx->fillRect(KDRect(Metric::CommonLeftMargin - 1, 59, bounds().width() - 2 * Metric::CommonLeftMargin + 2, 32), Palette::ListCellBorder);
  const char * lignes[] = {
    "alpha : basculer lettres <-> chiffres et symboles",
    "shift : majuscules <-> minuscules",
    "EXE : se connecter      retour : annuler",
    "Sur le PC (écran miroir) : touche Inser = saisie texte",
  };
  for (int i = 0; i < 4; i++) {
    ctx->drawString(lignes[i], KDPoint(Metric::CommonLeftMargin, 100 + 17 * i), KDFont::SmallFont, Palette::SecondaryText, Palette::BackgroundApps);
  }
}

void WifiPasswordController::ContentView::layoutSubviews(bool force) {
  m_textField.setFrame(KDRect(Metric::CommonLeftMargin, 60, bounds().width() - 2 * Metric::CommonLeftMargin, 30), force);
}

WifiPasswordController::WifiPasswordController(Responder * parentResponder, InputEventHandlerDelegate * inputEventHandlerDelegate) :
  ViewController(parentResponder),
  m_view(this, inputEventHandlerDelegate),
  m_ssid{0},
  m_letters(true)
{
}

void WifiPasswordController::setLetters(bool letters) {
  m_letters = letters;
  m_view.setLetters(letters);
  AppsContainer::sharedAppsContainer()->setShiftAlphaStatus(letters ? Ion::Events::ShiftAlphaStatus::AlphaLock : Ion::Events::ShiftAlphaStatus::Default);
}

/* La touche alpha devient un simple interrupteur lettres / chiffres :
 * plus besoin de connaître les doubles appuis de la NumWorks. */
bool WifiPasswordController::textFieldDidReceiveEvent(TextField * textField, Ion::Events::Event event) {
  if (event == Ion::Events::Alpha) {
    setLetters(!m_letters);
    return true;
  }
  return false;
}

const char * WifiPasswordController::title() { return "Wi-Fi"; }

void WifiPasswordController::setNetwork(const char * ssid) {
  strlcpy(m_ssid, ssid, sizeof(m_ssid));
  m_view.setSsid(ssid);
  m_view.textField()->setText("");
}

void WifiPasswordController::didBecomeFirstResponder() {
  // Verrou alpha en minuscules : les touches tapent des lettres sans appuyer sur alpha
  setLetters(true);
  m_view.textField()->setEditing(true);
  Container::activeApp()->setFirstResponder(m_view.textField());
}

bool WifiPasswordController::handleEvent(Ion::Events::Event event) {
  if (event == Ion::Events::Back || event == Ion::Events::Left) {
    AppsContainer::sharedAppsContainer()->setShiftAlphaStatus(Ion::Events::ShiftAlphaStatus::Default);
    static_cast<StackViewController *>(parentResponder())->pop();
    return true;
  }
  return false;
}

bool WifiPasswordController::textFieldShouldFinishEditing(TextField * textField, Ion::Events::Event event) {
  return event == Ion::Events::OK || event == Ion::Events::EXE;
}

bool WifiPasswordController::textFieldDidFinishEditing(TextField * textField, const char * text, Ion::Events::Event event) {
  AppsContainer::sharedAppsContainer()->setShiftAlphaStatus(Ion::Events::ShiftAlphaStatus::Default);
  hal_wifi_connect(m_ssid, text);
  static_cast<StackViewController *>(parentResponder())->pop();
  return true;
}

bool WifiPasswordController::textFieldDidAbortEditing(TextField * textField) {
  AppsContainer::sharedAppsContainer()->setShiftAlphaStatus(Ion::Events::ShiftAlphaStatus::Default);
  static_cast<StackViewController *>(parentResponder())->pop();
  return true;
}

/* ---------- Liste des réseaux ---------- */

WifiController::WifiController(Responder * parentResponder, InputEventHandlerDelegate * inputEventHandlerDelegate) :
  ViewController(parentResponder),
  m_selectableTableView(this, this, this),
  m_passwordController(this, inputEventHandlerDelegate),
  m_timer(this),
  m_numberOfNetworks(0),
  m_scanPending(true),
  m_scanning(false),
  m_lastStatus(-1)
{
}

const char * WifiController::title() { return "Wi-Fi"; }

void WifiController::didBecomeFirstResponder() {
  if (selectedRow() < 0) {
    selectCellAtLocation(0, 0);
  }
  Container::activeApp()->setFirstResponder(&m_selectableTableView);
}

void WifiController::viewWillAppear() {
  ViewController::viewWillAppear();
  m_lastStatus = -1;
  TimerManager::AddTimer(&m_timer);
  m_selectableTableView.reloadData();
}

void WifiController::viewDidDisappear() {
  TimerManager::RemoveTimer(&m_timer);
  ViewController::viewDidDisappear();
}

void WifiController::tick() {
  if (m_scanPending) {
    // L'écran affiche déjà « Recherche… » : on peut bloquer pendant la recherche.
    m_scanPending = false;
    m_numberOfNetworks = hal_wifi_scan(m_networks, k_maxNetworks);
    m_scanning = false;
    m_selectableTableView.reloadData();
    return;
  }
  int status = hal_wifi_status();
  if (status != m_lastStatus) {
    m_lastStatus = status;
    m_selectableTableView.reloadCellAtLocation(0, 0);
  }
}

bool WifiController::handleEvent(Ion::Events::Event event) {
  if (event == Ion::Events::OK || event == Ion::Events::EXE || event == Ion::Events::Right) {
    int row = selectedRow();
    if (row == 0) {
      m_scanPending = true;
      m_scanning = true;
      m_selectableTableView.reloadCellAtLocation(0, 0);
      return true;
    }
    const hal_wifi_network_t & n = m_networks[row - 1];
    if (n.secure) {
      m_passwordController.setNetwork(n.ssid);
      stackController()->push(&m_passwordController);
    } else {
      hal_wifi_connect(n.ssid, "");
    }
    return true;
  }
  if (event == Ion::Events::Left) {
    stackController()->pop();
    return true;
  }
  return false;
}

void WifiController::willDisplayCellForIndex(HighlightCell * cell, int index) {
  WifiTextCell * c = static_cast<WifiTextCell *>(cell);
  if (index == 0) {
    char right[40];
    if (m_scanning || m_scanPending) {
      strlcpy(right, "recherche...", sizeof(right));
    } else {
      switch (hal_wifi_status()) {
        case HAL_WIFI_CONNECTED: snprintf(right, sizeof(right), "connecté : %.24s", hal_wifi_ssid()); break;
        case HAL_WIFI_CONNECTING: strlcpy(right, "connexion...", sizeof(right)); break;
        case HAL_WIFI_FAILED: strlcpy(right, "échec de connexion", sizeof(right)); break;
        default: strlcpy(right, "non connecté", sizeof(right)); break;
      }
    }
    c->setTexts("Actualiser", right);
    return;
  }
  const hal_wifi_network_t & n = m_networks[index - 1];
  char right[40];
  const char * force = n.rssi > -60 ? "fort" : (n.rssi > -75 ? "moyen" : "faible");
  bool current = hal_wifi_status() == HAL_WIFI_CONNECTED && strcmp(n.ssid, hal_wifi_ssid()) == 0;
  snprintf(right, sizeof(right), "%s%s, %s", current ? "actif, " : "", force, n.secure ? "protégé" : "ouvert");
  char left[24];
  strlcpy(left, n.ssid, sizeof(left));
  c->setTexts(left, right);
}

}
