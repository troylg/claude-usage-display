#include "tz_auto.h"
#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <task_prefs.h>
#include <task_network.h>

namespace {

  #define TZ_LOOKUP_URL      "http://ip-api.com/json/?fields=status,timezone,offset"
  #define TZ_RETRY_MS        (60UL * 60 * 1000)   // After a failed lookup
  #define TZ_FIRST_DELAY_MS  5000UL               // After WiFi connects

  struct Zone { const char* iana; const char* posix; };

  // Same table as web/src/timezones.js.
  const Zone ZONES[] = {
    { "Pacific/Honolulu",    "HST10" },
    { "America/Anchorage",   "AKST9AKDT,M3.2.0,M11.1.0" },
    { "America/Los_Angeles", "PST8PDT,M3.2.0,M11.1.0" },
    { "America/Vancouver",   "PST8PDT,M3.2.0,M11.1.0" },
    { "America/Tijuana",     "PST8PDT,M3.2.0,M11.1.0" },
    { "America/Phoenix",     "MST7" },
    { "America/Denver",      "MST7MDT,M3.2.0,M11.1.0" },
    { "America/Edmonton",    "MST7MDT,M3.2.0,M11.1.0" },
    { "America/Boise",       "MST7MDT,M3.2.0,M11.1.0" },
    { "America/Regina",      "CST6" },
    { "America/Chicago",     "CST6CDT,M3.2.0,M11.1.0" },
    { "America/Winnipeg",    "CST6CDT,M3.2.0,M11.1.0" },
    { "America/Mexico_City", "CST6" },
    { "America/New_York",    "EST5EDT,M3.2.0,M11.1.0" },
    { "America/Toronto",     "EST5EDT,M3.2.0,M11.1.0" },
    { "America/Detroit",     "EST5EDT,M3.2.0,M11.1.0" },
    { "America/Halifax",     "AST4ADT,M3.2.0,M11.1.0" },
    { "America/St_Johns",    "NST3:30NDT,M3.2.0,M11.1.0" },
    { "America/Sao_Paulo",   "<-03>3" },
    { "America/Argentina/Buenos_Aires", "<-03>3" },
    { "Europe/London",       "GMT0BST,M3.5.0/1,M10.5.0" },
    { "Europe/Dublin",       "GMT0IST,M3.5.0/1,M10.5.0" },
    { "Europe/Lisbon",       "WET0WEST,M3.5.0/1,M10.5.0" },
    { "Europe/Paris",        "CET-1CEST,M3.5.0,M10.5.0/3" },
    { "Europe/Berlin",       "CET-1CEST,M3.5.0,M10.5.0/3" },
    { "Europe/Madrid",       "CET-1CEST,M3.5.0,M10.5.0/3" },
    { "Europe/Rome",         "CET-1CEST,M3.5.0,M10.5.0/3" },
    { "Europe/Amsterdam",    "CET-1CEST,M3.5.0,M10.5.0/3" },
    { "Europe/Brussels",     "CET-1CEST,M3.5.0,M10.5.0/3" },
    { "Europe/Vienna",       "CET-1CEST,M3.5.0,M10.5.0/3" },
    { "Europe/Zurich",       "CET-1CEST,M3.5.0,M10.5.0/3" },
    { "Europe/Stockholm",    "CET-1CEST,M3.5.0,M10.5.0/3" },
    { "Europe/Oslo",         "CET-1CEST,M3.5.0,M10.5.0/3" },
    { "Europe/Copenhagen",   "CET-1CEST,M3.5.0,M10.5.0/3" },
    { "Europe/Prague",       "CET-1CEST,M3.5.0,M10.5.0/3" },
    { "Europe/Warsaw",       "CET-1CEST,M3.5.0,M10.5.0/3" },
    { "Europe/Athens",       "EET-2EEST,M3.5.0/3,M10.5.0/4" },
    { "Europe/Helsinki",     "EET-2EEST,M3.5.0/3,M10.5.0/4" },
    { "Europe/Kyiv",         "EET-2EEST,M3.5.0/3,M10.5.0/4" },
    { "Europe/Kiev",         "EET-2EEST,M3.5.0/3,M10.5.0/4" },
    { "Europe/Bucharest",    "EET-2EEST,M3.5.0/3,M10.5.0/4" },
    { "Europe/Istanbul",     "<+03>-3" },
    { "Europe/Moscow",       "MSK-3" },
    { "Asia/Dubai",          "<+04>-4" },
    { "Asia/Kolkata",        "IST-5:30" },
    { "Asia/Calcutta",       "IST-5:30" },
    { "Asia/Bangkok",        "<+07>-7" },
    { "Asia/Jakarta",        "<+07>-7" },
    { "Asia/Singapore",      "<+08>-8" },
    { "Asia/Manila",         "<+08>-8" },
    { "Asia/Shanghai",       "CST-8" },
    { "Asia/Taipei",         "CST-8" },
    { "Asia/Hong_Kong",      "HKT-8" },
    { "Asia/Tokyo",          "JST-9" },
    { "Asia/Seoul",          "KST-9" },
    { "Australia/Perth",     "AWST-8" },
    { "Australia/Adelaide",  "ACST-9:30ACDT,M10.1.0,M4.1.0/3" },
    { "Australia/Brisbane",  "AEST-10" },
    { "Australia/Sydney",    "AEST-10AEDT,M10.1.0,M4.1.0/3" },
    { "Australia/Melbourne", "AEST-10AEDT,M10.1.0,M4.1.0/3" },
    { "Australia/Hobart",    "AEST-10AEDT,M10.1.0,M4.1.0/3" },
    { "Pacific/Auckland",    "NZST-12NZDT,M9.5.0,M4.1.0/3" },
    { "UTC",                 "UTC0" },
    { "Etc/UTC",             "UTC0" },
  };

  volatile bool _running   = false;
  uint32_t      _nextTryMs = 0;
  bool          _wasConnected = false;

  // Unknown zone: fixed UTC offset (no DST). POSIX signs are inverted: UTC-5 = "<-05>5".
  void fixedOffset(long offsetS, char* out, size_t len) {
    long a = labs(offsetS);
    int h = a / 3600, m = (a % 3600) / 60;
    char sign = offsetS >= 0 ? '+' : '-';
    if (m) snprintf(out, len, "<%c%02d%02d>%s%d:%02d", sign, h, m, offsetS > 0 ? "-" : "", h, m);
    else   snprintf(out, len, "<%c%02d>%s%d",          sign, h,    offsetS > 0 ? "-" : "", h);
  }

  void lookupTask(void*) {
    HTTPClient http;
    http.setTimeout(8000);
    bool ok = false;
    if (http.begin(TZ_LOOKUP_URL)) {
      int code = http.GET();
      if (code == 200) {
        StaticJsonDocument<256> doc;
        if (!deserializeJson(doc, http.getString()) && strcmp(doc["status"] | "", "success") == 0) {
          const char* iana = doc["timezone"] | "";
          long offset      = doc["offset"]   | 0L;
          char posix[PREFS_TZ_LEN] = "";
          for (const Zone& z : ZONES) if (strcmp(z.iana, iana) == 0) { strlcpy(posix, z.posix, sizeof(posix)); break; }
          if (!posix[0]) fixedOffset(offset, posix, sizeof(posix));
          String err;
          if (task_prefs::get().tz[0] == '\0') {   // The web app may have set one meanwhile
            ok = task_prefs::setClock(posix, task_prefs::get().clock24, err);
          } else {
            ok = true;
          }
          Serial.printf("[tz] auto: %s -> %s\n", iana, posix);
        }
      } else {
        Serial.printf("[tz] lookup HTTP %d\n", code);
      }
      http.end();
    }
    if (!ok) _nextTryMs = millis() + TZ_RETRY_MS;
    _running = false;
    vTaskDelete(nullptr);
  }
}

void tzAutoLoop() {
  bool connected = task_net::isWifiConnected();
  if (connected && !_wasConnected) _nextTryMs = millis() + TZ_FIRST_DELAY_MS;
  _wasConnected = connected;

  if (!connected || _running || task_prefs::get().tz[0]) return;
  if ((int32_t)(millis() - _nextTryMs) < 0) return;

  _running = true;
  _nextTryMs = millis() + TZ_RETRY_MS;
  if (xTaskCreatePinnedToCore(lookupTask, "tzauto", 6144, nullptr, 1, nullptr, 1) != pdPASS) _running = false;
}
