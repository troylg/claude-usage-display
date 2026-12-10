#include "task_network.h"
#include "task_prefs.h"
#include <ArduinoJson.h>
#include <DNSServer.h>
#include <ESPmDNS.h>

namespace task_net {

  namespace {

    AsyncWebServer       _server(80);
    DNSServer            _dns;
    onNetStatusUpdateFn  _onNetStatusUpdateCb = nullptr;

    // Shared with web handlers (async_tcp task) - plain flags only.
    volatile bool        _reconnectRequested = false;
    volatile uint32_t    _forceApUntilMs     = 0;

    // Loop-only state
    bool                 _apActive        = false;
    bool                 _wasConnected    = false;
    uint32_t             _lastLinkMs      = 0;     // Last time the router link was up (or attempt started)
    uint32_t             _connectedSinceMs = 0;
    uint32_t             _lastStaAttemptMs = 0;
    volatile uint8_t     _lastReason      = 0;     // Last STA disconnect reason (0 = none since connect)
    // Last real drop since boot (kept after reconnecting, unlike _lastReason): for the screen/web.
    volatile uint8_t     _dropReason      = 0;
    volatile uint32_t    _dropMs          = 0;
    volatile uint16_t    _dropCount       = 0;
    volatile uint16_t    _failsSinceUp    = 0;     // Failed join tries since the last connect
    volatile bool        _staUp           = false; // Connected (got an IP) - a disconnect now is a drop

    void notify(NET_JOB job, NET_JOB_STATUS st) {
      if (_onNetStatusUpdateCb) _onNetStatusUpdateCb(job, st);
    }

    bool staConfigured() {
      return task_prefs::get().wifiSsid[0] != '\0';
    }

    void beginSta() {
      task_prefs::Settings s = task_prefs::get();
      _lastStaAttemptMs = millis();
      _lastReason = 0;                      // Report only failures from this attempt
      if (!s.wifiSsid[0]) return;
      lg.notice(F("[WIFI] joining '%s'\n"), s.wifiSsid);
      WiFi.begin(s.wifiSsid, s.wifiPass);   // No channel pin: find the router wherever it is.
    }

    void startAp() {
      if (_apActive) return;
      task_prefs::Settings s = task_prefs::get();
      // While the AP is up, retry the router on a timer instead of continuously:
      // constant reconnect scans make the AP hop channels and drop phones.
      WiFi.setAutoReconnect(false);
      WiFi.mode(WIFI_AP_STA);
      if (!WiFi.softAP(s.apSsid, s.apPass)) {
        lg.error(F("[WIFI] setup AP failed to start\n"));
        return;
      }
      _dns.setErrorReplyCode(DNSReplyCode::NoError);
      _dns.start(53, "*", WiFi.softAPIP());   // Captive portal: every name -> us
      _apActive = true;
      lg.notice(F("[WIFI] setup AP '%s' up at %s\n"), s.apSsid, WiFi.softAPIP().toString().c_str());
      notify(NET_JOB::ACCESS_POINT, NET_JOB_STATUS::CONNECTED);
    }

    void stopAp() {
      if (!_apActive) return;
      _dns.stop();
      WiFi.softAPdisconnect(true);
      WiFi.mode(WIFI_STA);
      WiFi.setAutoReconnect(true);
      _apActive = false;
      lg.notice(F("[WIFI] setup AP stopped\n"));
      notify(NET_JOB::ACCESS_POINT, NET_JOB_STATUS::DISCONNECTED);
    }

    bool isOurHost(const String& host) {
      if (host.length() == 0) return true;
      String h = host; h.toLowerCase();
      int colon = h.indexOf(':'); if (colon >= 0) h = h.substring(0, colon);
      String mdns = String(task_prefs::get().host) + ".local"; mdns.toLowerCase();
      return h == mdns
          || h == WiFi.softAPIP().toString()
          || (WiFi.isConnected() && h == WiFi.localIP().toString());
    }

    void onWifiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
      switch (event) {
        case ARDUINO_EVENT_WIFI_STA_GOT_IP:
          lg.notice(F("[WIFI] connected to '%s', IP %s, ch %d, rssi %d, dns %s %s\n"),
                    WiFi.SSID().c_str(), WiFi.localIP().toString().c_str(), WiFi.channel(), WiFi.RSSI(),
                    WiFi.dnsIP(0).toString().c_str(), WiFi.dnsIP(1).toString().c_str());
          _lastReason = 0;
          _failsSinceUp = 0;
          _staUp = true;
          notify(NET_JOB::STATION, NET_JOB_STATUS::CONNECTED);
          break;
        case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
          _lastReason = info.wifi_sta_disconnected.reason;
          if (_lastReason != WIFI_REASON_ASSOC_LEAVE) {   // 8 = we disconnected on purpose
            // Lost a working connection = a drop. Failing to join (e.g. the first try after
            // boot, often refused) only counts as a failed try (Connecting screen).
            if (_staUp) { _dropReason = _lastReason; _dropMs = millis(); if (_dropCount < 65535) _dropCount++; }
            if (_failsSinceUp < 65535) _failsSinceUp++;
          }
          _staUp = false;
          // 201 = network not found, 15/202/204 = wrong password
          lg.notice(F("[WIFI] disconnected, reason %d\n"), info.wifi_sta_disconnected.reason);
          notify(NET_JOB::STATION, NET_JOB_STATUS::DISCONNECTED);
          break;
        default:
          break;
      }
    }

  } // namespace

  void setup(onNetStatusUpdateFn onNetStatusUpdateCb) {
    lg.verbose(F("task_network::setup(...)\n"));
    _onNetStatusUpdateCb = onNetStatusUpdateCb;
    task_prefs::Settings s = task_prefs::get();

    WiFi.persistent(false);              // Credentials live in our own NVS namespace.
    WiFi.onEvent(onWifiEvent);
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(s.host);
    WiFi.setAutoReconnect(true);
    // No modem sleep: with it on, some routers drop the ESP32's traffic and the first
    // HTTPS connections after boot hang. Costs ~80 mA more, fine on USB power.
    WiFi.setSleep(false);

    _lastLinkMs = millis();
    if (s.wifiSsid[0]) beginSta();
    else               startAp();

    if (MDNS.begin(s.host)) {
      MDNS.addService("http", "tcp", 80);
      lg.notice(F("[WIFI] mDNS: http://%s.local\n"), s.host);
    } else {
      lg.error(F("[WIFI] mDNS failed to start\n"));
    }

    // Captive portal / unknown URLs. Routes are added by the app (src/web_api.cpp).
    _server.onNotFound([](AsyncWebServerRequest* req) {
      if (_apActive && !isOurHost(req->host())) {
        req->redirect("http://" + WiFi.softAPIP().toString() + "/");
      } else {
        req->send(404, "text/plain", "Not found");
      }
    });
    _server.begin();
  }

  void loop() {
    uint32_t now = millis();
    if (_apActive) _dns.processNextRequest();

    if (_reconnectRequested) {
      _reconnectRequested = false;
      WiFi.disconnect(false, false);
      _lastLinkMs = now;
      if (staConfigured()) beginSta();
      else if (!_apActive) startAp();
    }

    bool connected = WiFi.status() == WL_CONNECTED;
    if (connected) {
      if (!_wasConnected) _connectedSinceMs = now;
      _lastLinkMs = now;
    }
    _wasConnected = connected;

    bool forced = _forceApUntilMs && (int32_t)(_forceApUntilMs - now) > 0;
    if (!forced) _forceApUntilMs = 0;

    if (!_apActive) {
      bool needAp = forced || !staConfigured() || (now - _lastLinkMs > NET_AP_FALLBACK_MS);
      if (needAp) startAp();
    } else if (connected) {
      // Back online: drop the AP once nobody is using it (don't cut off someone mid-setup).
      if (!forced && now - _connectedSinceMs > NET_AP_STOP_DELAY_MS && WiFi.softAPgetStationNum() == 0) stopAp();
    } else if (staConfigured() && now - _lastStaAttemptMs > NET_STA_RETRY_MS) {
      beginSta();
    }
  }

  bool isWifiConnected()      { return WiFi.status() == WL_CONNECTED; }

  uint16_t failsSinceConnect() { return _failsSinceUp; }

  bool lastDrop(uint8_t* reason, uint32_t* agoS, uint16_t* count) {
    uint8_t r = _dropReason;
    if (reason) *reason = r;
    if (agoS)   *agoS = (millis() - _dropMs) / 1000;
    if (count)  *count = _dropCount;
    return r != 0;
  }

  // Short, plain words for a disconnect reason (fits the OLED).
  const char* reasonText(uint8_t r) {
    switch (r) {
      case 0:   return "";
      case WIFI_REASON_AUTH_EXPIRE:            return "no answer";      // 2: router didn't respond
      case WIFI_REASON_AUTH_LEAVE:             return "kicked off";     // 3
      case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT: return "bad password";   // 15
      case WIFI_REASON_HANDSHAKE_TIMEOUT:      return "bad password";   // 204
      case 34:                                 return "weak link";      // Missing ACKs
      case WIFI_REASON_BEACON_TIMEOUT:         return "lost signal";    // 200
      case WIFI_REASON_NO_AP_FOUND:            return "not found";      // 201
      case WIFI_REASON_AUTH_FAIL:              return "auth failed";    // 202
      case WIFI_REASON_ASSOC_FAIL:             return "join failed";    // 203
      default:                                 return "error";
    }
  }
  uint8_t lastDisconnectReason() { return _lastReason; }
  IPAddress getStationIp()    { return WiFi.localIP(); }
  int32_t getRssi()           { return isWifiConnected() ? WiFi.RSSI() : 0; }
  bool isApActive()           { return _apActive; }
  IPAddress getAccessPointIp(){ return WiFi.softAPIP(); }
  uint8_t apClientCount()     { return _apActive ? WiFi.softAPgetStationNum() : 0; }
  String getMacAddrStr()      { return WiFi.macAddress(); }
  void reconnect()            { _reconnectRequested = true; }
  void forceSetupAp(uint32_t ms) { _forceApUntilMs = millis() + ms; if (!_forceApUntilMs) _forceApUntilMs = 1; }

  String scanJson() {
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_FAILED) {                 // Not started (or failed): start one.
      WiFi.scanNetworks(true);
      return "{\"scanning\":true}";
    }
    if (n == WIFI_SCAN_RUNNING) return "{\"scanning\":true}";

    DynamicJsonDocument doc(4096);
    JsonArray arr = doc.createNestedArray("networks");
    for (int i = 0; i < n; i++) {
      String ssid = WiFi.SSID(i);
      if (!ssid.length()) continue;               // Hidden network
      bool dup = false;                           // Same name on several APs: keep strongest
      for (JsonObject o : arr) {
        if (ssid == o["ssid"].as<const char*>()) {
          dup = true;
          if (WiFi.RSSI(i) > o["rssi"].as<int>()) o["rssi"] = WiFi.RSSI(i);
          break;
        }
      }
      if (dup || arr.size() >= 30) continue;
      JsonObject o = arr.createNestedObject();
      o["ssid"]   = ssid;
      o["rssi"]   = WiFi.RSSI(i);
      o["secure"] = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
    }
    WiFi.scanDelete();                            // Next call starts a fresh scan.
    String out; serializeJson(doc, out);
    return out;
  }

  AsyncWebServer* getServer() { return &_server; }

  bool checkAuth(AsyncWebServerRequest* request) {
    task_prefs::Settings s = task_prefs::get();
    return request->authenticate(s.webUser, s.webPass);
  }

}
