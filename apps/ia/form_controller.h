#ifndef IA_FORM_CONTROLLER_H
#define IA_FORM_CONTROLLER_H

#include <escher.h>
#include "templates.h"

namespace Ia {

class AnswerController;

/* Écran « formulaire à compléter » : l'équation est dessinée avec des cases.
 *   flèches : changer de case     OK : modifier (ou ouvrir la liste)     EXE : envoyer à l'IA
 *   taper directement un chiffre, une lettre, une fonction... remplace le contenu de la case
 *   ⌫ : vider la case
 * La case modifiée s'édite en bas avec l'éditeur NumWorks (fractions, puissances...). */
class FormController : public ViewController, public LayoutFieldDelegate {
public:
  FormController(Responder * parentResponder, InputEventHandlerDelegate * inputEventHandlerDelegate, LayoutFieldDelegate * appDelegate, AnswerController * answerController);
  void setTemplate(const TemplateDef * t, I18n::Message familyName, const FormValues * values = nullptr);
  const char * title() override;
  DisplayParameter displayParameter() override { return DisplayParameter::WantsMaximumSpace; }
  const char * header() const { return m_header; }
  View * view() override { return &m_view; }
  void didBecomeFirstResponder() override;
  bool handleEvent(Ion::Events::Event event) override;
  // LayoutFieldDelegate
  bool layoutFieldShouldFinishEditing(LayoutField * layoutField, Ion::Events::Event event) override;
  bool layoutFieldDidReceiveEvent(LayoutField * layoutField, Ion::Events::Event event) override;
  bool layoutFieldDidFinishEditing(LayoutField * layoutField, Poincare::Layout layout, Ion::Events::Event event) override;
  bool layoutFieldDidAbortEditing(LayoutField * layoutField) override;
  void layoutFieldDidChangeSize(LayoutField * layoutField) override {}
  Poincare::Context * context() const override;

  // Pour la vue
  struct Segment {
    enum class Type : uint8_t { Text, Hint, Cell, Super } type;
    const char * text;
    int length;
    int cell;
    KDCoordinate width, height, baseline;
  };
  static constexpr int k_maxSegments = 24;
  int rowSegments(int row, Segment * segments) const;
  bool rowIsVisible(int row) const;
  const TemplateDef * templateDef() const { return m_template; }
  Poincare::Layout cellLayout(int c) const { return m_cellLayouts[c]; }
  bool cellShowsPlaceholder(int c) const;
  int selectedCell() const { return m_selected; }
  int choiceOf(int c) const { return m_values.choice(c); }
  bool isEditing() const { return m_editing; }
  bool dropdownOpen() const { return m_dropdown; }
  int dropdownIndex() const { return m_dropdownIndex; }
  Poincare::Layout preview() const { return m_preview; }
  I18n::Message footerMessage() const { return m_footer; }
  bool footerIsWarning() const { return m_footerWarning; }
private:
  class ContentView : public View {
  public:
    ContentView(FormController * controller, InputEventHandlerDelegate * inputEventHandlerDelegate);
    LayoutField * editor() { return &m_editor; }
    void drawRect(KDContext * ctx, KDRect rect) const override;
    void reload() { layoutSubviews(); markRectAsDirty(bounds()); }
    // Position des cases (après mise en page) : x, y, largeur, hauteur, ligne
    KDRect cellRect(int c) const { return KDRect(m_cellX[c], m_cellY[c], m_cellW[c], m_cellH[c]); }
    int cellRow(int c) const { return m_cellRow[c]; }
    KDCoordinate rowY(int r) const { return m_rowY[r]; }
    KDCoordinate rowHeight(int r) const { return m_rowHeight[r]; }
    void computeGeometry() const;
    KDCoordinate rowsTop() const;
    KDCoordinate rowsBottom() const;
  private:
    int numberOfSubviews() const override { return 1; }
    View * subviewAtIndex(int index) override { return &m_editor; }
    void layoutSubviews(bool force = false) override;
    void drawRow(KDContext * ctx, int row, KDCoordinate y, KDCoordinate height, KDCoordinate baseline) const;
    FormController * m_controller;
    LayoutField m_editor;
    mutable KDCoordinate m_cellX[k_maxCells], m_cellY[k_maxCells], m_cellW[k_maxCells], m_cellH[k_maxCells];
    mutable int8_t m_cellRow[k_maxCells];
    mutable KDCoordinate m_rowY[k_maxRows];
    mutable KDCoordinate m_rowHeight[k_maxRows];
    mutable KDCoordinate m_rowBaseline[k_maxRows];
    mutable KDCoordinate m_contentHeight;
  public:
    KDCoordinate m_scroll;
  };
  StackViewController * stack() { return static_cast<StackViewController *>(parentResponder()); }
  void refreshCell(int c);
  void refreshAll();
  void startEditing(bool keepText);
  void stopEditing();
  void moveHorizontally(int direction);
  void moveVertically(int direction);
  void selectFirstCell();
  void ensureSelectionVisible();
  bool cellIsVisible(int c) const;
  void send();
  int nextCell(int c) const;
  ContentView m_view;
  LayoutFieldDelegate * m_appDelegate;
  AnswerController * m_answerController;
  const TemplateDef * m_template;
  I18n::Message m_familyName;
  FormValues m_values;
  Poincare::Layout m_cellLayouts[k_maxCells];
  Poincare::Layout m_preview;
  int m_selected;
  bool m_editing;
  bool m_dropdown;
  int m_dropdownIndex;
  I18n::Message m_footer;
  bool m_footerWarning;
  char m_title[48];
  char m_header[80];
  bool m_resetScroll;
};

}

#endif
