#include "web_api.h"
#include "web_app.h"
#include "web_pair.h"
#include "reset_log.h"
#include "ota_url.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <Update.h>
#include <task_network.h>
#include <task_prefs.h>
#include <claude_config.h>
#include <claude_usage.h>

namespace {

  volatile uint32_t _rebootAtMs = 0;

  void scheduleReboot(uint32_t inMs = 1500) {
    _rebootAtMs = millis() + inMs;
    if (!_rebootAtMs) _rebootAtMs = 1;
  }

  void sendJson(AsyncWebServerRequest* req, int code, const JsonDocument& doc) {
    String out; serializeJson(doc, out);
    req->send(code, "application/json", out);
  }

  void sendOk(AsyncWebServerRequest* req, bool reboot = false) {
    StaticJsonDocument<64> d; d["ok"] = true; if (reboot) d["reboot"] = true;
    sendJson(req, 200, d);
  }

  void sendErr(AsyncWebServerRequest* req, int code, const String& msg) {
    StaticJsonDocument<256> d; d["ok"] = false; d["error"] = msg;
    sendJson(req, code, d);
  }

  // A browser key from button sign-in, or the web username/password.
  bool isAuthorized(AsyncWebServerRequest* req) {
    if (req->hasHeader("Authorization") && pairCheckToken(req->header("Authorization"))) return true;
    return task_net::checkAuth(req);
  }

  // No WWW-Authenticate header on purpose: the app has its own login form.
  bool authed(AsyncWebServerRequest* req) {
    if (isAuthorized(req)) return true;
    sendErr(req, 401, "Login required");
    return false;
  }

  String param(AsyncWebServerRequest* req, const char* name) {
    return req->hasParam(name, true) ? req->getParam(name, true)->value() : String();
  }

  // True when the request came in over the device's own setup WiFi. Joining that network
  // already needs the password shown on the screen, so WiFi setup there needs no sign-in.
  bool viaSetupAp(AsyncWebServerRequest* req) {
    return task_net::isApActive() && req->client() && req->client()->localIP() == task_net::getAccessPointIp();
  }

  // Routes open without sign-in on the setup WiFi only (status, scan, set WiFi).
  void setupGet(const char* uri, ArRequestHandlerFunction fn) {
    task_net::getServer()->on(uri, HTTP_GET, [fn](AsyncWebServerRequest* req) {
      if (viaSetupAp(req) || authed(req)) fn(req);
    });
  }
  void setupPost(const char* uri, ArRequestHandlerFunction fn) {
    task_net::getServer()->on(uri, HTTP_POST, [fn](AsyncWebServerRequest* req) {
      if (viaSetupAp(req) || authed(req)) fn(req);
    });
  }

  // Registers a POST route that requires the web login.
  void post(const char* uri, ArRequestHandlerFunction fn) {
    task_net::getServer()->on(uri, HTTP_POST, [fn](AsyncWebServerRequest* req) {
      if (authed(req)) fn(req);
    });
  }

  void get(const char* uri, ArRequestHandlerFunction fn) {
    task_net::getServer()->on(uri, HTTP_GET, [fn](AsyncWebServerRequest* req) {
      if (authed(req)) fn(req);
    });
  }

  void addStaticFiles() {
    for (size_t i = 0; i < WEB_APP_FILE_COUNT; i++) {
      const WebAppFile* f = &WEB_APP_FILES[i];
      task_net::getServer()->on(f->path, HTTP_GET, [f](AsyncWebServerRequest* req) {
        // no-cache = always revalidate; the ETag makes that a cheap 304 when nothing changed.
        if (req->hasHeader("If-None-Match") && req->header("If-None-Match") == f->etag) {
          AsyncWebServerResponse* r = req->beginResponse(304);
          r->addHeader("ETag", f->etag);
          r->addHeader("Cache-Control", "no-cache");
          return req->send(r);
        }
        AsyncWebServerResponse* r = req->beginResponse_P(200, f->mime, f->data, f->len);
        r->addHeader("Content-Encoding", "gzip");
        r->addHeader("ETag", f->etag);
        r->addHeader("Cache-Control", "no-cache");
        req->send(r);
      });
    }
  }

  void statusJson(AsyncWebServerRequest* req) {
    task_prefs::Settings s = task_prefs::get();
    DynamicJsonDocument doc(3072);

    JsonObject dev = doc.createNestedObject("device");
    dev["version"] = FIRMWARE_VERSION;
    dev["host"]    = s.host;
    dev["mac"]     = task_net::getMacAddrStr();
    dev["uptimeS"] = millis() / 1000;
    dev["heap"]    = ESP.getFreeHeap();
    dev["heapMin"] = ESP.getMinFreeHeap();
    dev["heapMaxBlock"] = ESP.getMaxAllocHeap();
    dev["resetReason"]  = (int)esp_reset_reason();
    ResetLog rl = resetLogGet();
    JsonObject crash = dev.createNestedObject("crashes");
    crash["total"]   = rl.total;
    crash["inARow"]  = rl.inARow;
    crash["last"]    = rl.lastReason ? resetReasonText(rl.lastReason) : "";
    crash["upS"]     = rl.lastUptimeS;              // Running time before the last one
    if (rl.lastAgoS != UINT32_MAX) crash["agoS"] = rl.lastAgoS;   // Only when it was this boot
    dev["drawAgeMs"]    = drawAgeMs();
    dev["tzSet"]   = s.tz[0] != '\0';

    JsonObject wifi = doc.createNestedObject("wifi");
    wifi["configured"] = s.wifiSsid[0] != '\0';
    wifi["ssid"]       = s.wifiSsid;
    wifi["connected"]  = task_net::isWifiConnected();
    wifi["ip"]         = task_net::isWifiConnected() ? task_net::getStationIp().toString() : String();
    wifi["rssi"]       = task_net::getRssi();
    wifi["reason"]     = task_net::lastDisconnectReason();
    uint8_t dr; uint32_t dAgo; uint16_t dCount;
    if (task_net::lastDrop(&dr, &dAgo, &dCount)) {
      JsonObject drop = wifi.createNestedObject("lastDrop");
      drop["reason"] = dr;
      drop["text"]   = task_net::reasonText(dr);
      drop["agoS"]   = dAgo;
      drop["count"]  = dCount;
    }

    JsonObject ap = doc.createNestedObject("ap");
    ap["active"]  = task_net::isApActive();
    ap["ssid"]    = s.apSsid;
    ap["ip"]      = task_net::isApActive() ? task_net::getAccessPointIp().toString() : String();
    ap["clients"] = task_net::apClientCount();
    ap["here"]    = viaSetupAp(req);   // This browser is on the setup WiFi

    String msg;
    claude::LoginState ls = claude::loginState(&msg);
    JsonObject login = doc.createNestedObject("login");
    login["state"] = claude::loginStateText(ls);
    login["msg"]   = msg;

    doc["claude"] = serialized(claude::toJson());
    sendJson(req, 200, doc);
  }

}

void webApiBegin() {
  AsyncWebServer* srv = task_net::getServer();
  pairBegin();
  addStaticFiles();

  /* ---- Sign in with the device button (public: the button press is the proof) */
  srv->on("/api/pair-start", HTTP_POST, [](AsyncWebServerRequest* req) {
    String id, code, err;
    if (!pairStart(id, code, err)) return sendErr(req, 409, err);
    StaticJsonDocument<192> d;
    d["id"] = id; d["code"] = code; d["timeoutS"] = PAIR_TIMEOUT_MS / 1000;
    sendJson(req, 200, d);
  });
  srv->on("/api/pair-poll", HTTP_GET, [](AsyncWebServerRequest* req) {
    String token;
    String id = req->hasParam("id") ? req->getParam("id")->value() : String();
    PairState st = pairPoll(id, token);
    StaticJsonDocument<192> d;
    d["state"] = pairStateText(st);
    if (token.length()) d["token"] = token;
    sendJson(req, 200, d);
  });
  post("/api/sessions-clear", [](AsyncWebServerRequest* req) { pairClearSessions(); sendOk(req); });

  /* ---- Public usage JSON -------------------------------------------------- */
  srv->on("/claude", HTTP_GET, [](AsyncWebServerRequest* req) {
    req->send(200, "application/json", claude::toJson());
  });

  /* ---- Status / settings -------------------------------------------------- */
  setupGet("/api/status", statusJson);

  get("/api/settings", [](AsyncWebServerRequest* req) {
    task_prefs::Settings s = task_prefs::get();
    StaticJsonDocument<512> d;
    d["wifiSsid"]    = s.wifiSsid;
    d["wifiHasPass"] = s.wifiPass[0] != '\0';
    d["apSsid"]      = s.apSsid;
    d["apPass"]      = s.apPass;      // Shown on the OLED anyway; the caller is logged in.
    d["host"]        = s.host;
    d["webUser"]     = s.webUser;
    d["tz"]          = s.tz;
    d["clock24"]     = s.clock24;
    d["sessions"]    = pairSessionCount();
    d["pollS"]       = s.pollS;
    d["nightMode"]   = s.nightMode;
    d["nightStart"]  = s.nightStart;
    d["nightEnd"]    = s.nightEnd;
    sendJson(req, 200, d);
  });

  post("/api/poll", [](AsyncWebServerRequest* req) {
    String err;
    uint16_t secs = param(req, "seconds").toInt();
    if (!task_prefs::setPoll(secs, err)) return sendErr(req, 400, err);
    claude::setPollInterval(secs);
    sendOk(req);
  });

  post("/api/night", [](AsyncWebServerRequest* req) {
    String err;
    if (!task_prefs::setNight(param(req, "mode").toInt(), param(req, "start").toInt(), param(req, "end").toInt(), err)) {
      return sendErr(req, 400, err);
    }
    sendOk(req);
  });

  post("/api/clock", [](AsyncWebServerRequest* req) {
    String err;
    bool clock24 = param(req, "clock24") == "1";
    if (!task_prefs::setClock(param(req, "tz").c_str(), clock24, err)) return sendErr(req, 400, err);
    sendOk(req);
  });

  setupGet("/api/scan", [](AsyncWebServerRequest* req) {
    req->send(200, "application/json", task_net::scanJson());
  });

  /* ---- WiFi --------------------------------------------------------------- */
  setupPost("/api/wifi", [](AsyncWebServerRequest* req) {
    String ssid = param(req, "ssid");
    bool   hasPass = req->hasParam("pass", true);
    String pass = param(req, "pass");
    if (!ssid.length()) return sendErr(req, 400, "Network name is required");
    if (hasPass && pass.length() && pass.length() < 8) return sendErr(req, 400, "WiFi passwords are at least 8 characters");
    if (!task_prefs::setWifi(ssid.c_str(), hasPass ? pass.c_str() : nullptr)) return sendErr(req, 400, "Name or password too long");
    task_net::reconnect();
    sendOk(req);
  });

  post("/api/wifi-forget", [](AsyncWebServerRequest* req) {
    task_prefs::forgetWifi();
    task_net::reconnect();
    sendOk(req);
  });

  /* ---- Device ------------------------------------------------------------- */
  post("/api/device", [](AsyncWebServerRequest* req) {
    task_prefs::Settings before = task_prefs::get();
    String host = param(req, "host"), user = param(req, "webUser"), wpass = param(req, "webPass");
    String apSsid = param(req, "apSsid"), apPass = param(req, "apPass");
    String err;
    if (!task_prefs::setDevice(host.c_str(), user.c_str(), wpass.c_str(), apSsid.c_str(), apPass.c_str(), err)) {
      return sendErr(req, 400, err);
    }
    task_prefs::Settings after = task_prefs::get();
    // Hostname and AP settings are applied at boot.
    bool reboot = strcmp(before.host, after.host) || strcmp(before.apSsid, after.apSsid) || strcmp(before.apPass, after.apPass);
    if (reboot) scheduleReboot();
    sendOk(req, reboot);
  });

  post("/api/reboot", [](AsyncWebServerRequest* req) { scheduleReboot(); sendOk(req, true); });

  post("/api/factory-reset", [](AsyncWebServerRequest* req) {
    claude::logout();
    task_prefs::factoryReset();
    scheduleReboot(2500);   // Give the Claude task time to drop its token.
    sendOk(req, true);
  });

  /* ---- Claude ------------------------------------------------------------- */
  post("/api/login-start", [](AsyncWebServerRequest* req) {
    StaticJsonDocument<1024> d;
    d["url"] = claude::startLogin();
    sendJson(req, 200, d);
  });

  post("/api/login-code", [](AsyncWebServerRequest* req) {
    if (!claude::submitLoginCode(param(req, "code"))) return sendErr(req, 400, "Start the login first, then paste the whole code");
    sendOk(req);
  });

  post("/api/logout",  [](AsyncWebServerRequest* req) { claude::logout(); sendOk(req); });
  post("/api/refresh", [](AsyncWebServerRequest* req) {
    uint32_t waitS = claude::requestRefresh();
    if (waitS) return sendErr(req, 429, "Just updated - try again in " + String(waitS) + "s");
    sendOk(req);
  });

  /* ---- Firmware update ---------------------------------------------------- */
  post("/api/ota-url", [](AsyncWebServerRequest* req) {
    String why;
    if (!otaUrlStart(param(req, "url"), why)) return sendErr(req, 409, why);
    sendOk(req);
  });

  get("/api/ota-url", [](AsyncWebServerRequest* req) {
    static const char* PHASES[] = { "idle", "running", "done", "failed" };
    OtaUrlState s = otaUrlState();
    StaticJsonDocument<256> d;
    d["phase"] = PHASES[s.phase];
    d["bytes"] = s.bytes;
    d["total"] = s.total;
    if (s.phase == OTA_URL_FAILED) d["error"] = (const char*)s.error;
    sendJson(req, 200, d);
  });

  srv->on("/api/ota", HTTP_POST,
    [](AsyncWebServerRequest* req) {
      if (!authed(req)) return;
      if (otaUrlState().phase == OTA_URL_RUNNING) return sendErr(req, 409, "An update from a link is already running");
      if (Update.hasError()) return sendErr(req, 500, String("Update failed: ") + Update.errorString());
      scheduleReboot();
      sendOk(req, true);
    },
    [](AsyncWebServerRequest* req, String filename, size_t index, uint8_t* data, size_t len, bool final) {
      if (!isAuthorized(req)) return;   // Final handler answers 401.
      if (otaUrlState().phase == OTA_URL_RUNNING) return;   // A link download owns Update
      if (index == 0) {
        Serial.printf("[ota] start: %s\n", filename.c_str());
        if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) Update.printError(Serial);
      }
      if (len && Update.write(data, len) != len) Update.printError(Serial);
      if (final) {
        if (Update.end(true)) Serial.printf("[ota] done: %u bytes\n", (unsigned)(index + len));
        else Update.printError(Serial);
      }
    });
}

void webApiLoop() {
  // Link update finished: restart into it (after a moment, so the page can show "done").
  static bool otaDoneSeen = false;
  if (!otaDoneSeen && otaUrlState().phase == OTA_URL_DONE) { otaDoneSeen = true; scheduleReboot(3000); }

  if (_rebootAtMs && (int32_t)(millis() - _rebootAtMs) >= 0) {
    Serial.println("Rebooting (requested from web)...");
    delay(100);
    ESP.restart();
  }
}
