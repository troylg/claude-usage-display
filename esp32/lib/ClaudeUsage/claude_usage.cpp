#include "claude_usage.h"

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <claude_root_ca.h>
#include <esp_system.h>
#include <mbedtls/md.h>
#include <mbedtls/base64.h>

#if CLAUDE_DEBUG
  #define CLOG(fmt, ...) Serial.printf("[claude] " fmt "\n", ##__VA_ARGS__)
#else
  #define CLOG(fmt, ...)
#endif

namespace claude {

  uint32_t nowEpoch();

  namespace {

    struct WindowDef { const char* key; const char* label; uint32_t lengthS; };
    const WindowDef WINDOW_DEFS[] = { CLAUDE_WINDOW_LIST };
    const uint8_t   WINDOW_COUNT  = min((size_t)CLAUDE_MAX_WINDOWS, sizeof(WINDOW_DEFS) / sizeof(WINDOW_DEFS[0]));

    // Shared state (guarded by _lock)
    SemaphoreHandle_t _lock = nullptr;
    Snapshot          _snap;
    uint32_t          _serverEpoch   = 0;     // From HTTP Date header
    uint32_t          _serverEpochMs = 0;     // millis() when _serverEpoch was taken
    bool              _pendingLogout = false;
    volatile uint32_t _pollMs        = CLAUDE_POLL_MS;
    uint8_t           _netFails      = 0;     // Consecutive network errors (quick-retry backoff)
    uint8_t           _rateFails     = 0;     // Consecutive rate-limit replies (backoff)
    uint32_t          _wifiUpMs      = 0;     // When WiFi last came up (0 = down)
    uint32_t          _resetKicked   = 0;     // Reset epoch we already fetched early for

    // Browser login (PKCE). Set from the web task, exchanged by the worker.
    LoginState        _loginState    = LoginState::IDLE;
    String            _loginMsg;
    String            _loginVerifier;
    String            _loginStateTok;
    String            _loginCode;             // Pasted code waiting for exchange
    uint32_t          _loginStartedMs = 0;

    // Worker-only state
    TaskHandle_t      _task = nullptr;
    String            _refresh;
    String            _access;
    uint32_t          _accessExpMs = 0;
    uint32_t          _accessExpEpoch = 0;   // Wall-clock expiry, so a reboot can reuse the token
    uint32_t          _nextPollMs  = 0;
    volatile bool     _dumpNext    = false;   // Print the next usage response (serial "dumpusage")
    uint32_t          _lastPollMs  = 0;
    bool              _everPolled  = false;
    Preferences       _nvs;

    // Created on first use: the UI calls get() before begin() runs.
    struct Lock {
      Lock()  {
        if (!_lock) _lock = xSemaphoreCreateMutex();
        xSemaphoreTake(_lock, portMAX_DELAY);
      }
      ~Lock() { xSemaphoreGive(_lock); }
    };

    /* ----------------------------------------------------------- time --- */

    int32_t daysFromCivil(int y, unsigned m, unsigned d) {
      y -= m <= 2;
      const int      era = (y >= 0 ? y : y - 399) / 400;
      const unsigned yoe = (unsigned)(y - era * 400);
      const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
      const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
      return era * 146097 + (int32_t)doe - 719468;
    }

    uint32_t toEpoch(int y, int mo, int d, int h, int mi, int s) {
      return (uint32_t)(daysFromCivil(y, mo, d) * 86400L + h * 3600L + mi * 60L + s);
    }

    // "2026-11-28T22:00:00.123456+00:00" / "...Z" -> Unix seconds (0 on failure)
    uint32_t parseIso8601(const char* str) {
      if (!str || !*str) return 0;
      int y, mo, d, h, mi, s;
      if (sscanf(str, "%4d-%2d-%2dT%2d:%2d:%2d", &y, &mo, &d, &h, &mi, &s) != 6) return 0;
      int32_t epoch = toEpoch(y, mo, d, h, mi, s);
      const char* tz = str + 19;
      while (*tz && *tz != '+' && *tz != '-' && *tz != 'Z') tz++;
      if (*tz == '+' || *tz == '-') {
        int th = 0, tm = 0;
        sscanf(tz + 1, "%2d:%2d", &th, &tm);
        int32_t off = th * 3600 + tm * 60;
        epoch += (*tz == '+') ? -off : off;
      }
      return (uint32_t)epoch;
    }

    // "Sat, 28 Nov 2026 17:15:00 GMT" -> Unix seconds (0 on failure)
    uint32_t parseHttpDate(const String& str) {
      static const char* MONTHS = "JanFebMarAprMayJunJulAugSepOctNovDec";
      int d, y, h, mi, s;
      char mon[4] = {0};
      if (sscanf(str.c_str(), "%*[^,], %d %3s %d %d:%d:%d", &d, mon, &y, &h, &mi, &s) != 6) return 0;
      const char* p = strstr(MONTHS, mon);
      if (!p) return 0;
      return toEpoch(y, (int)(p - MONTHS) / 3 + 1, d, h, mi, s);
    }

    /* --------------------------------------------------------- status --- */

    void setStatus(Status st, int http, const char* err, uint32_t retryMs) {
      _nextPollMs = millis() + retryMs;
      Lock l;
      _snap.status       = st;
      _snap.lastHttpCode = http;
      strlcpy(_snap.lastError, err ? err : "", sizeof(_snap.lastError));
      if (st == Status::OK) _snap.okCount++; else _snap.errCount++;
      if (st != Status::NET_ERROR) _netFails = 0;
      if (st != Status::RATE_LIMITED) _rateFails = 0;
      CLOG("status=%s http=%d %s (next in %lus)", statusText(st), http, _snap.lastError, retryMs / 1000);
    }

    // Maps an HTTP status from either endpoint to a status + retry delay.
    void setHttpFailure(int code, const char* what, const String& retryAfter) {
      char msg[48];
      if (code < 0) {
        snprintf(msg, sizeof(msg), "%s: %s", what, HTTPClient::errorToString(code).c_str());
        // Often transient (e.g. right after WiFi connects): retry soon, backing off to the normal
        // delay. No backoff before the first data, so startup reaches the main screen quickly.
        bool hasData; { Lock l; hasData = _snap.hasData; }
        uint8_t steps = hasData ? (_netFails < 4 ? _netFails : 4) : 0;
        uint32_t retry = (uint32_t)CLAUDE_NET_RETRY_FIRST_MS << steps;
        if (retry > CLAUDE_ERROR_RETRY_MS) retry = CLAUDE_ERROR_RETRY_MS;
        _netFails++;
        setStatus(Status::NET_ERROR, code, msg, retry);
      } else if (code == 400 || code == 404 || code == 410) {
        // Endpoint moved/removed or the request format (e.g. beta header) was retired.
        snprintf(msg, sizeof(msg), "%s: HTTP %d (API changed?)", what, code);
        setStatus(Status::API_CHANGED, code, msg, _pollMs);
      } else if (code == 429 || code == 403) {
        // Back off 2, 4, 8 min; use the server's Retry-After instead when it's sooner.
        uint32_t wait = CLAUDE_RATE_LIMIT_FIRST_MS << (_rateFails < 2 ? _rateFails : 2);
        if (wait > CLAUDE_RATE_LIMIT_MS) wait = CLAUDE_RATE_LIMIT_MS;
        uint32_t ra = retryAfter.toInt();
        if (ra > 0 && (ra + 5) * 1000UL < wait) wait = (ra + 5) * 1000UL;
        if (_rateFails < 255) _rateFails++;
        snprintf(msg, sizeof(msg), "%s: HTTP %d", what, code);
        CLOG("rate limited (Retry-After '%s') - waiting %lus", retryAfter.c_str(), wait / 1000);
        setStatus(Status::RATE_LIMITED, code, msg, wait);
      } else {
        snprintf(msg, sizeof(msg), "%s: HTTP %d", what, code);
        setStatus(Status::HTTP_ERROR, code, msg, CLAUDE_ERROR_RETRY_MS);
      }
    }

    /* ---------------------------------------------------------- https --- */

    void prepClient(WiFiClientSecure& c) {
#if CLAUDE_TLS_VERIFY
      c.setCACert(CLAUDE_ROOT_CA);
#else
      c.setInsecure();
#endif
    }

    void prepHttp(HTTPClient& http) {
      static const char* HDRS[] = { "Date", "Retry-After" };
      http.setUserAgent(CLAUDE_USER_AGENT);
      http.setTimeout(CLAUDE_HTTP_TIMEOUT_MS);
      http.collectHeaders(HDRS, 2);
    }

    void noteServerDate(HTTPClient& http) {
      uint32_t e = parseHttpDate(http.header("Date"));
      if (e) { Lock l; _serverEpoch = e; _serverEpochMs = millis(); }
    }

    /* ----------------------------------------------------------- auth --- */

    // The refresh token rotates on every use, so it lives only in NVS.
    void saveRefresh(const String& t) {
      _nvs.begin(CLAUDE_NVS_NAMESPACE, false);
      if (t.length()) _nvs.putString("refresh", t); else if (_nvs.isKey("refresh")) _nvs.remove("refresh");
      if (_nvs.isKey("seed")) _nvs.remove("seed");   // Left over from the old compiled-in token scheme.
      _nvs.end();
    }

    // The access token is saved too, so a reboot reuses it instead of spending a refresh.
    // Every refresh rotates the refresh token; if its reply is lost (flaky WiFi) the
    // stored one is dead and the device needs a new browser login. Fewer refreshes = fewer chances.
    void saveAccess(const String& at, uint32_t expEpoch) {
      _accessExpEpoch = expEpoch;
      _nvs.begin(CLAUDE_NVS_NAMESPACE, false);
      _nvs.putString("access", at);
      _nvs.putUInt("accessExp", expEpoch);
      _nvs.end();
    }

    void loadTokens() {
      _nvs.begin(CLAUDE_NVS_NAMESPACE, false);   // Read-write so the namespace exists on first boot
      _refresh = _nvs.isKey("refresh") ? _nvs.getString("refresh", "") : String();
      _access  = _nvs.isKey("access")  ? _nvs.getString("access", "")  : String();
      _accessExpEpoch = _nvs.isKey("accessExp") ? _nvs.getUInt("accessExp", 0) : 0;
      _nvs.end();
      // Wall time is unknown until the first response; assume valid for now. A 401 triggers
      // a refresh, and the real expiry is applied once the server's Date header arrives.
      if (_access.length()) _accessExpMs = millis() + 10UL * 60 * 1000;
    }

    // After any response with a Date header: convert the saved expiry to millis().
    void syncAccessExpiry() {
      uint32_t now = nowEpoch();
      if (!_access.length() || !_accessExpEpoch || !now) return;
      int32_t left = (int32_t)(_accessExpEpoch - now);
      _accessExpMs = millis() + (left > 0 ? (uint32_t)left * 1000UL : 0);
    }

    void setNoToken() {
      setStatus(Status::NO_TOKEN, 0, "Log in from the web page", CLAUDE_AUTH_RETRY_MS);
    }

    /* ---------------------------------------------------- login (PKCE) --- */

    String b64url(const uint8_t* data, size_t len) {
      unsigned char out[96]; size_t olen = 0;
      if (mbedtls_base64_encode(out, sizeof(out), &olen, data, len) != 0) return String();
      String s;
      for (size_t i = 0; i < olen; i++) {
        char c = (char)out[i];
        if (c == '+') c = '-'; else if (c == '/') c = '_'; else if (c == '=') continue;
        s += c;
      }
      return s;
    }

    String randomB64url(size_t bytes) {
      uint8_t buf[32];
      bytes = min(bytes, sizeof(buf));
      esp_fill_random(buf, bytes);
      return b64url(buf, bytes);
    }

    String urlEncode(const char* s) {
      static const char* HEX_CHARS = "0123456789ABCDEF";
      String o;
      for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
        else { o += '%'; o += HEX_CHARS[c >> 4]; o += HEX_CHARS[c & 15]; }
      }
      return o;
    }

    void setLogin(LoginState st, const char* msg) {
      Lock l;
      _loginState = st;
      _loginMsg   = msg;
    }

    // Worker: swap the pasted code for tokens.
    void exchangeLoginCode(String raw) {
      String verifier, stateTok;
      { Lock l; verifier = _loginVerifier; stateTok = _loginStateTok; }
      if (!verifier.length()) { setLogin(LoginState::FAILED, "Start the login first"); return; }

      raw.trim();
      int hash = raw.indexOf('#');
      String code     = hash >= 0 ? raw.substring(0, hash) : raw;
      String retState = hash >= 0 ? raw.substring(hash + 1) : String();
      code.trim(); retState.trim();
      if (retState.length() && retState != stateTok) {
        setLogin(LoginState::FAILED, "Code is from a different login attempt - start again");
        return;
      }

      CLOG("exchanging login code");
      WiFiClientSecure client; prepClient(client);
      HTTPClient http;         prepHttp(http);
      if (!http.begin(client, CLAUDE_TOKEN_URL)) { setLogin(LoginState::FAILED, "Bad token URL"); return; }
      http.addHeader("Content-Type", "application/json");

      DynamicJsonDocument req(1024);
      req["grant_type"]    = "authorization_code";
      req["code"]          = code;
      req["state"]         = stateTok;
      req["client_id"]     = CLAUDE_OAUTH_CLIENT_ID;
      req["redirect_uri"]  = CLAUDE_REDIRECT_URI;
      req["code_verifier"] = verifier;
      String body; serializeJson(req, body);

      int httpCode = http.POST(body);
      String resp = httpCode > 0 ? http.getString() : String();
      noteServerDate(http);
      http.end();

      if (httpCode != 200) {
        CLOG("login exchange HTTP %d: %s", httpCode, resp.substring(0, 160).c_str());
        char msg[64];
        if (httpCode < 0) snprintf(msg, sizeof(msg), "Network error: %s", HTTPClient::errorToString(httpCode).c_str());
        else if (httpCode == 400) strlcpy(msg, "Code rejected (expired or already used) - start again", sizeof(msg));
        else snprintf(msg, sizeof(msg), "Login server returned HTTP %d", httpCode);
        setLogin(httpCode < 0 ? LoginState::WAITING_CODE : LoginState::FAILED, msg);
        return;
      }

      DynamicJsonDocument doc(2048);
      if (deserializeJson(doc, resp)) { setLogin(LoginState::FAILED, "Bad response from login server"); return; }
      const char* rt = doc["refresh_token"] | "";
      const char* at = doc["access_token"]  | "";
      long expiresIn = doc["expires_in"]    | 3600L;
      if (!*rt) { setLogin(LoginState::FAILED, "Login server returned no refresh token"); return; }

      _refresh = rt; saveRefresh(_refresh);
      _access  = at;
      long validS0 = max(60L, expiresIn - CLAUDE_TOKEN_MARGIN_S);
      _accessExpMs = millis() + (uint32_t)validS0 * 1000UL;
      saveAccess(_access, nowEpoch() ? nowEpoch() + validS0 : 0);
      _nextPollMs  = millis();
      _everPolled  = false;
      { Lock l; _loginVerifier = ""; _loginStateTok = ""; }
      setLogin(LoginState::DONE, "Logged in");
      CLOG("login ok");
    }

    // Ensures _access is valid. Returns false (with status set) if not.
    bool ensureAccess() {
      if (_access.length() && (int32_t)(_accessExpMs - millis()) > 0) return true;
      if ((_refresh.length() == 0)) {
        setNoToken();
        return false;
      }

      { Lock l; _snap.step = STEP_SIGNING_IN; }
      CLOG("refreshing access token");
      WiFiClientSecure client; prepClient(client);
      HTTPClient http;         prepHttp(http);
      if (!http.begin(client, CLAUDE_TOKEN_URL)) {
        setStatus(Status::NET_ERROR, -1, "token: bad URL", CLAUDE_ERROR_RETRY_MS);
        return false;
      }
      http.addHeader("Content-Type", "application/json");

      StaticJsonDocument<512> req;
      req["grant_type"]    = "refresh_token";
      req["refresh_token"] = _refresh.c_str();
      req["client_id"]     = CLAUDE_OAUTH_CLIENT_ID;
      String body; serializeJson(req, body);

      int code = http.POST(body);
      if (code < 0) {
        char e[100] = "";
        client.lastError(e, sizeof(e));
        CLOG("token connect failed: %s", e);
      }
      String resp = code > 0 ? http.getString() : String();
      String retryAfter = http.header("Retry-After");
      noteServerDate(http);
      http.end();

      if (code == 400 || code == 401) {
        // invalid_grant etc. - the refresh token is dead.
        CLOG("token rejected: %s", resp.substring(0, 120).c_str());
        _access = "";
        setStatus(Status::AUTH_FAILED, code, "Login rejected - re-login", CLAUDE_AUTH_RETRY_MS);
        return false;
      }
      if (code != 200) { setHttpFailure(code, "token", retryAfter); return false; }

      DynamicJsonDocument doc(2048);
      if (deserializeJson(doc, resp)) {
        setStatus(Status::PARSE_ERROR, code, "token: bad JSON", CLAUDE_ERROR_RETRY_MS);
        return false;
      }
      const char* at = doc["access_token"]  | "";
      const char* rt = doc["refresh_token"] | "";
      long expiresIn = doc["expires_in"]    | 3600L;
      if (!*at) {
        setStatus(Status::PARSE_ERROR, code, "token: no access_token", CLAUDE_ERROR_RETRY_MS);
        return false;
      }
      // Refresh tokens rotate: persist the new one immediately or the device loses its login.
      if (*rt && _refresh != rt) { _refresh = rt; saveRefresh(_refresh); }
      _access = at;
      long validS = max(60L, expiresIn - CLAUDE_TOKEN_MARGIN_S);
      _accessExpMs = millis() + (uint32_t)validS * 1000UL;
      saveAccess(_access, nowEpoch() ? nowEpoch() + validS : 0);
      CLOG("access token ok, valid %lds", validS);
      return true;
    }

    /* ---------------------------------------------------------- usage --- */

    // Money fields are in minor units (cents); "decimal_places" says how many, default 2.
    float money(JsonVariant v, int decimals) {
      if (v.isNull()) return -1;
      float f = v.as<float>();
      while (decimals-- > 0) f /= 10;
      return f;
    }

    // First top-level key with a value that isn't in CLAUDE_KNOWN_KEYS, or "" if none.
    void findNewKey(JsonDocument& doc, char* out, size_t len) {
      static const char* KNOWN[] = { CLAUDE_KNOWN_KEYS };
      out[0] = '\0';
      for (JsonPair kv : doc.as<JsonObject>()) {
        if (kv.value().isNull()) continue;   // Code-named features that don't apply
        bool known = false;
        for (const char* k : KNOWN) if (!strcmp(kv.key().c_str(), k)) { known = true; break; }
        if (!known) { strlcpy(out, kv.key().c_str(), len); return; }
      }
    }

    // Optional extras: "extra_usage" and the newer "limits" list. Missing or odd = left empty
    // (never an API-changed error; the windows above are what the screen depends on).
    void parseShares(JsonDocument& doc, Share* sh, uint8_t& count) {
      count = 0;
      for (JsonObject r : doc["seven_day_breakdown"]["rows"].as<JsonArray>()) {
        if (count >= CLAUDE_MAX_SHARES) break;
        Share& o = sh[count++];
        strlcpy(o.name, r["display_name"] | (r["key"] | "?"), sizeof(o.name));
        o.pctOfLimit = r["percent_of_limit"] | 0.0f;
      }
    }

    void parseExtras(JsonDocument& doc, Extra& ex, Limit* lim, uint8_t& limCount) {
      memset(&ex, 0, sizeof(ex));
      ex.used = ex.limit = ex.pct = -1;
      JsonObject e = doc["extra_usage"];
      if (!e.isNull()) {
        int dp = e["decimal_places"].isNull() ? 2 : e["decimal_places"].as<int>();
        ex.known        = true;
        ex.enabled      = e["is_enabled"] | false;
        ex.limitReached = e["spend_limit_reached"] | false;
        ex.used         = money(e["used_credits"], dp);
        ex.limit        = money(e["monthly_limit"], dp);
        if (!e["utilization"].isNull()) ex.pct = e["utilization"].as<float>() * CLAUDE_PCT_SCALE;
        strlcpy(ex.currency, e["currency"] | "", sizeof(ex.currency));
        strlcpy(ex.offReason, e["disabled_reason"] | "", sizeof(ex.offReason));
      }
      limCount = 0;
      for (JsonObject l : doc["limits"].as<JsonArray>()) {
        if (limCount >= CLAUDE_MAX_LIMITS) break;
        Limit& o = lim[limCount++];
        memset(&o, 0, sizeof(o));
        strlcpy(o.kind, l["kind"] | "", sizeof(o.kind));
        strlcpy(o.name, l["scope"]["model"]["display_name"] | "", sizeof(o.name));
        o.pct        = (l["percent"] | 0.0f);
        o.resetEpoch = parseIso8601(l["resets_at"] | "");
        o.active     = l["is_active"] | true;
      }
    }

    // Returns HTTP code. Updates snapshot on success.
    int fetchUsage() {
      { Lock l; _snap.step = STEP_GETTING_USAGE; }
      WiFiClientSecure client; prepClient(client);
      HTTPClient http;         prepHttp(http);
      if (!http.begin(client, CLAUDE_USAGE_URL)) {
        setStatus(Status::NET_ERROR, -1, "usage: bad URL", CLAUDE_ERROR_RETRY_MS);
        return -1;
      }
      http.addHeader("Authorization", "Bearer " + _access);
      http.addHeader("anthropic-beta", CLAUDE_BETA_HEADER);
      http.addHeader("Content-Type", "application/json");

      int code = http.GET();
      String resp = code > 0 ? http.getString() : String();
      String retryAfter = http.header("Retry-After");
      if (_dumpNext) {
        _dumpNext = false;
        Serial.printf("[claude] usage HTTP %d response:\n%s\n", code, resp.c_str());
      }
      noteServerDate(http);
      syncAccessExpiry();
      http.end();

      if (code == 401) return code;   // Caller refreshes and retries once.
      if (code != 200) {
        CLOG("usage HTTP %d: %s", code, resp.substring(0, 160).c_str());
        setHttpFailure(code, "usage", retryAfter);
        return code;
      }

      DynamicJsonDocument doc(CLAUDE_JSON_DOC_SIZE);
      DeserializationError err = deserializeJson(doc, resp);
      if (err) {
        CLOG("parse error %s: %s", err.c_str(), resp.substring(0, 160).c_str());
        setStatus(Status::PARSE_ERROR, code, "usage: bad JSON", CLAUDE_ERROR_RETRY_MS);
        return code;
      }

      Window win[CLAUDE_MAX_WINDOWS];
      uint8_t found = 0;
      const char* changed = nullptr;   // First sign the response shape changed
      for (uint8_t i = 0; i < WINDOW_COUNT; i++) {
        JsonVariant v  = doc[WINDOW_DEFS[i].key];
        JsonVariant pv = v[CLAUDE_JSON_PCT_FIELD];
        win[i] = { WINDOW_DEFS[i].key, WINDOW_DEFS[i].label, false, 0, 0, WINDOW_DEFS[i].lengthS };
        // The first two windows (5h, weekly) are always in the response, even when idle.
        if (i < 2 && !doc.containsKey(WINDOW_DEFS[i].key)) { if (!changed) changed = WINDOW_DEFS[i].key; continue; }
        if (!v.isNull() && !pv.isNull()) {
          const char* rs = v[CLAUDE_JSON_RESET_FIELD] | "";
          if (!pv.is<float>())              { if (!changed) changed = CLAUDE_JSON_PCT_FIELD; continue; }
          win[i].present    = true;
          win[i].pct        = pv.as<float>() * CLAUDE_PCT_SCALE;
          win[i].pctPrecise = (v[CLAUDE_JSON_PRECISE_FIELD] | 0.0f) * CLAUDE_PCT_SCALE;
          win[i].resetEpoch = parseIso8601(rs);
          if (win[i].pct < 0 || win[i].pct > 150) { if (!changed) changed = CLAUDE_JSON_PCT_FIELD; }
          if (rs[0] && !win[i].resetEpoch)        { if (!changed) changed = CLAUDE_JSON_RESET_FIELD; }
          found++;
        }
      }
      if (!found) {
        CLOG("no known windows in: %s", resp.substring(0, 200).c_str());
        setStatus(Status::API_CHANGED, code, "usage: no windows", _pollMs);
        return code;
      }

      if (changed) {
        // Keep the last good numbers on screen, flagged, rather than show wrong ones.
        char msg[48];
        snprintf(msg, sizeof(msg), "usage: '%s' changed", changed);
        CLOG("API change? %s in: %s", changed, resp.substring(0, 200).c_str());
        setStatus(Status::API_CHANGED, code, msg, _pollMs);
        return code;
      }

      Extra ex;
      Limit lim[CLAUDE_MAX_LIMITS];
      uint8_t limCount;
      parseExtras(doc, ex, lim, limCount);
      Share sh[CLAUDE_MAX_SHARES];
      uint8_t shCount;
      parseShares(doc, sh, shCount);
      char newKey[sizeof(_snap.newKey)];
      findNewKey(doc, newKey, sizeof(newKey));
      if (newKey[0]) CLOG("new key in usage response: %s", newKey);

      {
        Lock l;
        memcpy(_snap.win, win, sizeof(win));
        _snap.extra      = ex;
        memcpy(_snap.limits, lim, sizeof(lim));
        _snap.limitCount = limCount;
        memcpy(_snap.shares, sh, sizeof(sh));
        _snap.shareCount = shCount;
        strlcpy(_snap.newKey, newKey, sizeof(_snap.newKey));
        _snap.hasData     = true;
        _snap.fetchedAtMs = millis();
      }
      setStatus(Status::OK, code, "", _pollMs);
      return code;
    }

    void pollOnce() {
      _lastPollMs = millis();
      _everPolled = true;
      if (!ensureAccess()) return;
      int code = fetchUsage();
      if (code == 401) {
        CLOG("usage 401 - forcing token refresh");
        _access = "";
        if (!ensureAccess()) return;
        if (fetchUsage() == 401) {
          setStatus(Status::AUTH_FAILED, 401, "usage: 401 after refresh", CLAUDE_AUTH_RETRY_MS);
        }
      }
    }

    /* --------------------------------------------------------- worker --- */

    void worker(void*) {
      loadTokens();
      if ((_refresh.length() == 0)) setNoToken();

      for (;;) {
        // Pick up a token sent from the web endpoint.
        String code;
        bool logout;
        {
          Lock l;
          if (_loginCode.length())    { code = _loginCode; _loginCode = ""; }
          logout = _pendingLogout; _pendingLogout = false;
          if (_loginState == LoginState::WAITING_CODE && millis() - _loginStartedMs > CLAUDE_LOGIN_TIMEOUT_MS) {
            _loginState = LoginState::FAILED; _loginMsg = "Login timed out - start again";
          }
        }
        if (logout) {
          CLOG("logged out via web");
          _refresh = ""; _access = ""; saveRefresh(""); saveAccess("", 0);
          { Lock l; _snap.hasData = false; }
          setNoToken();
        }
        if (code.length()) {
          if (WiFi.isConnected()) exchangeLoginCode(code);
          else setLogin(LoginState::WAITING_CODE, "No internet yet - connect WiFi, then submit the code again");
        }

        bool wifiUp = WiFi.isConnected();
        if (wifiUp && !_wifiUpMs) {
          // (Re)connected: drop any network-error backoff and fetch as soon as the link settles.
          _wifiUpMs = millis() | 1;
          if (_netFails) { _netFails = 0; _nextPollMs = millis(); }
        }
        if (!wifiUp) _wifiUpMs = 0;
        // Give the network a moment after connecting (DNS/routing) before the first request.
        bool settled = wifiUp && millis() - _wifiUpMs >= CLAUDE_WIFI_SETTLE_MS;

        if (!wifiUp) {
          Lock l;
          if (_snap.status != Status::NO_TOKEN && _snap.status != Status::AUTH_FAILED) {
            _snap.status = Status::NO_WIFI;
          }
        } else if (settled) {
          // A window just reset: fetch fresh numbers a few seconds after the reset time instead
          // of waiting for the next scheduled poll (once per reset; rate-limit backoff still wins).
          Snapshot cur = get();
          if (cur.status != Status::RATE_LIMITED) {
            for (uint8_t i = 0; i < cur.winCount; i++) {
              const Window& w = cur.win[i];
              if (w.present && hasReset(w) && w.resetEpoch != _resetKicked && nowEpoch() >= w.resetEpoch + 5) {
                _resetKicked = w.resetEpoch;
                if ((int32_t)(_nextPollMs - millis()) > 0) _nextPollMs = millis();
                CLOG("window %s reset - showing %.0f%%, fetching now", w.key, displayPct(w));
                break;
              }
            }
          }
        }
        if (settled && _refresh.length() && (!_everPolled || (int32_t)(millis() - _nextPollMs) >= 0)) {
          { Lock l; _snap.fetching = true; }
          pollOnce();
        }

        // New numbers, status, countdown and "fetch done" all become visible together.
        {
          Lock l;
          _snap.nextPollInS = (int32_t)(_nextPollMs - millis()) > 0 ? (_nextPollMs - millis()) / 1000 : 0;
          if (_snap.fetching) { _snap.fetching = false; _snap.fetchCount++; }
          _snap.step = STEP_NONE;
        }

        // Sleep up to 1s, or wake early on requestRefresh()/login.
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
      }
    }

  } // namespace

  /* ------------------------------------------------------------ public --- */

  void begin() {
    if (_task) return;
    Lock l;
    memset(&_snap, 0, sizeof(_snap));
    _snap.status   = Status::STARTING;
    _snap.winCount = WINDOW_COUNT;
    for (uint8_t i = 0; i < WINDOW_COUNT; i++) {
      _snap.win[i] = { WINDOW_DEFS[i].key, WINDOW_DEFS[i].label, false, 0, 0, WINDOW_DEFS[i].lengthS };
    }
    xTaskCreatePinnedToCore(worker, "claude", CLAUDE_TASK_STACK, nullptr, 1, &_task, CLAUDE_TASK_CORE);
  }

  Snapshot get() {
    Lock l;
    return _snap;
  }

  uint32_t requestRefresh() {
    if (!_task) return 0;
    uint32_t since = millis() - _lastPollMs;
    if (_everPolled && since < CLAUDE_MIN_POLL_MS) return (CLAUDE_MIN_POLL_MS - since + 999) / 1000;
    _nextPollMs = millis();
    xTaskNotifyGive(_task);
    return 0;
  }

  String startLogin() {
    String verifier = randomB64url(32);
    String stateTok = randomB64url(32);
    uint8_t digest[32];
    mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),
               (const unsigned char*)verifier.c_str(), verifier.length(), digest);
    String challenge = b64url(digest, sizeof(digest));

    String url = CLAUDE_AUTH_URL;
    url += "?code=true";
    url += "&client_id=";             url += urlEncode(CLAUDE_OAUTH_CLIENT_ID);
    url += "&response_type=code";
    url += "&redirect_uri=";          url += urlEncode(CLAUDE_REDIRECT_URI);
    url += "&scope=";                 url += urlEncode(CLAUDE_SCOPES);
    url += "&code_challenge=";        url += challenge;
    url += "&code_challenge_method=S256";
    url += "&state=";                 url += stateTok;

    Lock l;
    _loginVerifier  = verifier;
    _loginStateTok  = stateTok;
    _loginCode      = "";
    _loginStartedMs = millis();
    _loginState     = LoginState::WAITING_CODE;
    _loginMsg       = "Open the link, approve, then paste the code here";
    return url;
  }

  bool submitLoginCode(const String& code) {
    if (!_task || code.length() < 10 || code.length() > 600) return false;
    {
      Lock l;
      if (_loginState != LoginState::WAITING_CODE && _loginState != LoginState::FAILED) return false;
      if (!_loginVerifier.length()) return false;
      _loginCode  = code;
      _loginState = LoginState::EXCHANGING;
      _loginMsg   = "Checking code...";
    }
    xTaskNotifyGive(_task);
    return true;
  }

  LoginState loginState(String* msg) {
    Lock l;
    if (msg) *msg = _loginMsg;
    return _loginState;
  }

  const char* loginStateText(LoginState st) {
    switch (st) {
      case LoginState::IDLE:         return "idle";
      case LoginState::WAITING_CODE: return "waiting_code";
      case LoginState::EXCHANGING:   return "exchanging";
      case LoginState::DONE:         return "done";
      case LoginState::FAILED:       return "failed";
    }
    return "?";
  }

  void logout() {
    if (!_task) return;
    {
      Lock l;
      _pendingLogout = true;
      _loginState = LoginState::IDLE; _loginMsg = "";
    }
    xTaskNotifyGive(_task);
  }

  void setPollInterval(uint32_t seconds) {
    if (seconds < CLAUDE_POLL_MIN_S) seconds = CLAUDE_POLL_MIN_S;
    if (seconds > CLAUDE_POLL_MAX_S) seconds = CLAUDE_POLL_MAX_S;
    _pollMs = seconds * 1000UL;
    // Shorter than before: don't wait out the old, longer interval.
    if (_everPolled && (int32_t)(_nextPollMs - (_lastPollMs + _pollMs)) > 0) {
      _nextPollMs = _lastPollMs + _pollMs;
      if (_task) xTaskNotifyGive(_task);
    }
  }

  uint32_t nowEpoch() {
    Lock l;
    if (!_serverEpoch) return 0;
    return _serverEpoch + (millis() - _serverEpochMs) / 1000;
  }

  int32_t secondsUntilReset(const Window& w) {
    uint32_t now = nowEpoch();
    if (!w.resetEpoch || !now) return -1;
    return w.resetEpoch > now ? (int32_t)(w.resetEpoch - now) : 0;
  }

  // Test hook (serial "testreset <s>"): pretend the first window resets soon, so the
  // rollover path can be checked without waiting hours. The next fetch restores real data.
  bool simulateReset(uint32_t inSeconds) {
    uint32_t now = nowEpoch();
    if (!now) return false;
    Lock l;
    for (uint8_t i = 0; i < _snap.winCount; i++) {
      if (!_snap.win[i].present) continue;
      _snap.win[i].resetEpoch = now + inSeconds;
      CLOG("TEST: %s now resets in %lus (shown %.0f%%)", _snap.win[i].key, (unsigned long)inSeconds, _snap.win[i].pct);
      return true;
    }
    return false;
  }

  // Test hook (serial "testpct <n>"): show the first window at n% until the next fetch.
  bool simulatePct(float pct) {
    Lock l;
    for (uint8_t i = 0; i < _snap.winCount; i++) {
      if (!_snap.win[i].present) continue;
      _snap.win[i].pct = pct;
      CLOG("TEST: %s now shows %.0f%%", _snap.win[i].key, pct);
      return true;
    }
    return false;
  }

  bool hasReset(const Window& w) {
    uint32_t now = nowEpoch();
    return w.present && w.resetEpoch && now && now >= w.resetEpoch;
  }

  // Claude only starts a window on the first message after the last one ended; until
  // then the API reports no reset time. A window whose reset time just passed is idle too.
  bool isIdle(const Window& w) {
    return w.present && (!w.resetEpoch || hasReset(w));
  }

  float displayPct(const Window& w) {
    return hasReset(w) ? 0.0f : w.pct;
  }

  uint32_t ageSeconds(const Snapshot& s) {
    return s.hasData ? (millis() - s.fetchedAtMs) / 1000 : UINT32_MAX;
  }

  bool isStale(const Snapshot& s) {
    return !s.hasData || (millis() - s.fetchedAtMs) > CLAUDE_STALE_MS;
  }

  const char* statusText(Status st) {
    switch (st) {
      case Status::STARTING:     return "Starting";
      case Status::NO_TOKEN:     return "No token";
      case Status::NO_WIFI:      return "No WiFi";
      case Status::OK:           return "OK";
      case Status::AUTH_FAILED:  return "Login failed";
      case Status::RATE_LIMITED: return "Rate limited";
      case Status::NET_ERROR:    return "Network error";
      case Status::HTTP_ERROR:   return "HTTP error";
      case Status::PARSE_ERROR:  return "Bad response";
      case Status::API_CHANGED:  return "API changed";
    }
    return "?";
  }

  void formatDuration(int32_t secs, char* out, size_t len) {
    if (secs < 0)          { strlcpy(out, "--", len); return; }
    if (secs < 3600)       { snprintf(out, len, "%dm", (secs + 59) / 60); return; }
    if (secs < 86400)      { snprintf(out, len, "%dh%02dm", secs / 3600, (secs % 3600) / 60); return; }
    snprintf(out, len, "%dd%dh", secs / 86400, (secs % 86400) / 3600);
  }

  float displayPrecise(const Window& w) {
    if (hasReset(w)) return 0;
    return w.pctPrecise > 0 ? w.pctPrecise : w.pct;
  }

  bool apiChanged(const Snapshot& s) {
    return s.status == Status::API_CHANGED;   // A new key alone is harmless: see newKey
  }

  void dumpNextResponse() {
    _dumpNext = true;
    requestRefresh();
  }

  String toJson() {
    Snapshot s = get();
    DynamicJsonDocument doc(3072);
    doc["status"]      = statusText(s.status);
    doc["error"]       = s.lastError;
    doc["http"]        = s.lastHttpCode;
    doc["stale"]       = isStale(s);
    doc["ageS"]        = s.hasData ? (long)ageSeconds(s) : -1L;
    doc["nextPollS"]   = s.nextPollInS;
    doc["ok"]          = s.okCount;
    doc["errors"]      = s.errCount;
    doc["now"]         = nowEpoch();
    JsonObject w = doc.createNestedObject("windows");
    for (uint8_t i = 0; i < s.winCount; i++) {
      if (!s.win[i].present) continue;
      JsonObject o = w.createNestedObject(s.win[i].key);
      o["pct"]     = displayPct(s.win[i]);
      o["resetAt"] = s.win[i].resetEpoch;
      o["resetInS"] = secondsUntilReset(s.win[i]);
      o["lengthS"]  = s.win[i].lengthS;
    }
    if (s.extra.known) {
      JsonObject e = doc.createNestedObject("extra");
      e["enabled"]      = s.extra.enabled;
      e["limitReached"] = s.extra.limitReached;
      if (s.extra.used  >= 0) e["used"]  = s.extra.used;
      if (s.extra.limit >= 0) e["limit"] = s.extra.limit;
      if (s.extra.pct   >= 0) e["pct"]   = s.extra.pct;
      e["currency"] = s.extra.currency;
    }
    doc["apiChanged"] = apiChanged(s);
    doc["newKey"]     = s.newKey;
    JsonArray la = doc.createNestedArray("limits");
    for (uint8_t i = 0; i < s.limitCount; i++) {
      JsonObject o = la.createNestedObject();
      o["kind"] = s.limits[i].kind; o["name"] = s.limits[i].name; o["pct"] = s.limits[i].pct;
      o["resetAt"] = s.limits[i].resetEpoch; o["active"] = s.limits[i].active;
    }
    String out; serializeJson(doc, out);
    return out;
  }

}
