#include "ota_url.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Update.h>
#include <WiFi.h>

namespace {

  #define OTA_URL_STACK       8192
  #define OTA_URL_TIMEOUT_MS  15000   // No data for this long = give up
  #define OTA_URL_MAX_LEN     400

  portMUX_TYPE _mux = portMUX_INITIALIZER_UNLOCKED;
  OtaUrlState  _st  = { OTA_URL_IDLE, 0, 0, "" };
  String       _url;

  void setPhase(OtaUrlPhase p, const char* err = nullptr) {
    portENTER_CRITICAL(&_mux);
    _st.phase = p;
    if (err) strlcpy(_st.error, err, sizeof(_st.error));
    portEXIT_CRITICAL(&_mux);
  }

  void setBytes(uint32_t bytes, uint32_t total) {
    portENTER_CRITICAL(&_mux);
    _st.bytes = bytes; _st.total = total;
    portEXIT_CRITICAL(&_mux);
  }

  void fail(const char* msg) {
    Serial.printf("[ota-url] failed: %s\n", msg);
    if (Update.isRunning()) Update.abort();
    setPhase(OTA_URL_FAILED, msg);
  }

  // Returns true when the new firmware is written and verified.
  bool download(const String& url) {
    char msg[96];
    bool https = url.startsWith("https://");

    // Links can point at any site (GitHub's downloads redirect to another host), so the
    // server certificate isn't checked. The image itself is still verified: Update.end()
    // rejects anything that isn't a complete, valid ESP32 firmware (SHA-256 check).
    WiFiClientSecure secure;
    WiFiClient       plain;
    if (https) secure.setInsecure();

    HTTPClient http;
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setTimeout(OTA_URL_TIMEOUT_MS);
    http.setUserAgent("claude-usage-display");
    if (!(https ? http.begin(secure, url) : http.begin(plain, url))) { fail("Bad link"); return false; }

    int code = http.GET();
    if (code != HTTP_CODE_OK) {
      if (code < 0) snprintf(msg, sizeof(msg), "Download failed: %s", HTTPClient::errorToString(code).c_str());
      else if (code == 404) snprintf(msg, sizeof(msg), "Not found (HTTP 404) - check the link");
      else snprintf(msg, sizeof(msg), "Download failed: HTTP %d", code);
      http.end(); fail(msg); return false;
    }

    int len = http.getSize();   // -1 when the server doesn't say
    uint32_t total = len > 0 ? (uint32_t)len : 0;
    setBytes(0, total);
    Serial.printf("[ota-url] downloading %u bytes\n", (unsigned)total);

    if (!Update.begin(total ? total : UPDATE_SIZE_UNKNOWN, U_FLASH)) {
      snprintf(msg, sizeof(msg), total ? "Too big for this device (%u bytes)" : "Can't start update", (unsigned)total);
      http.end(); fail(msg); return false;
    }

    WiFiClient* stream = http.getStreamPtr();
    static uint8_t buf[1024];
    uint32_t done = 0, lastData = millis();
    while (!total || done < total) {
      size_t avail = stream->available();
      if (avail) {
        size_t n = stream->readBytes(buf, avail < sizeof(buf) ? avail : sizeof(buf));
        if (n && Update.write(buf, n) != n) {
          snprintf(msg, sizeof(msg), "Write failed: %s", Update.errorString());
          http.end(); fail(msg); return false;
        }
        done += n; lastData = millis();
        setBytes(done, total);
      } else if (!stream->connected()) {
        break;                                   // Server closed: end of file (or cut short)
      } else if (millis() - lastData > OTA_URL_TIMEOUT_MS) {
        http.end(); fail("Download stalled - check the WiFi and try again"); return false;
      } else {
        delay(5);
      }
    }
    http.end();

    if (total && done < total) { fail("Download cut short - try again"); return false; }
    if (!Update.end(true)) {
      snprintf(msg, sizeof(msg), "Not a valid firmware file (%s)", Update.errorString());
      fail(msg); return false;
    }
    Serial.printf("[ota-url] done: %u bytes\n", (unsigned)done);
    return true;
  }

  void task(void*) {
    if (download(_url)) setPhase(OTA_URL_DONE);
    _url = String();
    vTaskDelete(nullptr);
  }
}

bool otaUrlStart(const String& url, String& whyNot) {
  if (otaUrlBusy()) { whyNot = "An update is already running"; return false; }
  if (!url.startsWith("https://") && !url.startsWith("http://")) { whyNot = "The link must start with https://"; return false; }
  if (url.length() > OTA_URL_MAX_LEN) { whyNot = "Link too long"; return false; }
  if (WiFi.status() != WL_CONNECTED) { whyNot = "Not connected to the internet"; return false; }

  _url = url;
  portENTER_CRITICAL(&_mux);
  _st.phase = OTA_URL_RUNNING; _st.bytes = 0; _st.total = 0; _st.error[0] = 0;
  portEXIT_CRITICAL(&_mux);

  // Core 1 like the Claude worker: TLS on core 0 can trip the idle watchdog.
  if (xTaskCreatePinnedToCore(task, "otaurl", OTA_URL_STACK, nullptr, 1, nullptr, 1) != pdPASS) {
    setPhase(OTA_URL_FAILED, "Not enough memory");
    whyNot = "Not enough memory - restart the device and try again";
    return false;
  }
  return true;
}

OtaUrlState otaUrlState() {
  portENTER_CRITICAL(&_mux);
  OtaUrlState s = _st;
  portEXIT_CRITICAL(&_mux);
  return s;
}

bool otaUrlBusy() {
  return otaUrlState().phase == OTA_URL_RUNNING || Update.isRunning();
}
