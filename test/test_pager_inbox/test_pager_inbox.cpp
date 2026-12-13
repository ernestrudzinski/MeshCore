#include <gtest/gtest.h>
#include <helpers/ui/companion-new/PagerHistory.h>
#include <algorithm>
#include <string>
#include <vector>

TEST(PagerInbox, KeepsFullMessagesInReceiveOrder) {
  PagerInbox inbox;
  const std::string fullText(MAX_PACKET_PAYLOAD, 'a');
  inbox.add("Ola", fullText.c_str(), false, 1);
  const uint32_t first = inbox.at(0).id;
  inbox.add("#warszawa", "Zażółć gęślą jaźń", true, 2);

  ASSERT_EQ(inbox.count(), 2u);
  EXPECT_EQ(inbox.find(first), 1u);
  EXPECT_STREQ(inbox.at(1).text, fullText.c_str());
  EXPECT_STREQ(inbox.at(0).text, "Zażółć gęślą jaźń");
  EXPECT_TRUE(inbox.at(0).channel);
  EXPECT_EQ(inbox.at(0).receivedAt, 2u);
}

TEST(PagerInbox, CountsUnreadAndOnlyEvictsTheOldestEntry) {
  PagerInbox inbox;
  for (size_t i = 0; i < PagerInbox::Capacity; ++i) inbox.add("Ola", "Test", false, i);
  const uint32_t oldest = inbox.at(PagerInbox::Capacity - 1).id;
  const uint32_t selected = inbox.at(3).id;
  inbox.markRead(3);
  inbox.markRead(3);
  EXPECT_EQ(inbox.unreadCount(), PagerInbox::Capacity - 1);

  inbox.add("Ola", "Nowszy", false, 100);
  EXPECT_EQ(inbox.count(), PagerInbox::Capacity);
  EXPECT_EQ(inbox.find(oldest), inbox.count());
  EXPECT_EQ(inbox.find(selected), 4u);
  EXPECT_EQ(inbox.unreadCount(), PagerInbox::Capacity - 1);
  EXPECT_FALSE(inbox.at(4).unread);
}

TEST(PagerInbox, CopiesThePrivateRecipientAndClearsItWhenTheSlotIsReused) {
  PagerInbox inbox;
  uint8_t recipient[PUB_KEY_SIZE]{};
  recipient[0] = 0xb0;
  recipient[PUB_KEY_SIZE - 1] = 0x7d;
  inbox.add("Oscar Base", "Wiadomość prywatna", false, 1, recipient);

  const auto opened = inbox.at(0);
  recipient[0] = 0;
  EXPECT_TRUE(opened.canReply);
  EXPECT_EQ(opened.recipientKey[0], 0xb0);
  EXPECT_EQ(opened.recipientKey[PUB_KEY_SIZE - 1], 0x7d);
  EXPECT_EQ(inbox.at(0).recipientKey[0], 0xb0);

  for (size_t i = 0; i < PagerInbox::Capacity; ++i) {
    inbox.add("Public", "Wiadomość kanałowa", true, 2, recipient);
  }
  EXPECT_FALSE(inbox.at(0).canReply);
  EXPECT_EQ(inbox.at(0).recipientKey[PUB_KEY_SIZE - 1], 0);
  EXPECT_EQ(opened.recipientKey[PUB_KEY_SIZE - 1], 0x7d);
}

TEST(PagerInbox, RemovesOnlyTheSelectedEntryFromAWrappedRing) {
  PagerInbox inbox;
  for (size_t i = 0; i <= PagerInbox::Capacity; ++i) {
    inbox.add("Ola", "Test", false, i);
  }
  const auto newest = inbox.at(0).id;
  const auto afterRemoved = inbox.at(4).id;
  const auto oldest = inbox.at(inbox.count() - 1).id;
  inbox.markRead(3);
  inbox.removeAt(3);
  EXPECT_EQ(inbox.count(), PagerInbox::Capacity - 1);
  EXPECT_EQ(inbox.unreadCount(), inbox.count());
  EXPECT_EQ(inbox.at(0).id, newest);
  EXPECT_EQ(inbox.at(3).id, afterRemoved);
  inbox.add("Ola", "Nowa", false, 50);
  EXPECT_EQ(inbox.count(), PagerInbox::Capacity);
  EXPECT_EQ(inbox.at(inbox.count() - 1).id, oldest);
  inbox.removeAt(0);
  inbox.removeAt(inbox.count() - 1);
  EXPECT_EQ(inbox.at(0).id, newest);
  EXPECT_EQ(inbox.unreadCount(), inbox.count());
  EXPECT_EQ(inbox.find(oldest), inbox.count());
}

namespace {

struct HistoryFile {
  std::vector<uint8_t> bytes;
  size_t cursor = 0;
  size_t writeLimit = pager_history::MaxFileSize;

  size_t size() const { return bytes.size(); }

  size_t write(const uint8_t* src, size_t count) {
    count = std::min(count, writeLimit - bytes.size());
    bytes.insert(bytes.end(), src, src + count);
    return count;
  }

  int read(void* dest, size_t count) {
    count = std::min(count, bytes.size() - cursor);
    memcpy(dest, bytes.data() + cursor, count);
    cursor += count;
    return int(count);
  }
};

}  // namespace

TEST(PagerHistory, RestoresTheLast32EntriesWithReadFlagsAndReplyKeys) {
  constexpr uint32_t epoch = 1800000000;
  PagerInbox inbox;
  uint8_t key[PUB_KEY_SIZE]{};
  key[PUB_KEY_SIZE - 1] = 0x7d;
  for (size_t i = 0; i <= PagerInbox::Capacity; ++i) {
    const bool channel = (i % 2 == 0);
    inbox.add(channel ? "Public" : "Oscar Base", "Zażółć gęślą jaźń", channel, 42,
              channel ? nullptr : key, epoch + i);
  }
  inbox.markRead(1);

  HistoryFile file;
  ASSERT_TRUE(pager_history::write(file, inbox));
  EXPECT_EQ(file.size(), pager_history::MaxFileSize);
  ASSERT_TRUE(pager_history::validate(file));
  file.cursor = 0;
  PagerInbox restored;
  ASSERT_TRUE(pager_history::restore(file, restored));
  EXPECT_EQ(restored.count(), PagerInbox::Capacity);
  EXPECT_EQ(restored.unreadCount(), PagerInbox::Capacity - 1);
  EXPECT_EQ(restored.at(0).receivedEpoch, epoch + PagerInbox::Capacity);
  EXPECT_EQ(restored.at(PagerInbox::Capacity - 1).receivedEpoch, epoch + 1);
  EXPECT_TRUE(restored.at(0).restored);
  EXPECT_TRUE(restored.at(0).channel);
  EXPECT_FALSE(restored.at(0).canReply);
  EXPECT_FALSE(restored.at(1).unread);
  EXPECT_TRUE(restored.at(1).canReply);
  EXPECT_EQ(restored.at(1).recipientKey[PUB_KEY_SIZE - 1], 0x7d);
  EXPECT_STREQ(restored.at(1).sender, "Oscar Base");
  EXPECT_STREQ(restored.at(1).text, "Zażółć gęślą jaźń");

  const uint32_t before = restored.at(0).id;
  restored.add("Public", "Po restarcie", true, 42);
  EXPECT_NE(restored.at(0).id, before);
  EXPECT_EQ(restored.find(before), 1u);
  EXPECT_FALSE(restored.at(0).restored);
}

TEST(PagerHistory, PersistsSingleAndFullDeletionWithoutChangingTheLiveInbox) {
  PagerInbox inbox;
  inbox.add("Public", "Najstarsza", true, 1);
  inbox.add("Oscar Base", "Wybrana", false, 2);
  inbox.add("Public", "Najnowsza", true, 3);
  inbox.markRead(2);

  HistoryFile file;
  ASSERT_TRUE(pager_history::write(file, inbox, 1, 1));
  PagerInbox restored;
  ASSERT_TRUE(pager_history::restore(file, restored));
  ASSERT_EQ(restored.count(), 2u);
  EXPECT_STREQ(restored.at(0).text, "Najnowsza");
  EXPECT_STREQ(restored.at(1).text, "Najstarsza");
  EXPECT_EQ(restored.unreadCount(), 1u);
  EXPECT_EQ(inbox.count(), 3u);

  HistoryFile empty;
  ASSERT_TRUE(pager_history::write(empty, inbox, 0, inbox.count()));
  ASSERT_TRUE(pager_history::restore(empty, restored));
  EXPECT_EQ(restored.count(), 0u);
  EXPECT_EQ(restored.unreadCount(), 0u);
  EXPECT_EQ(inbox.count(), 3u);

  HistoryFile invalid;
  EXPECT_FALSE(pager_history::write(invalid, inbox, inbox.count(), 1));
  EXPECT_EQ(invalid.size(), 0u);
}

TEST(PagerHistory, RejectsPartialOrCorruptSnapshotsWithoutKeepingAnyEntries) {
  PagerInbox inbox;
  inbox.add("Ola", "Pierwsza", false, 1);
  inbox.add("Ola", "Druga", false, 2);
  HistoryFile good;
  ASSERT_TRUE(pager_history::write(good, inbox));

  HistoryFile partial;
  partial.writeLimit = good.size() - 1;
  EXPECT_FALSE(pager_history::write(partial, inbox));
  PagerInbox restored;
  EXPECT_FALSE(pager_history::restore(partial, restored));
  EXPECT_EQ(restored.count(), 0u);

  HistoryFile corrupt = good;
  corrupt.bytes.back() ^= 0x20;
  EXPECT_FALSE(pager_history::restore(corrupt, restored));
  EXPECT_EQ(restored.count(), 0u);
  EXPECT_EQ(restored.unreadCount(), 0u);

  HistoryFile unknown = good;
  unknown.bytes[3] = 2;
  EXPECT_FALSE(pager_history::restore(unknown, restored));
  EXPECT_EQ(restored.count(), 0u);
}

TEST(PagerText, KeepsPolishAndNormalizesLineBreaksAndFallbacks) {
  const auto fontWidth = [](uint32_t glyph) { return glyph <= 0x17C ? 6 : 0; };
  char out[64];
  pager_text::sanitize("Zażółć\r\ngęślą\tjaźń 😀", out, sizeof(out), fontWidth);
  EXPECT_STREQ(out, "Zażółć\ngęślą jaźń ?");

  const char malformed[] = {'A', char(0xC0), 'B', '\0'};
  pager_text::sanitize(malformed, out, sizeof(out), fontWidth);
  EXPECT_STREQ(out, "A?B");

  char small[3];
  pager_text::sanitize("ąż", small, sizeof(small), fontWidth);
  EXPECT_STREQ(small, "ą");
}

TEST(PagerText, WrapsAtSpacesAndNeverSplitsAGlyph) {
  const auto width = [](uint32_t glyph) { return glyph == U'ł' ? 3 : 6; };
  const char* text = "a  b\n\nłążąąą";
  std::vector<std::string> lines;
  while (*text) {
    const auto line = pager_text::wrapLine(text, 12, width);
    ASSERT_GT(line.next, text);
    lines.emplace_back(line.start, line.bytes);
    text = line.next;
  }
  EXPECT_EQ(lines, (std::vector<std::string>{"a", "b", "", "łą", "żą", "ąą"}));
  EXPECT_EQ(pager_text::fitPrefix("łó", 8, width), 2u);
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
