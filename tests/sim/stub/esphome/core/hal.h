#pragma once
#include <cstdint>
namespace esphome {
extern uint32_t g_sim_ms;
inline uint32_t millis() { return g_sim_ms; }
}  // namespace esphome
