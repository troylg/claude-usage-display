#ifndef task_btn_H
#define task_btn_H

#include <OneButton.h>
#include <stdint.h>
#include <ArduinoLog.h>

enum class BTN_EVENT:uint8_t {
  RELEASE    = 0,
  DBL_CLICK  = 1,
  HOLD       = 2,
  PRESS      = 3,
};

typedef void (*onBtnActionFn) (uint8_t btnId, BTN_EVENT action);

/**
 * The dev board's BOOT button, reported as two logical buttons:
 *   click        -> (2, PRESS)    next screen / allow sign-in
 *   double-click -> (1, RELEASE)  refresh now / deny sign-in
 *   hold 1 s     -> (1, HOLD)     "small": setup WiFi
 */
namespace task_btn {

  #define PIN_BTN_BOOT 0   // Only read after boot, so it's safe to use
  #define BTN_ARM_MS   200 // Released this long after boot before clicks count

  void setup(onBtnActionFn cb);
  void loop();

}

#endif
