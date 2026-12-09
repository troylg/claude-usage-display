#include "task_button.h"

namespace task_btn {

  namespace {
    OneButton     _btnBoot(PIN_BTN_BOOT, true, true);
    onBtnActionFn _onBtnActionCb;

    void onClick()    { _onBtnActionCb(2, BTN_EVENT::PRESS); }
    void onDblClick() { _onBtnActionCb(1, BTN_EVENT::RELEASE); }
    void onHold()     { _onBtnActionCb(1, BTN_EVENT::HOLD); }
  }

  void setup(onBtnActionFn cb) {
    _onBtnActionCb = cb;
    _btnBoot.attachClick(onClick);
    _btnBoot.attachDoubleClick(onDblClick);
    _btnBoot.attachLongPressStart(onHold);
    _btnBoot.setDebounceTicks(50);
    _btnBoot.setClickTicks(400);     // Double-click window
    _btnBoot.setPressTicks(1000);   // Hold length
  }

  // GPIO0 is the BOOT pin: the USB auto-reset circuit can hold it low while the board
  // restarts, and its release then reads as a click (the app opened on screen 2). Ignore
  // the button until it has read released for a moment after boot.
  void loop() {
    static bool     armed = false;
    static uint32_t upSince = 0;
    if (!armed) {
      if (digitalRead(PIN_BTN_BOOT) == LOW) { upSince = 0; return; }
      if (!upSince) upSince = millis() | 1;
      if (millis() - upSince < BTN_ARM_MS) return;
      armed = true;
    }
    _btnBoot.tick();
  }

}
