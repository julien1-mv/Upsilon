#include "apps_container.h"
#include "global_preferences.h"
#include <poincare/init.h>
#include <string.h>
#ifdef ESP32_CALC
extern "C" void esp_rom_printf(const char *, ...);
#define T(m) esp_rom_printf("[upsilon] %s\n", m)
#else
#define T(m)
#endif

#ifndef DUMMY_MAIN
#define DUMMY_MAIN 0
#endif
#if DUMMY_MAIN
#include <kandinsky/ion_context.h>
#include <kandinsky/font.h>

/* Test du portage ESP32 : couche ion + kandinsky (polices) sans les apps */
void ion_main(int argc, const char * const argv[]) {
  Ion::Backlight::init();
  KDContext * ctx = KDIonContext::sharedContext();
  ctx->fillRect(KDRect(0, 0, Ion::Display::Width, Ion::Display::Height), KDColorWhite);
  ctx->fillRect(KDRect(0, 0, Ion::Display::Width, 18), KDColor::RGB24(0xFFB734));
  ctx->drawString("TEST PORTAGE ESP32", KDPoint(90, 1), KDFont::SmallFont, KDColorWhite, KDColor::RGB24(0xFFB734));
  ctx->drawString("kandinsky + ion : OK", KDPoint(40, 100), KDFont::LargeFont, KDColorBlack, KDColorWhite);
  int n = 0;
  while (1) {
    ctx->fillRect(KDRect(150, 150, 20, 20), (n & 1) ? KDColorRed : KDColorBlue);
    T(n & 1 ? "dummy: rouge" : "dummy: bleu");
    Ion::Keyboard::scan();   // envoie l'image à l'écran
    Ion::Timing::msleep(500);
    n++;
  }
}

#else

void ion_main(int argc, const char * const argv[]) {
  /* Lock OTP on older devices to prevent garbage being written where the PCB
   * version is read. */
#if 0 // We don't want OTP locked on omega :p
  Ion::Board::lockUnlockedPCBVersion();
#endif

#if EPSILON_GETOPT
  for (int i=1; i<argc; i++) {
    if (argv[i][0] != '-' || argv[i][1] != '-') {
      continue;
    }
    /* Option should be given at run-time:
     * $ ./epsilon.elf --language fr
     */
    if (strcmp(argv[i], "--language") == 0 && argc > i+1) {
      const char * requestedLanguageId = argv[i+1];
      if (strcmp(requestedLanguageId, "none") == 0) {
        continue;
      }
      for (int j = 0; j < I18n::NumberOfLanguages; j++) {
        if (strcmp(requestedLanguageId, I18n::LanguageISO6391Codes[j]) == 0) {
          GlobalPreferences::sharedGlobalPreferences()->setLanguage((I18n::Language)j);
          GlobalPreferences::sharedGlobalPreferences()->setCountry(I18n::DefaultCountryForLanguage[j]);
          break;
        }
      }
      continue;
    }

    /* Option should be given at run-time:
     * $ ./epsilon.elf --open-app code
     */
    const char * appNames[] = {"home", EPSILON_APPS_NAMES};
    if (strcmp(argv[i], "--open-app") == 0 && argc > i+1) {
      const char * requestedAppName = argv[i+1];
      for (int j = 0; j < AppsContainer::sharedAppsContainer()->numberOfApps(); j++) {
        App::Snapshot * snapshot = AppsContainer::sharedAppsContainer()->appSnapshotAtIndex(j);
        if (strcmp(requestedAppName, appNames[j]) == 0) {
          AppsContainer::sharedAppsContainer()->setStartApp(snapshot);
          break;
        }
      }
      continue;
    }

    /* Option should be given at run-time:
     * $ ./epsilon.elf --[app_name]-[option] [arguments]
     * For example:
     * $ make -j8 PLATFORM=emscripten EPSILON_APPS=code
     * $ ./epsilon.elf --code-script hello_world.py:print("hello") --code-lock-on-console
     */
    for (int j = 0; j < AppsContainer::sharedAppsContainer()->numberOfApps(); j++) {
      App::Snapshot * snapshot = AppsContainer::sharedAppsContainer()->appSnapshotAtIndex(j);
      // Compare name in order to find if the firsts chars which are different are NULL and '-'
      // -> check if the app name is in the argv
      const char * s1 = argv[i]+2;
      const char * s2 = appNames[j];
      while (*s1 != '\0' && (*s1 == *s2)) {s1++; s2++;}
      if (*s2 == '\0' && *s1 == '-') {
        snapshot->setOpt(argv[i]+2+strlen(appNames[j])+1, argv[i+1]);
        break;
      }
    }
  }
#endif

#if !PLATFORM_DEVICE
  /* s_stackStart must be defined as early as possible to ensure that there
   * cannot be allocated memory pointers before. Otherwise, with MicroPython for
   * example, stack pointer could go backward after initialization and allocated
   * memory pointers could be overlooked during mark procedure. */
  volatile int stackTop;
  Ion::setStackStart((void *)(&stackTop));
#endif
  T("main: stack ok");

  Ion::updateSlotInfo();
  T("main: slot ok");

  AppsContainer::sharedAppsContainer()->run();
}

#endif
