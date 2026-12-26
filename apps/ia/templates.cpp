#include "templates.h"
#include <apps/shared/poincare_helpers.h>
#include <poincare/expression.h>
#include <poincare/horizontal_layout.h>
#include <poincare/layout_helper.h>
#include <poincare/preferences.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

using namespace Poincare;

namespace Ia {

using M = I18n::Message;

/* ---------- Valeurs ---------- */

void FormValues::setText(int cell, const char * text) {
  strlcpy(m_text[cell], text ? text : "", k_cellTextSize);
}

void FormValues::clear() {
  for (int i = 0; i < k_maxCells; i++) { m_text[i][0] = 0; m_choice[i] = 0; }
}

void cleanSerialization(char * text) {
  for (char * p = text; *p; p++) {
    if (*p == 0x12) *p = '(';
    else if (*p == 0x13) *p = ')';
  }
}

void hidePowerParentheses(char * text) {
  for (char * p = text; *p; p++) {
    if (p[0] == '^' && p[1] == '(') {
      int depth = 0;
      for (char * q = p + 1; *q; q++) {
        if (*q == '(') depth++;
        else if (*q == ')' && --depth == 0) { p[1] = 0x12; *q = 0x13; break; }
      }
    }
  }
}

/* ---------- Texte -> layout ---------- */

Layout layoutFromText(const char * text, const KDFont * font) {
  if (!text || !text[0]) {
    return LayoutHelper::String("", 0, font);
  }
  char buffer[k_cellTextSize * 2];
  strlcpy(buffer, text, sizeof(buffer));
  hidePowerParentheses(buffer);
  Expression e = Expression::Parse(buffer, nullptr, false);
  if (!e.isUninitialized()) {
    Layout l = e.createLayout(Preferences::PrintFloatMode::Decimal, Preferences::sharedPreferences()->numberOfSignificantDigits());
    if (!l.isUninitialized()) { return l; }
  }
  return LayoutHelper::String(text, strlen(text), font);
}

/* ---------- Assemblage ---------- */

Assembler::Assembler(const TemplateDef * t, const FormValues * v) :
  m_template(t),
  m_values(v),
  m_preview(HorizontalLayout::Builder()),
  m_equation{0},
  m_task{0},
  m_firstTerm(true)
{
}

bool Assembler::isEmpty(int cell) const {
  return m_values->text(cell)[0] == 0;
}

const char * Assembler::value(int cell) const {
  if (!isEmpty(cell)) { return m_values->text(cell); }
  const char * p = m_template->cells[cell].placeholder;
  return p ? p : "";
}

const char * Assembler::choice(int cell) const {
  const CellDef & d = m_template->cells[cell];
  int c = m_values->choice(cell);
  return (c >= 0 && c < d.numberOfChoices) ? d.choices[c] : "";
}

void Assembler::appendText(const char * s) {
  // ℯ (e de la touche e^x) -> e, plus lisible pour l'IA
  size_t n = strlen(m_equation);
  while (*s && n < sizeof(m_equation) - 1) {
    if ((uint8_t)s[0] == 0xE2 && (uint8_t)s[1] == 0x84 && (uint8_t)s[2] == 0xAF) { m_equation[n++] = 'e'; s += 3; continue; }
    if (*s == 0x12) { m_equation[n++] = '('; s++; continue; }
    if (*s == 0x13) { m_equation[n++] = ')'; s++; continue; }
    m_equation[n++] = *s++;
  }
  m_equation[n] = 0;
}

void Assembler::appendLayout(Layout l) {
  HorizontalLayout h = static_cast<HorizontalLayout &>(m_preview);
  h.addOrMergeChildAtIndex(l, h.numberOfChildren(), false);
}

void Assembler::symbol(const char * s) {
  appendText(s);
  appendLayout(LayoutHelper::String(s, strlen(s)));
}

// Vrai si le texte contient un + ou un - hors parenthèses, ailleurs qu'au tout début
static bool hasTopLevelSum(const char * s) {
  int depth = 0;
  for (int i = 0; s[i]; i++) {
    char c = s[i];
    if (c == '(' || c == '[' || c == '{' || c == 0x12) depth++;
    else if (c == ')' || c == ']' || c == '}' || c == 0x13) depth--;
    else if (depth == 0 && i > 0 && (c == '+' || c == '-')) {
      char p = s[i - 1];
      if (p != 'E' && p != '^') return true;  // 1E-3, x^-1 : pas une somme
    }
  }
  return false;
}

void Assembler::expression(const char * text, bool parenthesesIfSum) {
  bool paren = parenthesesIfSum && hasTopLevelSum(text);
  if (paren) appendText("(");
  appendText(text);
  if (paren) appendText(")");
  Layout l = layoutFromText(text);
  appendLayout(paren ? LayoutHelper::Parentheses(l, false) : l);
}

void Assembler::term(int coefficientCell, const char * sym) {
  const char * v = value(coefficientCell);
  while (*v == ' ') v++;
  if (v[0] == 0 || strcmp(v, "0") == 0) return;
  bool sum = hasTopLevelSum(v);
  bool negative = !sum && v[0] == '-';
  const char * body = negative ? v + 1 : v;
  if (m_firstTerm) {
    if (negative) symbol("-");
  } else {
    symbol(negative ? "-" : "+");
  }
  m_firstTerm = false;
  if (strcmp(body, "1") == 0 && sym[0]) {
    symbol(sym);
    return;
  }
  expression(body, true);
  if (sym[0]) {
    // Dans le texte, « * » sauf après un simple nombre (5y' reste lisible)
    bool number = true;
    for (const char * p = body; *p; p++) {
      if (!((*p >= '0' && *p <= '9') || *p == '.')) { number = false; break; }
    }
    if (!number) appendText("*");
    appendText(sym);
    appendLayout(LayoutHelper::String(sym, strlen(sym)));
  }
}

void Assembler::task(const char * format, ...) {
  va_list args;
  va_start(args, format);
  vsnprintf(m_task, sizeof(m_task), format, args);
  va_end(args);
}

/* ---------- Petits mots traduits (@x dans les lignes) ---------- */

I18n::Message hintMessage(char c) {
  switch (c) {
    case 'v': return M::IaHintVariable;
    case 'u': return M::IaHintFunction;
    case 'o': return M::IaHintOrder;
    case 'd': return M::IaHintFrom;
    case 't': return M::IaHintTo;
    case 'e': return M::IaHintEvalAt;
    case 'p': return M::IaHintAtPoint;
    case 'w': return M::IaHintWrt;
    case 's': return M::IaHintSize;
    case 'l': return M::IaHintFromLeft;
    case 'r': return M::IaHintFromRight;
    case 'c': return M::IaHintConditions;
    case 'k': return M::IaHintUnknown;
    default: return M::Default;
  }
}

/* ---------- Listes de choix ---------- */

static const char * const k_functions[] = {"y", "z", "f", "u", "x"};
static const char * const k_variables[] = {"x", "t", "y", "z"};
static const char * const k_partialVariables[] = {"x", "y", "z"};
static const char * const k_sizes[] = {"2×2", "3×3", "4×4"};

#define N(a) static_cast<uint8_t>(sizeof(a) / sizeof(a[0]))
#define EXPR(p, req) {CellKind::Expression, p, req, nullptr, 0}
#define CHOICE(list) {CellKind::Choice, nullptr, false, list, N(list)}

/* ---------- Équations différentielles ---------- */
// cases : 0 fonction, 1 variable, 2.. coefficients, second membre, conditions

static const CellDef k_ode1Cells[] = {CHOICE(k_functions), CHOICE(k_variables), EXPR("1", false), EXPR("0", false), EXPR("0", false), EXPR("0", false), EXPR(nullptr, false)};
static const char * const k_ode1Rows[] = {"@u #a ( #b )", "#c$F' + #d$F = #e"};
static const char * const k_ode1cRows[] = {"@u #a ( #b )", "#c$F' + #d$F = #e", "@c  $F( #f ) = #g"};

static void buildOde1(Assembler & a, bool condition) {
  const char * F = a.choice(0); const char * V = a.choice(1);
  char d1[8]; snprintf(d1, sizeof(d1), "%s'", F);
  a.startTerms(); a.term(2, d1); a.term(3, F); a.endTerms();
  a.symbol("="); a.cell(4);
  if (condition && !a.isEmpty(6)) {
    a.task("Solve the first order differential equation %s, where %s is a function of %s, "
           "with the initial condition %s(%s)=%s. Give the general solution, then the particular solution.",
           a.equation(), F, V, F, a.value(5), a.value(6));
  } else {
    a.task("Solve the first order differential equation %s, where %s is a function of %s. Give the general solution.",
           a.equation(), F, V);
  }
}
static void buildOde1Plain(Assembler & a) { buildOde1(a, false); }
static void buildOde1Cond(Assembler & a) { buildOde1(a, true); }

static const CellDef k_ode2Cells[] = {CHOICE(k_functions), CHOICE(k_variables), EXPR("1", false), EXPR("0", false), EXPR("0", false), EXPR("0", false), EXPR("0", false), EXPR(nullptr, false), EXPR(nullptr, false)};
static const char * const k_ode2Rows[] = {"@u #a ( #b )", "#c$F'' + #d$F' + #e$F", "= #f"};
static const char * const k_ode2cRows[] = {"@u #a ( #b )", "#c$F'' + #d$F' + #e$F", "= #f", "@c  $F( #g ) = #h", "$F'( &g ) = #i"};

static void buildOde2(Assembler & a, bool conditions) {
  const char * F = a.choice(0); const char * V = a.choice(1);
  char d2[8]; snprintf(d2, sizeof(d2), "%s''", F);
  char d1[8]; snprintf(d1, sizeof(d1), "%s'", F);
  a.startTerms(); a.term(2, d2); a.term(3, d1); a.term(4, F); a.endTerms();
  a.symbol("="); a.cell(5);
  if (conditions && (!a.isEmpty(7) || !a.isEmpty(8))) {
    char cond[200] = "";
    if (!a.isEmpty(7)) snprintf(cond, sizeof(cond), "%s(%s)=%s", F, a.value(6), a.value(7));
    if (!a.isEmpty(8)) {
      size_t l = strlen(cond);
      snprintf(cond + l, sizeof(cond) - l, "%s%s'(%s)=%s", l ? ", " : "", F, a.value(6), a.value(8));
    }
    a.task("Solve the second order differential equation %s, where %s is a function of %s, "
           "with the initial conditions %s. Give the general solution, then the particular solution.",
           a.equation(), F, V, cond);
  } else {
    a.task("Solve the second order differential equation %s, where %s is a function of %s. Give the general solution.",
           a.equation(), F, V);
  }
}
static void buildOde2Plain(Assembler & a) { buildOde2(a, false); }
static void buildOde2Cond(Assembler & a) { buildOde2(a, true); }

/* ---------- Dérivées ---------- */
// 0 variable, 1 f, 2 point (facultatif), 3 ordre n

static const CellDef k_derCells[] = {CHOICE(k_variables), EXPR(nullptr, true), EXPR(nullptr, false), EXPR("3", false)};
static const char * const k_derRows[] = {"@v #a", "f($V) = #b", "@e #c"};
static const char * const k_derNRows[] = {"@v #a", "f($V) = #b", "@o #d", "@e #c"};

static void buildDerivative(Assembler & a, const char * order) {
  const char * V = a.choice(0);
  a.symbol("f("); a.symbol(V); a.symbol(")="); a.cell(1);
  char at[160] = "";
  if (!a.isEmpty(2)) snprintf(at, sizeof(at), " Then evaluate it at %s=%s.", V, a.value(2));
  a.task("Compute the %s derivative of %s with respect to %s and simplify it.%s", order, a.equation(), V, at);
}
static void buildDer1(Assembler & a) { buildDerivative(a, "first"); }
static void buildDer2(Assembler & a) { buildDerivative(a, "second"); }
static void buildDerN(Assembler & a) {
  char order[64]; snprintf(order, sizeof(order), "order %s", a.value(3));
  buildDerivative(a, order);
}

static const CellDef k_partialCells[] = {EXPR(nullptr, true), CHOICE(k_partialVariables), EXPR("1", false)};
static const char * const k_partialRows[] = {"f = #a", "@w #b", "@o #c"};
static void buildPartial(Assembler & a) {
  a.symbol("f="); a.cell(0);
  a.task("Compute the partial derivative of order %s of %s with respect to %s and simplify it.", a.value(2), a.equation(), a.choice(1));
}

/* ---------- Primitive ---------- */

static const CellDef k_antiCells[] = {CHOICE(k_variables), EXPR(nullptr, true)};
static const char * const k_antiRows[] = {"@v #a", "f($V) = #b"};
static void buildAnti(Assembler & a) {
  const char * V = a.choice(0);
  a.symbol("f("); a.symbol(V); a.symbol(")="); a.cell(1);
  a.task("Find an antiderivative of %s with respect to %s.", a.equation(), V);
}

/* ---------- Intégrales ---------- */
// simple : 0 variable, 1 a, 2 b, 3 f

static const CellDef k_int1Cells[] = {CHOICE(k_variables), EXPR(nullptr, false), EXPR(nullptr, false), EXPR(nullptr, true)};
static const char * const k_int1Rows[] = {"@v #a", "∫ @d #b @t #c", "f($V) = #d"};
static void buildInt1(Assembler & a) {
  const char * V = a.choice(0);
  a.symbol("f("); a.symbol(V); a.symbol(")="); a.cell(3);
  if (a.isEmpty(1) || a.isEmpty(2)) {
    a.task("Compute the indefinite integral of %s with respect to %s.", a.equation(), V);
  } else {
    a.task("Compute the integral of %s with respect to %s from %s=%s to %s=%s. Give the exact value, then an approximate value.",
           a.equation(), V, V, a.value(1), V, a.value(2));
  }
}

static const CellDef k_int2Cells[] = {EXPR(nullptr, true), EXPR(nullptr, true), EXPR(nullptr, true), EXPR(nullptr, true), EXPR(nullptr, true), EXPR(nullptr, true), EXPR(nullptr, true)};
static const char * const k_int2Rows[] = {"f(x,y) = #a", "x : @d #b @t #c", "y : @d #d @t #e"};
static const char * const k_int3Rows[] = {"f(x,y,z) = #a", "x : @d #b @t #c", "y : @d #d @t #e", "z : @d #f @t #g"};
static void buildInt2(Assembler & a) {
  a.symbol("f="); a.cell(0);
  a.task("Compute the double integral of %s for x from %s to %s and y from %s to %s. Give the exact value.",
         a.equation(), a.value(1), a.value(2), a.value(3), a.value(4));
}
static void buildInt3(Assembler & a) {
  a.symbol("f="); a.cell(0);
  a.task("Compute the triple integral of %s for x from %s to %s, y from %s to %s and z from %s to %s. Give the exact value.",
         a.equation(), a.value(1), a.value(2), a.value(3), a.value(4), a.value(5), a.value(6));
}

/* ---------- Équations et systèmes ---------- */

static const CellDef k_eq1Cells[] = {CHOICE(k_variables), EXPR(nullptr, true), EXPR("0", false)};
static const char * const k_eq1Rows[] = {"@k #a", "#b = #c"};
static void buildEq1(Assembler & a) {
  a.cell(1); a.symbol("="); a.cell(2);
  a.task("Solve the equation %s for %s. Give all exact solutions (real ones, and complex ones if there are no real solutions).",
         a.equation(), a.choice(0));
}

static const CellDef k_sys2Cells[] = {EXPR("0", false), EXPR("0", false), EXPR("0", false), EXPR("0", false), EXPR("0", false), EXPR("0", false)};
static const char * const k_sys2Rows[] = {"#a x + #b y = #c", "#d x + #e y = #f"};
static const CellDef k_sys3Cells[] = {EXPR("0", false), EXPR("0", false), EXPR("0", false), EXPR("0", false), EXPR("0", false), EXPR("0", false),
                                     EXPR("0", false), EXPR("0", false), EXPR("0", false), EXPR("0", false), EXPR("0", false), EXPR("0", false)};
static const char * const k_sys3Rows[] = {"#a x + #b y + #c z = #d", "#e x + #f y + #g z = #h", "#i x + #j y + #k z = #l"};

static void buildSystem(Assembler & a, int unknowns) {
  static const char * const vars[] = {"x", "y", "z"};
  int width = unknowns + 1;
  for (int r = 0; r < unknowns; r++) {
    if (r > 0) a.symbol(" ; ");
    a.startTerms();
    for (int c = 0; c < unknowns; c++) a.term(r * width + c, vars[c]);
    a.endTerms();
    a.symbol("="); a.cell(r * width + unknowns);
  }
  a.task("Solve the system of %d linear equations: %s. Unknowns: %s.", unknowns, a.equation(), unknowns == 2 ? "x, y" : "x, y, z");
}
static void buildSys2(Assembler & a) { buildSystem(a, 2); }
static void buildSys3(Assembler & a) { buildSystem(a, 3); }

/* ---------- Limites ---------- */
// 0 variable, 1 f, 2 a

static const CellDef k_limCells[] = {CHOICE(k_variables), EXPR(nullptr, true), EXPR("0", false)};
static const char * const k_limPointRows[] = {"@v #a", "f($V) = #b", "$V → #c"};
static const char * const k_limPlusRows[] = {"@v #a", "f($V) = #b", "$V → +∞"};
static const char * const k_limMinusRows[] = {"@v #a", "f($V) = #b", "$V → -∞"};
static const char * const k_limLeftRows[] = {"@v #a", "f($V) = #b", "$V → #c @l"};
static const char * const k_limRightRows[] = {"@v #a", "f($V) = #b", "$V → #c @r"};

static void buildLimit(Assembler & a, const char * to, const char * side) {
  const char * V = a.choice(0);
  a.symbol("f("); a.symbol(V); a.symbol(")="); a.cell(1);
  a.task("Compute the limit of %s as %s tends to %s%s.", a.equation(), V, to ? to : a.value(2), side);
}
static void buildLimPoint(Assembler & a) { buildLimit(a, nullptr, ""); }
static void buildLimPlus(Assembler & a) { buildLimit(a, "+infinity", ""); }
static void buildLimMinus(Assembler & a) { buildLimit(a, "-infinity", ""); }
static void buildLimLeft(Assembler & a) { buildLimit(a, nullptr, " from the left"); }
static void buildLimRight(Assembler & a) { buildLimit(a, nullptr, " from the right"); }

/* ---------- Développement limité ---------- */

static const CellDef k_taylorCells[] = {CHOICE(k_variables), EXPR(nullptr, true), EXPR("0", false), EXPR("3", false)};
static const char * const k_taylorRows[] = {"@v #a", "f($V) = #b", "@p #c", "@o #d"};
static void buildTaylor(Assembler & a) {
  const char * V = a.choice(0);
  a.symbol("f("); a.symbol(V); a.symbol(")="); a.cell(1);
  a.task("Compute the Taylor expansion (développement limité) of %s at %s=%s up to order %s.", a.equation(), V, a.value(2), a.value(3));
}

/* ---------- Matrices ---------- */
// 0 taille, puis m(i,j) = case 1 + 4i + j

static const CellDef k_matrixCells[] = {CHOICE(k_sizes),
  EXPR("0", false), EXPR("0", false), EXPR("0", false), EXPR("0", false),
  EXPR("0", false), EXPR("0", false), EXPR("0", false), EXPR("0", false),
  EXPR("0", false), EXPR("0", false), EXPR("0", false), EXPR("0", false),
  EXPR("0", false), EXPR("0", false), EXPR("0", false), EXPR("0", false)};
static const char * const k_matrixRows[] = {"@s #a", "#b #c[3 #d][4 #e]", "#f #g[3 #h][4 #i]", "?3#j #k #l[4 #m]", "?4#n #o #p #q"};

static void buildMatrix(Assembler & a, const char * operation) {
  int n = a.choice(0)[0] - '0';
  // Texte NumWorks [[a,b][c,d]] : l'aperçu devient une vraie matrice
  char m[400] = "[";
  for (int i = 0; i < n; i++) {
    strlcat(m, "[", sizeof(m));
    for (int j = 0; j < n; j++) {
      if (j > 0) strlcat(m, ",", sizeof(m));
      strlcat(m, a.value(1 + 4 * i + j), sizeof(m));
    }
    strlcat(m, "]", sizeof(m));
  }
  strlcat(m, "]", sizeof(m));
  a.expression(m);
  a.task("Compute the %s of the %dx%d matrix %s (written row by row).", operation, n, n, a.equation());
}
static void buildDet(Assembler & a) { buildMatrix(a, "determinant"); }
static void buildInverse(Assembler & a) { buildMatrix(a, "inverse"); }
static void buildEigen(Assembler & a) { buildMatrix(a, "eigenvalues and eigenvectors"); }

/* ---------- Catalogue ---------- */

#define T(id, title, cells, rows, f, v, s, build) {id, title, cells, N(cells), rows, N(rows), f, v, s, build}

static const TemplateDef k_templates[] = {
  T("der1", M::IaOrder1, k_derCells, k_derRows, -1, 0, -1, buildDer1),
  T("der2", M::IaOrder2, k_derCells, k_derRows, -1, 0, -1, buildDer2),
  T("dern", M::IaOrderN, k_derCells, k_derNRows, -1, 0, -1, buildDerN),
  T("dpar", M::IaPartialDerivative, k_partialCells, k_partialRows, -1, -1, -1, buildPartial),
  T("anti", M::IaAntiderivative, k_antiCells, k_antiRows, -1, 0, -1, buildAnti),
  T("int1", M::IaSimpleIntegral, k_int1Cells, k_int1Rows, -1, 0, -1, buildInt1),
  T("int2", M::IaDoubleIntegral, k_int2Cells, k_int2Rows, -1, -1, -1, buildInt2),
  T("int3", M::IaTripleIntegral, k_int2Cells, k_int3Rows, -1, -1, -1, buildInt3),
  T("ode1", M::IaOrder1, k_ode1Cells, k_ode1Rows, 0, 1, -1, buildOde1Plain),
  T("ode2", M::IaOrder2, k_ode2Cells, k_ode2Rows, 0, 1, -1, buildOde2Plain),
  T("ode1c", M::IaOrder1WithCondition, k_ode1Cells, k_ode1cRows, 0, 1, -1, buildOde1Cond),
  T("ode2c", M::IaOrder2WithConditions, k_ode2Cells, k_ode2cRows, 0, 1, -1, buildOde2Cond),
  T("eq1", M::IaOneUnknown, k_eq1Cells, k_eq1Rows, -1, 0, -1, buildEq1),
  T("sys2", M::IaTwoUnknowns, k_sys2Cells, k_sys2Rows, -1, -1, -1, buildSys2),
  T("sys3", M::IaThreeUnknowns, k_sys3Cells, k_sys3Rows, -1, -1, -1, buildSys3),
  T("limp", M::IaLimitAtPoint, k_limCells, k_limPointRows, -1, 0, -1, buildLimPoint),
  T("lim+", M::IaLimitPlusInfinity, k_limCells, k_limPlusRows, -1, 0, -1, buildLimPlus),
  T("lim-", M::IaLimitMinusInfinity, k_limCells, k_limMinusRows, -1, 0, -1, buildLimMinus),
  T("limg", M::IaLimitLeft, k_limCells, k_limLeftRows, -1, 0, -1, buildLimLeft),
  T("limd", M::IaLimitRight, k_limCells, k_limRightRows, -1, 0, -1, buildLimRight),
  T("dl", M::IaTaylorExpansion, k_taylorCells, k_taylorRows, -1, 0, -1, buildTaylor),
  T("det", M::IaDeterminant, k_matrixCells, k_matrixRows, -1, -1, 0, buildDet),
  T("inv", M::IaInverse, k_matrixCells, k_matrixRows, -1, -1, 0, buildInverse),
  T("eig", M::IaEigenvalues, k_matrixCells, k_matrixRows, -1, -1, 0, buildEigen),
};

static_assert(N(k_ode2Cells) <= k_maxCells, "trop de cases");
static_assert(N(k_matrixCells) <= k_maxCells, "trop de cases");
static_assert(N(k_ode2cRows) <= k_maxRows, "trop de lignes");

const TemplateDef * templateWithId(const char * id) {
  for (unsigned i = 0; i < N(k_templates); i++) {
    if (strcmp(k_templates[i].id, id) == 0) return &k_templates[i];
  }
  return nullptr;
}

const TemplateDef * templateFor(int family, int option) {
  // Ordre des familles : voir families.cpp
  static const char * const derivative[] = {"der1", "der2", "dern", "dpar"};
  static const char * const integral[] = {"int1", "int2", "int3"};
  static const char * const ode[] = {"ode1", "ode2", "ode1c", "ode2c"};
  static const char * const equation[] = {"eq1", "sys2", "sys3"};
  static const char * const limit[] = {"limp", "lim+", "lim-", "limg", "limd"};
  static const char * const matrix[] = {"det", "inv", "eig"};
  switch (family) {
    case 0: return option >= 0 && option < 4 ? templateWithId(derivative[option]) : nullptr;
    case 1: return templateWithId("anti");
    case 2: return option >= 0 && option < 3 ? templateWithId(integral[option]) : nullptr;
    case 3: return option >= 0 && option < 4 ? templateWithId(ode[option]) : nullptr;
    case 4: return option >= 0 && option < 3 ? templateWithId(equation[option]) : nullptr;
    case 5: return option >= 0 && option < 5 ? templateWithId(limit[option]) : nullptr;
    case 6: return templateWithId("dl");
    case 7: return option >= 0 && option < 3 ? templateWithId(matrix[option]) : nullptr;
    default: return nullptr;
  }
}

}
