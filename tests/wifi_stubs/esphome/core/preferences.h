// Host stand-in for ESPHome's preferences: flash is a map that outlives the
// component, so a test can restart the panel.
#pragma once

#include <cstdint>
#include <cstring>
#include <map>
#include <string>

namespace esphome {

namespace fake_flash {
inline std::map<uint32_t, std::string> blobs;
}

class ESPPreferenceObject {
 public:
  ESPPreferenceObject() = default;
  explicit ESPPreferenceObject(uint32_t key) : key_(key) {}
  template<typename T> bool save(const T *src) {
    fake_flash::blobs[this->key_] = std::string(reinterpret_cast<const char *>(src), sizeof(T));
    return true;
  }
  template<typename T> bool load(T *dest) {
    auto it = fake_flash::blobs.find(this->key_);
    if (it == fake_flash::blobs.end() || it->second.size() != sizeof(T))
      return false;
    memcpy(dest, it->second.data(), sizeof(T));
    return true;
  }

 protected:
  uint32_t key_{0};
};

class ESPPreferences {
 public:
  template<typename T> ESPPreferenceObject make_preference(uint32_t key, bool) { return ESPPreferenceObject(key); }
  bool sync() { return true; }
};

inline ESPPreferences fake_preferences;
inline ESPPreferences *global_preferences = &fake_preferences;

}  // namespace esphome
