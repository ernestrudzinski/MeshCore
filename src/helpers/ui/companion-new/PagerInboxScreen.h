#pragma once

#include "PagerChannelLabel.h"
#include "PagerFooter.h"

#include "PagerHistory.h"
#include "UITask.h"
#include <helpers/ui/U8g2Display.h>
#include <Adafruit_LittleFS.h>

class PagerInboxScreen : public UIScreen {
public:
  explicit PagerInboxScreen(UITask* task) : task(task) {}

  void addMessage(const char* sender, const char* text, bool channel, const uint8_t* recipientKey = nullptr,
                  bool privateChannel = false) {
    const uint32_t epoch = task->getMesh()->getRTCClock()->getCurrentTime();
    inbox.add(sender, text, channel, millis(), recipientKey, epoch, privateChannel);
    markHistoryDirty();
  }

  void addChannelMessage(const ChannelDetails& channel, const char* text) {
    addMessage(channel.name, text, true, nullptr, !pagerChannelUsesPublicKey(channel));
  }

  void loadHistory(Adafruit_LittleFS* filesystem) {
    historyFS = filesystem;
    auto file = historyFS->open(historyPath(), Adafruit_LittleFS_Namespace::FILE_O_READ);
    if (file) {
      pager_history::restore(file, inbox);
      file.close();
    }
  }

  void pollHistory() {
    if (historyDirty && uint32_t(millis() - historyDueFrom) >= historyDelay) flushHistory();
  }

  void flushHistory() {
    if (!historyDirty) return;
    if (saveHistory()) {
      historyDirty = false;
    } else {
      historyDueFrom = millis();
      historyDelay = 60000;  // Back off if QSPI is full or temporarily unavailable.
    }
  }

  size_t count() const { return inbox.count(); }
  size_t unreadCount() const { return inbox.unreadCount(); }
  void showList() { view = View::List; }

  bool composeTo(const uint8_t* recipientKey) {
    if (!beginOutgoing(OutgoingTarget::Contact)) return false;
    memcpy(outgoingRecipient, recipientKey, sizeof(outgoingRecipient));
    return true;
  }

  bool composeToChannel(int slot, const ChannelDetails& channel) {
    if (!channel.name[0] || !beginOutgoing(OutgoingTarget::Channel)) return false;
    outgoingChannelSlot = slot;
    outgoingChannel = channel;
    return true;
  }

  void showClearConfirmation() {
    rememberClearTarget();
    view = clearCount ? View::ConfirmClear : View::List;
  }

  void poll() override {
    if (delivery == Delivery::Waiting && uint32_t(millis() - replySentAt) >= replyTimeout) {
      delivery = Delivery::TimedOut;
    }
  }

  bool receiveReplyAck(uint32_t ack) {
    poll();
    if (delivery != Delivery::Waiting || ack != expectedAck) return false;
    delivery = Delivery::Confirmed;
    return view == View::ReplyResult;
  }

  int render(DisplayDriver& driver) override {
    auto& display = static_cast<U8g2Display&>(driver);
    display.setPagerTextFont();
    switch (view) {
      case View::List: renderList(display); break;
      case View::Message: renderMessage(display); break;
      case View::Actions: renderActions(display); break;
      case View::ConfirmRemove:
      case View::ConfirmClear: renderDeletionConfirmation(display); break;
      case View::Replies: renderReplies(display); break;
      case View::ConfirmReply: renderReplyConfirmation(display); break;
      case View::ReplyResult: renderReplyResult(display); break;
    }
    return 1000;
  }

  bool handleInput(char input) override {
    const uint8_t key = static_cast<uint8_t>(input);
    const bool backwards = key == KEY_LEFT || key == KEY_PREV;
    if (view == View::Replies || view == View::ConfirmReply || view == View::ReplyResult) {
      return handleReplyInput(key, backwards);
    }
    if (view == View::Actions) return handleActionInput(key, backwards);
    if (view == View::ConfirmRemove || view == View::ConfirmClear) {
      return handleDeletionInput(key, backwards);
    }
    if (view == View::Message) {
      if (backwards) {
        if (page > 0) --page;
        else showList();
        return true;
      }
      if (key == KEY_NEXT) {
        if (page + 1 < pages) ++page;
        return true;
      }
      if (key == KEY_ENTER) {
        deleteActionSelected = !opened.canReply;
        view = View::Actions;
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
      if (inbox.markRead(index)) markHistoryDirty();
      // The message stays open even if a burst overwrites its inbox entry.
      opened = inbox.at(index);
      page = 0;
      pages = 1;
      view = View::Message;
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
  enum class View { List, Message, Actions, ConfirmRemove, ConfirmClear, Replies, ConfirmReply, ReplyResult };
  enum class Delivery { Failed, MissingContact, ChangedChannel, Sent, Waiting, Confirmed, TimedOut };
  enum class OutgoingTarget { Reply, Contact, Channel };
  View view = View::List;
  Delivery delivery = Delivery::Failed;
  static constexpr size_t replyCount = 3;
  size_t replyIndex = 0;
  uint8_t outgoingRecipient[PUB_KEY_SIZE]{};
  OutgoingTarget outgoingTarget = OutgoingTarget::Reply;
  int outgoingChannelSlot = -1;
  ChannelDetails outgoingChannel{};
  uint32_t expectedAck = 0;
  uint32_t replySentAt = 0;
  uint32_t replyTimeout = 0;
  bool deleteActionSelected = false;
  size_t clearCount = 0;
  uint32_t clearNewestId = 0;

  Adafruit_LittleFS* historyFS = nullptr;
  bool historyDirty = false;
  uint32_t historyDueFrom = 0;
  uint32_t historyDelay = 0;

  static const char* historyPath() { return "/pager-history.bin"; }
  static const char* temporaryHistoryPath() { return "/pager-history.tmp"; }

  void markHistoryDirty() {
    if (!historyFS || historyDirty) return;
    historyDirty = true;
    historyDueFrom = millis();
    historyDelay = 10000;
  }

  bool saveHistory(size_t skipIndex = 0, size_t skipCount = 0) {
    if (!historyFS) return false;
    using namespace Adafruit_LittleFS_Namespace;
    const char* temp = temporaryHistoryPath();
    if (historyFS->exists(temp) && !historyFS->remove(temp)) return false;
    {
      auto file = historyFS->open(temp, FILE_O_WRITE);
      if (!file) return false;
      const bool written = pager_history::write(file, inbox, skipIndex, skipCount);
      file.close();
      if (!written) return false;
    }
    {
      // The File wrapper does not report close or sync errors. Verify the
      // complete snapshot before letting LittleFS replace the committed one.
      auto file = historyFS->open(temp, FILE_O_READ);
      if (!file) return false;
      const bool valid = pager_history::validate(file);
      file.close();
      if (!valid) return false;
    }
    return historyFS->rename(temp, historyPath());
  }

  void rememberClearTarget() {
    clearCount = inbox.count();
    clearNewestId = clearCount ? inbox.at(0).id : 0;
  }

  bool handleActionInput(uint8_t key, bool backwards) {
    if (backwards) {
      if (opened.canReply && deleteActionSelected) deleteActionSelected = false;
      else view = View::Message;
    } else if (key == KEY_NEXT) {
      if (opened.canReply) deleteActionSelected = !deleteActionSelected;
    } else if (key == KEY_ENTER) {
      if (deleteActionSelected) {
        view = View::ConfirmRemove;
      } else {
        if (beginOutgoing(OutgoingTarget::Reply)) {
          memcpy(outgoingRecipient, opened.recipientKey, sizeof(outgoingRecipient));
        }
      }
    } else {
      return false;
    }
    return true;
  }

  bool handleDeletionInput(uint8_t key, bool backwards) {
    const bool clearAll = view == View::ConfirmClear;
    if (backwards) {
      if (clearAll) task->gotoHomeScreen();
      else view = View::Actions;
      return true;
    }
    if (key != KEY_ENTER) return false;

    const size_t count = inbox.count();
    const size_t index = clearAll ? 0 : inbox.find(opened.id);
    if (index == count) {
      task->showAlert("Brak wpisu", 1000);
      showList();
      return true;
    }
    if (clearAll && (count != clearCount || inbox.at(0).id != clearNewestId)) {
      rememberClearTarget();
      task->showAlert("Lista sie zmienila", 1000);
      return true;
    }
    // Commit the new snapshot before changing the visible inbox.
    if (!saveHistory(index, clearAll ? count : 1)) {
      task->showAlert("Blad zapisu", 1000);
      return true;
    }
    historyDirty = false;
    if (clearAll) {
      inbox.clear();
      selectedId = 0;
    } else {
      inbox.removeAt(index);
      const size_t countAfter = inbox.count();
      selectedId = countAfter ? inbox.at(index < countAfter ? index : countAfter - 1).id : 0;
    }
    firstVisible = 0;
    opened = {};
    showList();
    return true;
  }

  void formatAge(const PagerInbox::Entry& entry, char* age, size_t size) {
    uint32_t elapsed;
    if (entry.restored) {
      const auto now = task->getMesh()->getRTCClock()->getCurrentTime();
      if (entry.receivedEpoch == 0 || now < entry.receivedEpoch) {
        snprintf(age, size, "--");
        return;
      }
      elapsed = now - entry.receivedEpoch;
    } else {
      elapsed = uint32_t(millis() - entry.receivedAt) / 1000;
    }
    const auto seconds = static_cast<unsigned long>(elapsed);
    if (seconds < 60) snprintf(age, size, "%lus", seconds);
    else if (seconds < 3600) snprintf(age, size, "%lum", seconds / 60);
    else snprintf(age, size, "%luh", seconds / 3600);
  }

  static const char* replyText(size_t index) {
    static const char* const replies[replyCount] = {"Odebrałem", "Dziękuję", "Oddzwonię"};
    return replies[index];
  }

  bool beginOutgoing(OutgoingTarget target) {
    poll();
    if (delivery == Delivery::Waiting) {
      task->showAlert("Czekam na ACK", 1000);
      return false;
    }
    outgoingTarget = target;
    replyIndex = 0;
    view = View::Replies;
    return true;
  }

  const ContactInfo* findReplyContact() {
    const auto* contact = task->getMesh()->lookupContactByPubKey(outgoingRecipient, sizeof(outgoingRecipient));
    return contact && contact->type == ADV_TYPE_CHAT ? contact : nullptr;
  }

  bool findOutgoingChannel(ChannelDetails& channel) {
    return task->getMesh()->getChannel(outgoingChannelSlot, channel) &&
           channel.name[0] && strcmp(channel.name, outgoingChannel.name) == 0 &&
           memcmp(channel.channel.secret, outgoingChannel.channel.secret, sizeof(channel.channel.secret)) == 0;
  }

  void sendChannelMessage() {
    ChannelDetails channel;
    if (!findOutgoingChannel(channel)) {
      delivery = Delivery::ChangedChannel;
      return;
    }
    auto* mesh = task->getMesh();
    const auto timestamp = mesh->getRTCClock()->getCurrentTimeUnique();
    const char* text = replyText(replyIndex);
    delivery = mesh->sendGroupMessage(timestamp, channel.channel, task->getPagerNodeName(), text, strlen(text))
                 ? Delivery::Sent : Delivery::Failed;
  }

  void sendReply() {
    auto* mesh = task->getMesh();
    const auto* recipient = findReplyContact();
    if (!recipient) {
      delivery = Delivery::MissingContact;
    } else {
      const auto timestamp = mesh->getRTCClock()->getCurrentTimeUnique();
      const int status = mesh->sendMessage(*recipient, timestamp, 0, replyText(replyIndex), expectedAck, replyTimeout);
      delivery = status == MSG_SEND_FAILED ? Delivery::Failed : Delivery::Waiting;
      replySentAt = millis();
    }
  }

  bool handleReplyInput(uint8_t key, bool backwards) {
    switch (view) {
      case View::Replies:
        if (backwards) {
          if (outgoingTarget != OutgoingTarget::Reply) task->gotoHomeScreen();
          else if (replyIndex > 0) --replyIndex;
          else view = View::Actions;
        } else if (key == KEY_NEXT) {
          replyIndex = (replyIndex + 1) % replyCount;
        } else if (key == KEY_ENTER) {
          view = View::ConfirmReply;
        } else {
          return false;
        }
        return true;
      case View::ConfirmReply:
        if (backwards) view = View::Replies;
        else if (key == KEY_ENTER) {
          if (outgoingTarget == OutgoingTarget::Channel) sendChannelMessage();
          else sendReply();
          view = View::ReplyResult;
        } else return false;
        return true;
      case View::ReplyResult:
        if (!backwards) return false;
        if (outgoingTarget != OutgoingTarget::Reply) task->gotoHomeScreen();
        else view = View::Message;
        return true;
      default:
        return false;
    }
  }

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
    if (entry.privateChannel) {
      constexpr int iconAdvance = 10;
      display.drawXbm(x, y + 1, lock_icon, 8, 8);
      drawFitText(display, name + (name[0] == '#'), x + iconAdvance, y, width - iconAdvance);
      return;
    }
    const char* prefix = entry.channel && name[0] != '#' ? "#" : "";
    snprintf(text, sizeof(text), "%s%s", prefix, name);

    drawFitText(display, text, x, y, width);
  }

  static void drawFitText(U8g2Display& display, const char* text, int x, int y, int width) {
    char clean[40];
    auto glyphWidth = [&display](uint32_t glyph) { return display.pagerGlyphWidth(glyph); };
    pager_text::sanitize(text, clean, sizeof(clean), glyphWidth);
    const size_t fit = pager_text::fitPrefix(clean, width, glyphWidth);
    if (clean[fit]) {
      const size_t ellipsis = pager_text::fitPrefix(clean, width - 3 * glyphWidth('.'), glyphWidth);
      strcpy(clean + ellipsis, "...");
    }
    display.drawPagerText(x, y, clean);
  }

  static void drawFooter(U8g2Display& display, const char* left, const char* right) {
    display.setColor(UIColor::primary_txt);
    display.fillRect(0, pagerFooterTextY(display) - 1, display.width(), 1);
    drawPagerFooter(display, left, right);
  }

  static void drawPanelHeader(U8g2Display& display, const char* title) {
    display.setColor(UIColor::primary_txt);
    display.drawPagerText(1, 0, title);
    display.fillRect(0, 12, display.width(), 1);
  }

  static void drawActionRow(U8g2Display& display, int y, const char* text, bool selected) {
    display.setColor(UIColor::primary_txt);
    if (selected) {
      display.fillRect(0, y, display.width(), 12);
      display.setColor(UIColor::window_bkg);
    }
    display.drawPagerText(2, y + 1, text);
  }

  void renderActions(U8g2Display& display) {
    drawPanelHeader(display, "Akcje");
    if (opened.canReply) drawActionRow(display, 14, "Odpowiedz", !deleteActionSelected);
    drawActionRow(display, opened.canReply ? 27 : 14, "Usuń wiadomość", deleteActionSelected);
    drawFooter(display, "Wstecz", opened.canReply ? "Dalej / OK" : "Przytrzymaj OK");
  }

  void renderDeletionConfirmation(U8g2Display& display) {
    if (view == View::ConfirmClear) {
      drawPanelHeader(display, "Wyczyść skrzynkę");
      char question[32];
      snprintf(question, sizeof(question), clearCount == 1 ? "Usunąć %u wiadomość?" : "Usunąć %u wiadomości?",
               unsigned(clearCount));
      display.drawPagerText(1, 25, question);
    } else {
      drawPanelHeader(display, "Usuń wiadomość");
      display.drawPagerText(1, 18, "Usunąć tę wiadomość?");
      drawName(display, opened, 1, 34, display.width() - 2);
    }
    drawFooter(display, "Anuluj", "Przytrzymaj OK");
  }

  void renderReplies(U8g2Display& display) {
    drawPanelHeader(display, outgoingTarget == OutgoingTarget::Reply ? "Szybka odpowiedź" : "Napisz");
    for (size_t i = 0; i < replyCount; ++i) {
      drawActionRow(display, 14 + 13 * int(i), replyText(i), i == replyIndex);
    }
    drawFooter(display, "Wstecz", "Dalej / OK");
  }

  void renderReplyConfirmation(U8g2Display& display) {
    if (outgoingTarget == OutgoingTarget::Channel) {
      renderChannelConfirmation(display);
      return;
    }
    drawPanelHeader(display, outgoingTarget == OutgoingTarget::Reply ? "Wyślij odpowiedź" : "Wyślij wiadomość");
    const auto* contact = findReplyContact();
    if (contact) {
      display.drawPagerText(1, 15, "Do:");
      drawFitText(display, contact->name, 26, 15, display.width() - 27);
      display.drawPagerText(1, 28, replyText(replyIndex));
    } else {
      display.drawPagerText(1, 24, "Brak kontaktu");
    }
    drawFooter(display, "Anuluj", contact ? "Przytrzymaj OK" : "");
  }

  void renderChannelConfirmation(U8g2Display& display) {
    drawPanelHeader(display, "Wyślij na kanał");
    ChannelDetails channel;
    if (!findOutgoingChannel(channel)) {
      display.drawPagerText(1, 24, "Kanał zmieniony");
      drawFooter(display, "Anuluj", "");
      return;
    }

    const int channelLastY = drawPagerChannelLabel(display, channel, 1, 15, 28);
    display.drawPagerText(1, channelLastY + 13, replyText(replyIndex));
    drawFooter(display, "Anuluj", "Przytrzymaj OK");
  }

  void renderReplyResult(U8g2Display& display) {
    drawPanelHeader(display, outgoingTarget == OutgoingTarget::Reply ? "Odpowiedź" : "Wiadomość");
    const char* status = "";
    switch (delivery) {
      case Delivery::Failed: status = "Błąd wysyłki"; break;
      case Delivery::MissingContact: status = "Brak kontaktu"; break;
      case Delivery::ChangedChannel: status = "Kanał zmieniony"; break;
      case Delivery::Sent: status = "Wysłano"; break;
      case Delivery::Waiting: status = "Czekam na ACK"; break;
      case Delivery::Confirmed: status = "Dostarczono"; break;
      case Delivery::TimedOut: status = "Brak ACK"; break;
    }
    display.drawPagerText(1, 23, status);
    drawFooter(display, "Wstecz", "");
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

      char age[12];
      formatAge(entry, age, sizeof(age));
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
    drawFooter(display, page == 0 ? "Lista" : "Wstecz", page + 1 < pages ? "Dalej / Akcje" : "Akcje");
  }
};
