// Host tests for firmware/include/bms_logic.h.  Build and run:  make -C tests
#include "../firmware/include/bms_logic.h"

#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

using namespace bmsd;

// --- a very small test runner -------------------------------------------------
static int g_fail = 0, g_checks = 0;
static std::vector<std::pair<const char *, std::function<void()>>> &tests() {
  static std::vector<std::pair<const char *, std::function<void()>>> t;
  return t;
}
struct Reg { Reg(const char *n, std::function<void()> f) { tests().push_back({n, f}); } };
#define TEST(name) static void name(); static Reg reg_##name(#name, name); static void name()
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_EQ(a, b) do { g_checks++; auto _a = (a); auto _b = (b); if (!(_a == _b)) { g_fail++; \
  std::printf("  FAIL %s:%d  %s == %s  (got %s)\n", __FILE__, __LINE__, #a, #b, std::to_string((long long) _a).c_str()); } } while (0)
#define CHECK_NEAR(a, b, eps) do { g_checks++; double _a = (a), _b = (b); if (!(std::fabs(_a - _b) <= (eps))) { g_fail++; \
  std::printf("  FAIL %s:%d  %s ~ %s  (got %g)\n", __FILE__, __LINE__, #a, #b, _a); } } while (0)
#define CHECK_STR(a, b) do { g_checks++; if (std::strcmp((a), (b)) != 0) { g_fail++; \
  std::printf("  FAIL %s:%d  \"%s\" != \"%s\"\n", __FILE__, __LINE__, (a), (b)); } } while (0)

static Snapshot snap(float soc, float amps, float cell = 3.30f) {
  Snapshot d;
  d.valid = true; d.soc = soc; d.current = amps; d.voltage = cell * 4; d.power = d.voltage * amps;
  d.capacity_ah = 320; d.remaining_ah = 320 * soc / 100; d.temp1_c = 20; d.temp2_c = 20; d.mosfet_c = 25;
  d.cell_count = 4;
  for (int i = 0; i < 4; i++) d.cells[i] = cell;
  return d;
}

// --- settings -----------------------------------------------------------------
TEST(settings_defaults_match_the_design) {
  Settings s;
  CHECK_EQ(s.return_s, 30); CHECK_EQ(s.dim_s, 120); CHECK_EQ(s.brightness, 80); CHECK_EQ(s.dim_level, 20);
  CHECK_EQ(s.soc_amber, 20); CHECK_EQ(s.soc_red, 10); CHECK_EQ(s.delta_amber_mv, 30); CHECK_EQ(s.delta_red_mv, 50);
  CHECK_EQ(s.temp_low_f, 32); CHECK_EQ(s.temp_high_f, 113); CHECK_EQ(s.units_c, 0);
  Settings t = sanitize(s);
  CHECK(std::memcmp(&s, &t, sizeof s) == 0);  // defaults are already valid
}

TEST(sanitize_repairs_garbage_from_flash) {
  Settings s; s.version = 7;  // unknown layout -> defaults
  CHECK_EQ(sanitize(s).return_s, 30);
  Settings b; b.brightness = 250; b.dim_level = 90; b.soc_amber = 15; b.soc_red = 30; b.delta_amber_mv = 80; b.delta_red_mv = 40;
  b.temp_low_f = -40; b.units_c = 9;
  Settings r = sanitize(b);
  CHECK_EQ(r.brightness, 100);
  CHECK(r.dim_level <= r.brightness);
  CHECK(r.soc_red < r.soc_amber);
  CHECK(r.delta_red_mv > r.delta_amber_mv);
  CHECK_EQ(r.temp_low_f, 14);
  CHECK_EQ(r.units_c, 1);
}

TEST(step_setting_respects_ranges) {
  Settings s;
  for (int i = 0; i < 50; i++) step_setting(s, SettingId::Brightness, 0, +1);
  CHECK_EQ(s.brightness, 100);
  for (int i = 0; i < 50; i++) step_setting(s, SettingId::ReturnTime, 0, -1);
  CHECK_EQ(s.return_s, 0);  // 0 = never
  CHECK_EQ(step_setting(s, SettingId::Units, 0, +1), 1);
  CHECK_EQ(step_setting(s, SettingId::Units, 0, +1), 0);  // toggles either way
  CHECK_EQ(step_setting(s, SettingId::Units, 0, -1), 1);
}

TEST(step_setting_keeps_amber_and_red_apart) {
  Settings s;  // 20 / 10
  step_setting(s, SettingId::SocLimits, 1, +1);  // red 15
  CHECK_EQ(s.soc_red, 15);
  step_setting(s, SettingId::SocLimits, 1, +1);  // red 20 would equal amber -> amber pushed to 25
  CHECK_EQ(s.soc_red, 20); CHECK_EQ(s.soc_amber, 25);
  Settings t;
  for (int i = 0; i < 10; i++) step_setting(t, SettingId::SocLimits, 0, -1);  // amber down to its floor
  CHECK(t.soc_red < t.soc_amber);
  CHECK_EQ(t.soc_amber, 10); CHECK_EQ(t.soc_red, 5);
  Settings d;
  for (int i = 0; i < 10; i++) step_setting(d, SettingId::DeltaLimits, 0, +1);  // amber 30 -> 80
  CHECK_EQ(d.delta_amber_mv, 80); CHECK(d.delta_red_mv > d.delta_amber_mv);
  Settings b;
  for (int i = 0; i < 6; i++) step_setting(b, SettingId::Brightness, 0, -1);  // 80 -> 20
  CHECK(b.dim_level <= b.brightness);
}

TEST(setting_texts) {
  Settings s; char buf[32];
  setting_text(s, SettingId::ReturnTime, buf, sizeof buf); CHECK_STR(buf, "30 s");
  setting_text(s, SettingId::DimDelay, buf, sizeof buf); CHECK_STR(buf, "2 min");
  setting_text(s, SettingId::SocLimits, buf, sizeof buf); CHECK_STR(buf, "20% \xC2\xB7 10%");
  setting_text(s, SettingId::TempLimits, buf, sizeof buf); CHECK_STR(buf, "32\xE2\x80\x93" "113\xC2\xB0" "F");
  s.units_c = 1;
  setting_text(s, SettingId::TempLimits, buf, sizeof buf); CHECK_STR(buf, "0\xE2\x80\x93" "45\xC2\xB0" "C");
  setting_text(s, SettingId::Brightness, buf, sizeof buf); CHECK_STR(buf, "80% \xC2\xB7 20%");
  s.dim_level = 0; setting_text(s, SettingId::Brightness, buf, sizeof buf); CHECK_STR(buf, "80% \xC2\xB7 Off");
  setting_text(s, SettingId::TimeAvg, buf, sizeof buf); CHECK_STR(buf, "15 min avg");
  s.avg_min = 0; setting_text(s, SettingId::TimeAvg, buf, sizeof buf); CHECK_STR(buf, "Use now");
  s.return_s = 0; setting_text(s, SettingId::ReturnTime, buf, sizeof buf); CHECK_STR(buf, "Never");
  duration_text(90, buf, sizeof buf); CHECK_STR(buf, "1 min 30 s");
}

// --- temperatures ---------------------------------------------------------------
TEST(temperature_units) {
  CHECK_EQ(temp_in_units(0, false), 32);
  CHECK_EQ(temp_in_units(-2.2f, false), 28);
  CHECK_EQ(temp_in_units(45, false), 113);
  CHECK_EQ(temp_in_units(17.8f, true), 18);
  CHECK_EQ(temp_in_units(NAN, false), INT32_MIN);
  CHECK_EQ(limit_in_units(113, true), 45);
  Snapshot d = snap(50, 0); d.temp1_c = NAN; d.temp2_c = 5;
  CHECK_NEAR(coldest_c(d), 5, 1e-6); CHECK_NEAR(warmest_c(d), 5, 1e-6);
}

// --- cells ------------------------------------------------------------------------
TEST(cell_stats_high_low_delta) {
  Snapshot d = snap(50, 0);
  d.cells[0] = 3.302f; d.cells[1] = 3.298f; d.cells[2] = 3.305f; d.cells[3] = 3.299f;
  CellStats c = cell_stats(d);
  CHECK(c.valid); CHECK_EQ(c.count, 4);
  CHECK_EQ(c.low_index, 1); CHECK_EQ(c.high_index, 2);
  CHECK_EQ(c.delta_mv, 7);
  CHECK_NEAR(c.avg, 3.301, 0.0005);
}
TEST(cell_stats_ignores_missing_and_equal) {
  Snapshot d = snap(50, 0);
  d.cells[2] = 0;  // not reported
  CellStats c = cell_stats(d);
  CHECK_EQ(c.count, 3); CHECK_EQ(c.delta_mv, 0);
  CHECK_EQ(c.low_index, -1);  // all equal: no LOW/HIGH tags
  Snapshot e; e.valid = true; CHECK(!cell_stats(e).valid);
}
TEST(cells_balanced_below_10_mv) {
  Snapshot d = snap(50, 0);
  d.cells[0] = 3.294f; d.cells[1] = 3.295f; d.cells[2] = 3.294f; d.cells[3] = 3.293f;
  CHECK(cells_balanced(cell_stats(d)));           // the 2 mV on the real battery
  d.cells[1] = 3.302f; CHECK(cells_balanced(cell_stats(d)));    // 9 mV
  d.cells[1] = 3.303f; CHECK(!cells_balanced(cell_stats(d)));   // 10 mV: tagged
  Snapshot e; e.valid = true; CHECK(!cells_balanced(cell_stats(e)));
}

// --- flow --------------------------------------------------------------------------
TEST(flow_thresholds_and_hysteresis) {
  CHECK(classify_flow(snap(60, -0.4f), Flow::Resting) == Flow::Resting);
  CHECK(classify_flow(snap(60, -0.5f), Flow::Resting) == Flow::Discharging);
  CHECK(classify_flow(snap(60, -0.4f), Flow::Discharging) == Flow::Discharging);  // still discharging
  CHECK(classify_flow(snap(60, -0.2f), Flow::Discharging) == Flow::Resting);
  CHECK(classify_flow(snap(60, 0.49f), Flow::Resting) == Flow::Resting);
  CHECK(classify_flow(snap(60, 0.6f), Flow::Resting) == Flow::Charging);
  CHECK(classify_flow(snap(60, 0.35f), Flow::Charging) == Flow::Charging);
  CHECK(classify_flow(snap(60, 0.25f), Flow::Charging) == Flow::Resting);
}
TEST(flow_full) {
  CHECK(classify_flow(snap(100, 0.2f), Flow::Charging) == Flow::Full);
  CHECK(classify_flow(snap(100, 12), Flow::Charging) == Flow::Full);   // absorbing at the top still reads Full
  CHECK(classify_flow(snap(98.5f, 0.1f), Flow::Full) == Flow::Full);    // hysteresis
  CHECK(classify_flow(snap(97.5f, 0.1f), Flow::Full) == Flow::Resting);
  CHECK(classify_flow(snap(100, -3), Flow::Full) == Flow::Discharging); // camper drawing from it
  Snapshot bad; CHECK(classify_flow(bad, Flow::Charging) == Flow::Resting);
}

// --- warnings ------------------------------------------------------------------------
TEST(warnings_soc_levels_and_hysteresis) {
  Settings s; Warnings w;
  w = evaluate_warnings(snap(25, -5), s, w); CHECK(w.level == Level::Ok);
  w = evaluate_warnings(snap(20, -5), s, w); CHECK(w.level == Level::Amber); CHECK(w.cause == Cause::SocLow);
  w = evaluate_warnings(snap(21.5f, 5), s, w); CHECK(w.level == Level::Amber);  // needs 22% to clear
  w = evaluate_warnings(snap(22.5f, 5), s, w); CHECK(w.level == Level::Ok);
  w = evaluate_warnings(snap(10, -5), s, w); CHECK(w.level == Level::Red);
  w = evaluate_warnings(snap(11, 5), s, w); CHECK(w.level == Level::Red);
  w = evaluate_warnings(snap(12.5f, 5), s, w); CHECK(w.level == Level::Amber);
}
TEST(warnings_cell_gap) {
  Settings s; Warnings w;
  Snapshot d = snap(60, -5); d.cells[1] = 3.270f;  // 30 mV
  w = evaluate_warnings(d, s, w); CHECK(w.level == Level::Amber); CHECK(w.cause == Cause::CellGap);
  d.cells[1] = 3.250f;  // 50 mV
  w = evaluate_warnings(d, s, w); CHECK(w.level == Level::Red);
  d.cells[1] = 3.254f;  // 46 mV, inside the 5 mV clear band
  w = evaluate_warnings(d, s, w); CHECK(w.level == Level::Red);
  d.cells[1] = 3.296f;  // 4 mV
  w = evaluate_warnings(d, s, w); CHECK(w.level == Level::Ok);
}
TEST(warnings_temperature) {
  Settings s; Warnings w;
  Snapshot d = snap(60, 0); d.temp1_c = -0.1f;  // 31.8 F
  w = evaluate_warnings(d, s, w); CHECK(w.level == Level::Red); CHECK(w.cause == Cause::TooCold);
  d.temp1_c = 0.8f;  // 33.4 F: inside the 2 F band, still red
  w = evaluate_warnings(d, s, w); CHECK(w.cause == Cause::TooCold);
  d.temp1_c = 1.5f;  // 34.7 F
  w = evaluate_warnings(d, s, w); CHECK(w.level == Level::Ok);
  d.temp2_c = 45.1f;
  w = evaluate_warnings(d, s, w); CHECK(w.cause == Cause::TooHot);
  s.temp_high_f = 120; Warnings fresh;
  CHECK(evaluate_warnings(d, s, fresh).level == Level::Ok);  // limits follow the settings
}
TEST(warnings_priority) {
  Settings s; Warnings w;
  Snapshot d = snap(15, -5); d.cells[0] = 3.25f;     // amber charge + red gap
  w = evaluate_warnings(d, s, Warnings{}); CHECK(w.level == Level::Red); CHECK(w.cause == Cause::CellGap);
  d.temp1_c = -5;                                    // red cold beats red gap
  w = evaluate_warnings(d, s, Warnings{}); CHECK(w.cause == Cause::TooCold);
  std::snprintf(d.alarms, sizeof d.alarms, "Cell undervoltage");
  w = evaluate_warnings(d, s, Warnings{}); CHECK(w.cause == Cause::BmsAlarm);
  Snapshot none; CHECK(evaluate_warnings(none, s, w).level == Level::Ok);  // no data: no warnings
  CHECK_STR(cause_title(Cause::TooCold), "Too cold");
}

// --- time estimates --------------------------------------------------------------------
TEST(hours_to_hm_rounds_and_caps) {
  HM a = hours_to_hm(31.2f); CHECK(a.valid); CHECK_EQ(a.h, 31); CHECK_EQ(a.m, 12);
  HM b = hours_to_hm(2.9999f); CHECK_EQ(b.h, 3); CHECK_EQ(b.m, 0);
  HM c = hours_to_hm(500); CHECK(c.over);
  CHECK(!hours_to_hm(NAN).valid); CHECK(!hours_to_hm(-1).valid);
}
TEST(time_left_and_to_full) {
  Snapshot d = snap(78, -8);  // 249.6 Ah left / 8 A = 31.2 h
  HM l = time_left(d, -8, 0); CHECK_EQ(l.h, 31); CHECK_EQ(l.m, 12);
  CHECK(!time_left(d, -0.05f, 0).valid);  // resting: no estimate
  CHECK(!time_left(d, 5, 0).valid); CHECK(!time_left(d, NAN, 0).valid);
  HM w = time_left(d, -8, 20); CHECK_EQ(w.h, 23); CHECK_EQ(w.m, 12);      // 64 Ah less, to the 20 % warning
  HM z = time_left(d, -8, 90); CHECK(z.valid); CHECK_EQ(z.h, 0); CHECK_EQ(z.m, 0);  // already past it
  Snapshot c = snap(62, 41);  // 121.6 Ah missing / 41 A = 2.97 h + 0.25 h tail
  HM f = time_to_full(c, 41); CHECK_EQ(f.h, 3); CHECK_EQ(f.m, 13);
  Snapshot top = snap(98, 5);  // 6.4 Ah / 5 A, no tail above 97 %
  HM t = time_to_full(top, 5); CHECK_EQ(t.h, 1); CHECK_EQ(t.m, 17);
  Snapshot nocap = snap(50, -10); nocap.capacity_ah = NAN; nocap.remaining_ah = NAN;
  HM n = time_left(nocap, -10, 0); CHECK_EQ(n.h, 16);  // falls back to 320 Ah
}
TEST(current_filter_smooths_and_resets_on_direction) {
  CurrentFilter f;
  CHECK_NEAR(f.update(-8, 0), -8, 1e-6);
  f.update(-20, 1000);                         // one-second spike
  CHECK(f.value > -9 && f.value < -8);         // barely moves
  for (uint32_t t = 2000; t <= 200000; t += 1000) f.update(-20, t);
  CHECK_NEAR(f.value, -20, 0.1);               // settles after a few minutes
  f.update(30, 201000);                        // started charging
  CHECK_NEAR(f.value, 30, 1e-6);
}

// --- propane --------------------------------------------------------------------------
TEST(horizontal_tank_formula) {
  CHECK_NEAR(cylinder_fill(0, 300), 0, 1e-6); CHECK_NEAR(cylinder_fill(300, 300), 1, 1e-6); CHECK_NEAR(cylinder_fill(150, 300), 0.5, 1e-5);
  CHECK_NEAR(cylinder_fill(75, 300), 0.195501, 1e-4);           // a quarter of the height is a fifth of the gas, not 25 %
  CHECK_NEAR(cylinder_fill(225, 300), 0.804499, 1e-4);
  CHECK_NEAR(cylinder_fill(30, 300), 0.052044, 1e-4);           // 10 % of the height is 5 %
  CHECK_NEAR(cylinder_fill(-5, 300), 0, 1e-6); CHECK_NEAR(cylinder_fill(999, 300), 1, 1e-6);
  CHECK(std::isnan(cylinder_fill(NAN, 300))); CHECK(std::isnan(cylinder_fill(50, 0)));
  float mid = cylinder_fill(160, 300) - cylinder_fill(140, 300), low = cylinder_fill(20, 300) - cylinder_fill(0, 300);
  CHECK(mid > 2.5f * low);                                      // the middle holds far more than the bottom
  float prev = -1;
  for (int h = 0; h <= 300; h++) { float f = cylinder_fill(h, 300); CHECK(f >= prev); CHECK_NEAR(f + cylinder_fill(300 - h, 300), 1, 1e-5); prev = f; }
}
TEST(propane_percent_uses_the_tank_numbers) {
  PropaneTank t; t.diameter_mm = 300;
  CHECK_NEAR(propane_pct(cylinder_height(0.8f, 300), t), 100, 0.01);  // full = the legal 80 % fill
  CHECK_NEAR(propane_pct(150, t), 62.5, 0.01);                        // half the tank is 50 of 80
  CHECK_NEAR(propane_pct(0, t), 0, 0.01); CHECK_NEAR(propane_pct(290, t), 100, 0.01);
  t.empty_mm = 30; t.full_mm = 225;
  CHECK_NEAR(propane_pct(30, t), 0, 0.01); CHECK_NEAR(propane_pct(10, t), 0, 0.01); CHECK_NEAR(propane_pct(225, t), 100, 0.01);
  CHECK_NEAR(propane_pct(150, t), (0.5 - 0.052044) / (0.804499 - 0.052044) * 100, 0.02);
  for (int p = 0; p <= 100; p += 5) CHECK_NEAR(propane_pct(propane_height(p, t), t), p, 0.05);
  t.full_mm = 20; CHECK(std::isnan(propane_pct(150, t)));             // full below empty: no number beats a wrong one
  t.diameter_mm = 0; CHECK(std::isnan(propane_pct(150, t)));
}
TEST(show_propane_switch) {
  SavedPropane p; CHECK(!propane_on(p)); CHECK_EQ(p.amber, 25); CHECK_EQ(p.red, 10);  // nothing saved: off
  save_propane(p, 0xC8478CFACE01ull); CHECK(propane_on(p));           // on by default once saved
  p.amber = 30; p.red = 15; p.show = 0; CHECK(!propane_on(p));
  SavedPropane r; std::memcpy(&r, &p, sizeof p); r = sanitize(r);     // reboot
  CHECK(!propane_on(r)); CHECK(r.mac == p.mac); CHECK_EQ(r.amber, 30); CHECK_EQ(r.red, 15);
  r.show = 1; CHECK(propane_on(r)); CHECK(r.mac == p.mac);            // back on without picking again
  forget_propane(r); CHECK(!propane_on(r)); CHECK_EQ(r.amber, 30);    // the limits stay
  save_propane(r, 0); CHECK(!propane_on(r));
  SavedPropane bad; bad.version = 9; bad.mac = 5; CHECK(sanitize(bad).mac == 0);
  bad = SavedPropane{}; bad.mac = 0xFFFFFFFFFFFFull; bad.amber = 12; bad.red = 40; bad = sanitize(bad);
  CHECK(bad.mac == 0); CHECK(bad.red < bad.amber);
  uint8_t a = 25, b = 10;
  for (int i = 0; i < 20; i++) { step_low_pair(a, b, 1, +1); CHECK(b < a); }
  for (int i = 0; i < 20; i++) { step_low_pair(a, b, 0, -1); CHECK(b < a); }
  char n[20]; propane_name(0xC8478CFACE01ull, n, sizeof n); CHECK_STR(n, "Mopeka FACE01");
}
TEST(propane_sensor_readings) {
  PropaneTank t; PropaneSensor s; s.reset(1000);
  CHECK(s.state == PropaneState::Waiting); CHECK(std::isnan(s.live_pct()));
  s.level(150, t, 2000); CHECK(s.state == PropaneState::Ok); CHECK_NEAR(s.mm, 150, 1e-4);  // the first one shows at once
  for (uint32_t i = 0; i < 4; i++) s.level(150 + i, t, 3000 + i);
  s.level(5, t, 4000); CHECK(s.mm > 149); s.level(290, t, 5000); CHECK(s.mm < 154);         // bad echoes are ignored
  for (int i = 0; i < 3; i++) s.level(80, t, 6000); CHECK_NEAR(s.mm, 80, 1e-4);             // a real change comes through
  s.level(NAN, t, 7000); CHECK_NEAR(s.mm, 80, 1e-4);
  s.tick(6000 + kPropaneStaleMs - 1); CHECK(s.state == PropaneState::Ok);
  s.tick(6000 + kPropaneStaleMs); CHECK(s.state == PropaneState::NoReading); CHECK(std::isnan(s.live_pct())); CHECK(!s.heard);
  CHECK_NEAR(s.mm, 80, 1e-4);                                                                // still there for "last 23 %"
  s.tick(5000); CHECK(s.state == PropaneState::NoReading);                                   // and it stays after 49 days
  s.level(200, t, 9000000); CHECK_NEAR(s.mm, 200, 1e-4); CHECK(s.state == PropaneState::Ok); // a new tank: no old heights
  PropaneSensor q; q.reset(0); q.tick(kPropaneStaleMs); CHECK(q.state == PropaneState::NoReading);  // never heard
  CHECK_STR(quality_text(3), "Good"); CHECK_STR(quality_text(-1), "--"); CHECK_STR(quality_text(4), "--");
}
TEST(propane_warnings) {
  Settings s; Snapshot d = snap(80, -5); PropaneCheck p;
  CHECK(evaluate_warnings(d, s, Warnings{}, p).level == Level::Ok);   // no sensor, off or no reading
  p.pct = 26; CHECK(evaluate_warnings(d, s, Warnings{}, p).level == Level::Ok);
  p.pct = 25; Warnings w = evaluate_warnings(d, s, Warnings{}, p); CHECK(w.level == Level::Amber); CHECK(w.cause == Cause::PropaneLow);
  p.pct = 26.5f; w = evaluate_warnings(d, s, w, p); CHECK(w.level == Level::Amber);          // needs 27 to clear
  p.pct = 27.5f; w = evaluate_warnings(d, s, w, p); CHECK(w.level == Level::Ok);
  p.pct = 10; w = evaluate_warnings(d, s, w, p); CHECK(w.level == Level::Red);
  Snapshot low = snap(15, -5); w = evaluate_warnings(low, s, Warnings{}, p); CHECK(w.cause == Cause::PropaneLow);  // red beats amber
  low = snap(8, -5); w = evaluate_warnings(low, s, Warnings{}, p); CHECK(w.cause == Cause::SocLow);                // the battery comes first
  p.amber = 50; p.pct = 45; CHECK(evaluate_warnings(d, s, Warnings{}, p).level == Level::Amber);
}
TEST(knows_a_mopeka) {
  uint8_t d[10] = {0x03}; CHECK(is_mopeka(true, true, d, 10)); d[0] = 0x0C; CHECK(is_mopeka(true, true, d, 10));
  CHECK(!is_mopeka(false, true, d, 10)); CHECK(!is_mopeka(true, false, d, 10)); CHECK(!is_mopeka(true, true, d, 9));
  CHECK(!is_mopeka(true, true, nullptr, 0)); d[0] = 0x04; CHECK(!is_mopeka(true, true, d, 10));    // the top-down air model
}
TEST(propane_demo_scenes) {
  for (DemoScene s : {DemoScene::PropaneOk, DemoScene::PropaneLow, DemoScene::PropaneVeryLow})
    for (uint32_t t = 0; t < 24u * 3600000u; t += 600000) {
      PropaneCheck p; p.pct = demo_propane_pct(s, t);
      Level want = s == DemoScene::PropaneOk ? Level::Ok : s == DemoScene::PropaneLow ? Level::Amber : Level::Red;
      CHECK(evaluate_warnings(demo_snapshot(s, t), Settings{}, Warnings{}, p).level == want);
    }
  CHECK(std::isnan(demo_propane_pct(DemoScene::PropaneNone, 0))); CHECK(std::isnan(demo_propane_pct(DemoScene::Discharging, 0)));
  CHECK(is_propane_scene(DemoScene::PropaneOff)); CHECK(!is_propane_scene(DemoScene::NoConnection));
}

// --- gauge --------------------------------------------------------------------------
TEST(ring_lights_to_the_exact_level) {
  CHECK_NEAR(ring_fill(50, 0), 1, 1e-6); CHECK_NEAR(ring_fill(50, 27), 1, 1e-5); CHECK_NEAR(ring_fill(50, 28), 0, 1e-5);
  CHECK_NEAR(ring_fill(76, 42), 0.56, 1e-3);                   // last tick part lit
  CHECK_NEAR(ring_fill(100, kRingTicks - 1), 1, 1e-6); CHECK_NEAR(ring_fill(NAN, 0), 0, 1e-6);
}
TEST(pulse_follows_the_energy) {
  CHECK(pulse_speed(800) > pulse_speed(-100)); CHECK_NEAR(pulse_speed(1e6), 60, 1e-6); CHECK_NEAR(pulse_speed(NAN), 0, 1e-6);
  Pulse p; p.last_ms = 1000;
  p.update(1100, 50, 40);                                      // 5 ticks in
  CHECK_NEAR(p.glow(5, 40, false), 1, 1e-4);                   // charging: runs up from empty
  CHECK_NEAR(p.glow(34, 40, true), 1, 1e-4);                   // using: runs down from the level
  CHECK(p.glow(3, 40, false) > p.glow(1, 40, false)); CHECK_NEAR(p.glow(6, 40, false), 0, 1e-6);
  CHECK_NEAR(p.glow(45, 40, true), 0, 1e-6);                   // never past the level
  float at = p.pos; p.update(60000, 50, 40); CHECK(p.pos < at + 13);  // no jump after a long gap
  for (uint32_t t = 60080; t < 70000; t += 80) { p.update(t, 60, 40); CHECK(p.pos >= 0 && p.pos < 68); }
}
TEST(time_left_setting) {
  Settings s; CHECK_EQ(s.avg_min, 15);
  step_setting(s, SettingId::TimeAvg, 0, -1); CHECK_EQ(s.avg_min, 0);
  for (int i = 0; i < 20; i++) step_setting(s, SettingId::TimeAvg, 0, +1);
  CHECK_EQ(s.avg_min, 120);
  Settings old; old.version = 1; old.avg_min = 0; old.brightness = 60; old.soc_amber = 35;  // saved by the last build
  Settings r = sanitize(old); CHECK_EQ(r.avg_min, 15); CHECK_EQ(r.brightness, 60); CHECK_EQ(r.soc_amber, 35);
  Settings now; now.avg_min = 0; CHECK_EQ(sanitize(now).avg_min, 0);  // "now" is kept
  CHECK_EQ(time_left_target(49, r), 35); CHECK_EQ(time_left_target(35, r), 10); CHECK_EQ(time_left_target(10, r), 0);
  CHECK_EQ(time_left_target(NAN, r), 35);
}
static void use(History &h, uint32_t &t, float w, int mins) { for (int i = 0; i < mins * 60; i++, t += 1000) h.add(w, t); }
TEST(average_use_over_the_window) {
  History h; uint32_t t = 5000; CHECK(std::isnan(h.avg_use_w(15)));
  h.add(-120, t); CHECK_NEAR(h.avg_use_w(15), 120, 0.5);       // just started: what there is
  use(h, t, -120, 30); CHECK_NEAR(h.avg_use_w(15), 120, 0.5);
  use(h, t, -300, 1); CHECK_NEAR(h.avg_use_w(15), 132, 5);      // one minute of kettle barely moves it
  use(h, t, -300, 14); CHECK_NEAR(h.avg_use_w(15), 300, 1);     // all 15 minutes
  CHECK_NEAR(h.avg_use_w(60), 179, 3);                          // 31 min at 120, 15 at 300, nothing before that
  History f; t = 0; for (int i = 0; i < 6; i++) { use(f, t, -60, 5); use(f, t, 0, 5); }
  CHECK_NEAR(f.avg_use_w(60), 30, 3);                           // a fridge that cycles: rest counts
  use(f, t, 500, 10); CHECK_NEAR(f.avg_use_w(60), 30, 4);       // charging doesn't
  History c; t = 0; use(c, t, 500, 20); CHECK(std::isnan(c.avg_use_w(15)));
  float prev = NAN; History g; t = 0; use(g, t, -50, 20);       // slides without jumps
  for (int i = 0; i < 900; i++, t += 1000) {
    g.add(-250, t); float a = g.avg_use_w(15);
    if (i) CHECK(std::fabs(a - prev) < 1.5f);
    prev = a;
  }
}
TEST(history_averages_and_scrolls) {
  History h; CHECK_EQ(h.peak(), 0);
  h.add(-100, 1000); h.add(-200, 2000);
  CHECK_EQ(h.watts[kHistoryBars - 1], -150);
  h.add(NAN, 3000); CHECK_EQ(h.watts[kHistoryBars - 1], -150);
  h.add(300, 1000 + kHistoryBarMs);                            // next bar
  CHECK_EQ(h.watts[kHistoryBars - 1], 300); CHECK_EQ(h.watts[kHistoryBars - 2], -150); CHECK_EQ(h.peak(), 300);
  h.add(50, 1000 + 4 * kHistoryBarMs);                         // a gap stays empty
  CHECK_EQ(h.watts[kHistoryBars - 2], kNoReading); CHECK_EQ(h.watts[kHistoryBars - 4], 300);
  h.add(50, 1000 + 500 * kHistoryBarMs);                       // hours without data: all gone
  CHECK_EQ(h.watts[kHistoryBars - 2], kNoReading); CHECK_EQ(h.peak(), 50);
  History w; w.add(-10, 0xFFFFFF00u); w.add(-30, 0x00000100u); // the clock rolls over after 49 days
  CHECK_EQ(w.watts[kHistoryBars - 1], -20);
  CHECK_EQ(history_bar_h(kNoReading, 100, 50), 0); CHECK_EQ(history_bar_h(0, 100, 50), 2);
  CHECK_EQ(history_bar_h(-100, 100, 50), 50); CHECK_EQ(history_bar_h(30, 30, 60), 30);  // small loads aren't blown up
}
TEST(cells_zoom_around_the_average) {
  Snapshot d; d.cell_count = 4; float v[4] = {3.295f, 3.294f, 3.295f, 3.293f};
  for (int i = 0; i < 4; i++) d.cells[i] = v[i];
  CellStats cs = cell_stats(d);
  CHECK_NEAR(cell_window_mv(cs), 30, 1e-6); CHECK_NEAR(cell_level(cs.avg, cs), 0.5, 1e-4);
  CHECK(cell_level(3.293f, cs) > 0.45f);                       // 2 mV apart looks level
  d.cells[1] = 3.20f; cs = cell_stats(d);
  CHECK(cell_window_mv(cs) > 80); CHECK(cell_level(3.20f, cs) > 0.05f && cell_level(3.20f, cs) < 0.15f);
  CHECK_NEAR(cell_level(NAN, cs), 0, 1e-6);
}

// --- link ------------------------------------------------------------------------------
TEST(link_grace_and_no_connection) {
  Link l; uint32_t boot = 1000;
  CHECK(l.connecting(5000, boot)); CHECK(l.fresh(5000, boot));
  CHECK(!l.fresh(31001, boot));                  // nothing for 30 s after boot
  l.note_data(40000);
  CHECK(l.fresh(69999, boot)); CHECK(!l.fresh(70000, boot));
  CHECK_EQ(l.age_s(160000), 120u);
  char b[16]; age_text(120, b, sizeof b); CHECK_STR(b, "2 min ago");
}
TEST(link_app_pause_countdown) {
  Link l; l.note_data(0);
  l.start_pause(1000);
  CHECK(l.paused); CHECK_EQ(l.pause_left_s(1000), 300u); CHECK_EQ(l.pause_left_s(1500), 300u);
  char b[8]; mmss(l.pause_left_s(2000), b, sizeof b); CHECK_STR(b, "4:59");
  CHECK(!l.tick_pause(300999));
  CHECK(l.tick_pause(301000));                    // ends exactly once
  CHECK(!l.paused); CHECK(!l.tick_pause(301001));
  CHECK(l.fresh(320000, 0));                      // fresh grace while it reconnects
  l.start_pause(400000); l.cancel_pause(410000); CHECK(!l.paused);
}

// --- ui timers -----------------------------------------------------------------------------
TEST(ui_dim_and_wake) {
  Settings s; Ui u;
  u.on_touch(0);
  u.tick(119999, s, false, false); CHECK(!u.dimmed);
  u.tick(120000, s, false, false); CHECK(u.dimmed);
  CHECK_EQ(u.backlight_pct(s), 20);
  CHECK(u.on_touch(121000));                      // first tap only wakes
  CHECK(!u.dimmed); CHECK_EQ(u.backlight_pct(s), 80);
  CHECK(!u.on_touch(122000));                     // second tap acts
  u.tick(400000, s, true, false); CHECK(!u.dimmed);  // warnings stay bright
  s.dim_s = 0; Ui n; n.tick(10000000, s, false, false); CHECK(!n.dimmed);  // never dim
}
TEST(ui_return_to_main) {
  Settings s; Ui u;
  u.open(Page::Cells, 0);
  u.tick(29999, s, false, false); CHECK(u.page == Page::Cells);
  u.tick(30000, s, false, false); CHECK(u.page == Page::Main);
  u.open(Page::Settings, 40000);
  u.tick(90000, s, false, true); CHECK(u.page == Page::Settings);  // not while editing a value
  s.return_s = 0; u.tick(900000, s, false, false); CHECK(u.page == Page::Settings);
}

// --- screens ------------------------------------------------------------------------------
TEST(screen_choice) {
  Warnings ok, amber; amber.level = Level::Amber;
  CHECK(pick_screen(true, false, Flow::Discharging, ok) == Screen::Discharging);
  CHECK(pick_screen(true, false, Flow::Resting, ok) == Screen::Discharging);
  CHECK(pick_screen(true, false, Flow::Charging, ok) == Screen::Charging);
  CHECK(pick_screen(true, false, Flow::Full, ok) == Screen::Full);
  CHECK(pick_screen(true, false, Flow::Charging, amber) == Screen::Warning);
  CHECK(pick_screen(false, false, Flow::Charging, amber) == Screen::NoConnection);
  CHECK(pick_screen(false, true, Flow::Charging, amber) == Screen::Paused);
}

// --- finding the BMS, and its MAC -------------------------------------------------------------
static Bms who(const char *name, bool jbd = false, bool ffe0 = false, bool jk = false) {
  Advert a; a.name = name; a.jbd_service = jbd; a.jk_service = ffe0; a.jk_company = jk;
  return identify_bms(a);
}
TEST(tells_the_brands_apart) {
  CHECK(who("DP04S007L4S200A", true) == Bms::JBD);             // what the camper battery sends
  CHECK(who("", true) == Bms::JBD); CHECK(who(nullptr, true) == Bms::JBD); CHECK(who("xiaoxiang BMS") == Bms::JBD);
  CHECK(who("JK_B2A8S20P") == Bms::JK); CHECK(who("jk-pb2a16s") == Bms::JK); CHECK(who("My battery", false, true, true) == Bms::JK);
  CHECK(who("DL-40A1B2C3D4E5") == Bms::Daly);
  // Not a BMS: things heard around the camper, and bare 0xFFE0 modules.
  for (const char *n : {"Govee_H5151_3E27", "Galaxy Watch4 (7BYL)", "ResMed 833352", "vLinker MC-IOS", "BT Speaker", "JKL", "J", ""})
    CHECK(who(n) == Bms::Unknown);
  CHECK(who("HMSoft", false, true) == Bms::Unknown); CHECK(who(nullptr) == Bms::Unknown);
  for (Bms b : {Bms::JBD, Bms::JK, Bms::Daly}) CHECK(bms_from_name(bms_name(b)) == b);
  CHECK(bms_from_name("ANT") == Bms::Unknown); CHECK(bms_from_name(nullptr) == Bms::Unknown);
}
TEST(jk_layout_from_its_software) {
  CHECK_EQ(jk_cell_layout("11.26"), 32); CHECK_EQ(jk_cell_layout("15.41"), 32); CHECK_EQ(jk_cell_layout("10.07"), 24);
  CHECK_EQ(jk_cell_layout("V10.2"), 24); CHECK_EQ(jk_cell_layout(""), 0); CHECK_EQ(jk_cell_layout(nullptr), 0);
}
TEST(alarms_keep_only_real_faults) {
  char o[64];
  alarm_text("Charging under temperature", o, sizeof o); CHECK_STR(o, "Charging under temperature");
  alarm_text("Cell overvoltage;Short circuit", o, sizeof o); CHECK_STR(o, "Cell overvoltage; Short circuit");
  alarm_text("Warning: SOC too low", o, sizeof o); CHECK_STR(o, "");
  alarm_text("Warning: SOC too low;Critical: Cell voltage too low", o, sizeof o); CHECK_STR(o, "Cell voltage too low");
  alarm_text("Offline", o, sizeof o); CHECK_STR(o, ""); alarm_text("", o, sizeof o); CHECK_STR(o, ""); alarm_text(nullptr, o, sizeof o); CHECK_STR(o, "");
  char s[12]; alarm_text("Cell overvoltage;Short circuit", s, sizeof s); CHECK(std::strlen(s) < sizeof s);
}
TEST(capacity_when_the_bms_does_not_send_it) {
  Snapshot d; CHECK_NEAR(capacity_or_default(d), 320, 1e-3);
  d.remaining_ah = 50; d.soc = 50; CHECK_NEAR(capacity_or_default(d), 100, 1e-3);   // Daly
  d.soc = 3; d.remaining_ah = 3; CHECK_NEAR(capacity_or_default(d), 320, 1e-3);     // too low to trust
  d.capacity_ah = 280; CHECK_NEAR(capacity_or_default(d), 280, 1e-3);
}
TEST(mac_parse_and_format) {
  CHECK(parse_mac("C8:47:80:12:34:56") == 0xC84780123456ull);
  CHECK(parse_mac("c8-47-80-12-34-56") == 0xC84780123456ull);
  CHECK(parse_mac("C8:47:80:12:34") == 0);
  CHECK(parse_mac("C8:47:80:12:34:56:78") == 0);
  CHECK(parse_mac("ZZ:47:80:12:34:56") == 0);
  char b[18]; format_mac(0x0A0B0C0D0E0Full, b); CHECK_STR(b, "0A:0B:0C:0D:0E:0F");
  CHECK(is_placeholder_mac(parse_mac("00:00:00:00:00:00")));
}
TEST(no_battery_saved_boots_into_picker) {
  SavedBatteries none;
  CHECK(boot_into_picker(none, 0, false));
  CHECK(!boot_into_picker(none, 0, true));                     // demo mode works without a battery
  CHECK(!boot_into_picker(none, 0xC84780123456ull, false));    // optional MAC from the YAML
  SavedBatteries one; save_battery(one, 0xAA, "JK_B2A8S20P", Bms::JBD);
  CHECK(!boot_into_picker(one, 0, false));
}
TEST(save_and_forget_battery) {
  SavedBatteries b; uint64_t yaml = 0xC84780000001ull;
  CHECK(!has_battery(b));
  CHECK(mac_to_use(b, yaml) == yaml);
  CHECK(mac_to_use(b, 0) == 0);
  CHECK(!save_battery(b, 0, "x", Bms::JBD));             // placeholder can't be saved
  CHECK(save_battery(b, 0xAA, "DP04S007L4S200A", Bms::JBD));
  CHECK(!save_battery(b, 0xAB, "x", Bms::Unknown));
  CHECK(has_battery(b)); CHECK_EQ(b.count, 1);
  CHECK(mac_to_use(b, yaml) == 0xAA);                          // saved beats the YAML default
  CHECK_STR(b.items[0].name, "DP04S007L4S200A");
  CHECK(save_battery(b, 0xBB, "a very long bluetooth name", Bms::JBD));  // replaces
  CHECK_EQ(b.count, 1); CHECK(b.items[0].mac == 0xBB); CHECK_EQ(std::strlen(b.items[0].name), 17u);
  forget_battery(b);
  CHECK(!has_battery(b)); CHECK(mac_to_use(b, 0) == 0);
}
TEST(saved_battery_survives_a_reboot) {
  // What the firmware writes to flash is the raw struct; read it back byte for byte.
  SavedBatteries b; save_battery(b, 0xC84780123456ull, "JK_PB2A16S", Bms::JBD);
  unsigned char flash[sizeof(SavedBatteries)];
  std::memcpy(flash, &b, sizeof b);
  SavedBatteries r; std::memcpy(&r, flash, sizeof r);
  r = sanitize(r);
  CHECK(has_battery(r)); CHECK(r.items[0].mac == 0xC84780123456ull);
  // Blank or damaged flash reads as "nothing saved", not as a bogus battery.
  SavedBatteries blank; std::memset(&blank, 0xFF, sizeof blank);
  CHECK(!has_battery(sanitize(blank)));
  SavedBatteries zero; std::memset(&zero, 0, sizeof zero);
  CHECK(!has_battery(sanitize(zero)));
  CHECK(r.items[0].kind == Bms::JBD);
  SavedBatteries v2 = b; v2.version = 2; v2.items[0].kind = Bms::Unknown;  // saved before brands existed
  CHECK(has_battery(sanitize(v2))); CHECK(sanitize(v2).items[0].kind == Bms::JBD);
  SavedBatteries wrong = b; wrong.items[0].kind = (Bms) 77; CHECK(!has_battery(sanitize(wrong)));
  SavedBatteries old = b; old.version = 1;
  CHECK(!has_battery(sanitize(old)));
  SavedBatteries odd = b; odd.items[0].mac = 0;
  CHECK(!has_battery(sanitize(odd)));
  // Settings do the same.
  Settings s; s.brightness = 50; unsigned char f2[sizeof(Settings)]; std::memcpy(f2, &s, sizeof s);
  Settings t; std::memcpy(&t, f2, sizeof t); CHECK_EQ(sanitize(t).brightness, 50);
  std::memset(&t, 0xFF, sizeof t); CHECK_EQ(sanitize(t).brightness, 80);  // blank flash -> defaults
}
TEST(picker_lists_strongest_first_and_forgets_old) {
  Picker p;
  p.heard(0xA, "JK-A", -80, Bms::JBD, 0);
  p.heard(0xB, "JK-B", -55, Bms::JBD, 100);
  p.heard(0xC, "", -70, Bms::JBD, 200);
  CHECK_EQ(p.count, 3);
  CHECK(p.items[0].mac == 0xB); CHECK(p.items[1].mac == 0xC); CHECK(p.items[2].mac == 0xA);
  p.heard(0xA, "", -50, Bms::JBD, 300);                                  // moved closer, name kept
  CHECK(p.items[0].mac == 0xA); CHECK_STR(p.items[0].name, "JK-A");
  CHECK_EQ(p.count, 3);
  p.previewing = 0xC;
  p.expire(20250);                                             // B not heard for 20.15 s
  CHECK_EQ(p.count, 2); CHECK(p.find(0xB) == nullptr);
  CHECK(p.find(0xC) != nullptr);                               // kept while previewing
  for (uint64_t m = 0x10; m < 0x20; m++) p.heard(m, "", -90, Bms::JBD, 21000);
  CHECK_EQ(p.count, kPickerMax);
  p.heard(0x99, "", -40, Bms::JBD, 21000);                               // stronger one still gets in
  CHECK(p.items[0].mac == 0x99);
  CHECK_EQ(signal_bars(-55), 4); CHECK_EQ(signal_bars(-75), 2); CHECK_EQ(signal_bars(-95), 0);
  p.clear(); CHECK_EQ(p.count, 0);
}

// --- demo mode: each situation lands on the right screen, and stays there -------------
static Screen run_demo(DemoScene sc, uint32_t from_ms, uint32_t to_ms, Warnings *last_w = nullptr, bool *changed = nullptr) {
  Settings s; Warnings w; Flow flow = Flow::Resting;
  Screen first = Screen::Discharging, cur = first; bool init = false;
  for (uint32_t t = from_ms; t <= to_ms; t += 500) {
    Snapshot d = demo_snapshot(sc, t);
    flow = classify_flow(d, flow);
    w = evaluate_warnings(d, s, w);
    cur = pick_screen(d.valid, false, flow, w);
    if (!init) { first = cur; init = true; }
    else if (cur != first && changed) *changed = true;
  }
  if (last_w) *last_w = w;
  return cur;
}
TEST(demo_each_situation_lands_on_its_screen) {
  Warnings w;
  CHECK(run_demo(DemoScene::Discharging, 0, 60000) == Screen::Discharging);
  CHECK(run_demo(DemoScene::Resting, 0, 60000) == Screen::Discharging);   // resting shares the main screen
  CHECK(run_demo(DemoScene::Charging, 0, 60000) == Screen::Charging);
  CHECK(run_demo(DemoScene::Full, 0, 60000) == Screen::Full);
  CHECK(run_demo(DemoScene::Low, 0, 60000, &w) == Screen::Warning); CHECK(w.level == Level::Amber); CHECK(w.cause == Cause::SocLow);
  CHECK(run_demo(DemoScene::VeryLow, 0, 60000, &w) == Screen::Warning); CHECK(w.level == Level::Red); CHECK(w.cause == Cause::SocLow);
  CHECK(run_demo(DemoScene::Cold, 0, 60000, &w) == Screen::Warning); CHECK(w.cause == Cause::TooCold);
  CHECK(run_demo(DemoScene::CellsUneven, 0, 60000, &w) == Screen::Warning); CHECK(w.cause == Cause::CellGap);
  CHECK(run_demo(DemoScene::NoConnection, 0, 60000) == Screen::NoConnection);
}
TEST(demo_never_moves_on_by_itself) {
  // A whole day in every situation: the screen it opens on is the screen it stays on.
  for (int i = 0; i < (int) DemoScene::Count; i++) {
    bool changed = false;
    run_demo((DemoScene) i, 0, 24u * 3600u * 1000u, nullptr, &changed);
    CHECK(!changed);
  }
}
TEST(demo_numbers_drift_like_a_battery) {
  Snapshot a = demo_snapshot(DemoScene::Discharging, 0), b = demo_snapshot(DemoScene::Discharging, 600000);
  CHECK(b.soc < a.soc);                                        // drains
  CHECK(demo_snapshot(DemoScene::Discharging, 10u * 3600000u).soc >= 40);  // then holds
  Snapshot c = demo_snapshot(DemoScene::Charging, 0), e = demo_snapshot(DemoScene::Charging, 600000);
  CHECK(e.soc > c.soc); CHECK(demo_snapshot(DemoScene::Charging, 10u * 3600000u).soc <= 98);
  bool varied = false;
  for (uint32_t t = 0; t < 20000; t += 1000) varied |= std::fabs(demo_snapshot(DemoScene::Discharging, t).current - a.current) > 0.2f;
  CHECK(varied);                                               // the draw wobbles
  CHECK_NEAR(a.voltage, a.cells[0] + a.cells[1] + a.cells[2] + a.cells[3], 1e-5);
  CHECK(!demo_snapshot(DemoScene::NoConnection, 0).valid);
  CHECK_STR(demo_scene_name(DemoScene::Full), "Full");
}

// --- level --------------------------------------------------------------------------
// The sensor as the case guide mounts it: flat on the floor, chip up, +X toward the screen's right.
static const Vec3 kRight{1, 0, 0}, kUp{0, 0, 1};
// What the accelerometer reads when the camper is tipped: right end up by r degrees (about
// the screen's out axis) and near end up by n degrees (about the screen's right axis).
static Vec3 reading(float right_up_deg, float near_up_deg) {
  float r = right_up_deg / 57.29578f, nn = near_up_deg / 57.29578f;
  // up tips away from the raised end: toward -X for right up; toward -out for near up.
  // out = right x up = (1,0,0)x(0,0,1) = (0,-1,0), so -out = +Y.
  Vec3 v{-std::sin(r), std::sin(nn), 0};
  v.z = std::sqrt(1 - v.x * v.x - v.y * v.y);
  return v;
}
TEST(level_flat_reads_zero) {
  LevelCal c;
  Tilt t = level_tilt({0, 0, 1}, c, kRight, kUp);
  CHECK_NEAR(t.side, 0, 0.01); CHECK_NEAR(t.fore, 0, 0.01);
}
TEST(level_facing_rear_maps_right_to_passenger) {
  LevelCal c; c.facing = (uint8_t) Facing::Rear;   // on the front wall, you look forward
  Tilt t = level_tilt(reading(2, 0), c, kRight, kUp);
  CHECK_NEAR(t.side, 2, 0.05); CHECK_NEAR(t.fore, 0, 0.05);   // right = passenger, up 2
  t = level_tilt(reading(0, 1.5f), c, kRight, kUp);
  CHECK_NEAR(t.fore, -1.5f, 0.05);                            // near end = back end, up: front low
}
TEST(level_each_facing) {
  LevelCal c;
  c.facing = (uint8_t) Facing::Front;      // on the back wall: your right is the driver side
  Tilt t = level_tilt(reading(2, 1), c, kRight, kUp);
  CHECK_NEAR(t.side, -2, 0.05); CHECK_NEAR(t.fore, 1, 0.05);
  c.facing = (uint8_t) Facing::Driver;     // on the passenger wall, you look toward it: right = back
  t = level_tilt(reading(2, 1), c, kRight, kUp);
  CHECK_NEAR(t.fore, -2, 0.05); CHECK_NEAR(t.side, -1, 0.05);  // near end is the driver side
  c.facing = (uint8_t) Facing::Passenger;  // on the driver wall: right = front
  t = level_tilt(reading(2, 1), c, kRight, kUp);
  CHECK_NEAR(t.fore, 2, 0.05); CHECK_NEAR(t.side, 1, 0.05);
}
TEST(level_set_level_zeroes_a_crooked_mount) {
  LevelCal c;
  Vec3 crooked = reading(3, -2);           // case hung crooked on a camper that is level
  Tilt t = level_tilt(crooked, c, kRight, kUp);
  CHECK(std::fabs(t.side) > 2);
  CHECK(steady_reading(crooked));
  set_level(c, crooked);
  t = level_tilt(crooked, c, kRight, kUp);
  CHECK_NEAR(t.side, 0, 0.01); CHECK_NEAR(t.fore, 0, 0.01);
  // raise the right end 1 more degree: reads about 1
  Tilt t2 = level_tilt(reading(4, -2), c, kRight, kUp);
  CHECK_NEAR(t2.side, 1, 0.1); CHECK_NEAR(t2.fore, 0, 0.1);
}
TEST(level_set_level_refuses_a_moving_reading) {
  CHECK(!steady_reading({0, 0, 1.4f})); CHECK(!steady_reading({0, 0, 0.5f})); CHECK(!steady_reading({}));
  CHECK(steady_reading({0.1f, 0, 0.99f}));
}
TEST(level_saved_cal_is_checked) {
  LevelCal c; c.version = 7; c.set = 1;
  CHECK_EQ(sanitize(c).set, 0);
  c = LevelCal{}; c.facing = 9; c.set = 1; c.up[0] = 0; c.up[1] = 0; c.up[2] = 1.02f;
  LevelCal s = sanitize(c);
  CHECK_EQ(s.facing, 0); CHECK_EQ(s.set, 1); CHECK_NEAR(s.up[2], 1, 1e-5);
  c.up[2] = 0; CHECK_EQ(sanitize(c).set, 0);   // nonsense direction: not set
  c.up[2] = NAN; CHECK_EQ(sanitize(c).set, 0);
}
TEST(level_words_say_which_side_to_raise) {
  char a[32];
  tilt_text(0.2f, true, a, sizeof(a)); CHECK_STR(a, "Level");
  tilt_text(1.2f, true, a, sizeof(a)); CHECK_STR(a, "Raise driver side");     // passenger high
  tilt_text(-1.2f, true, a, sizeof(a)); CHECK_STR(a, "Raise passenger side");
  tilt_text(0.8f, false, a, sizeof(a)); CHECK_STR(a, "Raise back");           // front high
  tilt_text(-0.8f, false, a, sizeof(a)); CHECK_STR(a, "Raise front");
  tilt_deg_text(-1.24f, a, sizeof(a)); CHECK_STR(a, "1.2\xC2\xB0");
  tilt_deg_text(12.4f, a, sizeof(a)); CHECK_STR(a, "12\xC2\xB0");
}
TEST(level_filter_settles) {
  LevelFilter f;
  f.add({0, 0, 1}); CHECK_NEAR(f.v.z, 1, 1e-6);
  for (int i = 0; i < 30; i++) f.add({0.1f, 0, 1});
  CHECK_NEAR(f.v.x, 0.1, 0.001);
}
TEST(level_facing_cycles) {
  CHECK(next_facing(Facing::Passenger) == Facing::Rear);
  CHECK_STR(facing_name(Facing::Driver), "Driver side");
}

TEST(level_page_stays_awake_and_put) {
  Settings s; Ui u;
  u.open(Page::Level, 0);
  u.tick(10 * 60 * 1000, s, false, false);
  CHECK(u.page == Page::Level); CHECK(!u.dimmed);
  u.open(Page::Cells, 0);
  u.tick(10 * 60 * 1000, s, false, false);
  CHECK(u.page == Page::Main); CHECK(u.dimmed);
}

TEST(level_inches_to_raise) {
  // default truck: 68.3 in rear track, 158.9 in wheelbase
  CHECK_NEAR(raise_in(1.0f, 68.3f), 1.19, 0.01);
  CHECK_NEAR(raise_in(-1.0f, 68.3f), 1.19, 0.01);       // same either way
  CHECK_NEAR(raise_in(0.5f, 158.9f), 1.39, 0.01);
  char a[16];
  raise_text(1.0f, 68.3f, a, sizeof(a)); CHECK_STR(a, "1");     // 1.19 in
  raise_text(2.0f, 68.3f, a, sizeof(a)); CHECK_STR(a, "2");     // 2.39 in
  raise_text(3.0f, 68.3f, a, sizeof(a)); CHECK_STR(a, "4");     // 3.58 in rounds up
  raise_text(0.35f, 68.3f, a, sizeof(a)); CHECK_STR(a, "1");    // 0.42 in: not level, so not 0
  raise_text(0.2f, 68.3f, a, sizeof(a)); CHECK_STR(a, "0");     // counts as level
  CHECK_STR(raise_text(1.0f, 68.3f, a, sizeof(a)), "in");
  raise_text(4.0f, 158.9f, a, sizeof(a)); CHECK_STR(a, "11");   // 11.1 in
  // 12 in and over in feet and inches, with no unit after
  CHECK_STR(raise_text(5.0f, 158.9f, a, sizeof(a)), ""); CHECK_STR(a, "1' 2\"");  // 13.9 in
  raise_text(6.46f, 158.9f, a, sizeof(a)); CHECK_STR(a, "1' 6\"");  // 18.0 in
  raise_text(4.3f, 158.9f, a, sizeof(a)); CHECK_STR(a, "1' 0\"");   // 11.95 rounds to 12
  raise_text(8.6f, 158.9f, a, sizeof(a)); CHECK_STR(a, "2' 0\"");   // 24.0 in
  // too steep to block, and never a negative height (tan of 152 degrees is negative)
  CHECK_STR(raise_text(10.5f, 158.9f, a, sizeof(a)), ""); CHECK_STR(a, "--");
  raise_text(152.0f, 68.3f, a, sizeof(a)); CHECK_STR(a, "--");
  raise_text(-126.0f, 158.9f, a, sizeof(a)); CHECK_STR(a, "--");
  char w[32];
  tilt_text(152.0f, true, w, sizeof(w)); CHECK_STR(w, "Too steep");
  tilt_text(9.9f, true, w, sizeof(w)); CHECK_STR(w, "Raise driver side");
}

int main() {
  for (auto &t : tests()) {
    int before = g_fail;
    t.second();
    std::printf("%s %s\n", g_fail == before ? "ok  " : "FAIL", t.first);
  }
  std::printf("\n%zu tests, %d checks, %d failed\n", tests().size(), g_checks, g_fail);
  return g_fail ? 1 : 0;
}
