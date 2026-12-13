#pragma once

#include "PagerInbox.h"
#include "UITask.h"
#include <helpers/ui/U8g2Display.h>

class PagerInboxScreen : public UIScreen {
public:
  explicit PagerInboxScreen(UITask* task) : task(task) {}

  void addMessage(const char* sender, const char* text, bool channel) {
    inbox.add(sender, text, channel, millis());
  }

  size_t count() const { return inbox.count(); }
  size_t unreadCount() const { return inbox.unreadCount(); }
  void showList() { reading = false; }

  int render(DisplayDriver& driver) override {
    auto& display = static_cast<U8g2Display&>(driver);
    display.setPagerTextFont();
    if (reading) renderMessage(display);
    else renderList(display);
    return 1000;
  }

  bool handleInput(char input) override {
    const uint8_t key = static_cast<uint8_t>(input);
    const bool backwards = key == KEY_LEFT || key == KEY_PREV;
    if (reading) {
      if (backwards) {
        if (page > 0) --page;
        else showList();
        return true;
      }
      if (key == KEY_NEXT) {
        if (page + 1 < pages) ++page;
        return true;
      }
      return false;
    }

    const size_t index = selectedIndex();
    if (backwards) {
      if (index > 0) selectedId = inbox.at(index - 1).id;
      else task->gotoHomeScreen();
      return true;
    }
    if (key == KEY_NEXT && index + 1 < inbox.count()) {
      selectedId = inbox.at(index + 1).id;
      return true;
    }
    if (key == KEY_ENTER && inbox.count()) {
      inbox.markRead(index);
      // The message stays open even if a burst overwrites its inbox entry.
      opened = inbox.at(index);
      page = 0;
      pages = 1;
      reading = true;
      return true;
    }
    return false;
  }

private:
  UITask* task;
  PagerInbox inbox;
  PagerInbox::Entry opened{};
  uint32_t selectedId = 0;
  size_t firstVisible = 0;
  size_t page = 0;
  size_t pages = 1;
  bool reading = false;

  size_t selectedIndex() {
    if (!inbox.count()) return 0;
    size_t index = inbox.find(selectedId);
    if (index == inbox.count()) {
      index = selectedId ? inbox.count() - 1 : 0;
      selectedId = inbox.at(index).id;
    }
    return index;
  }

  void drawName(U8g2Display& display, const PagerInbox::Entry& entry, int x, int y, int width) {
    char text[sizeof(entry.sender) + 1];
    const char* name = entry.sender[0] ? entry.sender : "?";
    const char* prefix = entry.channel && name[0] != '#' ? "#" : "";
    snprintf(text, sizeof(text), "%s%s", prefix, name);

    char clean[sizeof(text) + 3];
    auto glyphWidth = [&display](uint32_t glyph) { return display.pagerGlyphWidth(glyph); };
    pager_text::sanitize(text, clean, sizeof(text), glyphWidth);
    const size_t fit = pager_text::fitPrefix(clean, width, glyphWidth);
    if (clean[fit]) {
      const size_t ellipsis = pager_text::fitPrefix(clean, width - 3 * glyphWidth('.'), glyphWidth);
      strcpy(clean + ellipsis, "...");
    }
    display.drawPagerText(x, y, clean);
  }

  static void drawFooter(U8g2Display& display, const char* left, const char* right) {
    display.setColor(UIColor::primary_txt);
    display.fillRect(0, 54, display.width(), 1);
    display.setTextSize(1);
    display.drawTextLeftAlign(1, 57, left);
    display.drawTextRightAlign(display.width() - 1, 57, right);
  }

  void renderList(U8g2Display& display) {
    display.setColor(UIColor::primary_txt);
    display.drawPagerText(1, 0, "Wiadomości");
    char count[12];
    snprintf(count, sizeof(count), "Nowe %u", unsigned(inbox.unreadCount()));
    display.drawPagerText(display.width() - int(strlen(count)) * display.pagerGlyphWidth('0'), 0, count);
    display.fillRect(0, 12, display.width(), 1);

    if (!inbox.count()) {
      display.drawPagerText(19, 26, "Brak wiadomości");
      drawFooter(display, "Wstecz", "");
      return;
    }

    constexpr size_t visibleRows = 3;
    const size_t selected = selectedIndex();
    if (selected < firstVisible) firstVisible = selected;
    if (selected >= firstVisible + visibleRows) firstVisible = selected + 1 - visibleRows;

    for (size_t row = 0; row < visibleRows && firstVisible + row < inbox.count(); ++row) {
      const size_t index = firstVisible + row;
      const auto& entry = inbox.at(index);
      const int y = 14 + 13 * int(row);
      const bool focused = index == selected;
      if (focused) {
        display.setColor(UIColor::primary_txt);
        display.fillRect(0, y, display.width(), 12);
      }
      display.setColor(focused ? UIColor::window_bkg : UIColor::primary_txt);
      if (entry.unread) display.fillRect(2, y + 4, 3, 3);

      const unsigned long seconds = uint32_t(millis() - entry.receivedAt) / 1000;
      char age[12];
      if (seconds < 60) snprintf(age, sizeof(age), "%lus", seconds);
      else if (seconds < 3600) snprintf(age, sizeof(age), "%lum", seconds / 60);
      else snprintf(age, sizeof(age), "%luh", seconds / 3600);
      const int ageX = display.width() - 2 - int(strlen(age)) * display.pagerGlyphWidth('0');
      drawName(display, entry, 8, y + 1, ageX - 10);
      display.drawPagerText(ageX, y + 1, age);
    }
    drawFooter(display, "Wstecz", "Dalej / OK");
  }

  void renderMessage(U8g2Display& display) {
    char text[sizeof(opened.text)];
    auto glyphWidth = [&display](uint32_t glyph) { return display.pagerGlyphWidth(glyph); };
    pager_text::sanitize(opened.text, text, sizeof(text), glyphWidth);

    constexpr size_t linesPerPage = 3;
    size_t lines = 0;
    const char* cursor = text;
    char lineText[sizeof(text)];
    display.setColor(UIColor::primary_txt);
    while (*cursor) {
      const auto line = pager_text::wrapLine(cursor, display.width() - 2, glyphWidth);
      if (lines / linesPerPage == page) {
        memcpy(lineText, line.start, line.bytes);
        lineText[line.bytes] = '\0';
        display.drawPagerText(1, 15 + 13 * int(lines % linesPerPage), lineText);
      }
      ++lines;
      cursor = line.next;
    }
    pages = lines ? (lines + linesPerPage - 1) / linesPerPage : 1;

    char position[18];
    snprintf(position, sizeof(position), "%u/%u", unsigned(page + 1), unsigned(pages));
    const int positionX = display.width() - 1 - int(strlen(position)) * display.pagerGlyphWidth('0');
    drawName(display, opened, 1, 0, positionX - 4);
    display.drawPagerText(positionX, 0, position);
    display.fillRect(0, 12, display.width(), 1);
    drawFooter(display, page == 0 ? "Lista" : "Wstecz", page + 1 < pages ? "Dalej" : "");
  }
};
