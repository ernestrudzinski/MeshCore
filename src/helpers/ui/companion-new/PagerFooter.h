#pragma once

#include <helpers/ui/DisplayDriver.h>

inline int pagerFooterTextY(const DisplayDriver& display) {
  // The compact font draws descenders at y + 7. Leave two blank rows below them.
  return display.height() - 10;
}

inline void drawPagerFooter(DisplayDriver& display, const char* left, const char* right) {
  const int y = pagerFooterTextY(display);
  display.setColor(UIColor::primary_txt);
  display.setTextSize(1);
  display.drawTextLeftAlign(1, y, left);
  display.drawTextRightAlign(display.width() - 1, y, right);
}
