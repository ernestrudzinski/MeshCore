#include <gtest/gtest.h>
#include <helpers/ui/companion-new/PagerInbox.h>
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
