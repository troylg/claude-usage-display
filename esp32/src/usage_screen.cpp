/**
 * usage_screen.cpp - OLED layout for the Claude usage display (128x64).
 * Change positions/fonts here; data comes from claude::get().
 */
#include "usage_screen.h"
#include <claude_usage.h>
#include <task_network.h>
#include <helv_8.h>
#include <helv_b10.h>
#include <helv_digits_13.h>
#include <time.h>
#include <qrcode.h>

namespace {

  /* ---- Layout (pixels) ------------------------------------------------ */
  // Bitmap fonts drawn for small screens (X11 Helvetica; tools/bdf2font.py), lined up on the
  // rows the earlier Dialog fonts used so the layout below stays the same.
  const uint8_t* FONT_BIG   = HelvB_10;  // Screen titles
  const uint8_t* FONT_SMALL = Helv_8;    // Usage rows, status, info screen
  const int16_t  STATUS_Y   = 51;               // Bottom status line
  const int16_t  STATUS_DROP = 2;   // Status text without descenders: down to the bottom row
  const int16_t  ROW_H      = 12;               // Small-font line spacing (Details screen)

  void printRight(Canvas* c, const char* txt, int16_t y) {
    c->print(txt, c->width() - c->getStringWidth(txt), y);
  }


  // Local reset time: "5:20PM" / "5PM", or "Tu 5PM" when it's not today.
  // Returns false if it can't be shown (no time zone set, or time not known yet).
  // With `pm` given (12-hour clock), the AM/PM suffix is left off, minutes are always shown
  // ("5:00"), and *pm is set to 0 (AM) or 1 (PM) for the caller to draw as a dot; -1 in 24-hour mode.
  bool formatResetClock(const claude::Window& w, const NetInfo& n, char* out, size_t len, int8_t* pm = nullptr) {
    if (pm) *pm = -1;
    uint32_t now = claude::nowEpoch();
    if (!n.tzSet || !now || !w.resetEpoch) return false;
    time_t t = (time_t)(w.resetEpoch + 30) / 60 * 60;   // Round to the minute (resets land on :59:59)
    struct tm tm;
    localtime_r(&t, &tm);

    char hm[12];
    if (n.clock24) {
      snprintf(hm, sizeof(hm), "%d:%02d", tm.tm_hour, tm.tm_min);
    } else {
      int h = tm.tm_hour % 12; if (h == 0) h = 12;
      const char* ap = tm.tm_hour < 12 ? "AM" : "PM";   // Capitals: no descender to hit the bar
      if (pm) { *pm = tm.tm_hour >= 12; snprintf(hm, sizeof(hm), "%d:%02d", h, tm.tm_min); }
      else if (tm.tm_min) snprintf(hm, sizeof(hm), "%d:%02d%s", h, tm.tm_min, ap);
      else           snprintf(hm, sizeof(hm), "%d%s", h, ap);
    }

    // Day (two letters) whenever the reset isn't today.
    static const char* DAYS[] = { "Su", "Mo", "Tu", "We", "Th", "Fr", "Sa" };
    time_t nowT = now;
    struct tm today;
    localtime_r(&nowT, &today);
    bool otherDay = tm.tm_yday != today.tm_yday || tm.tm_year != today.tm_year;
    if (otherDay) snprintf(out, len, "%s %s", DAYS[tm.tm_wday], hm);
    else                              strlcpy(out, hm, len);
    return true;
  }


  // Clock-style time: "0:11", "1:19", "1:05:30".
  void clockFmt(uint32_t sec, char* out, size_t len) {
    if (sec < 3600) snprintf(out, len, "%lu:%02lu", (unsigned long)(sec / 60), (unsigned long)(sec % 60));
    else            snprintf(out, len, "%lu:%02lu:%02lu", (unsigned long)(sec / 3600),
                             (unsigned long)(sec % 3600 / 60), (unsigned long)(sec % 60));
  }

  // Status line: "Refresh In: 1m45s", or a problem when there is one ("Rate limited  Last 3:12",
  // drawn after the failure icon).
  void statusLine(const claude::Snapshot& s, const char* flashMsg, char* out, size_t len) {
    if (flashMsg) { strlcpy(out, flashMsg, len); return; }
    if (s.fetching) { strlcpy(out, s.hasData ? "Refreshing..." : "Getting usage...", len); return; }
    if (!s.hasData) {   // Main screen before the first numbers (spinners in the bands)
      if (s.status == claude::Status::STARTING || s.status == claude::Status::NO_WIFI || !s.nextPollInS)
        strlcpy(out, "Getting usage...", len);
      else snprintf(out, len, "%s, retry %lus", claude::statusText(s.status), (unsigned long)s.nextPollInS);
      return;
    }
    char age[12];
    clockFmt(claude::ageSeconds(s), age, sizeof(age));
    if (s.status == claude::Status::API_CHANGED) { strlcpy(out, "API changed", len); return; }
    if (claude::isStale(s))                  { snprintf(out, len, "STALE  Last %s", age); return; }
    if (s.status != claude::Status::OK)      { snprintf(out, len, "%s  Last %s", claude::statusText(s.status), age); return; }
    uint32_t n = s.nextPollInS;
    if (!n)            strlcpy(out, "Refreshing...", len);
    else if (n < 60)   snprintf(out, len, "Refresh In: %lus", (unsigned long)n);
    else if (n < 3600) snprintf(out, len, "Refresh In: %lum%02lus", (unsigned long)(n / 60), (unsigned long)(n % 60));
    else               snprintf(out, len, "Refresh In: %luh%02lum", (unsigned long)(n / 3600), (unsigned long)(n % 3600 / 60));
  }


  // Setup access point: what to join and where to browse.
  void drawSetup(Canvas* c, const NetInfo& n) {
    char buf[80];
    c->setFont(FONT_BIG);
    // "Not working" only when a saved network can't be reached (not when opened with the button).
    c->print(n.staConfigured && !n.staConnected ? "WiFi not working" : "Setup Info", 0, 0);
    c->setFont(FONT_SMALL);
    snprintf(buf, sizeof(buf), "Join: %s", n.apSsid);
    c->print(buf, 0, 15);
    snprintf(buf, sizeof(buf), "Pass: %s", n.apPass);
    c->print(buf, 0, 27);
    snprintf(buf, sizeof(buf), "Device: %s", n.apIp[0] ? n.apIp : "192.168.4.1");   // On the setup WiFi
    c->print(buf, 0, 39);
    if (n.staConnected) {                                                            // On the home WiFi
      snprintf(buf, sizeof(buf), "Local: %s", n.staIp);
      c->print(buf, 0, STATUS_Y);
    }
    else if (n.webLoginIsDefault) c->print("Web login: admin + Pass", 0, STATUS_Y);
  }

  // A browser asked to sign in: confirm the code matches, then press a button.
  void drawPair(Canvas* c, const NetInfo& n) {
    char buf[32];
    c->setFont(FONT_BIG);
    // "Web sign-in" plus "Code 1234" is wider than the screen: show just the digits on the right.
    c->print("Web sign-in", 0, 0);
    printRight(c, n.pairCode, 0);
    c->setFont(FONT_SMALL);
    c->print("Same code in browser?", 0, 17);
    c->print("Press BOOT = allow", 0, 29);
    c->print("Double-press = deny", 0, 41);
    snprintf(buf, sizeof(buf), "%lus", (unsigned long)n.pairSecsLeft);
    printRight(c, buf, STATUS_Y);
  }

  /* ---- QR code for the web page ------------------------------------- */
  const int QR_MAX_VERSION = 4;                   // 33x33 modules max; a short URL needs v2 (25x25)
  uint8_t   _qr[33 * 33];
  int       _qrSize = 0;
  char      _qrText[40] = "";

  void qrCapture(esp_qrcode_handle_t q) {
    int n = esp_qrcode_get_size(q);
    if (n > 33) { _qrSize = 0; return; }
    _qrSize = n;
    for (int y = 0; y < n; y++)
      for (int x = 0; x < n; x++) _qr[y * n + x] = esp_qrcode_get_module(q, x, y);
  }

  // Regenerates only when the text changes.
  bool qrFor(const char* text) {
    if (strcmp(text, _qrText) == 0 && _qrSize) return true;
    esp_qrcode_config_t cfg = ESP_QRCODE_CONFIG_DEFAULT();
    cfg.display_func       = qrCapture;
    cfg.max_qrcode_version = QR_MAX_VERSION;
    cfg.qrcode_ecc_level   = ESP_QRCODE_ECC_LOW;
    _qrSize = 0;
    if (esp_qrcode_generate(&cfg, text) != ESP_OK || !_qrSize) { _qrText[0] = '\0'; return false; }
    strlcpy(_qrText, text, sizeof(_qrText));
    return true;
  }

  void drawQr(Canvas* c, const NetInfo& n) {
    const char* ip = n.staConnected ? n.staIp : (n.apActive ? n.apIp : "");
    c->setFont(FONT_SMALL);
    if (!ip[0]) { c->print("No network yet", 0, 20); return; }
    char url[40];
    snprintf(url, sizeof(url), "http://%s/", ip);
    if (!qrFor(url)) { c->print("QR failed", 0, 20); return; }

    // Dark modules on a light square with a 1-module quiet zone (the black screen around it
    // adds contrast; 2 modules would leave too little room for the IP address).
    const int QUIET = 1;
    int scale = (64 - 2) / (_qrSize + 2 * QUIET); if (scale > 2) scale = 2; if (scale < 1) scale = 1;
    int side  = (_qrSize + 2 * QUIET) * scale;
    int ox = 0, oy = (64 - side) / 2;
    c->fillRect(ox, oy, side, side);
    __tft.setColor(OLEDDISPLAY_COLOR::BLACK);
    for (int y = 0; y < _qrSize; y++)
      for (int x = 0; x < _qrSize; x++)
        if (_qr[y * _qrSize + x]) c->fillRect(ox + (x + QUIET) * scale, oy + (y + QUIET) * scale, scale, scale);
    __tft.setColor(OLEDDISPLAY_COLOR::WHITE);

    int tx = side + 2;
    c->print("Scan for the", tx, 2);
    c->print("settings page", tx, 14);
    c->print("or open:", tx, 30);
    c->print(ip, tx, 42);
  }

  const char* httpText(int code);   // Below

  // Step markers for the connecting screen, 7x7 px, top-left at (x, y).
  enum Mark : uint8_t { MARK_WAIT, MARK_BUSY, MARK_DONE, MARK_FAIL };
  void drawMark(int16_t x, int16_t y, Mark m) {
    switch (m) {
      case MARK_DONE:   // Tick
        for (int16_t i = 0; i < 3; i++) __tft.fillRect(x + i, y + 3 + i, 2, 2);
        for (int16_t i = 0; i < 4; i++) __tft.fillRect(x + 3 + i, y + 4 - i, 2, 2);
        break;
      case MARK_FAIL:   // Cross
        for (int16_t i = 0; i < 6; i++) { __tft.fillRect(x + i, y + i, 2, 2); __tft.fillRect(x + 5 - i, y + i, 2, 2); }
        break;
      case MARK_BUSY:   // Arrow, blinking (redraws are 1 s apart)
        if ((millis() / 1000) % 2) break;
        for (int16_t i = 0; i < 4; i++) __tft.drawVerticalLine(x + 1 + i, y + i, 7 - 2 * i);
        break;
      default:          // Not started: small dot
        __tft.fillRect(x + 2, y + 3, 2, 2);
        break;
    }
  }

  // One step line: marker, then text (small font, line box at y).
  void stepLine(Canvas* c, int16_t y, Mark m, const char* txt) {
    drawMark(0, y + 3, m);
    c->print(txt, 10, y);
  }

  // Shown until the first good update, and in turns with the setup info when WiFi fails:
  // each step (WiFi, address, Claude) with its state, so you can see exactly where it is.
  // title: NULL = "Connecting" / "Connected" / "Reconnecting" by state (startup);
  // the Connections screen passes its own.
  void drawConnecting(Canvas* c, const claude::Snapshot& s, const char* flashMsg, const NetInfo& n,
                      const char* title = NULL) {
    char buf[48], hint[48] = "";
    c->setFont(FONT_BIG);
    bool allDone = n.staConnected && s.hasData && s.status == claude::Status::OK && !s.fetching;
    c->print(title ? title : allDone ? "Connected" : s.hasData ? "Reconnecting" : "Connecting", 0, 0);
    c->setFont(FONT_SMALL);

    // 1. WiFi
    if (!n.staConfigured) {
      stepLine(c, 16, MARK_FAIL, "WiFi: not set up");
      snprintf(hint, sizeof(hint), "Join %s", n.apSsid);
    } else if (n.staConnected) {
      // Name on the left (shortened with ".." if long), signal quality on the right.
      const char* q = n.rssi >= -55 ? "excellent" : n.rssi >= -67 ? "good" : n.rssi >= -75 ? "fair" : "weak";
      int16_t room = c->width() - 10 - c->getStringWidth(q) - 6;
      snprintf(buf, sizeof(buf), "WiFi %s", n.staSsid);
      if (c->getStringWidth(buf) > room) {
        size_t len = strlen(buf);
        while (len > 6) {
          buf[--len] = '\0';
          char t[48]; snprintf(t, sizeof(t), "%s..", buf);
          if (c->getStringWidth(t) <= room) { strlcpy(buf, t, sizeof(buf)); break; }
        }
      }
      stepLine(c, 16, MARK_DONE, buf);
      printRight(c, q, 16);
    } else {
      if (n.staFails) snprintf(buf, sizeof(buf), "WiFi %s (try %u)", n.staSsid, n.staFails + 1);
      else            snprintf(buf, sizeof(buf), "WiFi %s", n.staSsid);
      stepLine(c, 16, MARK_BUSY, buf);
    }

    // 2. Address (or why WiFi keeps failing)
    if (n.staConnected) {
      snprintf(buf, sizeof(buf), "IP %s", n.staIp);
      stepLine(c, 28, MARK_DONE, buf);
    } else if (n.staConfigured && n.staFails && n.staFailReason) {
      snprintf(buf, sizeof(buf), "Last fail: %s", task_net::reasonText(n.staFailReason));
      c->print(buf, 10, 28);
    } else {
      stepLine(c, 28, MARK_WAIT, "IP address");
    }

    // 3. Claude
    Mark m = MARK_WAIT;
    const char* what = "Claude";
    char wait[12], claudeTxt[32];
    if (n.staConnected) {
      if (s.fetching) {
        m = MARK_BUSY;
        what = s.step == claude::STEP_SIGNING_IN    ? "Claude: signing in"
             : s.step == claude::STEP_GETTING_USAGE ? "Claude: getting usage"
             :                                        "Claude: connecting";
      } else switch (s.status) {
        case claude::Status::OK:
          m = MARK_DONE;
          snprintf(claudeTxt, sizeof(claudeTxt), "Claude: %d %s", s.lastHttpCode, httpText(s.lastHttpCode));
          what = claudeTxt; break;
        case claude::Status::NO_TOKEN:
          m = MARK_FAIL; what = "Claude: not signed in";
          snprintf(hint, sizeof(hint), "Log in: http://%s", n.staIp); break;
        case claude::Status::AUTH_FAILED:
          m = MARK_FAIL; what = "Claude: login rejected";
          snprintf(hint, sizeof(hint), "Log in: http://%s", n.staIp); break;
        case claude::Status::RATE_LIMITED:
          m = MARK_FAIL; what = "Claude: busy"; break;
        case claude::Status::STARTING:
        case claude::Status::NO_WIFI:
          m = MARK_BUSY; what = "Claude: waiting"; break;
        case claude::Status::NET_ERROR:
          m = MARK_FAIL; what = "Claude: no connection";
          strlcpy(hint, s.lastError, sizeof(hint)); break;
        default:
          m = MARK_FAIL; what = "Claude: error";
          strlcpy(hint, s.lastError, sizeof(hint)); break;
      }
      // Failed and waiting to retry: say when (unless there's a fix to show).
      if (m == MARK_FAIL && s.nextPollInS && (!hint[0] || s.status == claude::Status::NET_ERROR ||
                                               s.status == claude::Status::RATE_LIMITED)) {
        clockFmt(s.nextPollInS, wait, sizeof(wait));
        snprintf(hint, sizeof(hint), "Retry in %s", wait);
      }
    }
    stepLine(c, 40, m, what);

    // Bottom line: a message ("Refreshing..."), else what to do / when it retries.
    c->print(flashMsg ? flashMsg : hint, 0, STATUS_Y);
  }

  // Two-colour OLEDs: rows 0-15 are yellow, the rest blue. Each window is a
  // 16-row band, so the first fits the yellow part exactly:
  const int16_t SECOND_Y   = 27;   // Weekly section, centred between the yellow band and the status line



  // Each section is 16 px tall:
  //   5 |    |3:00•           4h25m     <- times: rows 0-9, right of the percent
  //   h | 82%|[██████░░░░░░░░░░░░]      <- bar: rows 11-15
  // Vertical label, then the percent using all 16 rows ("%" level with its top), then times over the bar.
  const uint8_t* FONT_PCT = HelvB_Digits_13;   // Digits only, rows 3-15 of the line (bottom of the band)
  const int16_t  PCT_TOP  = 3;                 // First row of the big digits: the "%" sits level with it
  // Measured on the real panel: small-font digits 8 rows tall.
  const int16_t  SMALL_Y = -1;   // Line-box offset that puts the small-font times' bottom on row 9
  const int16_t  DIGIT_TOP = 3;  // Small-font digits fill rows 3-9 of their line box
  const int16_t  DIGIT_BOT = 9;
  const int16_t  BAR_TOP = 11;
  const int16_t  BAR_H   = 5;
  const uint16_t SPIN_FRAME_MS = 60;   // Spinner step time (matches UI_SPIN_MS redraws)
  uint8_t  _spinHead   = 0;            // Spinner frame, advanced once per redraw (see stepSpinner)
  uint32_t _spinStepMs = 0;

  // One frame per scheduled redraw, however late it ran: no skipped or doubled frames
  // when the fetch hogs the CPU. Extra redraws (button, flash) soon after don't step it.
  void stepSpinner() {
    uint32_t now = millis();
    if (now - _spinStepMs < SPIN_FRAME_MS * 2 / 3) return;
    _spinStepMs = now;
    _spinHead = (_spinHead + 1) % 8;
  }

  // Moves rows 0-15 of columns [x0, x1) up by `by` px. Lets text sit above row 0 of its
  // line box without drawing at a negative y (the library drops glyph rows there).
  void shiftUp(int16_t x0, int16_t x1, uint8_t by) {
    uint8_t* buf = __tft.buffer;
    int16_t  w   = __tft.width();
    if (x0 < 0) x0 = 0; if (x1 > w) x1 = w;
    for (int16_t x = x0; x < x1; x++) {
      uint16_t col = (buf[x] | (buf[w + x] << 8)) >> by;
      buf[x] = col & 0xFF; buf[w + x] = col >> 8;
    }
  }

  // Draws text whose line box starts at `y` (negative only within the top 16 rows).
  int16_t textAt(Canvas* c, const char* txt, int16_t x, int16_t y) {
    int16_t wpx = c->getStringWidth(txt);
    if (y >= 0) { c->print(txt, x, y); return wpx; }
    c->print(txt, x, 0);
    shiftUp(x, x + wpx + 1, -y);
    return wpx;
  }

  // 5x7 "%", top-left at (x, y); the font's "%" is too wide to leave room for the times.
  const int16_t PCT_SIGN_W = 5;
  void drawPctSign(int16_t x, int16_t y) {
    static const uint8_t ROWS[7] = { 0b11001, 0b11010, 0b00010, 0b00100, 0b01000, 0b01011, 0b10011 };
    for (int16_t r = 0; r < 7; r++)
      for (int16_t b = 0; b < PCT_SIGN_W; b++)
        if (ROWS[r] & (0b10000 >> b)) __tft.setPixel(x + b, y + r);
  }

  // Busy spinner: a 3-dot comet going round a ring of 8 positions, 15x15 px centred on (cx, cy).
  void drawSpinner(int16_t cx, int16_t cy) {
    static const int8_t RING[8][2] = { {6,0}, {4,4}, {0,6}, {-4,4}, {-6,0}, {-4,-4}, {0,-6}, {4,-4} };
    uint8_t head = _spinHead;
    for (uint8_t i = 0; i < 8; i++) {
      uint8_t back = (head + 8 - i) % 8;   // 0 = head, 1-2 = tail, rest = faint ring
      int16_t x = cx + RING[i][0], y = cy + RING[i][1];
      if (back == 0)      __tft.fillRect(x - 1, y - 1, 3, 3);
      else if (back <= 2) __tft.fillRect(x - 1, y - 1, 2, 2);
      else                __tft.setPixel(x, y);
    }
  }

  // WiFi signal, 15x13 px, top-left at (x, y): dot plus three arcs fanning up. Lit arcs =
  // strength; unlit ones are faint dots. Not connected: faint arcs, no dot.
  const int16_t WIFI_ICON_W = 15;
  void drawWifiIcon(int16_t x, int16_t y, bool connected, int8_t rssi) {
    static const uint16_t ROWS[13] = {   // Bit 14 = leftmost column
      0b000011111110000, 0b001111111111100, 0b011100000001110, 0b011000000000110,   // Arc 3
      0b000001111100000, 0b000111111111000, 0b001100000001100,                      // Arc 2
      0b000000111000000, 0b000011111110000, 0b000010000010000,                      // Arc 1
      0, 0b000000111000000, 0b000000111000000 };                                    // Dot
    static const int8_t PART[13] = { 3, 3, 3, 3, 2, 2, 2, 1, 1, 1, 0, 0, 0 };
    uint8_t bars = !connected ? 0 : rssi >= -60 ? 3 : rssi >= -70 ? 2 : rssi >= -80 ? 1 : 0;
    __tft.setColor(OLEDDISPLAY_COLOR::BLACK);
    __tft.fillRect(x - 2, y, WIFI_ICON_W + 2, 13);   // Clear behind it (long status text)
    __tft.setColor(OLEDDISPLAY_COLOR::WHITE);
    for (int16_t r = 0; r < 13; r++) {
      int8_t part = PART[r];
      bool lit = part == 0 ? connected : part <= bars;
      for (int16_t b = 0; b < WIFI_ICON_W; b++)
        if (ROWS[r] & (1 << (WIFI_ICON_W - 1 - b)))
          if (lit || (part && (b + r) % 2 == 0)) __tft.setPixel(x + b, y + r);
    }
  }

  // Last update failed: a 9x9 warning triangle with "!" cut out, top-left at (x, y).
  void drawFailIcon(int16_t x, int16_t y) {
    for (int16_t i = 0; i < 9; i++) __tft.drawHorizontalLine(x + 4 - i / 2, y + i, (i / 2) * 2 + 1);
    __tft.setColor(OLEDDISPLAY_COLOR::BLACK);
    __tft.drawVerticalLine(x + 4, y + 3, 3);
    __tft.setPixel(x + 4, y + 7);
    __tft.setColor(OLEDDISPLAY_COLOR::WHITE);
  }

  // Left part of a band: vertical 2-letter label, then the big percentage (or the spinner).
  // Shared by Main and Extra. pct < 0 = not known yet ("--%"). Returns x where the times/text
  // and bar start.
  int16_t drawBandPct(Canvas* c, const char* label, float pct, int16_t top, bool spin) {
    char buf[8], ch[2] = { 0, 0 };

    // Vertical label over the full 16 rows: first char rows 0-6, second rows 8-15.
    c->setFont(FONT_SMALL);
    int16_t labelW = c->getStringWidth("W") + 2;
    ch[0] = label[0];
    if (ch[0]) textAt(c, ch, (labelW - c->getStringWidth(ch)) / 2, top - 2);
    ch[0] = label[0] ? label[1] : 0;
    if (ch[0]) textAt(c, ch, (labelW - c->getStringWidth(ch)) / 2, top + 6);

    // Percentage over all 16 rows, left-aligned, "%" right after it. Room for two digits only:
    // 100% (or more) is drawn in the small font instead.
    c->setFont(FONT_PCT);
    int16_t pctX = labelW + 1;
    int16_t x0   = pctX + c->getStringWidth("00") + PCT_SIGN_W + 5;   // Times and bar start here
    if (spin) {
      drawSpinner((pctX + x0 - 5) / 2, top + 7);
    } else if (pct < 0) {
      c->setFont(FONT_SMALL);   // Not known yet: small "--%", centred in the percent space
      c->print("--%", pctX + (x0 - 5 - pctX - c->getStringWidth("--%")) / 2, top + 1);
    } else {
      int p = (int)(pct + 0.5f);
      if (p > 999) p = 999;
      if (p < 100) {
        snprintf(buf, sizeof(buf), "%d", p);
        int16_t pw = c->print(buf, pctX, top);   // Each digit's last column is blank: 1 px gap
        drawPctSign(pctX + pw, top + PCT_TOP);
      } else {
        // Used up: "100%" in the small font, centred in the percent space (digits rows 4-10).
        c->setFont(FONT_SMALL);
        snprintf(buf, sizeof(buf), "%d%%", p);
        c->print(buf, pctX + (x0 - 5 - pctX - c->getStringWidth(buf)) / 2, top + 1);
      }
    }
    return x0;
  }

  // top = first pixel row of the section (0 = yellow band). spin = show the busy spinner
  // instead of the percentage (a fetch is running).
  void drawBand(Canvas* c, const claude::Window& w, const NetInfo& n, int16_t top, bool spin) {
    char when[16], dur[12];
    int8_t pm = -1;
    float dpct = claude::displayPct(w);
    int16_t x0 = drawBandPct(c, w.label, dpct < 0 ? 0 : dpct, top, spin);

    // No numbers yet (main screen before the first fetch): spinner and an empty bar.
    int16_t bx = x0, by = top + BAR_TOP, bw = c->width() - bx;
    if (!w.present) { c->drawRect(bx, by, bw, BAR_H); return; }

    // Reset time left, countdown right; small-font digits end on row 9 of the line.
    c->setFont(FONT_SMALL);
    int16_t ty = top + SMALL_Y;
    claude::formatDuration(claude::secondsUntilReset(w), dur, sizeof(dur));
    int16_t room = c->width() - x0;
    if (claude::isIdle(w)) {
      // Nothing running: the window (and its timer) starts with the next message.
      const char* idle = c->getStringWidth("Waiting for use") <= room ? "Waiting for use" : "Idle";
      textAt(c, idle, x0, ty);
    } else if (formatResetClock(w, n, when, sizeof(when), &pm)) {
      int16_t tw = textAt(c, when, x0, ty);
      if (pm >= 0) {
        // AM/PM as a 3x3 dot after the time: level with the digits' top = AM, bottom = PM.
        c->fillRect(x0 + tw + 1, ty + (pm ? DIGIT_BOT - 2 : DIGIT_TOP), 3, 3);
        tw += 5;
      }
      if (tw + 4 + c->getStringWidth(dur) <= room) {   // Drop the countdown rather than overlap
        textAt(c, dur, c->width() - c->getStringWidth(dur), ty);
      }
    } else {
      textAt(c, dur, c->width() - c->getStringWidth(dur), ty);
    }

    // Bar under the times, right of the percentage.
    c->drawRect(bx, by, bw, BAR_H);
    float dp = claude::displayPct(w);   // 0 after the reset time, until fresh data arrives
    float p = dp < 0 ? 0 : (dp > 100 ? 100 : dp);
    int16_t fill = (int16_t)((bw - 2) * p / 100.0f + 0.5f);
    if (fill > 0) c->fillRect(bx + 1, by + 1, fill, BAR_H - 2);

  }




  void drawStatusRow(Canvas* c, const claude::Snapshot& s, const char* flashMsg, const NetInfo& n);

  void drawMain(Canvas* c, const claude::Snapshot& s, const char* flashMsg, const NetInfo& n) {
    // First two *present* windows from CLAUDE_WINDOW_LIST.
    uint8_t shown = 0;
    // Before the first data: the first two windows, spinning.
    for (uint8_t i = 0; i < s.winCount && shown < 2; i++) {
      if (s.hasData && !s.win[i].present) continue;
      drawBand(c, s.win[i], n, shown == 0 ? 0 : SECOND_Y, s.fetching || !s.hasData);
      shown++;
    }
    drawStatusRow(c, s, flashMsg, n);
  }

  // Bottom row shared by the usage screens: status text (with the failure icon) and WiFi icon.
  void drawStatusRow(Canvas* c, const claude::Snapshot& s, const char* flashMsg, const NetInfo& n) {
    char line[40];
    statusLine(s, flashMsg, line, sizeof(line));
    c->setFont(FONT_SMALL);
    // Last update failed (and not retrying right now): warning icon in front of the status text.
    // Before the first data only a real error counts (not "starting" or waiting for WiFi).
    bool waiting = !s.hasData && (s.status == claude::Status::STARTING || s.status == claude::Status::NO_WIFI);
    bool failed = !s.fetching && !waiting && (s.status != claude::Status::OK || claude::isStale(s));
    // Sit on the bottom row (level with the WiFi icon) unless a letter hangs below the line
    // (g, p, y...), which the screen edge would cut off.
    int16_t drop = strpbrk(line, "gjpqy,") ? 0 : STATUS_DROP;
    if (failed) drawFailIcon(0, STATUS_Y + 1 + drop);
    c->print(line, failed ? 12 : 0, STATUS_Y + drop);
    // Bottom-right; moves left when the blinking "!" (API changed) has the corner.
    int16_t wx = c->width() - WIFI_ICON_W - (claude::apiChanged(s) ? 9 : 0);
    drawWifiIcon(wx, STATUS_Y, n.staConnected, n.rssi);

  }


  // "$12.34", "$100" (no cents when whole); other currencies as "CAD $12.34".
  void fmtMoney(float v, const char* cur, char* out, size_t len) {
    bool usd   = !cur[0] || !strcmp(cur, "USD");
    bool whole = v == (float)(long)v;
    if (usd) snprintf(out, len, whole ? "$%.0f" : "$%.2f", v);
    else     snprintf(out, len, whole ? "%s $%.0f" : "%s $%.2f", cur, v);
  }

  // Paid extra usage, the top band drawn like a Main band, without the label:
  //           CAD $12.50   <- yellow band: % of the cap used (big, as on Main), spent this month
  //   25%  [██████░░░░]    <- bar right of the percentage, as on Main
  //   Monthly cap:           CAD $50     <- cap and what's left (or why it's off)
  //   Remaining:          CAD $37.50     (or "Status:  Out of credits" / "Cap reached")
  //   Refresh In: 1m45s            wifi
  void drawSpend(Canvas* c, const claude::Snapshot& s, const char* flashMsg, const NetInfo& n) {
    const claude::Extra& e = s.extra;
    char buf[24], a[16];

    // Same as Main's bands (no label): big percent of the monthly cap, then the amount over the bar.
    float pct = e.pct >= 0 ? e.pct : (e.used >= 0 && e.limit > 0 ? e.used * 100 / e.limit : -1);
    bool showPct = s.hasData && e.known && pct >= 0;
    int16_t x0 = drawBandPct(c, "", showPct ? pct : -1, 0, s.fetching || !s.hasData);

    // Spent this month, right-justified over the bar: "$12.50" / "CAD $12.50", always with cents.
    c->setFont(FONT_SMALL);
    bool usd = !e.currency[0] || !strcmp(e.currency, "USD");
    if (!s.hasData || !e.known || e.used < 0) strlcpy(buf, "$--", sizeof(buf));
    else if (usd) snprintf(buf, sizeof(buf), "$%.2f", e.used);
    else          snprintf(buf, sizeof(buf), "%s $%.2f", e.currency, e.used);
    textAt(c, buf, c->width() - c->getStringWidth(buf), SMALL_Y);

    int16_t bw = c->width() - x0;
    c->drawRect(x0, BAR_TOP, bw, BAR_H);
    if (showPct && pct > 0) {
      float p = pct > 100 ? 100 : pct;
      int16_t fill = (int16_t)((bw - 2) * p / 100.0f + 0.5f);
      if (fill > 0) c->fillRect(x0 + 1, BAR_TOP + 1, fill, BAR_H - 2);
    }

    // Blue part: monthly cap and what's left, or why it isn't running.
    int16_t y1 = SECOND_Y - 2, y2 = y1 + ROW_H;
    if (!s.hasData) {
      // Nothing yet: spinner above says it's coming.
    } else if (!e.known) {
      c->print("Not in the reply", 0, y1);
    } else {
      if (e.limit >= 0) {
        c->print("Monthly cap:", 0, y1);
        fmtMoney(e.limit, e.currency, a, sizeof(a));
        printRight(c, a, y1);
      } else {
        c->print("No monthly cap", 0, y1);
      }
      if (!e.enabled) {
        // "Status:  Out of credits" - reason from the API, underscores as spaces, capitalised.
        char why[24];
        strlcpy(why, e.offReason[0] ? e.offReason : "off", sizeof(why));
        for (char* p = why; *p; p++) if (*p == '_') *p = ' ';
        why[0] = toupper(why[0]);
        c->print("Status:", 0, y2);
        if (c->getStringWidth("Status:") + 6 + c->getStringWidth(why) > c->width()) strlcpy(why, "Off", sizeof(why));
        printRight(c, why, y2);
      } else if (e.limitReached) {
        c->print("Status:", 0, y2);
        printRight(c, "Cap reached", y2);
      } else if (e.limit >= 0 && e.used >= 0) {
        float left = e.limit - e.used;
        c->print("Remaining:", 0, y2);
        fmtMoney(left < 0 ? 0 : left, e.currency, a, sizeof(a));
        printRight(c, a, y2);
      }
    }

    drawStatusRow(c, s, flashMsg, n);
  }

  // Week by app: this week's usage by app, each as a share of the weekly limit. All apps,
  // 0% included, so they add up to the main screen's weekly number.
  void drawApps(Canvas* c, const claude::Snapshot& s) {
    char buf[24];
    c->setFont(FONT_BIG);
    c->print("Week by app", 0, 0);
    c->setFont(FONT_SMALL);
    if (!s.shareCount) { c->print("Not in the reply", 0, 16); return; }
    int16_t y = 16;
    for (uint8_t i = 0; i < s.shareCount && y <= STATUS_Y + 1; i++, y += ROW_H) {   // 4 rows: 16, 28, 40, 52
      c->print(s.shares[i].name, 0, y);
      snprintf(buf, sizeof(buf), "%d%%", (int)(s.shares[i].pctOfLimit + 0.5f));
      printRight(c, buf, y);
    }
  }

  // Short meaning for an HTTP status on the Details screen.
  const char* httpText(int code) {
    switch (code) {
      case 200: return "OK";
      case 401: return "Login";
      case 403: return "Denied";
      case 404: return "Not found";
      case 429: return "Too many";
    }
    return code >= 500 ? "Server error" : "";
  }

  // Details: paid extra usage, model-specific weekly limits, the server's last reply, WiFi.
  void drawApiChangedMark(Canvas* c);

  void drawExtra(Canvas* c, const claude::Snapshot& s, const char* flashMsg, const NetInfo& n) {
    const claude::Extra& e = s.extra;
    char buf[40], a[16], b[16];
    c->setFont(FONT_BIG);
    c->print("Details", 0, 0);
    c->setFont(FONT_SMALL);

    // Paid extra usage: heading, then the state underneath ("$12.34 of $100" + "12%", bar).
    int16_t y = 16;
    if (e.known) {
      c->print("Paid Extra Usage:", 0, y); y += ROW_H;
      if (!e.enabled) {
        // "Off (out of credits)" - reason from the API, underscores as spaces.
        char why[24];
        strlcpy(why, e.offReason, sizeof(why));
        for (char* p = why; *p; p++) if (*p == '_') *p = ' ';
        if (why[0]) snprintf(buf, sizeof(buf), "Off (%s)", why);
        else        strlcpy(buf, "Off", sizeof(buf));
        if (c->getStringWidth(buf) > c->width()) strlcpy(buf, "Off", sizeof(buf));
        c->print(buf, 0, y); y += ROW_H;
      } else if (e.limitReached) {
        c->print("Monthly cap reached", 0, y); y += ROW_H;
      } else {
        float pct = e.pct >= 0 ? e.pct : (e.used >= 0 && e.limit > 0 ? e.used * 100 / e.limit : -1);
        if (e.used >= 0) fmtMoney(e.used, e.currency, a, sizeof(a));
        if (e.limit >= 0) fmtMoney(e.limit, e.currency, b, sizeof(b));
        if (e.used >= 0 && e.limit >= 0) snprintf(buf, sizeof(buf), "%s of %s", a, b);
        else if (e.used >= 0)            snprintf(buf, sizeof(buf), "%s spent", a);
        else                             strlcpy(buf, "On", sizeof(buf));
        c->print(buf, 0, y);
        if (pct >= 0) {
          snprintf(buf, sizeof(buf), "%d%%", (int)(pct + 0.5f));
          printRight(c, buf, y);
          float p = pct > 100 ? 100 : pct;
          int16_t bw = c->width();
          c->drawRect(0, y + 14, bw, BAR_H);
          int16_t fill = (int16_t)((bw - 2) * p / 100.0f + 0.5f);
          if (fill > 0) c->fillRect(1, y + 15, fill, BAR_H - 2);
          y += 23;
        } else {
          y += ROW_H;
        }
      }
    }

    // Model-specific weekly limits ("Opus  4%   Fr 7:00"); the main screen has the others.
    // A new key in the reply that doesn't stop anything working: keep the bottom row for a note.
    bool newKey = s.newKey[0] && !claude::apiChanged(s);
    int16_t lastY = newKey ? STATUS_Y - 1 : STATUS_Y;
    bool any = e.known;
    for (uint8_t i = 0; i < s.limitCount && y <= lastY; i++) {
      const claude::Limit& l = s.limits[i];
      if (strcmp(l.kind, "weekly_scoped") != 0) continue;
      snprintf(buf, sizeof(buf), "%s %d%%", l.name[0] ? l.name : "Model", (int)(l.pct + 0.5f));
      int16_t leftW = c->print(buf, 0, y);
      claude::Window w = { "", "", true, l.pct, l.resetEpoch, 7UL * 86400 };
      if (formatResetClock(w, n, a, sizeof(a)) && leftW + 6 + c->getStringWidth(a) <= c->width())
        printRight(c, a, y);
      y += ROW_H;
      any = true;
    }
    if (!any) c->print("Nothing else to show", 0, 16);
    if (newKey) {
      const char* msg = "API changed: no impact";
      if (c->getStringWidth(msg) > c->width() - 9) msg = "API changed, all OK";
      c->print(msg, 0, STATUS_Y);
      drawApiChangedMark(c);
    }
  }


  // Blinking "!" in the bottom-right corner: the usage API changed (see the Symbols screen).
  void drawApiChangedMark(Canvas* c) {
    if ((millis() / 1000) % 2) return;   // Redraws are 1 s apart: on, off, on...
    int16_t x = c->width() - 5;
    __tft.setColor(OLEDDISPLAY_COLOR::BLACK);
    c->fillRect(x - 2, STATUS_Y, 7, 13);   // Clear behind it so it's readable over text
    __tft.setColor(OLEDDISPLAY_COLOR::WHITE);
    c->fillRect(x, STATUS_Y + 2, 3, 6);    // Bold "!": bar rows 53-58, dot rows 60-61
    c->fillRect(x, STATUS_Y + 9, 3, 2);
  }

  // Help 1 of 2: the button.
  void drawHelpButtons(Canvas* c) {
    c->setFont(FONT_BIG);
    c->print("Button", 0, 0);
    c->setFont(FONT_SMALL);
    printRight(c, "Help 1/2", 2);
    c->print("Click: next screen", 0, 16);
    c->print("2 clicks on main: refresh", 0, 28);
    c->print("Hold: back to main", 0, 40);   // Sign-in buttons are explained on that screen
    c->print("Hold on main: WiFi setup", 0, STATUS_Y);
  }

  // Help 2 of 2: symbols.
  void drawHelpSymbols(Canvas* c, const claude::Snapshot& s) {
    char buf[40];
    c->setFont(FONT_BIG);
    c->print("Symbols", 0, 0);
    c->setFont(FONT_SMALL);
    printRight(c, "Help 2/2", 2);
    drawFailIcon(0, 18);
    c->print("Last update failed", 12, 16);
    c->fillRect(3, 30, 3, 6);    // Same bold "!" as the corner mark
    c->fillRect(3, 37, 3, 2);
    // Say what changed when we know.
    if (s.status == claude::Status::API_CHANGED) strlcpy(buf, s.lastError, sizeof(buf));
    else                                         strlcpy(buf, "API changed (blinks)", sizeof(buf));
    c->print(buf, 12, 28);
    c->fillRect(3, 43, 3, 3);    // AM/PM dot, top and bottom positions
    c->fillRect(3, 48, 3, 3);
    c->print("Dot: up AM, low PM", 12, 40);
    // A new key in the reply is harmless (no blinking): just name it here.
    if (s.newKey[0]) { snprintf(buf, sizeof(buf), "New key: %s", s.newKey); c->print(buf, 0, STATUS_Y); }
    else             c->print("Needs update if ! shows", 0, STATUS_Y);
  }


}

// Main can show (spinning) before the first data: WiFi up and the login isn't the problem.
static bool mainReady(const claude::Snapshot& s, const NetInfo& n) {
  return n.staConnected && s.status != claude::Status::NO_TOKEN && s.status != claude::Status::AUTH_FAILED;
}

void drawUsageScreen(Canvas* comp, UsageView view, const char* flashMsg, const NetInfo& net) {
  claude::Snapshot s = claude::get();
  if (s.fetching || !s.hasData) stepSpinner();
  comp->clear();
  // Setup AP up and no router link: setup instructions are the only useful thing to show.
  bool setup = net.apActive && (view == UsageView::SETUP || !net.staConnected);
  if (net.pairActive)               drawPair(comp, net);
  // Saved WiFi failing: setup info and connection progress take turns, 5 s each.
  else if (setup && view != UsageView::SETUP && net.staConfigured && (millis() / 5000) % 2)
                                    drawConnecting(comp, s, flashMsg, net);
  else if (setup)                   drawSetup(comp, net);
  else if (view == UsageView::CONNECTIONS) drawConnecting(comp, s, flashMsg, net, "Connections");
  else if (view == UsageView::QR)   drawQr(comp, net);
  else if (view == UsageView::HELP_BUTTONS) drawHelpButtons(comp);
  else if (view == UsageView::HELP_SYMBOLS) drawHelpSymbols(comp, s);
  // No data yet: Main (spinning) once WiFi is up and signed in, else the Connecting steps.
  else if (!s.hasData && ((view != UsageView::MAIN && view != UsageView::SPEND) || !mainReady(s, net)))
                                    drawConnecting(comp, s, flashMsg, net);
  else if (view == UsageView::SPEND) drawSpend(comp, s, flashMsg, net);
  else if (view == UsageView::APPS)  drawApps(comp, s);
  else if (view == UsageView::EXTRA) drawExtra(comp, s, flashMsg, net);
  else                              drawMain(comp, s, flashMsg, net);
  bool usageView = view == UsageView::MAIN || view == UsageView::SPEND || view == UsageView::APPS || view == UsageView::EXTRA;
  if (!net.pairActive && !setup && usageView && s.hasData && claude::apiChanged(s)) drawApiChangedMark(comp);
  comp->display();
}
