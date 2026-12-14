#pragma once

#include <helpers/BaseChatMesh.h>
#include <Adafruit_LittleFS.h>

class PagerFavorites {
public:
  void load(Adafruit_LittleFS* filesystem) {
    fs = filesystem;
    count = 0;
    auto file = fs->open(path(), Adafruit_LittleFS_Namespace::FILE_O_READ);
    if (!file) return;
    uint8_t signature[sizeof(magic)];
    const uint32_t size = file.size();
    if (size >= sizeof(magic) && size <= sizeof(magic) + sizeof(keys) &&
        (size - sizeof(magic)) % PUB_KEY_SIZE == 0 &&
        file.read(signature, sizeof(signature)) == sizeof(signature) &&
        memcmp(signature, magic, sizeof(magic)) == 0) {
      const int bytes = size - sizeof(magic);
      if (bytes == 0 || file.read(keys, bytes) == bytes) count = bytes / PUB_KEY_SIZE;
    }
    file.close();
  }

  bool contains(const uint8_t* key) const { return find(key) < count; }

  bool toggle(const uint8_t* key, BaseChatMesh& mesh) {
    if (!fs) return false;
    size_t skip = find(key);
    const bool adding = skip == count;
    if (adding && count == MAX_CONTACTS) {
      for (skip = 0; skip < count; ++skip) {
        if (!mesh.lookupContactByPubKey(keys[skip], PUB_KEY_SIZE)) break;
      }
      if (skip == count) return false;
    }

    const uint8_t* newKey = adding ? key : nullptr;
    if (!save(skip, newKey)) return false;
    if (skip < count) {
      --count;
      memmove(keys + skip, keys + skip + 1, (count - skip) * PUB_KEY_SIZE);
    }
    if (newKey) memcpy(keys[count++], newKey, PUB_KEY_SIZE);
    return true;
  }

private:
  static constexpr uint8_t magic[] = {'P', 'G', 'F', 1};
  static const char* path() { return "/pager-favorites.bin"; }
  static const char* tempPath() { return "/pager-favorites.tmp"; }

  Adafruit_LittleFS* fs = nullptr;
  size_t count = 0;
  uint8_t keys[MAX_CONTACTS][PUB_KEY_SIZE];

  size_t find(const uint8_t* key) const {
    size_t i = 0;
    while (i < count && memcmp(keys[i], key, PUB_KEY_SIZE) != 0) ++i;
    return i;
  }

  bool save(size_t skip, const uint8_t* newKey) {
    using namespace Adafruit_LittleFS_Namespace;
    if (fs->exists(tempPath()) && !fs->remove(tempPath())) return false;
    {
      auto file = fs->open(tempPath(), FILE_O_WRITE);
      if (!file) return false;
      bool ok = file.write(magic, sizeof(magic)) == sizeof(magic);
      for (size_t i = 0; ok && i < count; ++i) {
        if (i != skip) ok = file.write(keys[i], PUB_KEY_SIZE) == PUB_KEY_SIZE;
      }
      if (ok && newKey) ok = file.write(newKey, PUB_KEY_SIZE) == PUB_KEY_SIZE;
      file.close();
      if (!ok) return false;
    }
    {
      auto file = fs->open(tempPath(), FILE_O_READ);
      if (!file) return false;
      uint8_t record[PUB_KEY_SIZE];
      const size_t records = count - (skip < count) + (newKey != nullptr);
      bool ok = file.size() == sizeof(magic) + records * PUB_KEY_SIZE &&
                file.read(record, sizeof(magic)) == sizeof(magic) &&
                memcmp(record, magic, sizeof(magic)) == 0;
      for (size_t i = 0; ok && i < count; ++i) {
        if (i != skip) {
          ok = file.read(record, sizeof(record)) == sizeof(record) &&
               memcmp(record, keys[i], sizeof(record)) == 0;
        }
      }
      if (ok && newKey) {
        ok = file.read(record, sizeof(record)) == sizeof(record) &&
             memcmp(record, newKey, sizeof(record)) == 0;
      }
      file.close();
      if (!ok) return false;
    }
    return fs->rename(tempPath(), path());
  }
};

constexpr uint8_t PagerFavorites::magic[];
