#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <SSD1306Wire.h>

// 128x64 two-colour SSD1306: rows 0-15 are always yellow, rows 16-63 blue.
#define OLED_SDA      21
#define OLED_SCL      22
#define OLED_ADDRESS  0x3c

extern SSD1306Wire __tft;

/** Thin drawing helper used by usage_screen.cpp (whole screen, origin top-left). */
class Canvas {
  public:
    explicit Canvas(SSD1306Wire& d) : _d(d) {}
    uint16_t width()                            { return _d.width(); }
    void     setFont(const uint8_t* font)       { _d.setFont(font); }
    uint16_t getStringWidth(const char* s)      { return _d.getStringWidth(s); }
    uint16_t print(const char* s, int32_t x, int32_t y) { _d.drawString(x, y, s); return _d.getStringWidth(s); }
    void     drawRect(int16_t x, int16_t y, int16_t w, int16_t h) { _d.drawRect(x, y, w, h); }
    void     fillRect(int16_t x, int16_t y, int16_t w, int16_t h) { _d.fillRect(x, y, w, h); }
    void     invertRect(int16_t x, int16_t y, int16_t w, int16_t h) { _d.setColor(INVERSE); _d.fillRect(x, y, w, h); _d.setColor(WHITE); }
    void     clear()                            { _d.clear(); _d.setColor(WHITE); }
    void     display()                          { _d.display(); }
  private:
    SSD1306Wire& _d;
};

void oledBegin();   // Init the panel: flipped, left-aligned text
