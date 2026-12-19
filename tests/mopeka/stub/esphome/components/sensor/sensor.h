#pragma once
#include <functional>
namespace esphome::sensor {
class Sensor {
 public:
  std::function<void(float)> on_value;
  void publish_state(float v) { if (on_value) on_value(v); }
};
}  // namespace esphome::sensor
#define SUB_SENSOR(name) \
 protected: \
  sensor::Sensor *name##_sensor_{nullptr}; \
 public: \
  void set_##name##_sensor(sensor::Sensor *s) { this->name##_sensor_ = s; }
#define PUBLISH_STATE(entity, ...) do { if ((entity) != nullptr) (entity)->publish_state(__VA_ARGS__); } while (0)
