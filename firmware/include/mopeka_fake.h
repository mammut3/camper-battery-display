// Builds the Bluetooth packet a Mopeka Pro Check would send. For tests only:
// tests/mopeka (on a PC) and firmware/propane-fake-test.yaml (on the board).
#pragma once
#include <cstdint>
#include <cstring>

namespace bmsd {
constexpr int kFakeAdvLen = 21;
// quality 0..3. The raw number is worked back from the height with Mopeka's propane
// constants, which depend on the temperature, so what comes out may be 1 mm less.
inline void fake_mopeka_adv(uint8_t out[kFakeAdvLen], float height_mm, int temp_c, float volts, int quality, uint8_t type = 0x03) {
  int t = temp_c + 40;
  double k = 0.573045 - 0.002822 * t - 0.00000535 * t * t;
  uint16_t raw = (uint16_t) (height_mm / k + 0.999);
  const uint8_t adv[kFakeAdvLen] = {
      0x02, 0x01, 0x06,                    // flags
      0x03, 0x03, 0xE5, 0xFE,              // service 0xFEE5
      0x0D, 0xFF, 0x59, 0x00,              // maker data, company 0x0059
      type, (uint8_t) (volts * 32), (uint8_t) t, (uint8_t) (raw & 0xFF), (uint8_t) (((raw >> 8) & 0x3F) | (quality << 6)),
      0xFA, 0xCE, 0x01, 0x00, 0x00};       // end of the address, then the accelerometer
  std::memcpy(out, adv, kFakeAdvLen);
}
}  // namespace bmsd
