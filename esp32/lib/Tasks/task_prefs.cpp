#include "task_prefs.h"
#include <esp_system.h>
#include <esp_mac.h>
#include <claude_config.h>

namespace task_prefs {

  namespace {

    Settings          _s;
    Preferences       _nvs;
    SemaphoreHandle_t _lock = nullptr;

    struct Lock {
      Lock()  { if (!_lock) _lock = xSemaphoreCreateMutex(); xSemaphoreTake(_lock, portMAX_DELAY); }
      ~Lock() { xSemaphoreGive(_lock); }
    };

    // No 0/O/1/l/I so it can be read off the OLED without mistakes.
    void randomPassword(char* out, size_t len) {
      static const char CHARS[] = "abcdefghjkmnpqrstuvwxyz23456789";
      for (size_t i = 0; i < len; i++) out[i] = CHARS[esp_random() % (sizeof(CHARS) - 1)];
      out[len] = '\0';
    }

    void loadStr(const char* key, char* dst, size_t len, const char* def) {
      if (!_nvs.isKey(key)) { strlcpy(dst, def, len); return; }   // Avoids core "NOT_FOUND" log spam
      String v = _nvs.getString(key, def);
      strlcpy(dst, v.c_str(), len);
    }

    void saveStr(const char* key, const char* val) {
      _nvs.begin(PREFS_NAMESPACE, false);
      _nvs.putString(key, val);
      _nvs.end();
    }

    // localtime() everywhere follows this. Unset = UTC (the screen shows countdowns instead).
    void applyTz() {
      setenv("TZ", _s.tz[0] ? _s.tz : "UTC0", 1);
      tzset();
    }

    void mask(const char* pass, char* out, size_t len) {
      snprintf(out, len, "%s(%u chars)", *pass ? "****" : "", (unsigned)strlen(pass));
    }
  }

  void begin() {
    Lock l;
    memset(&_s, 0, sizeof(_s));
    _nvs.begin(PREFS_NAMESPACE, false);

    loadStr("wifiSsid", _s.wifiSsid, sizeof(_s.wifiSsid), "");
    loadStr("wifiPass", _s.wifiPass, sizeof(_s.wifiPass), "");
    loadStr("host",     _s.host,     sizeof(_s.host),     PREFS_DEFAULT_HOST);
    loadStr("webUser",  _s.webUser,  sizeof(_s.webUser),  PREFS_DEFAULT_WEB_USER);
    loadStr("apSsid",   _s.apSsid,   sizeof(_s.apSsid),   "");
    loadStr("apPass",   _s.apPass,   sizeof(_s.apPass),   "");
    loadStr("webPass",  _s.webPass,  sizeof(_s.webPass),  "");
    loadStr("tz",       _s.tz,       sizeof(_s.tz),       "");
    _s.clock24 = _nvs.isKey("clock24") ? _nvs.getBool("clock24", false) : false;
    _s.nightMode  = _nvs.isKey("nightMode")  ? _nvs.getUChar("nightMode", NIGHT_OFF)  : NIGHT_OFF;
    _s.nightStart = _nvs.isKey("nightStart") ? _nvs.getUShort("nightStart", 22 * 60) : 22 * 60;
    _s.pollS      = _nvs.isKey("pollS")      ? _nvs.getUShort("pollS", CLAUDE_POLL_MIN_S) : CLAUDE_POLL_MIN_S;
    if (_s.pollS < CLAUDE_POLL_MIN_S) _s.pollS = CLAUDE_POLL_MIN_S;   // Older saves allowed shorter
    _s.nightEnd   = _nvs.isKey("nightEnd")   ? _nvs.getUShort("nightEnd", 7 * 60)    : 7 * 60;
    applyTz();

    // First boot: generate a unique AP name and a random password, and persist them.
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);   // Works before WiFi is started.
    if (!_s.apSsid[0]) {
      snprintf(_s.apSsid, sizeof(_s.apSsid), "ClaudeUsage-%02X%02X", mac[4], mac[5]);
      _nvs.putString("apSsid", _s.apSsid);
    }
    // Hostname: unique per board ("claude-usage-d290"), so several boards don't clash on
    // .local. Also upgrades boards still on the old shared default; a custom name is kept.
    if (!_s.host[0] || !strcmp(_s.host, PREFS_DEFAULT_HOST)) {
      snprintf(_s.host, sizeof(_s.host), PREFS_DEFAULT_HOST "-%02x%02x", mac[4], mac[5]);
      _nvs.putString("host", _s.host);
    }
    if (strlen(_s.apPass) < PREFS_AP_PASS_MIN) {
      randomPassword(_s.apPass, 8);
      _nvs.putString("apPass", _s.apPass);
    }
    // The web login starts out with the same password as the setup AP (both shown on the OLED).
    if (!_s.webPass[0]) {
      strlcpy(_s.webPass, _s.apPass, sizeof(_s.webPass));
      _nvs.putString("webPass", _s.webPass);
    }
    _nvs.end();
  }

  Settings get() {
    Lock l;
    return _s;
  }

  void serialOut() {
    Settings s = get();
    char wp[24], ap[24], up[24];
    mask(s.wifiPass, wp, sizeof(wp));
    mask(s.apPass, ap, sizeof(ap));
    mask(s.webPass, up, sizeof(up));
    lg.notice(F(
      "Settings\n"
      "   --------------------------------\n"
      "   wifiSsid.. |%s|\n"
      "   wifiPass.. |%s|\n"
      "   apSsid.... |%s|\n"
      "   apPass.... |%s|\n"
      "   host...... |%s|\n"
      "   webUser... |%s|\n"
      "   webPass... |%s|\n"
      "   tz........ |%s|%s\n"
      "   --------------------------------\n"),
      s.wifiSsid, wp, s.apSsid, ap, s.host, s.webUser, up, s.tz, s.clock24 ? " (24h)" : "");
  }

  bool setWifi(const char* ssid, const char* pass) {
    if (!ssid || !*ssid || strlen(ssid) >= PREFS_SSID_LEN) return false;
    if (pass && strlen(pass) >= PREFS_PASS_LEN) return false;
    Lock l;
    strlcpy(_s.wifiSsid, ssid, sizeof(_s.wifiSsid));
    saveStr("wifiSsid", _s.wifiSsid);
    if (pass) {
      strlcpy(_s.wifiPass, pass, sizeof(_s.wifiPass));
      saveStr("wifiPass", _s.wifiPass);
    }
    return true;
  }

  void forgetWifi() {
    Lock l;
    _s.wifiSsid[0] = _s.wifiPass[0] = '\0';
    saveStr("wifiSsid", "");
    saveStr("wifiPass", "");
  }

  bool isValidHost(const char* h) {
    size_t n = strlen(h);
    if (n == 0 || n >= PREFS_HOST_LEN || h[0] == '-' || h[n - 1] == '-') return false;
    for (size_t i = 0; i < n; i++) {
      if (!isalnum((unsigned char)h[i]) && h[i] != '-') return false;
    }
    return true;
  }

  bool setDevice(const char* host, const char* webUser, const char* webPass,
                 const char* apSsid, const char* apPass, String& err) {
    auto has = [](const char* v) { return v && *v; };

    if (has(host) && !isValidHost(host))                               { err = "Hostname: letters, digits and '-' only (max 32)"; return false; }
    if (has(webUser) && strlen(webUser) >= PREFS_USER_LEN)             { err = "Username too long"; return false; }
    if (has(webPass) && (strlen(webPass) < 4 || strlen(webPass) >= PREFS_PASS_LEN)) { err = "Web password: 4-64 characters"; return false; }
    if (has(apSsid) && strlen(apSsid) >= PREFS_SSID_LEN)               { err = "AP name: max 32 characters"; return false; }
    if (has(apPass) && (strlen(apPass) < PREFS_AP_PASS_MIN || strlen(apPass) >= PREFS_PASS_LEN)) { err = "AP password: 8-64 characters"; return false; }

    Lock l;
    if (has(host))    { strlcpy(_s.host,    host,    sizeof(_s.host));    saveStr("host",    _s.host); }
    if (has(webUser)) { strlcpy(_s.webUser, webUser, sizeof(_s.webUser)); saveStr("webUser", _s.webUser); }
    if (has(webPass)) { strlcpy(_s.webPass, webPass, sizeof(_s.webPass)); saveStr("webPass", _s.webPass); }
    if (has(apSsid))  { strlcpy(_s.apSsid,  apSsid,  sizeof(_s.apSsid));  saveStr("apSsid",  _s.apSsid); }
    if (has(apPass))  { strlcpy(_s.apPass,  apPass,  sizeof(_s.apPass));  saveStr("apPass",  _s.apPass); }
    return true;
  }

  bool setClock(const char* tz, bool clock24, String& err) {
    if (!tz || strlen(tz) >= PREFS_TZ_LEN) { err = "Time zone too long"; return false; }
    for (const char* p = tz; *p; p++) {   // POSIX TZ: letters, digits, <>+-:,./
      if (!isalnum((unsigned char)*p) && !strchr("<>+-:,./", *p)) { err = "Invalid time zone"; return false; }
    }
    Lock l;
    strlcpy(_s.tz, tz, sizeof(_s.tz));
    _s.clock24 = clock24;
    _nvs.begin(PREFS_NAMESPACE, false);
    _nvs.putString("tz", _s.tz);
    _nvs.putBool("clock24", _s.clock24);
    _nvs.end();
    applyTz();
    return true;
  }

  bool setNight(uint8_t mode, uint16_t start, uint16_t end, String& err) {
    if (mode > NIGHT_BLANK)             { err = "Unknown night mode"; return false; }
    if (start >= 1440 || end >= 1440)   { err = "Times must be within the day"; return false; }
    Lock l;
    _s.nightMode = mode; _s.nightStart = start; _s.nightEnd = end;
    _nvs.begin(PREFS_NAMESPACE, false);
    _nvs.putUChar("nightMode", mode);
    _nvs.putUShort("nightStart", start);
    _nvs.putUShort("nightEnd", end);
    _nvs.end();
    return true;
  }

  bool setPoll(uint16_t seconds, String& err) {
    if (seconds < CLAUDE_POLL_MIN_S || seconds > CLAUDE_POLL_MAX_S) { err = "Update interval: 2 to 60 minutes"; return false; }
    Lock l;
    _s.pollS = seconds;
    _nvs.begin(PREFS_NAMESPACE, false);
    _nvs.putUShort("pollS", seconds);
    _nvs.end();
    return true;
  }

  void factoryReset() {
    Lock l;
    _nvs.begin(PREFS_NAMESPACE, false);
    _nvs.clear();
    _nvs.end();
  }

}
