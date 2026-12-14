#pragma once

#include <MeshCore.h>
#include <helpers/UTF8Helpers.h>
#include <string.h>

class PagerInbox {
public:
  static constexpr size_t Capacity = 32;
  static constexpr uint32_t MinValidEpoch = 1735689600UL;

  struct Entry {
    uint32_t id;
    uint32_t receivedAt;
    uint32_t receivedEpoch;
    bool restored;
    bool channel;
    bool privateChannel;
    bool unread;
    bool canReply;
    uint8_t recipientKey[PUB_KEY_SIZE];
    char sender[33];
    char text[MAX_PACKET_PAYLOAD + 1];
  };

  void add(const char* sender, const char* text, bool channel, uint32_t receivedAt,
           const uint8_t* recipientKey = nullptr, uint32_t receivedEpoch = 0, bool privateChannel = false) {
    Entry& entry = entries[next];
    if (used == Capacity) {
      if (entry.unread) --unread;
    } else {
      ++used;
    }

    entry.id = nextId++;
    if (nextId == 0) ++nextId;
    entry.receivedAt = receivedAt;
    entry.receivedEpoch = receivedEpoch >= MinValidEpoch ? receivedEpoch : 0;
    entry.restored = false;
    entry.channel = channel;
    entry.privateChannel = channel && privateChannel;
    entry.unread = true;
    entry.canReply = !channel && recipientKey != nullptr;
    if (entry.canReply) memcpy(entry.recipientKey, recipientKey, sizeof(entry.recipientKey));
    else memset(entry.recipientKey, 0, sizeof(entry.recipientKey));
    const size_t nameLength = mesh::validUtf8PrefixLength(sender, sizeof(entry.sender) - 1);
    memcpy(entry.sender, sender, nameLength);
    entry.sender[nameLength] = '\0';
    strncpy(entry.text, text, sizeof(entry.text) - 1);
    entry.text[sizeof(entry.text) - 1] = '\0';
    ++unread;
    next = (next + 1) % Capacity;
  }

  void restore(const char* sender, const char* text, bool channel, bool isUnread,
               const uint8_t* recipientKey, uint32_t receivedEpoch, bool privateChannel = false) {
    add(sender, text, channel, 0, recipientKey, receivedEpoch, privateChannel);
    entries[slot(0)].restored = true;
    if (!isUnread) markRead(0);
  }

  void clear() {
    used = unread = next = 0;
    nextId = 1;
  }

  void removeAt(size_t index) {
    if (index >= used) return;
    if (at(index).unread) --unread;
    for (size_t i = index; i + 1 < used; ++i) {
      entries[slot(i)] = at(i + 1);
    }
    --used;
  }

  size_t count() const { return used; }
  size_t unreadCount() const { return unread; }

  const Entry& at(size_t index) const { return entries[slot(index)]; }

  size_t find(uint32_t id) const {
    for (size_t i = 0; i < used; ++i) {
      if (at(i).id == id) return i;
    }
    return used;
  }

  bool markRead(size_t index) {
    Entry& entry = entries[slot(index)];
    if (entry.unread) {
      entry.unread = false;
      --unread;
      return true;
    }
    return false;
  }

private:
  size_t slot(size_t index) const { return (next + Capacity - 1 - index) % Capacity; }

  Entry entries[Capacity];
  uint32_t nextId = 1;
  size_t next = 0;
  size_t used = 0;
  size_t unread = 0;
};

namespace pager_text {

struct Glyph {
  uint32_t codepoint;
  size_t bytes;
};

inline Glyph readGlyph(const char* text) {
  const uint8_t first = uint8_t(*text);
  if (first < 0x80) return {first, 1};

  size_t bytes = 0;
  if (first >= 0xC2 && first <= 0xDF) bytes = 2;
  else if (first >= 0xE0 && first <= 0xEF) bytes = 3;
  else if (first >= 0xF0 && first <= 0xF4) bytes = 4;
  if (bytes == 0 || mesh::validUtf8PrefixLength(text, bytes) != bytes) return {'?', 1};

  uint32_t codepoint = first & (0x7F >> bytes);
  for (size_t i = 1; i < bytes; ++i) {
    codepoint = (codepoint << 6) | (uint8_t(text[i]) & 0x3F);
  }
  return {codepoint, bytes};
}

// Prepare text for the selected font. Preserve newlines and use a visible
// fallback for missing glyphs, including characters outside U8g2's range.
template<class Width>
void sanitize(const char* text, char* out, size_t capacity, Width width) {
  if (capacity == 0) return;
  size_t used = 0;
  while (*text) {
    const Glyph glyph = readGlyph(text);
    const char* next = text + glyph.bytes;
    if (glyph.codepoint == '\r' || glyph.codepoint == '\n') {
      if (used + 1 >= capacity) break;
      out[used++] = '\n';
      if (glyph.codepoint == '\r' && *next == '\n') ++next;
    } else if (glyph.codepoint < 0x20 || width(glyph.codepoint) <= 0) {
      if (used + 1 >= capacity) break;
      out[used++] = glyph.codepoint == '\t' ? ' ' : '?';
    } else if (glyph.bytes == 1) {
      if (used + 1 >= capacity) break;
      out[used++] = char(glyph.codepoint);
    } else {
      if (used + glyph.bytes >= capacity) break;
      memcpy(out + used, text, glyph.bytes);
      used += glyph.bytes;
    }
    text = next;
  }
  out[used] = '\0';
}

struct Line {
  const char* start;
  size_t bytes;
  const char* next;
};

template<class Width>
Line wrapLine(const char* text, int maxWidth, Width width) {
  while (*text == ' ') ++text;
  const char* cursor = text;
  const char* lastSpace = nullptr;
  const char* afterSpace = nullptr;
  int pixels = 0;

  while (*cursor && *cursor != '\n') {
    const Glyph glyph = readGlyph(cursor);
    if (*cursor == ' ' && (cursor == text || cursor[-1] != ' ')) {
      lastSpace = cursor;
      afterSpace = cursor;
      while (*afterSpace == ' ') ++afterSpace;
      if (*afterSpace == '\n' || !*afterSpace) {
        return {text, size_t(cursor - text), afterSpace + (*afterSpace == '\n')};
      }
    }
    pixels += width(glyph.codepoint);
    if (pixels > maxWidth && cursor != text) {
      if (lastSpace && lastSpace != text) return {text, size_t(lastSpace - text), afterSpace};
      return {text, size_t(cursor - text), cursor};
    }
    cursor += glyph.bytes;
  }
  return {text, size_t(cursor - text), cursor + (*cursor == '\n')};
}

template<class Width>
size_t fitPrefix(const char* text, int maxWidth, Width width) {
  const char* cursor = text;
  while (*cursor && *cursor != '\n') {
    const Glyph glyph = readGlyph(cursor);
    maxWidth -= width(glyph.codepoint);
    if (maxWidth < 0) break;
    cursor += glyph.bytes;
  }
  return size_t(cursor - text);
}

} // namespace pager_text
