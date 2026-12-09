#include "oled.h"

SSD1306Wire __tft(OLED_ADDRESS, OLED_SDA, OLED_SCL);

void oledBegin() {
  __tft.init();
  __tft.flipScreenVertically();
  __tft.setTextAlignment(TEXT_ALIGN_LEFT);
  __tft.clear();
  __tft.display();
}
