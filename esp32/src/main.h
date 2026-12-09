#ifndef CLAUDE_USAGE_MAIN_H
#define CLAUDE_USAGE_MAIN_H

#include <Arduino.h>
// _TASK_STATUS_REQUEST should be defined but it's causing core panics.
// I was able to get the desired functionality with no issues
// by manually commenting out the #ifndef _TASK_STATUS_REQUEST in
// the TaskScheduler library (not good) and it seems to work. The issue would
// appear to be something to do with the compiler getting mixed
// messages about what _TASK_STATUS_REQUEST is.
#define _TASK_STATUS_REQUEST
#include <TaskScheduler.h>
#include <stdint.h>
#include "oled.h"
#include <ArduinoLog.h>
#include "task_button.h"
#include "task_prefs.h"
#include <task_network.h>
#include <TaskSchedulerHelper.h>
#include <dialog_13.h>
#include <dialog_10.h>
#include <claude_config.h>
#include <claude_usage.h>
#include "usage_screen.h"
#include "web_api.h"
#include "web_pair.h"
#include "tz_auto.h"
#include "reset_log.h"

/**
 *  Prototypes
 */

/** General */
void initTasks();

/** UI */
void tUiInit();
void tUiRefreshCb();
void trackFetch();
void drawUsage();
void flash(const char* msg, uint32_t ms = 2000);
void applyNightMode();

/** Button */
void tBtnInit();
void tBtnCb();
void onBtnAction(uint8_t btnId, BTN_EVENT action);

/** Preferences (NVS) */
void tPrefsInit();

/** Network */
void tNetInit();
void tNetLoopCb();
void onNetStatusUpdateCb(NET_JOB jobType, NET_JOB_STATUS netStatus);

/**
 *  Variables / Constants
 */

/** UI */
#define UI_REFRESH_MS 1000          // Screen redraw interval (countdowns tick in minutes)
#define LOOP_TASK_PRIORITY 2         // Above the fetch task (1) so redraws aren't starved
#define UI_SPIN_MS    60            // Faster redraws while a fetch runs (animates the spinner)
#define FAIL_FLASH_MS 5000          // "Refresh failed" shows this long
#define NET_LOOP_MS   20            // WiFi state machine + captive-portal DNS
#define DAY_BRIGHTNESS  255
#define NIGHT_DIM_LEVEL 1           // Lowest the SSD1306 goes; still readable in the dark
#define NIGHT_WAKE_MS   30000UL     // A button press lights the screen this long at night

bool        _uiReady     = false;
UsageView   _view        = UsageView::MAIN;
char        _flashMsg[32] = "";
uint32_t    _flashUntilMs = 0;
uint32_t    _seenFetches  = 0;     // claude fetchCount already handled by the UI
bool        _screenBlank  = false;
uint8_t     _brightness   = DAY_BRIGHTNESS;
uint32_t    _wakeUntilMs  = 0;
volatile uint32_t _lastDrawMs = 0;
void heartbeat(void*);

/**
 * Log Levels for 'lg.<...>' calls throughout the system.
 * @note For production, turn off logging completely by
 * uncommenting line 31 (definition of DISABLE_LOGGING) in
 * ArduinoLog.h
*/
// #define LOG_LVL LOG_LEVEL_SILENT
// #define LOG_LVL LOG_LEVEL_FATAL
// #define LOG_LVL LOG_LEVEL_ERROR
// #define LOG_LVL LOG_LEVEL_WARNING
#define LOG_LVL LOG_LEVEL_NOTICE
// #define LOG_LVL LOG_LEVEL_TRACE
// #define LOG_LVL LOG_LEVEL_VERBOSE

/** Task Schedulers **/
Scheduler     _sched;
StatusRequest _srUi;
StatusRequest _srPrefsReady;

/** Tasks **/
Task _tPrefs        (NULL, &_sched);
Task _tUi           (NULL, &_sched);
Task _tBtn          (NULL, &_sched);
Task _tNet          (NULL, &_sched);
Task _tNetLoop      (NULL, &_sched);
Task _tUiRefresh    (NULL, &_sched);

#endif
