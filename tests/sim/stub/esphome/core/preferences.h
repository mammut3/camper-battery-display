#pragma once
// Host stand-in for ESPHome preferences: an in-memory flash, so tests can "reboot".
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>
namespace esphome {
struct SimFlash { std::map<uint32_t, std::vector<uint8_t>> data; int saves = 0, syncs = 0; };
extern SimFlash g_sim_flash;
class ESPPreferenceObject {
 public:
  ESPPreferenceObject() = default;
  explicit ESPPreferenceObject(uint32_t key) : key_(key), ok_(true) {}
  template<typename T> bool save(const T *src) {
    if (!ok_) return false;
    auto &v = g_sim_flash.data[key_];
    v.assign((const uint8_t *) src, (const uint8_t *) src + sizeof(T));
    g_sim_flash.saves++;
    return true;
  }
  template<typename T> bool load(T *dst) {
    if (!ok_) return false;
    auto it = g_sim_flash.data.find(key_);
    if (it == g_sim_flash.data.end() || it->second.size() != sizeof(T)) return false;
    std::memcpy(dst, it->second.data(), sizeof(T));
    return true;
  }
 private:
  uint32_t key_{0};
  bool ok_{false};
};
class ESPPreferences {
 public:
  template<typename T> ESPPreferenceObject make_preference(uint32_t key, bool) { return ESPPreferenceObject(key); }
  bool sync() { g_sim_flash.syncs++; return true; }
};
extern ESPPreferences *global_preferences;
}  // namespace esphome
