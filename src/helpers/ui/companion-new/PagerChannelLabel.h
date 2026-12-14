#pragma once

#include "PagerInbox.h"
#include "icons.h"
#include <helpers/ChannelDetails.h>
#include <helpers/ui/U8g2Display.h>

inline bool pagerChannelUsesPublicKey(const ChannelDetails& channel) {
  // MeshCore stores 16-byte channel keys padded with zeroes.
  static constexpr uint8_t publicKey[32] = {
    0x8b, 0x33, 0x87, 0xe9, 0xc5, 0xcd, 0xea, 0x6a,
    0xc9, 0xe5, 0xed, 0xba, 0xa1, 0x15, 0xcd, 0x72
  };
  static constexpr uint8_t zeroKey[32] = {};
  const auto* key = channel.channel.secret;
  if (memcmp(key, publicKey, sizeof(publicKey)) == 0 || memcmp(key, zeroKey, sizeof(zeroKey)) == 0) return true;
  if (channel.name[0] != '#') return false;

  uint8_t hashtagKey[32] = {};
  mesh::Utils::sha256(hashtagKey, 16, reinterpret_cast<const uint8_t*>(channel.name), strlen(channel.name));
  return memcmp(key, hashtagKey, sizeof(hashtagKey)) == 0;
}

inline int drawPagerChannelLabel(U8g2Display& display, const ChannelDetails& channel, int x, int y, int nextY = -1) {
  const bool publicChannel = pagerChannelUsesPublicKey(channel);
  const char* channelName = channel.name + (channel.name[0] == '#');
  char label[sizeof(channel.name) + 1];
  auto glyphWidth = [&display](uint32_t glyph) { return display.pagerGlyphWidth(glyph); };
  if (publicChannel) {
    label[0] = '#';
    pager_text::sanitize(channelName, label + 1, sizeof(label) - 1, glyphWidth);
  } else {
    display.drawXbm(x, y + 1, lock_icon, 8, 8);
    x += 10;
    pager_text::sanitize(channelName, label, sizeof(label), glyphWidth);
  }
  for (char* ch = label; *ch; ++ch) {
    if (*ch == '\n') *ch = ' ';
  }
  const int width = display.width() - x - 1;
  const size_t fit = pager_text::fitPrefix(label, width, glyphWidth);
  const bool wrapped = label[fit] && nextY >= 0;
  if (label[fit]) {
    if (wrapped) {
      display.drawPagerText(x, nextY, label + fit);
      label[fit] = '\0';
    } else {
      const size_t ellipsis = pager_text::fitPrefix(label, width - 3 * glyphWidth('.'), glyphWidth);
      strcpy(label + ellipsis, "...");
    }
  }
  display.drawPagerText(x, y, label);
  return wrapped ? nextY : y;
}
