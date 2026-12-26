#include "history.h"
#include <ion/storage.h>
#include <string.h>
#include <stdio.h>

namespace Ia {

/* Format : entrées séparées par RS (0x1e), la plus récente en premier.
 * Une entrée : id US équation US case0 US case1 ...   (US = 0x1f)
 * Une case : son texte, GS (0x1d), puis le n° du choix (un chiffre). */
static constexpr char RS = 0x1e, US = 0x1f, GS = 0x1d;
static constexpr const char * k_baseName = "ia_historique";
static constexpr const char * k_extension = "iah";
static constexpr int k_maxSize = 3072;

static char s_buffer[k_maxSize + 1];   // copie de travail (pas sur la pile)

static int load() {
  Ion::Storage::Record r = Ion::Storage::sharedStorage()->recordBaseNamedWithExtension(k_baseName, k_extension);
  if (r.isNull()) { s_buffer[0] = 0; return 0; }
  Ion::Storage::Record::Data d = r.value();
  int n = d.size < (size_t)k_maxSize ? (int)d.size : k_maxSize;
  memcpy(s_buffer, d.buffer, n);
  s_buffer[n] = 0;
  return n;
}

static void save(const char * data, int size) {
  Ion::Storage * st = Ion::Storage::sharedStorage();
  Ion::Storage::Record r = st->recordBaseNamedWithExtension(k_baseName, k_extension);
  if (size == 0) {
    if (!r.isNull()) r.destroy();
    return;
  }
  if (r.isNull()) {
    st->createRecordWithExtension(k_baseName, k_extension, data, size);
  } else {
    r.setValue(Ion::Storage::Record::Data{data, (size_t)size});
  }
}

// Début de l'entrée n (ou nullptr)
static const char * entryStart(const char * buffer, int index) {
  const char * p = buffer;
  for (int i = 0; i < index; i++) {
    p = strchr(p, RS);
    if (!p) return nullptr;
    p++;
  }
  return *p ? p : nullptr;
}

static int entryLength(const char * start) {
  const char * e = strchr(start, RS);
  return e ? (int)(e - start + 1) : (int)strlen(start);
}

void historyAdd(const char * templateId, const char * equation, const FormValues * values, int numberOfCells) {
  static char entry[1024];
  int n = snprintf(entry, sizeof(entry), "%s%c%s", templateId, US, equation);
  for (int c = 0; c < numberOfCells && n < (int)sizeof(entry) - 8; c++) {
    n += snprintf(entry + n, sizeof(entry) - n, "%c%s%c%d", US, values ? values->text(c) : "", GS, values ? values->choice(c) : 0);
  }
  if (n >= (int)sizeof(entry) - 2) n = sizeof(entry) - 2;
  entry[n++] = RS;
  entry[n] = 0;
  int oldSize = load();
  // Pas de doublon : on retire la même question si elle est déjà là
  for (int i = 0; ; i++) {
    const char * s = entryStart(s_buffer, i);
    if (!s) break;
    int len = entryLength(s);
    if (len == n && memcmp(s, entry, n) == 0) {
      memmove((char *)s, s + len, strlen(s + len) + 1);
      oldSize -= len;
      break;
    }
  }
  // Nouvelle entrée en tête, puis on coupe : 12 entrées et 3 Ko au plus
  static char merged[k_maxSize + 1024 + 1];
  memcpy(merged, entry, n);
  memcpy(merged + n, s_buffer, oldSize);
  int total = n + oldSize;
  merged[total] = 0;
  const char * cut = entryStart(merged, k_maxHistory);
  if (cut) total = (int)(cut - merged);
  while (total > k_maxSize) {
    // retire la dernière entrée
    int count = 0;
    while (entryStart(merged, count + 1) && entryStart(merged, count + 1) < merged + total) count++;
    const char * last = entryStart(merged, count);
    if (!last || last == merged) { total = 0; break; }
    total = (int)(last - merged);
  }
  save(merged, total);
}

int historyCount() {
  load();
  int n = 0;
  while (entryStart(s_buffer, n)) n++;
  return n;
}

bool historyEntry(int index, char * id, int idSize, char * equation, int equationSize, FormValues * values) {
  load();
  const char * s = entryStart(s_buffer, index);
  if (!s) return false;
  int len = entryLength(s);
  if (len > 0 && s[len - 1] == RS) len--;
  const char * end = s + len;
  // id
  const char * f = s;
  const char * sep = (const char *)memchr(f, US, end - f);
  if (!sep) sep = end;
  if (id) { int l = (int)(sep - f) < idSize - 1 ? (int)(sep - f) : idSize - 1; memcpy(id, f, l); id[l] = 0; }
  if (sep == end) { if (equation) equation[0] = 0; return true; }
  // équation
  f = sep + 1;
  sep = (const char *)memchr(f, US, end - f);
  if (!sep) sep = end;
  if (equation) { int l = (int)(sep - f) < equationSize - 1 ? (int)(sep - f) : equationSize - 1; memcpy(equation, f, l); equation[l] = 0; }
  if (values) {
    values->clear();
    int c = 0;
    while (sep < end && c < k_maxCells) {
      f = sep + 1;
      sep = (const char *)memchr(f, US, end - f);
      if (!sep) sep = end;
      const char * g = (const char *)memchr(f, GS, sep - f);
      const char * textEnd = g ? g : sep;
      char text[k_cellTextSize];
      int l = (int)(textEnd - f) < k_cellTextSize - 1 ? (int)(textEnd - f) : k_cellTextSize - 1;
      memcpy(text, f, l); text[l] = 0;
      values->setText(c, text);
      if (g && g + 1 < sep) values->setChoice(c, g[1] - '0');
      c++;
    }
  }
  return true;
}

void historyRemove(int index) {
  int size = load();
  const char * s = entryStart(s_buffer, index);
  if (!s) return;
  int len = entryLength(s);
  memmove((char *)s, s + len, strlen(s + len) + 1);
  save(s_buffer, size - len);
}

static char s_pending[160];
void setPendingQuestion(const char * text) { strlcpy(s_pending, text ? text : "", sizeof(s_pending)); }
const char * pendingQuestion() { return s_pending; }
void clearPendingQuestion() { s_pending[0] = 0; }
static bool s_openRequest = false;
void requestOpenIa() { s_openRequest = true; }
bool takeOpenIaRequest() { bool r = s_openRequest; s_openRequest = false; return r; }

}
