#include "reset_log.h"
#include <Preferences.h>
#include <esp_system.h>

namespace {
  // RTC memory survives crashes, watchdog and brownout resets, but not power-on.
  #define RTC_MAGIC 0xC1A0DE01
  RTC_NOINIT_ATTR uint32_t _rtcMagic;
  RTC_NOINIT_ATTR uint32_t _rtcUptimeS;   // Uptime of the running boot, saved every tick
  RTC_NOINIT_ATTR uint16_t _rtcInARow;

  ResetLog _log = {};
  bool     _thisBoot = false;

  bool unexpected(esp_reset_reason_t r) {
    return r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT
        || r == ESP_RST_WDT   || r == ESP_RST_BROWNOUT;
  }
}

void resetLogBegin() {
  esp_reset_reason_t r = esp_reset_reason();
  bool rtcValid = _rtcMagic == RTC_MAGIC && r != ESP_RST_POWERON;
  uint32_t prevUptime = rtcValid ? _rtcUptimeS : 0;
  uint16_t inARow     = rtcValid ? _rtcInARow : 0;

  Preferences p;
  p.begin("resetlog", false);
  if (unexpected(r)) {
    inARow++;
    p.putUChar("reason", (uint8_t)r);
    p.putULong("uptime", prevUptime);
    p.putUShort("total", p.getUShort("total", 0) + 1);
    _thisBoot = true;
    Serial.printf("[reset] unexpected restart: %s after %lus (%u in a row)\n",
                  resetReasonText(r), (unsigned long)prevUptime, inARow);
  } else {
    inARow = 0;
  }
  _log.lastReason  = p.getUChar("reason", 0);
  _log.lastUptimeS = p.getULong("uptime", 0);
  _log.total       = p.getUShort("total", 0);
  p.end();

  _log.inARow = inARow;
  _rtcMagic   = RTC_MAGIC;
  _rtcInARow  = inARow;
  _rtcUptimeS = 0;
}

void resetLogTick() {
  _rtcUptimeS = millis() / 1000;
  // Up a while without crashing: the next crash starts a new streak.
  if (_rtcInARow && _rtcUptimeS > 600) _rtcInARow = 0;
}

ResetLog resetLogGet() {
  ResetLog l = _log;
  l.lastAgoS = _thisBoot ? millis() / 1000 : UINT32_MAX;
  return l;
}

const char* resetReasonText(uint8_t reason) {
  switch (reason) {
    case ESP_RST_POWERON:   return "power on";
    case ESP_RST_EXT:       return "reset pin";
    case ESP_RST_SW:        return "restart";
    case ESP_RST_PANIC:     return "crash";
    case ESP_RST_INT_WDT:   return "watchdog (interrupt)";
    case ESP_RST_TASK_WDT:  return "watchdog (task)";
    case ESP_RST_WDT:       return "watchdog";
    case ESP_RST_BROWNOUT:  return "brownout (low power)";
    default:                return "unknown";
  }
}
