#include "wifi_controller.h"
#include <apps/i18n.h>
#include <escher/timer_manager.h>
#include <apps/apps_container.h>
#include <string.h>
#include <stdio.h>

namespace Settings {

/* ---------- Ligne de liste ---------- */

void WifiTextCell::setTexts(const char * left, const char * right) {
  hal_text_for_display(left, m_left, sizeof(m_left));
  hal_text_for_display(right, m_right, sizeof(m_right));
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

/* ---------- Saisie du mot de passe (clavier à l'écran) ---------- */

static const char * const k_rows[3][4] = {
  {"abcdefghij", "klmnopqrst", "uvwxyz-_.@", "1234567890"},
  {"ABCDEFGHIJ", "KLMNOPQRST", "UVWXYZ-_.@", "1234567890"},
  {"!#$%&*+=?/", "()[]{}<>:;", ",'\"~^|\\`-_", "1234567890"},
};
static const char * const k_pageNames[3] = {"ABC", "#+=", "abc"};   // libellé = page suivante
static const char * const k_actionNames[4] = {nullptr, "espace", "effacer", "VALIDER"};

const char * WifiPasswordController::charsOfRow(int page, int row) { return k_rows[page][row]; }

static constexpr KDCoordinate k_gridTop = 62;
static constexpr KDCoordinate k_cellW = 30;
static constexpr KDCoordinate k_cellH = 22;

void WifiPasswordController::ContentView::drawRect(KDContext * ctx, KDRect rect) const {
  const WifiPasswordController * c = m_controller;
  KDCoordinate w = bounds().width();
  KDColor bg = Palette::BackgroundApps;
  ctx->fillRect(bounds(), bg);
  char line[64];
  snprintf(line, sizeof(line), "Mot de passe de « %.24s »", c->m_ssid);
  ctx->drawString(hal_ui(line), KDPoint(Metric::CommonLeftMargin, 6), KDFont::SmallFont, Palette::SecondaryText, bg);
  // Champ du mot de passe
  KDCoordinate fx = Metric::CommonLeftMargin, fw = w - 2 * fx;
  ctx->fillRect(KDRect(fx - 1, 25, fw + 2, 30), Palette::ListCellBorder);
  ctx->fillRect(KDRect(fx, 26, fw, 28), Palette::BackgroundHard);
  const KDFont * big = KDFont::LargeFont;
  int maxShown = (fw - 12) / big->glyphSize().width();
  int len = strlen(c->m_password);
  const char * shown = len > maxShown ? c->m_password + (len - maxShown) : c->m_password;
  KDPoint end = ctx->drawString(shown, KDPoint(fx + 4, 31), big, Palette::PrimaryText, Palette::BackgroundHard);
  ctx->fillRect(KDRect(end.x() + 1, 30, 2, 20), Palette::AccentText);   // curseur
  // Grille de caractères
  KDCoordinate gx = (w - k_columns * k_cellW) / 2;
  for (int r = 0; r < k_charRows; r++) {
    const char * chars = k_rows[c->m_page][r];
    for (int col = 0; col < k_columns; col++) {
      bool sel = c->m_row == r && c->m_column == col;
      KDRect cell(gx + col * k_cellW, k_gridTop + r * k_cellH, k_cellW - 2, k_cellH - 2);
      KDColor cbg = sel ? Palette::AccentText : Palette::BackgroundHard;
      ctx->fillRect(cell, cbg);
      char s[2] = {chars[col], 0};
      KDSize gs = big->stringSize(s);
      ctx->drawString(s, KDPoint(cell.x() + (cell.width() - gs.width()) / 2, cell.y() + (cell.height() - gs.height()) / 2), big,
                      sel ? KDColorWhite : Palette::PrimaryText, cbg);
    }
  }
  // Ligne d'actions
  KDCoordinate ay = k_gridTop + k_charRows * k_cellH;
  KDCoordinate aw = (k_columns * k_cellW) / k_actions;
  for (int a = 0; a < k_actions; a++) {
    bool sel = c->m_row == k_charRows && c->m_column == a;
    KDRect cell(gx + a * aw, ay, aw - 2, k_cellH - 2);
    KDColor cbg = sel ? Palette::AccentText : (a == 3 ? Palette::ListCellBorder : Palette::BackgroundHard);
    ctx->fillRect(cell, cbg);
    const char * label = hal_ui(a == 0 ? k_pageNames[c->m_page] : k_actionNames[a]);
    KDSize ls = KDFont::SmallFont->stringSize(label);
    ctx->drawString(label, KDPoint(cell.x() + (cell.width() - ls.width()) / 2, cell.y() + (cell.height() - ls.height()) / 2),
                    KDFont::SmallFont, sel ? KDColorWhite : Palette::PrimaryText, cbg);
  }
  ctx->drawString(hal_ui("OK : taper   EXE : se connecter   retour : annuler"), KDPoint(gx, ay + k_cellH + 2), KDFont::SmallFont, Palette::SecondaryText, bg);
}

WifiPasswordController::WifiPasswordController(Responder * parentResponder) :
  ViewController(parentResponder),
  m_view(this),
  m_ssid{0},
  m_password{0},
  m_page(0),
  m_row(0),
  m_column(0)
{
}

const char * WifiPasswordController::title() { return "Wi-Fi"; }

void WifiPasswordController::setNetwork(const char * ssid) {
  strlcpy(m_ssid, ssid, sizeof(m_ssid));
  m_password[0] = 0;
  m_page = 0; m_row = 0; m_column = 0;
}

void WifiPasswordController::viewWillAppear() {
  ViewController::viewWillAppear();
  AppsContainer::sharedAppsContainer()->setShiftAlphaStatus(Ion::Events::ShiftAlphaStatus::Default);
  m_view.reload();
}

void WifiPasswordController::append(const char * text) {
  size_t len = strlen(m_password), add = strlen(text);
  if (len + add < sizeof(m_password)) {
    memcpy(m_password + len, text, add + 1);
  }
}

void WifiPasswordController::backspace() {
  size_t len = strlen(m_password);
  if (len == 0) return;
  len--;
  while (len > 0 && (m_password[len] & 0xC0) == 0x80) len--;   // caractère UTF-8 entier
  m_password[len] = 0;
}

void WifiPasswordController::leave() {
  AppsContainer::sharedAppsContainer()->setShiftAlphaStatus(Ion::Events::ShiftAlphaStatus::Default);
  static_cast<StackViewController *>(parentResponder())->pop();
}

void WifiPasswordController::connect() {
  hal_wifi_connect(m_ssid, m_password);
  leave();
}

bool WifiPasswordController::handleEvent(Ion::Events::Event event) {
  /* Les touches shift et alpha produisent selon l'état des modificateurs des événements
   * variés (« : » par exemple) : on regarde directement si la touche est enfoncée. */
  Ion::Keyboard::State keys = Ion::Keyboard::scan();
  bool modifierKey = keys.keyDown(Ion::Keyboard::Key::Shift) || keys.keyDown(Ion::Keyboard::Key::Alpha);
  int rowLength = m_row == k_charRows ? k_actions : k_columns;
  if (event == Ion::Events::Left) { m_column = (m_column + rowLength - 1) % rowLength; }
  else if (event == Ion::Events::Right) { m_column = (m_column + 1) % rowLength; }
  else if (event == Ion::Events::Up || event == Ion::Events::Down) {
    int newRow = (m_row + (event == Ion::Events::Up ? k_charRows : 1)) % (k_charRows + 1);
    // garder à peu près la même position horizontale entre la grille et la ligne d'actions
    if (newRow == k_charRows && m_row != k_charRows) m_column = m_column * k_actions / k_columns;
    else if (newRow != k_charRows && m_row == k_charRows) m_column = m_column * k_columns / k_actions + 1;
    m_row = newRow;
  } else if (event == Ion::Events::OK) {
    if (m_row < k_charRows) {
      char s[2] = {k_rows[m_page][m_row][m_column], 0};
      append(s);
    } else if (m_column == 0) { m_page = (m_page + 1) % k_pages; }
    else if (m_column == 1) { append(" "); }
    else if (m_column == 2) { backspace(); }
    else { connect(); return true; }
  } else if (event == Ion::Events::EXE) {
    connect();
    return true;
  } else if (event == Ion::Events::Backspace) {
    backspace();
  } else if (event == Ion::Events::Back) {
    leave();
    return true;
  } else if (event == Ion::Events::Shift || event == Ion::Events::Alpha || modifierKey) {
    // shift / alpha changent simplement de page (minuscules -> majuscules -> symboles)
    m_page = (m_page + 1) % k_pages;
    AppsContainer::sharedAppsContainer()->setShiftAlphaStatus(Ion::Events::ShiftAlphaStatus::Default);
  } else {
    // Un caractère tapé directement : chiffre du clavier ou texte venu du PC
    const char * t = event.text();
    if (t && t[0] && (unsigned char)t[0] >= 0x20 && (event == Ion::Events::ExternalText || strlen(t) == 1)) {
      append(t);
    } else {
      return false;
    }
  }
  m_view.reload();
  return true;
}

/* ---------- Liste des réseaux ---------- */

WifiController::WifiController(Responder * parentResponder, InputEventHandlerDelegate * inputEventHandlerDelegate) :
  ViewController(parentResponder),
  m_selectableTableView(this, this, this),
  m_passwordController(this),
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
    if (n.secure && !hal_wifi_is_saved(n.ssid)) {
      m_passwordController.setNetwork(n.ssid);
      stackController()->push(&m_passwordController);
    } else if (n.secure) {
      hal_wifi_connect(n.ssid, nullptr);   // réseau connu : mot de passe enregistré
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
  snprintf(right, sizeof(right), "%s%s, %s", current ? "actif, " : (hal_wifi_is_saved(n.ssid) ? "connu, " : ""), force, n.secure ? "protégé" : "ouvert");
  char left[24];
  strlcpy(left, n.ssid, sizeof(left));
  c->setTexts(left, right);
}

}
