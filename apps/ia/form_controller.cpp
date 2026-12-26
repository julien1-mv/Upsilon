#include "form_controller.h"
#include "answer_controller.h"
#include "history.h"
#include <apps/i18n.h>
#include <escher/palette.h>
#include <poincare/horizontal_layout.h>
#include <poincare/layout_helper.h>
#include <string.h>
#include <stdio.h>
#include "../shared/expression_field_delegate_app.h"

using namespace Poincare;

namespace Ia {

static const KDFont * k_font = KDFont::LargeFont;
static const KDFont * k_hintFont = KDFont::SmallFont;
static constexpr KDCoordinate k_margin = 8;
static constexpr KDCoordinate k_footerHeight = 18;
static constexpr KDCoordinate k_editorHeight = 48;
static constexpr KDCoordinate k_choiceArrowWidth = 12;
static constexpr KDCoordinate k_minCellWidth = 26;
static constexpr KDCoordinate k_rowPadding = 6;
static constexpr KDCoordinate k_dropdownRowHeight = 20;
static constexpr KDCoordinate k_headerHeight = 18;

/* ================= Vue ================= */

FormController::ContentView::ContentView(FormController * controller, InputEventHandlerDelegate * inputEventHandlerDelegate) :
  View(),
  m_controller(controller),
  m_editor(controller, inputEventHandlerDelegate, controller),
  m_contentHeight(0),
  m_scroll(0)
{
  m_editor.setBackgroundColor(Palette::BackgroundHard);
}

static KDCoordinate previewHeight(const Layout & preview) {
  if (preview.isUninitialized()) return 0;
  KDCoordinate h = preview.layoutSize().height();
  if (h > 90) return 0;   // trop haut (matrice 4×4...) : les cases suffisent
  return h + 12 < 30 ? 30 : h + 12;
}

KDCoordinate FormController::ContentView::rowsTop() const {
  return k_headerHeight + previewHeight(m_controller->preview());
}

KDCoordinate FormController::ContentView::rowsBottom() const {
  return bounds().height() - (m_controller->isEditing() ? k_editorHeight : k_footerHeight);
}

void FormController::ContentView::computeGeometry() const {
  const TemplateDef * t = m_controller->templateDef();
  for (int c = 0; c < k_maxCells; c++) { m_cellRow[c] = -1; m_cellX[c] = m_cellY[c] = m_cellW[c] = m_cellH[c] = 0; }
  if (!t) return;
  KDCoordinate y = rowsTop() + 4 - m_scroll;
  KDCoordinate top = y;
  Segment segments[k_maxSegments];
  for (int r = 0; r < t->numberOfRows; r++) {
    m_rowY[r] = y;
    m_rowHeight[r] = 0;
    if (!m_controller->rowIsVisible(r)) continue;
    int n = m_controller->rowSegments(r, segments);
    KDCoordinate baseline = k_font->glyphSize().height() / 2, below = k_font->glyphSize().height() / 2;
    for (int i = 0; i < n; i++) {
      if (segments[i].baseline > baseline) baseline = segments[i].baseline;
      if (segments[i].height - segments[i].baseline > below) below = segments[i].height - segments[i].baseline;
    }
    KDCoordinate h = baseline + below + k_rowPadding;
    m_rowHeight[r] = h;
    m_rowBaseline[r] = baseline + k_rowPadding / 2;
    KDCoordinate x = k_margin;
    for (int i = 0; i < n; i++) {
      if (segments[i].type == Segment::Type::Cell) {
        int c = segments[i].cell;
        m_cellRow[c] = r;
        m_cellX[c] = x; m_cellY[c] = y + m_rowBaseline[r] - segments[i].baseline;
        m_cellW[c] = segments[i].width; m_cellH[c] = segments[i].height;
      }
      x += segments[i].width;
    }
    y += h;
  }
  m_contentHeight = y - top;
}

void FormController::ContentView::layoutSubviews(bool force) {
  if (m_controller->isEditing()) {
    KDCoordinate h = bounds().height();
    m_editor.setFrame(KDRect(k_margin + 2, h - k_editorHeight + 4, bounds().width() - 2 * k_margin - 4, k_editorHeight - 8), force);
  } else {
    m_editor.setFrame(KDRectZero, force);
  }
}

void FormController::ContentView::drawRow(KDContext * ctx, int row, KDCoordinate y, KDCoordinate height, KDCoordinate baseline) const {
  Segment segments[k_maxSegments];
  int n = m_controller->rowSegments(row, segments);
  KDCoordinate x = k_margin;
  KDColor bg = Palette::BackgroundApps;
  for (int i = 0; i < n; i++) {
    const Segment & s = segments[i];
    KDCoordinate top = y + baseline - s.baseline;
    if (s.type == Segment::Type::Text) {
      char buffer[64];
      int len = s.length < (int)sizeof(buffer) - 1 ? s.length : (int)sizeof(buffer) - 1;
      memcpy(buffer, s.text, len); buffer[len] = 0;
      ctx->drawString(buffer, KDPoint(x, top), k_font, Palette::PrimaryText, bg);
    } else if (s.type == Segment::Type::Super) {
      char buffer[4] = {s.text[0], 0};
      ctx->drawString(buffer, KDPoint(x, top), k_hintFont, Palette::PrimaryText, bg);
    } else if (s.type == Segment::Type::Hint) {
      ctx->drawString(s.text, KDPoint(x, top), k_hintFont, Palette::SecondaryText, bg);
    } else {
      int c = s.cell;
      bool selected = c == m_controller->selectedCell();
      KDColor cellBg = selected ? Palette::ListCellBackgroundSelected : Palette::BackgroundHard;
      KDColor border = selected ? Palette::AccentText : Palette::ListCellBorder;
      KDRect r(x, top, s.width, s.height);
      ctx->fillRect(r, border);
      ctx->fillRect(KDRect(x + 1, top + 1, s.width - 2, s.height - 2), cellBg);
      Layout l = m_controller->cellLayout(c);
      bool choice = m_controller->templateDef()->cells[c].kind == CellKind::Choice;
      (void)l;
      if (choice) {
        const CellDef & cd = m_controller->templateDef()->cells[c];
        ctx->drawString(choiceText(cd, m_controller->choiceOf(c)), KDPoint(x + 4, top + 3), k_font, Palette::PrimaryText, cellBg);
      } else if (!l.isUninitialized()) {
        KDColor fg = m_controller->cellShowsPlaceholder(c) ? Palette::SecondaryText : Palette::PrimaryText;
        l.draw(ctx, KDPoint(x + 4, top + s.baseline - l.baseline()), fg, cellBg);
      }
      if (choice) {
        // petit triangle ▾
        KDCoordinate ax = x + s.width - k_choiceArrowWidth + 2, ay = top + s.height / 2 - 2;
        for (int k = 0; k < 4; k++) {
          ctx->fillRect(KDRect(ax + k, ay + k, 7 - 2 * k, 1), Palette::AccentText);
        }
      }
    }
    x += s.width;
  }
}

void FormController::ContentView::drawRect(KDContext * ctx, KDRect rect) const {
  KDCoordinate w = bounds().width(), h = bounds().height();
  computeGeometry();
  ctx->fillRect(bounds(), Palette::BackgroundApps);
  const TemplateDef * t = m_controller->templateDef();
  bool hiddenAbove = false, hiddenBelow = false;
  if (t) {
    KDCoordinate top = rowsTop(), bottom = rowsBottom();
    for (int r = 0; r < t->numberOfRows; r++) {
      if (m_rowHeight[r] == 0) continue;
      // seules les lignes entières sont dessinées
      if (m_rowY[r] < top) { hiddenAbove = true; continue; }
      if (m_rowY[r] + m_rowHeight[r] > bottom) { hiddenBelow = true; continue; }
      drawRow(ctx, r, m_rowY[r], m_rowHeight[r], m_rowBaseline[r]);
    }
  }
  // Aperçu (dessiné après les lignes pour les recouvrir si elles défilent dessous)
  // En-tête : type de calcul (une seule ligne au lieu des barres de titre de la pile)
  ctx->fillRect(KDRect(0, 0, w, k_headerHeight), Palette::BackgroundApps);
  ctx->drawString(m_controller->header(), KDPoint(k_margin, 2), k_hintFont, Palette::SecondaryText, Palette::BackgroundApps);
  ctx->fillRect(KDRect(0, k_headerHeight - 1, w, 1), Palette::ListCellBorder);
  KDCoordinate ph = rowsTop() - k_headerHeight;
  if (ph > 0) {
    ctx->fillRect(KDRect(0, k_headerHeight, w, ph), Palette::BackgroundHard);
    ctx->fillRect(KDRect(0, k_headerHeight + ph - 1, w, 1), Palette::ListCellBorder);
    Layout p = m_controller->preview();
    KDSize ps = p.layoutSize();
    KDCoordinate px = ps.width() < w - 2 * k_margin ? (w - ps.width()) / 2 : k_margin;
    p.draw(ctx, KDPoint(px, k_headerHeight + (ph - ps.height()) / 2), Palette::PrimaryText, Palette::BackgroundHard);
  }
  // Petites flèches : d'autres lignes au-dessus / en dessous
  for (int k = 0; k < 4; k++) {
    if (hiddenAbove) ctx->fillRect(KDRect(w - 14 + k, rowsTop() + 3 + 3 - k, 7 - 2 * k, 1), Palette::AccentText);
    if (hiddenBelow) ctx->fillRect(KDRect(w - 14 + k, rowsBottom() - 7 + k, 7 - 2 * k, 1), Palette::AccentText);
  }
  // Bas : éditeur ou aide
  KDCoordinate bottom = rowsBottom();
  ctx->fillRect(KDRect(0, bottom, w, h - bottom), Palette::BackgroundApps);
  ctx->fillRect(KDRect(0, bottom, w, 1), Palette::ListCellBorder);
  if (m_controller->isEditing()) {
    ctx->fillRect(KDRect(k_margin, bottom + 3, w - 2 * k_margin, k_editorHeight - 6), Palette::AccentText);
    ctx->fillRect(KDRect(k_margin + 1, bottom + 4, w - 2 * k_margin - 2, k_editorHeight - 8), Palette::BackgroundHard);
  } else {
    ctx->drawString(I18n::translate(m_controller->footerMessage()), KDPoint(k_margin, bottom + 3), k_hintFont,
                    m_controller->footerIsWarning() ? Palette::AccentText : Palette::SecondaryText, Palette::BackgroundApps);
  }
  // Liste déroulante
  if (m_controller->dropdownOpen()) {
    int c = m_controller->selectedCell();
    const CellDef & d = t->cells[c];
    KDRect cr = cellRect(c);
    KDCoordinate dw = 0;
    for (int i = 0; i < d.numberOfChoices; i++) {
      KDCoordinate sw = k_font->stringSize(choiceText(d, i)).width();
      if (sw > dw) dw = sw;
    }
    dw += 20;
    KDCoordinate dh = d.numberOfChoices * k_dropdownRowHeight + 2;
    KDCoordinate dx = cr.x(), dy = cr.y() + cr.height();
    if (dx + dw > w - 2) dx = w - 2 - dw;
    if (dy + dh > h - 2) dy = cr.y() - dh;
    if (dy < 0) dy = 0;
    ctx->fillRect(KDRect(dx, dy, dw, dh), Palette::AccentText);
    for (int i = 0; i < d.numberOfChoices; i++) {
      bool sel = i == m_controller->dropdownIndex();
      KDColor bg = sel ? Palette::ListCellBackgroundSelected : Palette::SubMenuBackground;
      KDRect ir(dx + 1, dy + 1 + i * k_dropdownRowHeight, dw - 2, k_dropdownRowHeight);
      ctx->fillRect(ir, bg);
      ctx->drawString(choiceText(d, i), KDPoint(dx + 10, ir.y() + (k_dropdownRowHeight - k_font->glyphSize().height()) / 2),
                      k_font, sel ? Palette::AccentText : Palette::PrimaryText, bg);
    }
  }
}

/* ================= Contrôleur ================= */

FormController::FormController(Responder * parentResponder, InputEventHandlerDelegate * inputEventHandlerDelegate, LayoutFieldDelegate * appDelegate, AnswerController * answerController) :
  ViewController(parentResponder),
  m_view(this, inputEventHandlerDelegate),
  m_appDelegate(appDelegate),
  m_answerController(answerController),
  m_template(nullptr),
  m_familyName(I18n::Message::Default),
  m_selected(0),
  m_editing(false),
  m_dropdown(false),
  m_dropdownIndex(0),
  m_footer(I18n::Message::IaFormFooter),
  m_footerWarning(false),
  m_title{0},
  m_header{0},
  m_resetScroll(false)
{
  m_values.clear();
}

Poincare::Context * FormController::context() const {
  return static_cast<Shared::ExpressionFieldDelegateApp *>(Container::activeApp())->localContext();
}

const char * FormController::title() {
  if (!m_template) return "";
  snprintf(m_title, sizeof(m_title), "%s", I18n::translate(m_template->title));
  return m_title;
}

void FormController::setTemplate(const TemplateDef * t, I18n::Message familyName, const FormValues * values) {
  m_template = t;
  m_familyName = familyName;
  if (values) {
    m_values = *values;
  } else {
    m_values.clear();
  }
  m_editing = false;
  m_dropdown = false;
  m_footer = I18n::Message::IaFormFooter;
  m_footerWarning = false;
  m_view.m_scroll = 0;
  m_resetScroll = true;
  snprintf(m_header, sizeof(m_header), "%s - %s", I18n::translate(familyName), I18n::translate(t->title));
  if (familyName == t->title) strlcpy(m_header, I18n::translate(familyName), sizeof(m_header));
  refreshAll();
  selectFirstCell();
}

bool FormController::cellShowsPlaceholder(int c) const {
  return m_template->cells[c].kind == CellKind::Expression && m_values.text(c)[0] == 0;
}

void FormController::refreshCell(int c) {
  const CellDef & d = m_template->cells[c];
  if (d.kind == CellKind::Choice) {
    int k = m_values.choice(c);
    if (k >= d.numberOfChoices) { k = 0; m_values.setChoice(c, 0); }
    const char * s = choiceText(d, k);
    m_cellLayouts[c] = Poincare::LayoutHelper::String(s, strlen(s), k_font);
  } else {
    const char * text = m_values.text(c);
    if (text[0] == 0) text = d.placeholder;
    m_cellLayouts[c] = (text && text[0]) ? layoutFromText(text) : Layout();
  }
}

void FormController::refreshAll() {
  if (!m_template) return;
  for (int c = 0; c < m_template->numberOfCells; c++) refreshCell(c);
  for (int c = m_template->numberOfCells; c < k_maxCells; c++) m_cellLayouts[c] = Layout();
  Assembler a(m_template, &m_values);
  m_template->build(a);
  m_preview = a.preview();
  m_view.reload();
}

/* ----- Description des lignes ----- */

static int sizeChoice(const TemplateDef * t, const FormValues & v) {
  if (t->sizeCell < 0) return 9;
  int k = v.choice(t->sizeCell);
  return 2 + k;   // 2×2, 3×3, 4×4
}

bool FormController::rowIsVisible(int row) const {
  const char * s = m_template->rows[row];
  if (s[0] == '?') return sizeChoice(m_template, m_values) >= s[1] - '0';
  if (s[0] == '%') return m_template->modelCell >= 0 && m_values.choice(m_template->modelCell) == s[1] - '0';
  return true;
}

static int cellIndex(char c) {
  if (c >= 'a' && c <= 'z') return c - 'a';
  if (c >= 'A' && c <= 'Z') return 26 + c - 'A';
  return -1;
}

int FormController::rowSegments(int row, Segment * seg) const {
  const char * s = m_template->rows[row];
  int size = sizeChoice(m_template, m_values);
  if (s[0] == '?' || s[0] == '%') s += 2;
  int n = 0;
  bool hidden = false;
  const char * litStart = nullptr;
  KDCoordinate gh = k_font->glyphSize().height();
  auto addText = [&](const char * text, int len, bool hint) {
    if (hidden || len <= 0 || n >= k_maxSegments) return;
    const KDFont * f = hint ? k_hintFont : k_font;
    KDSize sz = f->stringSize(text, len);
    if (hint) sz = KDSize(sz.width() + f->glyphSize().width() / 2, sz.height());
    seg[n++] = {hint ? Segment::Type::Hint : Segment::Type::Text, text, len, -1, sz.width(), sz.height(), (KDCoordinate)(sz.height() / 2)};
  };
  auto flush = [&](const char * end) {
    if (litStart && end > litStart) addText(litStart, (int)(end - litStart), false);
    litStart = nullptr;
  };
  while (*s) {
    char c = *s;
    if ((c == '#' || c == '&') && s[1]) {
      flush(s);
      int idx = cellIndex(s[1]);
      if (!hidden && idx >= 0 && idx < m_template->numberOfCells && n < k_maxSegments) {
        if (c == '#') {
          Layout l = m_cellLayouts[idx];
          KDCoordinate w = k_minCellWidth, h = gh + 6, b = h / 2;
          if (!l.isUninitialized()) {
            KDSize ls = l.layoutSize();
            if (ls.width() + 8 > w) w = ls.width() + 8;
            if (ls.height() + 6 > h) h = ls.height() + 6;
            b = l.baseline() + 3;
            if (b < 1) b = h / 2;
          }
          if (m_template->cells[idx].kind == CellKind::Choice) {
            // liste : texte simple (les accents s'affichent bien avec drawString)
            const char * t = choiceText(m_template->cells[idx], m_values.choice(idx));
            w = k_font->stringSize(t).width() + 8 + k_choiceArrowWidth;
            h = gh + 6; b = h / 2;
          }
          seg[n++] = {Segment::Type::Cell, nullptr, 0, idx, w, h, b};
        } else {
          const char * v = m_values.text(idx);
          if (!v[0]) v = m_template->cells[idx].placeholder ? m_template->cells[idx].placeholder : "";
          addText(v, strlen(v), false);
        }
      }
      s += 2;
      continue;
    }
    if (c == '$' && s[1]) {
      flush(s);
      int idx = s[1] == 'F' ? m_template->functionCell : m_template->variableCell;
      if (idx >= 0) {
        const CellDef & d = m_template->cells[idx];
        const char * v = choiceText(d, m_values.choice(idx));
        addText(v, strlen(v), false);
      } else {
        addText("x", 1, false);
      }
      s += 2;
      continue;
    }
    if (c == '`' && s[1]) {
      // petit exposant (x³)
      flush(s);
      if (!hidden && n < k_maxSegments) {
        KDCoordinate sw = k_hintFont->glyphSize().width(), sh = k_hintFont->glyphSize().height();
        seg[n++] = {Segment::Type::Super, s + 1, 1, -1, sw, sh, (KDCoordinate)(sh + 2)};
      }
      s += 2;
      continue;
    }
    if (c == '@' && s[1]) {
      flush(s);
      const char * h = I18n::translate(hintMessage(s[1]));
      addText(h, strlen(h), true);
      s += 2;
      continue;
    }
    if (c == '[' && s[1]) {
      flush(s);
      hidden = size < s[1] - '0';
      s += 2;
      continue;
    }
    if (c == ']') {
      flush(s);
      hidden = false;
      s++;
      continue;
    }
    if (!litStart) litStart = s;
    s++;
  }
  flush(s);
  return n;
}

/* ----- Sélection et navigation ----- */

bool FormController::cellIsVisible(int c) const {
  m_view.computeGeometry();
  return m_view.cellRow(c) >= 0;
}

// Cases visibles dans l'ordre de lecture
static int orderedCells(const FormController * f, int * out) {
  const TemplateDef * t = f->templateDef();
  FormController::Segment segments[FormController::k_maxSegments];
  int n = 0;
  for (int r = 0; r < t->numberOfRows; r++) {
    if (!f->rowIsVisible(r)) continue;
    int k = f->rowSegments(r, segments);
    for (int i = 0; i < k; i++) {
      if (segments[i].type == FormController::Segment::Type::Cell) out[n++] = segments[i].cell;
    }
  }
  return n;
}

void FormController::selectFirstCell() {
  int order[k_maxCells * 2];
  int n = orderedCells(this, order);
  // Première case à expression (les listes « fonction / variable » ont déjà une valeur)
  m_selected = n > 0 ? order[0] : 0;
  for (int i = 0; i < n; i++) {
    if (m_template->cells[order[i]].kind == CellKind::Expression) { m_selected = order[i]; break; }
  }
  ensureSelectionVisible();
}

int FormController::nextCell(int c) const {
  int order[k_maxCells * 2];
  int n = orderedCells(this, order);
  for (int i = 0; i < n - 1; i++) {
    if (order[i] == c) return order[i + 1];
  }
  return -1;
}

void FormController::moveHorizontally(int direction) {
  int order[k_maxCells * 2];
  int n = orderedCells(this, order);
  for (int i = 0; i < n; i++) {
    if (order[i] == m_selected) {
      int j = i + direction;
      if (j >= 0 && j < n) { m_selected = order[j]; }
      break;
    }
  }
  ensureSelectionVisible();
  m_view.reload();
}

void FormController::moveVertically(int direction) {
  m_view.computeGeometry();
  int row = m_view.cellRow(m_selected);
  KDRect cur = m_view.cellRect(m_selected);
  KDCoordinate cx = cur.x() + cur.width() / 2;
  for (int r = row + direction; r >= 0 && r < m_template->numberOfRows; r += direction) {
    int best = -1;
    KDCoordinate bestDistance = 10000;
    for (int c = 0; c < m_template->numberOfCells; c++) {
      if (m_view.cellRow(c) != r) continue;
      KDRect cr = m_view.cellRect(c);
      KDCoordinate d = cr.x() + cr.width() / 2 - cx;
      if (d < 0) d = -d;
      if (d < bestDistance) { bestDistance = d; best = c; }
    }
    if (best >= 0) { m_selected = best; break; }
  }
  ensureSelectionVisible();
  m_view.reload();
}

void FormController::ensureSelectionVisible() {
  if (m_view.bounds().height() == 0) return;   // pas encore à l'écran
  // On défile par lignes entières : la ligne choisie doit tenir entre l'aperçu et le bas
  KDCoordinate saved = m_view.m_scroll;
  m_view.m_scroll = 0;
  m_view.computeGeometry();
  int row = m_view.cellRow(m_selected);
  if (row < 0) { m_view.m_scroll = saved; return; }
  KDCoordinate top = m_view.rowsTop() + 4, available = m_view.rowsBottom() - top;
  KDCoordinate rowTop = m_view.rowY(row), rowBottom = rowTop + m_view.rowHeight(row);
  KDCoordinate scroll = saved;
  if (rowTop - scroll < top) {
    scroll = rowTop - top;
  } else if (rowBottom - scroll > top + available) {
    // première ligne visible : la plus haute qui laisse la ligne choisie entière
    for (int r = 0; r <= row; r++) {
      if (m_view.rowHeight(r) == 0) continue;
      if (rowBottom - m_view.rowY(r) <= available) { scroll = m_view.rowY(r) - top; break; }
    }
  }
  m_view.m_scroll = scroll < 0 ? 0 : scroll;
}

/* ----- Édition ----- */

void FormController::didBecomeFirstResponder() {
  if (m_resetScroll) {
    m_resetScroll = false;
    m_view.m_scroll = 0;
    ensureSelectionVisible();
  }
  if (m_editing) {
    Container::activeApp()->setFirstResponder(m_view.editor());
  }
  m_view.reload();
}

void FormController::startEditing(bool keepText) {
  m_editing = true;
  m_dropdown = false;
  LayoutField * e = m_view.editor();
  e->clearLayout();
  e->setEditing(true);
  if (keepText && m_values.text(m_selected)[0]) {
    e->handleEventWithText(m_values.text(m_selected), false, true);
  }
  ensureSelectionVisible();
  m_view.reload();
  Container::activeApp()->setFirstResponder(e);
}

void FormController::stopEditing() {
  m_editing = false;
  m_view.editor()->setEditing(false);
  Container::activeApp()->setFirstResponder(this);
  ensureSelectionVisible();
  m_view.reload();
}

bool FormController::layoutFieldShouldFinishEditing(LayoutField * layoutField, Ion::Events::Event event) {
  return m_appDelegate->layoutFieldShouldFinishEditing(layoutField, event);
}

bool FormController::layoutFieldDidReceiveEvent(LayoutField * layoutField, Ion::Events::Event event) {
  if (event == Ion::Events::XNT) {
    // x,n,t tape la variable du formulaire
    const char * v = "x";
    if (m_template->variableCell >= 0) {
      const CellDef & d = m_template->cells[m_template->variableCell];
      v = choiceText(d, m_values.choice(m_template->variableCell));
    }
    return layoutField->handleEventWithText(v);
  }
  if ((event == Ion::Events::OK || event == Ion::Events::EXE) && layoutField->layout().isEmpty()) {
    // Case vidée : elle reprend sa valeur par défaut
    m_values.setText(m_selected, "");
    stopEditing();
    refreshAll();
    return true;
  }
  return m_appDelegate->layoutFieldDidReceiveEvent(layoutField, event);
}

bool FormController::layoutFieldDidFinishEditing(LayoutField * layoutField, Layout layout, Ion::Events::Event event) {
  char buffer[k_cellTextSize];
  int n = layout.serializeParsedExpression(buffer, sizeof(buffer), context());
  if (n <= 0) {
    layout.serializeForParsing(buffer, sizeof(buffer));
  }
  m_values.setText(m_selected, buffer);
  stopEditing();
  int next = nextCell(m_selected);
  // On passe à la case suivante à remplir (les listes de choix sont sautées)
  while (next >= 0 && m_template->cells[next].kind != CellKind::Expression) next = nextCell(next);
  if (next >= 0) m_selected = next;
  m_footer = I18n::Message::IaFormFooter;
  m_footerWarning = false;
  refreshAll();
  ensureSelectionVisible();
  m_view.reload();
  return true;
}

bool FormController::layoutFieldDidAbortEditing(LayoutField * layoutField) {
  stopEditing();
  return true;
}

/* ----- Événements ----- */

static bool startsTyping(Ion::Events::Event e) {
  if (!e.isKeyboardEvent()) return false;
  namespace E = Ion::Events;
  return !(e == E::Left || e == E::Right || e == E::Up || e == E::Down || e == E::OK || e == E::EXE || e == E::Back ||
           e == E::Home || e == E::OnOff || e == E::Shift || e == E::Alpha || e == E::Backspace || e == E::Clear ||
           e == E::Copy || e == E::Cut || e == E::ShiftLeft || e == E::ShiftRight || e == E::ShiftUp || e == E::ShiftDown ||
           e == E::AlphaLock || e == E::ShiftHome || e == E::ShiftOK || e == E::ShiftBack || e == E::ShiftEXE ||
           e == E::BrightnessPlus || e == E::BrightnessMinus);
}

bool FormController::handleEvent(Ion::Events::Event event) {
  if (!m_template) return false;
  const CellDef & d = m_template->cells[m_selected];
  if (m_dropdown) {
    if (event == Ion::Events::Up) { m_dropdownIndex = (m_dropdownIndex + d.numberOfChoices - 1) % d.numberOfChoices; m_view.reload(); return true; }
    if (event == Ion::Events::Down) { m_dropdownIndex = (m_dropdownIndex + 1) % d.numberOfChoices; m_view.reload(); return true; }
    if (event == Ion::Events::OK || event == Ion::Events::EXE || event == Ion::Events::Right) {
      m_values.setChoice(m_selected, m_dropdownIndex);
      m_dropdown = false;
      refreshAll();
      // puis case suivante à remplir
      int next = nextCell(m_selected);
      while (next >= 0 && m_template->cells[next].kind != CellKind::Expression) next = nextCell(next);
      if (next >= 0) m_selected = next;
      ensureSelectionVisible();
      m_view.reload();
      return true;
    }
    if (event == Ion::Events::Back || event == Ion::Events::Left) { m_dropdown = false; m_view.reload(); return true; }
    return true;
  }
  if (event == Ion::Events::Left) { moveHorizontally(-1); return true; }
  if (event == Ion::Events::Right) { moveHorizontally(1); return true; }
  if (event == Ion::Events::Up) { moveVertically(-1); return true; }
  if (event == Ion::Events::Down) { moveVertically(1); return true; }
  if (event == Ion::Events::EXE) { send(); return true; }
  if (event == Ion::Events::OK) {
    if (d.kind == CellKind::Choice) {
      m_dropdown = true;
      m_dropdownIndex = m_values.choice(m_selected);
      m_view.reload();
    } else {
      startEditing(true);
    }
    return true;
  }
  if (event == Ion::Events::Backspace || event == Ion::Events::Clear) {
    if (d.kind == CellKind::Expression) { m_values.setText(m_selected, ""); refreshAll(); }
    return true;
  }
  if (event == Ion::Events::Back) {
    stack()->pop();
    return true;
  }
  if (d.kind == CellKind::Choice && startsTyping(event)) {
    // Sur une liste, taper une valeur passe à la case suivante à remplir
    int next = nextCell(m_selected);
    while (next >= 0 && m_template->cells[next].kind != CellKind::Expression) next = nextCell(next);
    if (next < 0) return true;
    m_selected = next;
    startEditing(false);
    return m_view.editor()->handleEvent(event);
  }
  if (d.kind == CellKind::Expression && startsTyping(event)) {
    // Taper directement remplace le contenu de la case
    startEditing(false);
    return m_view.editor()->handleEvent(event);
  }
  return false;
}

void FormController::send() {
  // Cases obligatoires
  int order[k_maxCells * 2];
  int n = orderedCells(this, order);
  for (int i = 0; i < n; i++) {
    int c = order[i];
    if (m_template->cells[c].required && m_values.text(c)[0] == 0) {
      m_selected = c;
      m_footer = I18n::Message::IaFillCell;
      m_footerWarning = true;
      ensureSelectionVisible();
      m_view.reload();
      return;
    }
  }
  m_footer = I18n::Message::IaFormFooter;
  m_footerWarning = false;
  Assembler a(m_template, &m_values);
  m_template->build(a);
  historyAdd(m_template->id, a.equation(), &m_values, m_template->numberOfCells);
  m_answerController->ask(I18n::translate(m_familyName), a.equation(), a.taskText());
  stack()->push(m_answerController);
}

}
