#pragma once
#include <stdint.h>

/**
 * Web app + JSON API (served on port 80 by task_net's server).
 *
 * Public:   GET  /            the Vue app (embedded from web/dist, see src/web_app.h)
 *           GET  /claude      usage JSON (no secrets)
 * Login:    every other /api/* call needs either a browser key from button sign-in
 *           ("Authorization: Bearer <key>", see web_pair.h) or HTTP basic auth with
 *           the web user/password (initially the setup AP password shown on the OLED).
 *
 *   POST /api/pair-start      (public) -> { id, code }; press the big button to allow
 *   GET  /api/pair-poll?id=   (public) -> { state, token }
 *   POST /api/sessions-clear  sign out every browser
 *           A 401 is sent WITHOUT a WWW-Authenticate header so browsers don't pop
 *           their own dialog - the app shows its own login form.
 *
 *   GET  /api/status          device + WiFi + usage + login state
 *   GET  /api/settings        stored settings (no WiFi / web passwords)
 *   GET  /api/scan            WiFi scan (poll until "networks" appears)
 *   POST /api/wifi            ssid, pass (omit pass to keep the stored one)
 *   POST /api/wifi-forget
 *   POST /api/device          host, webUser, webPass, apSsid, apPass (blank = unchanged)
 *   POST /api/clock           tz (POSIX TZ string), clock24 (0/1)
 *   POST /api/poll            seconds (120-3600) - usage update interval
 *   POST /api/night           mode (0 off, 1 dim, 2 screen off), start, end (minutes after midnight)
 *   POST /api/login-start     -> { url }   open it, approve, copy the code
 *   POST /api/login-code      code
 *   POST /api/logout          forget the Claude login
 *   POST /api/refresh         fetch usage now
 *   POST /api/reboot
 *   POST /api/factory-reset   erase device settings + Claude login, reboot
 *   POST /api/ota             multipart firmware.bin upload
 *   POST /api/ota-url         url - device downloads and installs firmware from a link
 *   GET  /api/ota-url         -> { phase: idle|running|done|failed, bytes, total, error }
 */
void webApiBegin();
void webApiLoop();   // Call from loop(): handles delayed reboots.
uint32_t drawAgeMs();    // ms since the UI last ran (redraw, or night blank) - grows only if the loop is stuck
