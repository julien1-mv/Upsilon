#ifndef IA_TEMPLATES_H
#define IA_TEMPLATES_H

#include <apps/i18n.h>
#include <poincare/layout.h>
#include <stdint.h>

namespace Ia {

/* Formulaires à compléter de l'appli IA.
 *
 * Un formulaire = des cases (expressions ou listes de choix) et des lignes qui les mettent
 * en forme comme l'équation elle-même. Une ligne est décrite par une petite chaîne :
 *   #a ... #q  case n° 0 ... 16
 *   $F / $V    texte choisi dans la case « fonction » / « variable »
 *   &a ... &q  valeur d'une case, affichée sans être modifiable ici
 *   @a ... @z  petit mot traduit (voir k_hints dans templates.cpp)
 *   `3         petit exposant (x`3 -> x³)
 *   %2 (début) ligne visible si le modèle de fonction choisi est le n° 2
 *   ?3 (début) ligne visible si la taille choisie (matrices) est >= 3
 *   [3 ... ]   morceau visible si la taille choisie est >= 3
 *   autre      texte affiché tel quel (police normale)
 */

constexpr int k_maxCells = 34;
constexpr int k_maxRows = 14;
constexpr int k_cellTextSize = 96;

enum class CellKind : uint8_t { Expression, Choice };

struct CellDef {
  CellKind kind;
  const char * placeholder;     // valeur par défaut si la case est vide (nullptr : pas de défaut)
  bool required;                // case à remplir obligatoirement
  const char * const * choices; // pour une liste de choix
  uint8_t numberOfChoices;
  const I18n::Message * messages;  // choix traduits (remplace choices), ou nullptr
};

const char * choiceText(const CellDef & d, int k);

class FormValues {
public:
  const char * text(int cell) const { return m_text[cell]; }
  void setText(int cell, const char * text);
  int choice(int cell) const { return m_choice[cell]; }
  void setChoice(int cell, int c) { m_choice[cell] = c; }
  void clear();
private:
  char m_text[k_maxCells][k_cellTextSize];
  uint8_t m_choice[k_maxCells];
};

struct TemplateDef;

/* Assemble à la fois l'aperçu (joli, en Layout), le texte de l'équation (envoyé et
 * affiché dans l'en-tête de la réponse) et la consigne pour l'IA. */
class Assembler {
public:
  Assembler(const TemplateDef * t, const FormValues * v);
  // valeur d'une case : son texte, ou sa valeur par défaut
  const char * value(int cell) const;
  bool isEmpty(int cell) const;
  const char * choice(int cell) const;
  int choiceIndex(int cell) const;
  // Équation : symbole, expression, terme « coefficient × symbole »
  void symbol(const char * s);
  void expression(const char * text, bool parenthesesIfSum = false);
  void cell(int c, bool parenthesesIfSum = false) { expression(value(c), parenthesesIfSum); }
  void term(int coefficientCell, const char * symbol);
  // Consigne pour l'IA (en anglais : la langue de la réponse est imposée à part)
  void task(const char * format, ...);
  // Aperçu et texte construits à la main (formulaires à modèle de fonction)
  void setPreview(Poincare::Layout l) { m_preview = l; }
  void setEquation(const char * text) { m_equation[0] = 0; appendText(text); }
  const char * equation() const { return m_equation; }
  const char * taskText() const { return m_task; }
  Poincare::Layout preview() const { return m_preview; }
private:
  void appendText(const char * s);
  void appendLayout(Poincare::Layout l);
  const TemplateDef * m_template;
  const FormValues * m_values;
  Poincare::Layout m_preview;
  char m_equation[400];
  char m_task[900];
  bool m_firstTerm;
public:
  void startTerms() { m_firstTerm = true; }
  void endTerms() { if (m_firstTerm) symbol("0"); }
};

struct TemplateDef {
  const char * id;              // identifiant stable (historique)
  I18n::Message title;
  const CellDef * cells;
  uint8_t numberOfCells;
  const char * const * rows;
  uint8_t numberOfRows;
  int8_t functionCell;          // case « fonction » ($F), -1 si aucune
  int8_t variableCell;          // case « variable » ($V), -1 si aucune
  int8_t sizeCell;              // case « taille » des matrices, -1 si aucune
  int8_t modelCell;             // case « modèle de fonction », -1 si aucune
  void (*build)(Assembler & a);
};

// Formulaire d'une famille du menu et de son option (option -1 : famille sans option)
const TemplateDef * templateFor(int family, int option);
const TemplateDef * templateWithId(const char * id);
I18n::Message hintMessage(char c);

// Parenthèses « système » (invisibles) de la sérialisation NumWorks -> vraies parenthèses
void cleanSerialization(char * text);
// L'inverse pour l'affichage : « ^( ... ) » -> parenthèses invisibles (e^(4x) s'affiche e⁴ˣ)
void hidePowerParentheses(char * text);
// Texte → joli layout (ou texte brut s'il ne s'analyse pas)
Poincare::Layout layoutFromText(const char * text, const KDFont * font = KDFont::LargeFont);

}

#endif
