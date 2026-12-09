#ifndef TASK_PREFS_H
#define TASK_PREFS_H

#include <Arduino.h>
#include <stdint.h>
#include <Preferences.h>
#include <ArduinoLog.h>

/**
 * Device settings, stored in NVS (survive reflashing; erased only by a full
 * flash erase or "Forget WiFi" / "Reset settings" in the web app).
 *
 * Nothing here is compiled in. On first boot the setup access point gets a
 * unique name (from the MAC address) and a random password; both are shown
 * on the OLED while setup mode is active.
 */
namespace task_prefs {

  #define PREFS_NAMESPACE   "device"
  #define PREFS_SSID_LEN    33   // 32 + NUL (802.11 max)
  #define PREFS_PASS_LEN    65   // 64 + NUL (WPA2 max)
  #define PREFS_HOST_LEN    33
  #define PREFS_USER_LEN    33
  #define PREFS_AP_PASS_MIN 8    // WPA2 minimum
  #define PREFS_TZ_LEN      64
  #define PREFS_DEFAULT_HOST     "claude-usage"
  #define PREFS_DEFAULT_WEB_USER "admin"

  struct Settings {
    char wifiSsid[PREFS_SSID_LEN];   // Router to join ("" = not configured -> setup mode)
    char wifiPass[PREFS_PASS_LEN];
    char apSsid[PREFS_SSID_LEN];     // Setup access point
    char apPass[PREFS_PASS_LEN];
    char host[PREFS_HOST_LEN];       // mDNS name: http://<host>.local
    char webUser[PREFS_USER_LEN];    // Web app login
    char webPass[PREFS_PASS_LEN];
    char tz[PREFS_TZ_LEN];           // POSIX TZ, e.g. "PST8PDT,M3.2.0,M11.1.0" ("" = not set)
    bool clock24;                    // 17:20 instead of 5:20pm
    uint8_t  nightMode;              // NIGHT_OFF / NIGHT_DIM / NIGHT_BLANK
    uint16_t nightStart;             // Minutes after local midnight, e.g. 22:00 = 1320
    uint16_t nightEnd;
    uint16_t pollS;                  // Usage update interval, seconds
  };

  enum : uint8_t { NIGHT_OFF = 0, NIGHT_DIM = 1, NIGHT_BLANK = 2 };

  void     begin();                  // Load from NVS, generating first-boot defaults.
  Settings get();                    // Thread-safe copy.
  void     serialOut();              // Log settings (passwords masked).

  bool     setWifi(const char* ssid, const char* pass);   // pass == nullptr keeps the stored one
  void     forgetWifi();
  // Any nullptr / "" argument keeps the current value. Returns false + reason on bad input.
  bool     setDevice(const char* host, const char* webUser, const char* webPass,
                     const char* apSsid, const char* apPass, String& err);
  // Time zone (POSIX TZ string, set by the web app from the browser's zone) + 12/24 h.
  bool     setClock(const char* tz, bool clock24, String& err);
  // Night screen schedule (needs the time zone). start/end: minutes after midnight.
  bool     setNight(uint8_t mode, uint16_t start, uint16_t end, String& err);
  bool     setPoll(uint16_t seconds, String& err);
  void     factoryReset();           // Erase all device settings (regenerated on next boot).

  bool     isValidHost(const char* host);

}

#endif
