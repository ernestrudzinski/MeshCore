#pragma once

#include "PagerInbox.h"

namespace pager_history {

namespace detail {

constexpr uint8_t magic[] = {'P', 'G', 'H'};
constexpr uint8_t legacyVersion = 1;
constexpr uint8_t versionWithChannelType = 2;
constexpr size_t headerSize = sizeof(magic) + 2;  // magic, version, record count
constexpr uint8_t channelFlag = 1;
constexpr uint8_t unreadFlag = 2;
constexpr uint8_t replyFlag = 4;
constexpr uint8_t privateChannelFlag = 8;
constexpr uint32_t initialChecksum = 2166136261UL;

struct Record {
  uint8_t flags;
  uint8_t epoch[4];
  uint8_t recipientKey[PUB_KEY_SIZE];
  char sender[sizeof(PagerInbox::Entry::sender)];
  char text[sizeof(PagerInbox::Entry::text)];
};

inline void encode32(uint8_t* bytes, uint32_t value) {
  for (int i = 0; i < 4; ++i) bytes[i] = uint8_t(value >> (8 * i));
}

inline uint32_t decode32(const uint8_t* bytes) {
  uint32_t value = 0;
  for (int i = 0; i < 4; ++i) value |= uint32_t(bytes[i]) << (8 * i);
  return value;
}

inline void updateChecksum(uint32_t& checksum, const void* data, size_t size) {
  const auto* bytes = static_cast<const uint8_t*>(data);
  for (size_t i = 0; i < size; ++i) checksum = (checksum ^ bytes[i]) * 16777619UL;
}

template<class File>
bool writePart(File& file, const void* data, size_t size, uint32_t& checksum) {
  if (file.write(static_cast<const uint8_t*>(data), size) != size) return false;
  updateChecksum(checksum, data, size);
  return true;
}

template<class File>
bool readPart(File& file, void* data, size_t size, uint32_t& checksum) {
  if (file.read(data, size) != int(size)) return false;
  updateChecksum(checksum, data, size);
  return true;
}

template<class File>
bool decode(File& file, PagerInbox* inbox) {
  uint32_t checksum = initialChecksum;
  uint8_t header[headerSize];
  if (!readPart(file, header, sizeof(header), checksum) ||
      memcmp(header, magic, sizeof(magic)) != 0) return false;

  const uint8_t version = header[sizeof(magic)];
  if (version != legacyVersion && version != versionWithChannelType) return false;
  const uint8_t allowedFlags = channelFlag | unreadFlag | replyFlag |
                               (version == versionWithChannelType ? privateChannelFlag : 0);
  const uint8_t count = header[sizeof(magic) + 1];
  uint8_t storedChecksum[4];
  if (count > PagerInbox::Capacity ||
      file.size() != sizeof(header) + count * sizeof(Record) + sizeof(storedChecksum)) return false;

  for (uint8_t i = 0; i < count; ++i) {
    Record record;
    if (!readPart(file, &record, sizeof(record), checksum)) return false;
    const bool channel = record.flags & channelFlag;
    const bool privateChannel = record.flags & privateChannelFlag;
    if ((record.flags & ~allowedFlags) || (channel && (record.flags & replyFlag)) ||
        (privateChannel && !channel) ||
        !memchr(record.sender, '\0', sizeof(record.sender)) ||
        !memchr(record.text, '\0', sizeof(record.text))) return false;

    if (inbox) {
      const auto* key = (record.flags & replyFlag) ? record.recipientKey : nullptr;
      inbox->restore(record.sender, record.text, channel, record.flags & unreadFlag,
                     key, decode32(record.epoch), privateChannel);
    }
  }
  return file.read(storedChecksum, sizeof(storedChecksum)) == int(sizeof(storedChecksum)) &&
         decode32(storedChecksum) == checksum;
}

}  // namespace detail

constexpr size_t MaxFileSize = detail::headerSize + PagerInbox::Capacity * sizeof(detail::Record) + 4;

template<class File>
bool write(File& file, const PagerInbox& inbox, size_t skipIndex = 0, size_t skipCount = 0) {
  using namespace detail;
  if (skipIndex > inbox.count() || skipCount > inbox.count() - skipIndex) return false;
  uint32_t checksum = initialChecksum;
  uint8_t header[headerSize];
  memcpy(header, magic, sizeof(magic));
  header[sizeof(magic)] = versionWithChannelType;
  header[sizeof(magic) + 1] = uint8_t(inbox.count() - skipCount);
  if (!writePart(file, header, sizeof(header), checksum)) return false;

  // Serialize oldest first so restoring the file naturally rebuilds the ring.
  for (size_t i = inbox.count(); i > 0; --i) {
    const size_t index = i - 1;
    if (index >= skipIndex && index < skipIndex + skipCount) continue;
    const auto& entry = inbox.at(index);
    Record record{};
    if (entry.channel) record.flags |= channelFlag;
    if (entry.unread) record.flags |= unreadFlag;
    if (entry.canReply) record.flags |= replyFlag;
    if (entry.privateChannel) record.flags |= privateChannelFlag;
    encode32(record.epoch, entry.receivedEpoch);
    memcpy(record.recipientKey, entry.recipientKey, sizeof(record.recipientKey));
    memcpy(record.sender, entry.sender, strlen(entry.sender) + 1);
    memcpy(record.text, entry.text, strlen(entry.text) + 1);
    if (!writePart(file, &record, sizeof(record), checksum)) return false;
  }

  uint8_t encodedChecksum[4];
  encode32(encodedChecksum, checksum);
  return file.write(encodedChecksum, sizeof(encodedChecksum)) == sizeof(encodedChecksum);
}

template<class File>
bool restore(File& file, PagerInbox& inbox) {
  inbox.clear();
  if (detail::decode(file, &inbox)) return true;
  inbox.clear();
  return false;
}

template<class File>
bool validate(File& file) {
  return detail::decode(file, nullptr);
}

}  // namespace pager_history
