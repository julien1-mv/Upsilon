/* Horloge de la calculatrice IA : l'heure système de l'ESP32, réglée à la main
 * (Paramètres > Date et heure) ou automatiquement par Internet (SNTP, voir net.c).
 * Fuseau : Europe/Paris, heure d'été comprise. */
#include <ion/rtc.h>
#include <time.h>
#include <sys/time.h>
#include <stdlib.h>

// Fonctions de newlib masquées par les en-têtes « bridge » d'Upsilon
extern "C" {
int setenv(const char * name, const char * value, int overwrite);
void tzset(void);
int settimeofday(const struct timeval * tv, const struct timezone * tz);
}

static Ion::RTC::Mode s_mode = Ion::RTC::Mode::HSE;

static void setParisTimezone() {
  static bool done = false;
  if (!done) {
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();
    done = true;
  }
}

void Ion::RTC::setMode(Ion::RTC::Mode mode) { s_mode = mode; }
Ion::RTC::Mode Ion::RTC::mode() { return s_mode; }

void Ion::RTC::setDateTime(Ion::RTC::DateTime dateTime) {
  setParisTimezone();
  struct tm t = {};
  t.tm_sec = dateTime.tm_sec;
  t.tm_min = dateTime.tm_min;
  t.tm_hour = dateTime.tm_hour;
  t.tm_mday = dateTime.tm_mday;
  t.tm_mon = dateTime.tm_mon - 1;
  t.tm_year = dateTime.tm_year - 1900;
  t.tm_isdst = -1;   // mktime détermine l'heure d'été
  struct timeval tv = { mktime(&t), 0 };
  settimeofday(&tv, nullptr);
}

Ion::RTC::DateTime Ion::RTC::dateTime() {
  setParisTimezone();
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  return DateTime {
    t.tm_sec, t.tm_min, t.tm_hour, t.tm_mday, t.tm_mon + 1, t.tm_year + 1900,
    t.tm_wday != 0 ? t.tm_wday - 1 : 6,
  };
}
