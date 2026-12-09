#pragma once

#include <Arduino.h>

// Remembers unexpected restarts (crash, watchdog, brownout) across reboots so the
// web app can show them. Plain power-on and intentional restarts are not counted.
struct ResetLog {
  uint8_t  lastReason;     // esp_reset_reason_t of the last unexpected restart (0 = none yet)
  uint32_t lastUptimeS;    // How long it had been running before that restart
  uint32_t lastAgoS;       // Seconds since that restart (only if it was this boot), else UINT32_MAX
  uint16_t total;          // Unexpected restarts recorded so far
  uint16_t inARow;         // Back-to-back unexpected restarts (no power-on in between)
};

void        resetLogBegin();       // Call once early in setup()
void        resetLogTick();        // Call every few seconds: tracks uptime for the next boot
ResetLog    resetLogGet();
const char* resetReasonText(uint8_t reason);
