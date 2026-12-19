// Fake Mopeka adverts through ESPHome's own Bluetooth parser and Mopeka decoder, then through
// this project's tank formula. Run: make -C tests/mopeka ESPHOME=<site-packages folder>
#include <cmath>
#include <cstdio>
#include "esphome/components/mopeka_pro_check/mopeka_pro_check.h"
#include "../../firmware/include/bms_logic.h"
#include "../../firmware/include/mopeka_fake.h"
using namespace bmsd;
using esphome::ble_device_base::ESPBTDevice;
using esphome::ble_device_base::ESPBTUUID;

static int fails = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { fails++; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

int main() {
  const uint64_t MAC = 0xC8478CFACE01ull;
  const uint8_t lsb[6] = {0x01, 0xCE, 0xFA, 0x8C, 0x47, 0xC8};
  esphome::mopeka_pro_check::MopekaProCheck dec;
  esphome::sensor::Sensor dist, qual, batt, temp;
  PropaneTank tank;
  PropaneSensor s;
  uint32_t now = 1000;
  float mm = NAN;
  int heights = 0;
  dist.on_value = [&](float v) { mm = v; heights++; s.level(v, tank, now); };
  qual.on_value = [&](float v) { s.quality = (int) v; };
  batt.on_value = [&](float v) { s.battery = v; };
  temp.on_value = [&](float v) { s.temp_c = v; };
  dec.set_distance_sensor(&dist); dec.set_signal_quality_sensor(&qual);
  dec.set_battery_level_sensor(&batt); dec.set_temperature_sensor(&temp);
  dec.set_min_signal_quality(esphome::mopeka_pro_check::QUALITY_MED);
  dec.set_address(MAC);
  // send one; also ask our own "is this a Mopeka" check, the way the YAML does
  auto send = [&](float height, int t, float volts, int q, uint8_t type = 0x03) {
    uint8_t adv[kFakeAdvLen];
    fake_mopeka_adv(adv, height, t, volts, q, type);
    ESPBTDevice dev;
    dev.from_scan_result(lsb, -66, 1, adv, kFakeAdvLen);
    CHECK(dev.address_uint64() == MAC); CHECK(dev.get_manufacturer_datas().size() == 1); CHECK(dev.get_service_uuids().size() == 1);
    const auto &md = dev.get_manufacturer_datas()[0];
    CHECK(is_mopeka(dev.get_service_uuids()[0] == ESPBTUUID::from_uint16(kMopekaService), md.uuid == ESPBTUUID::from_uint16(kMopekaCompany),
                    md.data.data(), md.data.size()) == (type != 0x04));
    return dec.parse_device(dev);
  };
  // Every height and temperature comes back within 1 mm, and the percent with it.
  for (int t = -30; t <= 45; t += 15)
    for (int h = 20; h <= 300; h += 20) {
      s.reset(now);
      CHECK(send(h, t, 2.9f, 3)); CHECK(std::fabs(mm - h) <= 1); CHECK(s.temp_c == t); CHECK(s.quality == 3);
      CHECK(std::fabs(s.live_pct() - propane_pct(h, tank)) < 0.7f);
    }
  for (uint8_t type : {0x03, 0x06, 0x08, 0x0C}) CHECK(send(150, 20, 2.9f, 2, type));
  // Sensor battery: 2.2 V is empty, 2.85 V and up is full.
  send(150, 20, 2.53f, 3); CHECK(s.battery > 40 && s.battery < 55);
  send(150, 20, 2.0f, 3); CHECK(s.battery == 0); send(150, 20, 3.0f, 3); CHECK(s.battery == 100);
  // A poor echo reports quality but no height, so ten minutes of them is "no reading".
  s.reset(now); send(150, 20, 2.9f, 3); int before = heights;
  for (int i = 0; i < 61; i++) { now += 10000; send(30, 20, 2.9f, i % 2); s.tick(now); }
  CHECK(heights == before); CHECK(s.quality <= 1); CHECK(s.state == PropaneState::NoReading);
  now += 1000; send(200, 20, 2.9f, 3); CHECK(s.state == PropaneState::Ok); CHECK(std::fabs(s.mm - 200) <= 1);
  // Not ours: another address (switched off = address 0), or the top-down air model.
  before = heights;
  dec.set_address(0); CHECK(!send(150, 20, 2.9f, 3)); dec.set_address(MAC + 1); CHECK(!send(150, 20, 2.9f, 3));
  dec.set_address(MAC); CHECK(!send(150, 20, 2.9f, 3, 0x04)); CHECK(heights == before);
  std::printf("%d checks, %d failed\n", checks, fails);
  return fails ? 1 : 0;
}
