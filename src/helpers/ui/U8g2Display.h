#pragma once

#include "DisplayDriver.h"
#include <U8g2lib.h>
#include <Wire.h>

#ifndef DISPLAY_ADDRESS
  #define DISPLAY_ADDRESS   0x3C
#endif

#ifndef OLED_WIDTH
  #define OLED_WIDTH        72
#endif

#ifndef OLED_HEIGHT
  #define OLED_HEIGHT       40
#endif

class U8g2Display : public DisplayDriver {
#ifdef SSD1309_RESET_PIN
  // This panel maps the visible columns to controller addresses 0 through 127.
  U8G2_SSD1309_128X64_NONAME0_F_HW_I2C _u8g2;
#else
  U8G2_SSD1306_72X40_ER_F_HW_I2C _u8g2;
#endif
  bool _isOn;
  uint8_t _drawColor;

  // Font metrics for current font (cached on setTextSize)
  uint8_t _fontAscent;
  uint8_t _fontHeight;

  void applyFont(int sz) {
    if (sz >= 2) {
      _u8g2.setFont(u8g2_font_6x10_mr); // slightly larger font for better readability. TODO: more font sizes?
    } else {
      _u8g2.setFont(u8g2_font_5x7_mr);
    }
    _fontAscent = _u8g2.getAscent();
    _fontHeight = _u8g2.getAscent() - _u8g2.getDescent();
  }

public:
  U8g2Display() : DisplayDriver(OLED_WIDTH, OLED_HEIGHT),
#ifdef SSD1309_RESET_PIN
      _u8g2(U8G2_R0, SSD1309_RESET_PIN),
#else
      _u8g2(U8G2_R0, U8X8_PIN_NONE),
#endif
      _isOn(false), _drawColor(1), _fontAscent(5), _fontHeight(6) {}

  bool begin() {
    // Wire must already be initialised by board.begin() before this is called
    _u8g2.setI2CAddress(DISPLAY_ADDRESS * 2);  // U8g2 uses 8-bit addresses
#ifdef SSD1309_RESET_PIN
    _u8g2.setBusClock(100000);
#endif
    bool ok = _u8g2.begin();
#ifdef SSD1309_RESET_PIN
    Wire.beginTransmission(DISPLAY_ADDRESS);
    Wire.write(uint8_t(0x00));
    Wire.write(uint8_t(0xE3));  // SSD1309 NOP
    ok = Wire.endTransmission() == 0 && ok;
#endif
    if (ok) {
      _u8g2.setFontPosTop();     // y coordinate = top of text, not baseline
      _u8g2.setFontMode(1);      // transparent background
      applyFont(1);              // default to compact font
      _isOn = true;
    }
    return ok;
  }

  bool isOn() override { return _isOn; }

  void turnOn() override {
    _u8g2.setPowerSave(0);
    _isOn = true;
  }

  void turnOff() override {
    _u8g2.setPowerSave(1);
    _isOn = false;
  }

  void clear() override {
    _u8g2.clearBuffer();
    _u8g2.sendBuffer();
  }

  void startFrame(ColorVal bkg = UIColor::window_bkg) override {
    _u8g2.clearBuffer();  // TODO: apply 'bkg' color
    _drawColor = UIColor::primary_txt;
    _u8g2.setDrawColor(_drawColor);
    applyFont(1);
  }

  void setTextSize(int sz) override {
    applyFont(sz);
  }

  void setColor(ColorVal c) override {
    _drawColor = c;
    _u8g2.setDrawColor(_drawColor);
  }

  void setCursor(int x, int y) override {
    _cursorX = x;
    _cursorY = y;
  }

  void print(const char* str) override {
    _u8g2.drawStr(_cursorX, _cursorY, str);
  }

#if UI_PAGER
  void printWordWrap(const char* str, int max_width) override {
    char line[129];
    const int columns = min(int(sizeof(line)) - 1, max_width / max(1, int(getTextWidth("M"))));
    if (columns <= 0) return;

    const int lineHeight = _fontHeight + 2;
    for (int y = _cursorY; *str && y + _fontHeight <= height(); y += lineHeight) {
      while (*str == ' ') ++str;
      int count = 0, lastSpace = 0;
      while (str[count] && count < columns) {
        if (str[count] == ' ') lastSpace = count;
        ++count;
      }
      if (str[count] && str[count] != ' ' && lastSpace > 0) count = lastSpace;
      for (int i = 0; i < count; ++i) {
        line[i] = uint8_t(str[i]) < 0x80 ? str[i] : '?';
      }
      line[count] = 0;
      _u8g2.drawStr(_cursorX, y, line);
      str += count;
    }
  }
#endif

  void fillRect(int x, int y, int w, int h) override {
    _u8g2.drawBox(x, y, w, h);
  }

  void drawRect(int x, int y, int w, int h) override {
    _u8g2.drawFrame(x, y, w, h);
  }

  void drawXbm(int x, int y, const uint8_t* bits, int w, int h) override {
#ifdef U8G2_BITMAP_MSB_FIRST
    // The full-size MeshCore UI stores bitmaps with the left pixel in bit 7.
    const int stride = (w + 7) / 8;
    for (int row = 0; row < h; ++row) {
      for (int col = 0; col < w; ++col) {
        const uint8_t byte = pgm_read_byte(bits + row * stride + col / 8);
        if (byte & (0x80 >> (col % 8))) {
          _u8g2.drawPixel(x + col, y + row);
        }
      }
    }
#else
    _u8g2.drawXBM(x, y, w, h, bits);
#endif
  }

  uint16_t getTextWidth(const char* str) override {
    return _u8g2.getStrWidth(str);
  }

  void endFrame() override {
    _u8g2.sendBuffer();
  }

private:
  int _cursorX = 0;
  int _cursorY = 0;
};
