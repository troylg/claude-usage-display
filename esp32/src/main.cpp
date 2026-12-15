#include "main.h"

/**
 *  Claude Usage Display
 *  BOOT button (see lib/Tasks/task_button.h):
 *  - Click: next screen (main / extra spend / details x2 / QR / help x2)
 *  - Double-click: refresh now on the main and extra-spend screens; elsewhere it counts as two clicks
 *  - Hold 1 s: back to the main screen; on the main screen, setup WiFi on for 10 min and shown
 *  - Web sign-in request on screen: click = allow, double-click = deny
 *  Settings: web app (stored in NVS)   Tunables: include/claude_config.h   Layout: src/usage_screen.cpp
 */

/**
 *  Core Routines
 */

void setup() {
#ifndef DISABLE_LOGGING
  Serial.begin(115200);
#endif
  lg.begin(LOG_LVL, &Serial);
  resetLogBegin();
  initTasks();
  lg.notice(F("Starting Claude usage display %s... (reset reason %d)\n"), FIRMWARE_VERSION, (int)esp_reset_reason());
  vTaskPrioritySet(NULL, LOOP_TASK_PRIORITY);   // See loop()
  xTaskCreatePinnedToCore(heartbeat, "hb", 3072, nullptr, 1, nullptr, 0);
}

// Diagnostics, independent of the main loop: if the screen stops updating, this keeps
// printing and shows whether the loop is stuck (draw age grows) or memory ran low.
// Age of the last redraw; read once (another core may update it) and never wraps.
uint32_t drawAgeMs() {
  uint32_t last = _lastDrawMs, now = millis();
  return (int32_t)(now - last) > 0 ? now - last : 0;
}

void heartbeat(void*) {
  for (uint32_t n = 1;; n++) {
    vTaskDelay(pdMS_TO_TICKS(5000));
    resetLogTick();                 // Uptime survives a crash, so the next boot can report it
    if (n % 12) continue;           // Print once a minute
    Serial.printf("[hb] up %lus heap %u min %u block %u draw %lums ago blank %d bright %u wifi %d\n",
                  millis() / 1000, ESP.getFreeHeap(), ESP.getMinFreeHeap(), ESP.getMaxAllocHeap(),
                  drawAgeMs(), _screenBlank, _brightness, WiFi.isConnected());
  }
}

void initTasks() {
  _srUi.setWaiting();

  /**      Task          Interval (MS)    Iterations    Callback        onEnable  onDisable  Trigger */
  initTask(_tPrefs,      TASK_IMMEDIATE,  TASK_ONCE,    &tPrefsInit,    NULL,     NULL);
  initTask(_tUi,         TASK_IMMEDIATE,  TASK_ONCE,    &tUiInit,       NULL,     NULL,      &_srPrefsReady);
  initTask(_tNet,        TASK_IMMEDIATE,  TASK_ONCE,    &tNetInit,      NULL,     NULL,      &_srUi);
  initTask(_tBtn,        1,               TASK_FOREVER, &tBtnInit,      NULL,     NULL,      &_srPrefsReady);
  initTask(_tUiRefresh,  UI_REFRESH_MS,   TASK_FOREVER, &tUiRefreshCb,  NULL,     NULL,      &_srUi);
  initTask(_tNetLoop,    NET_LOOP_MS,     TASK_FOREVER, &tNetLoopCb,    NULL,     NULL);   // Enabled by tNetInit()

  _tPrefs.enable();
}

// The loop runs above the fetch task (both on core 1): FreeRTOS doesn't reliably time-slice
// equal priorities, so the TLS handshake used to hold the core ~450 ms at a time and the
// spinner stuttered. The 1 ms sleep each pass hands the rest of the core to the fetch.
void loop() {
  _sched.execute();
  delay(1);
}

/**
 *  Task: UI
 */

void tUiInit() {
  lg.verbose(F("tUiInit()\n"));
  oledBegin();
  _uiReady = true;
  drawUsage();

  _srUi.signalComplete();
}

void drawUsage() {
  _lastDrawMs = millis();

  const char* flashMsg = NULL;
  if (_flashMsg[0] && (int32_t)(_flashUntilMs - millis()) > 0) flashMsg = _flashMsg;
  else _flashMsg[0] = '\0';

  task_prefs::Settings s = task_prefs::get();
  NetInfo net = {};
  net.staConnected = task_net::isWifiConnected();
  net.staConfigured = s.wifiSsid[0] != '\0';
  net.apActive = task_net::isApActive();
  strlcpy(net.apSsid, s.apSsid, sizeof(net.apSsid));
  strlcpy(net.apPass, s.apPass, sizeof(net.apPass));
  strlcpy(net.host,   s.host,   sizeof(net.host));
  net.tzSet   = s.tz[0] != '\0';
  net.clock24 = s.clock24;
  net.webLoginIsDefault = !strcmp(s.webUser, PREFS_DEFAULT_WEB_USER) && !strcmp(s.webPass, s.apPass);
  if (net.staConnected) strlcpy(net.staIp, task_net::getStationIp().toString().c_str(), sizeof(net.staIp));
  if (net.apActive)     strlcpy(net.apIp,  task_net::getAccessPointIp().toString().c_str(), sizeof(net.apIp));

  net.rssi = net.staConnected ? task_net::getRssi() : 0;
  task_net::lastDrop(&net.dropReason, &net.dropAgoS, NULL);
  strlcpy(net.staSsid, s.wifiSsid, sizeof(net.staSsid));
  net.staFails = task_net::failsSinceConnect();
  net.staFailReason = task_net::lastDisconnectReason();
  net.pairActive = pairPending(net.pairCode, sizeof(net.pairCode), &net.pairSecsLeft);

  Canvas canvas(__tft);
  drawUsageScreen(&canvas, _view, flashMsg, net);
}

// A fetch ended: drop the "Refreshing..." flash, say so if it failed, and redraw
// quickly only while a fetch runs (spinner).
void trackFetch() {
  claude::Snapshot s = claude::get();
  if (s.fetchCount != _seenFetches) {
    _seenFetches = s.fetchCount;
    if (!strcmp(_flashMsg, "Refreshing...")) _flashMsg[0] = '\0';
    if (s.hasData && s.status != claude::Status::OK) {
      strlcpy(_flashMsg, "Refresh failed", sizeof(_flashMsg));
      _flashUntilMs = millis() + FAIL_FLASH_MS;
    }
  }
  uint32_t want = s.fetching ? UI_SPIN_MS : UI_REFRESH_MS;
  if (_tUiRefresh.getInterval() != want) _tUiRefresh.setInterval(want);
}

void tUiRefreshCb() {
  applyNightMode();
  if (!_uiReady) return;
  trackFetch();
  if (_screenBlank) _lastDrawMs = millis();   // Blank on purpose: the UI is alive, so don't let the age grow
  else drawUsage();
}

// Night schedule: dim or blank the screen (also saves the OLED from burn-in).
// A button press wakes it for NIGHT_WAKE_MS. Needs the time (first fetch) and time zone.
bool inNightWindow(const task_prefs::Settings& s) {
  if (s.nightMode == task_prefs::NIGHT_OFF || !s.tz[0]) return false;
  uint32_t now = claude::nowEpoch();
  if (!now) return false;
  time_t t = now; struct tm tm; localtime_r(&t, &tm);
  uint16_t m = tm.tm_hour * 60 + tm.tm_min;
  if (s.nightStart == s.nightEnd) return false;
  return s.nightStart < s.nightEnd ? (m >= s.nightStart && m < s.nightEnd)        // e.g. 01:00-06:00
                                   : (m >= s.nightStart || m < s.nightEnd);       // e.g. 22:00-07:00
}

void applyNightMode() {
  task_prefs::Settings s = task_prefs::get();
  bool awake = (int32_t)(_wakeUntilMs - millis()) > 0;
  bool night = !awake && inNightWindow(s);
  bool blank = night && s.nightMode == task_prefs::NIGHT_BLANK;
  uint8_t bright = night && s.nightMode == task_prefs::NIGHT_DIM ? NIGHT_DIM_LEVEL : DAY_BRIGHTNESS;

  if (blank != _screenBlank) {
    _screenBlank = blank;
    lg.notice(F("[ui] night mode: screen %s\n"), blank ? "off" : "on");
    if (blank) __tft.displayOff(); else __tft.displayOn();
  }
  if (bright != _brightness) {
    _brightness = bright;
    __tft.setBrightness(bright);
  }
}

// Shows a short message on the status line.
void flash(const char* msg, uint32_t ms) {
  strlcpy(_flashMsg, msg, sizeof(_flashMsg));
  _flashUntilMs = millis() + ms;
  tUiRefreshCb();
}

/**
 *  Task: Button
 */

void tBtnInit() {
  lg.verbose(F("tBtnInit()\n"));
  task_btn::setup(onBtnAction);
  _tBtn.setCallback(tBtnCb);
  _tBtn.forceNextIteration();
}

void tBtnCb() {
  task_btn::loop();
}

void onBtnAction(uint8_t btnId, BTN_EVENT action) {
  lg.notice(F("[btn] button %d event %d\n"), btnId, (uint8_t)action);

  // While dimmed/blank at night, the first press just wakes the screen.
  bool wasDark = _screenBlank || _brightness != DAY_BRIGHTNESS;
  _wakeUntilMs = millis() + NIGHT_WAKE_MS;
  if (wasDark && !pairPending(NULL, 0, NULL)) { tUiRefreshCb(); return; }

  // A browser is asking to sign in: big = allow, small = deny (nothing else).
  char code[8];
  if (pairPending(code, sizeof(code), NULL)) {
    if (btnId == 2 && action == BTN_EVENT::PRESS)        { pairButton(true);  flash("Browser signed in"); }
    else if (btnId == 1 && action == BTN_EVENT::RELEASE) { pairButton(false); flash("Sign-in denied"); }
    tUiRefreshCb();
    return;
  }

  if (btnId == 2 && action == BTN_EVENT::PRESS) {            // Click: next screen
    // Cycle: main -> extra spend -> details 1/2 (by app) -> details 2/2 -> connections -> QR code -> help (button) -> help (symbols) -> main
    _view = _view == UsageView::MAIN         ? UsageView::SPEND
          : _view == UsageView::SPEND        ? UsageView::APPS
          : _view == UsageView::APPS         ? UsageView::EXTRA
          : _view == UsageView::EXTRA        ? UsageView::CONNECTIONS
          : _view == UsageView::CONNECTIONS  ? UsageView::QR
          : _view == UsageView::QR           ? UsageView::HELP_BUTTONS
          : _view == UsageView::HELP_BUTTONS ? UsageView::HELP_SYMBOLS
          : UsageView::MAIN;
    tUiRefreshCb();

  } else if (btnId == 1 && action == BTN_EVENT::HOLD && _view != UsageView::MAIN) {
    // Hold on any other screen: back to the main screen.
    _view = UsageView::MAIN;
    tUiRefreshCb();

  } else if (btnId == 1 && action == BTN_EVENT::HOLD) {      // Hold on main: setup WiFi on + shown
    task_net::forceSetupAp();
    _view = UsageView::SETUP;
    tUiRefreshCb();

  } else if (btnId == 1 && action == BTN_EVENT::RELEASE && _view != UsageView::MAIN && _view != UsageView::SPEND
             && claude::get().hasData) {
    // Off the main screen a double-click is just two clicks: move on two screens. (With no data
    // yet, every view shows the status screen, so a double-click refreshes there too.)
    onBtnAction(2, BTN_EVENT::PRESS);
    onBtnAction(2, BTN_EVENT::PRESS);

  } else if (btnId == 1 && action == BTN_EVENT::RELEASE) {   // Double-click (main / spend): refresh now
    lg.notice(F("[btn] refresh pressed\n"));
    char msg[32];
    uint32_t waitS = claude::requestRefresh();
    if (!task_net::isWifiConnected()) strlcpy(msg, "No WiFi - can't refresh", sizeof(msg));
    else if (waitS)                   snprintf(msg, sizeof(msg), "Just updated - wait %lus", (unsigned long)waitS);
    else                              strlcpy(msg, "Refreshing...", sizeof(msg));
    flash(msg);
  }
}

/**
 *  Task: Preferences (NVS)
 */

void tPrefsInit() {
  lg.verbose(F("tPrefsInit()\n"));
  task_prefs::begin();
  task_prefs::serialOut();
  _srPrefsReady.signalComplete();
}

/**
 *  Task: Network
 */

void tNetInit() {
  lg.verbose(F("tNetInit()\n"));
  task_net::setup(onNetStatusUpdateCb);
  webApiBegin();
  claude::setPollInterval(task_prefs::get().pollS);
  claude::begin();   // Background task; waits for WiFi on its own.
  _tNetLoop.enable();
}

// Serial test commands. "testreset 20" = first usage window resets in 20 s.
// "testpct 95" = first window shows 95% until the next fetch.
// "dumpusage" = print the raw usage response (fetches now if allowed, else at the next poll).
void serialCommands() {
  static char line[40]; static uint8_t len = 0;
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == '\r') continue;
    if (ch != '\n') { if (len < sizeof(line) - 1) line[len++] = ch; continue; }
    line[len] = '\0'; len = 0;
    unsigned secs, pct;
    if (sscanf(line, "testreset %u", &secs) == 1) {
      Serial.println(claude::simulateReset(secs) ? "[test] reset simulated" : "[test] no data/time yet");
    } else if (!strcmp(line, "dumpusage")) {
      claude::dumpNextResponse();
      Serial.println("[test] next usage response will be printed");
    } else if (sscanf(line, "testpct %u", &pct) == 1) {
      Serial.println(claude::simulatePct(pct) ? "[test] percent set" : "[test] no data yet");
    }
  }
}

void tNetLoopCb() {
  serialCommands();
  task_net::loop();
  webApiLoop();
  tzAutoLoop();
}

void onNetStatusUpdateCb(NET_JOB jobType, NET_JOB_STATUS jobStatus) {
  // Leaving setup mode: go back to the usage screen.
  if (jobType == NET_JOB::ACCESS_POINT && jobStatus == NET_JOB_STATUS::DISCONNECTED && _view == UsageView::SETUP) {
    _view = UsageView::MAIN;
  }
}
