#include "preferences_persist.h"
#include "global_preferences.h"
#include <poincare/preferences.h>
#include <ion/storage.h>
#include <string.h>

namespace PreferencesPersist {

static constexpr const char * k_name = "parametres";
static constexpr const char * k_extension = "prf";
static constexpr uint8_t k_version = 1;

struct Saved {
  uint8_t version, language, country, showPopUp, autocomplete, syntax, clearShift, fontSmall;
  uint8_t extWrite, extShown, angle, display, edition, complex, digits, symMul, symFunc, pythonFont;
  int16_t brightness, suspend, dimming, brightnessShortcut;
};

static Saved s_last;
static bool s_ready = false;

static void read(Saved * s) {
  memset(s, 0, sizeof(Saved));
  GlobalPreferences * g = GlobalPreferences::sharedGlobalPreferences();
  Poincare::Preferences * p = Poincare::Preferences::sharedPreferences();
  s->version = k_version;
  s->language = (uint8_t)g->language();
  s->country = (uint8_t)g->country();
  s->showPopUp = g->showPopUp();
  s->autocomplete = g->autocomplete();
  s->syntax = g->syntaxhighlighting();
  s->clearShift = g->clearShift();
  s->fontSmall = g->font() == KDFont::SmallFont;
  s->extWrite = g->externalAppWritePermission();
  s->extShown = g->externalAppShown();
  s->angle = (uint8_t)p->angleUnit();
  s->display = (uint8_t)p->displayMode();
  s->edition = (uint8_t)p->editionMode();
  s->complex = (uint8_t)p->complexFormat();
  s->digits = p->numberOfSignificantDigits();
  s->symMul = (uint8_t)p->symbolOfMultiplication();
  s->symFunc = (uint8_t)p->symbolOfFunction();
  s->pythonFont = (uint8_t)p->pythonFont();
  s->brightness = g->brightnessLevel();
  s->suspend = g->idleBeforeSuspendSeconds();
  s->dimming = g->idleBeforeDimmingSeconds();
  s->brightnessShortcut = g->brightnessShortcut();
}

void load() {
  Ion::Storage::Record r = Ion::Storage::sharedStorage()->recordBaseNamedWithExtension(k_name, k_extension);
  if (!r.isNull()) {
    Ion::Storage::Record::Data d = r.value();
    Saved s;
    if (d.size == sizeof(Saved)) {
      memcpy(&s, d.buffer, sizeof(Saved));
      if (s.version == k_version && s.language < I18n::NumberOfLanguages && s.country < I18n::NumberOfCountries) {
        GlobalPreferences * g = GlobalPreferences::sharedGlobalPreferences();
        Poincare::Preferences * p = Poincare::Preferences::sharedPreferences();
        g->setLanguage((I18n::Language)s.language);
        g->setCountry((I18n::Country)s.country);
        g->setShowPopUp(s.showPopUp);
        g->setAutocomplete(s.autocomplete);
        g->setSyntaxhighlighting(s.syntax);
        g->setClearShift(s.clearShift);
        g->setFont(s.fontSmall ? KDFont::SmallFont : KDFont::LargeFont);
        g->setExternalAppWritePermission(s.extWrite);
        g->setExternalAppShown(s.extShown);
        p->setAngleUnit((Poincare::Preferences::AngleUnit)s.angle);
        p->setDisplayMode((Poincare::Preferences::PrintFloatMode)s.display);
        p->setEditionMode((Poincare::Preferences::EditionMode)s.edition);
        p->setComplexFormat((Poincare::Preferences::ComplexFormat)s.complex);
        if (s.digits > 0) p->setNumberOfSignificantDigits(s.digits);
        p->setSymbolMultiplication((Poincare::Preferences::SymbolMultiplication)s.symMul);
        p->setSymbolOfFunction((Poincare::Preferences::SymbolFunction)s.symFunc);
        p->setPythonFont((Poincare::Preferences::PythonFont)s.pythonFont);
        g->setBrightnessLevel(s.brightness);
        if (s.suspend > 0) g->setIdleBeforeSuspendSeconds(s.suspend);
        if (s.dimming > 0) g->setIdleBeforeDimmingSeconds(s.dimming);
        g->setBrightnessShortcut(s.brightnessShortcut);
      }
    }
  }
  read(&s_last);
  s_ready = true;
}

void saveIfChanged() {
  if (!s_ready) return;
  Saved now;
  read(&now);
  if (memcmp(&now, &s_last, sizeof(Saved)) == 0) return;
  s_last = now;
  Ion::Storage * st = Ion::Storage::sharedStorage();
  Ion::Storage::Record r = st->recordBaseNamedWithExtension(k_name, k_extension);
  if (r.isNull()) {
    st->createRecordWithExtension(k_name, k_extension, &now, sizeof(Saved));
  } else {
    r.setValue(Ion::Storage::Record::Data{&now, sizeof(Saved)});
  }
}

}
