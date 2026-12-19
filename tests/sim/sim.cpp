// Host simulator for the battery display UI.
// Builds the real screens from firmware/include/bms_ui.h against LVGL 9.6 on the PC,
// drives them with simulated taps, checks behaviour, and writes a screenshot of each screen.
// Run: make -C tests/sim   (needs an LVGL v9.6.0 checkout, see Makefile)
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <functional>
#include <map>
#include "lvgl.h"
#include "esphome/core/hal.h"
#include "esphome/core/preferences.h"
#define private public   // test harness only: lets the checks look inside the App
#include "bms_ui.h"
#undef private

namespace esphome {
uint32_t g_sim_ms = 1000;
SimFlash g_sim_flash;
static ESPPreferences g_prefs;
ESPPreferences *global_preferences = &g_prefs;
}  // namespace esphome

using esphome::g_sim_ms;
static uint16_t fb[480 * 320];
static int touch_x = 0, touch_y = 0;
static bool touch_down = false;
static int fails = 0, checks = 0;
static uint64_t last_connect = 1234, last_propane = 1234;
static float last_backlight = -1;
static bmsd::Bms last_kind = bmsd::Bms::Unknown;
static std::string outdir = "shots";

#define CHECK(c) do { checks++; if (!(c)) { fails++; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static void flush_cb(lv_display_t *disp, const lv_area_t *a, uint8_t *px) {
  auto *p = (uint16_t *) px;
  for (int y = a->y1; y <= a->y2; y++)
    for (int x = a->x1; x <= a->x2; x++) fb[y * 480 + x] = *p++;
  lv_display_flush_ready(disp);
}
static void touch_cb(lv_indev_t *, lv_indev_data_t *d) {
  d->point.x = touch_x; d->point.y = touch_y;
  d->state = touch_down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}
static uint32_t tick_cb() { return g_sim_ms; }

// The simulator draws with the complete fonts, but the firmware only carries the characters
// listed in battery-display.yaml. Check every label against that list.
static std::map<const lv_font_t *, std::set<std::string>> font_chars;
static std::set<std::string> missing_chars;
static std::vector<std::string> split_chars(const std::string &t) {
  std::vector<std::string> out;
  for (char c : t) {
    if ((c & 0xC0) == 0x80 && !out.empty()) out.back() += c;
    else out.emplace_back(1, c);
  }
  return out;
}
static void check_chars(lv_obj_t *o) {
  if (lv_obj_is_hidden(o)) return;
  if (lv_obj_check_type(o, &lv_label_class)) {
    auto it = font_chars.find(lv_obj_get_style_text_font(o, LV_PART_MAIN));
    if (it != font_chars.end())
      for (const auto &c : split_chars(lv_label_get_text(o)))
        if (c != "\n" && !it->second.count(c)) missing_chars.insert("'" + c + "' in \"" + lv_label_get_text(o) + "\"");
  }
  for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) check_chars(lv_obj_get_child(o, i));
}
// The character list of each font id in the YAML; "*ascii" repeats the one marked "&ascii".
static std::map<std::string, std::set<std::string>> yaml_chars() {
  std::map<std::string, std::set<std::string>> out;
  std::set<std::string> ascii;
  std::ifstream in("../../firmware/battery-display.yaml");
  std::string line, id;
  while (std::getline(in, line)) {
    size_t at = line.find(" id: f_");
    if (at != std::string::npos) id = line.substr(at + 5);
    at = line.find("glyphs:");
    if (at == std::string::npos) continue;
    std::string t;
    bool quoted = false;
    for (size_t i = at; i < line.size(); i++) {
      if (line[i] == '\\' && quoted) t += line[++i];
      else if (line[i] == '"') quoted = !quoted;
      else if (quoted) t += line[i];
    }
    std::set<std::string> set;
    for (const auto &c : split_chars(t)) set.insert(c);
    if (line.find("&ascii") != std::string::npos) ascii = set;
    out[id] = line.find("*ascii") != std::string::npos ? ascii : set;
  }
  return out;
}

// Advance time, running the LVGL timers and the app loop (80 ms in the firmware).
static void run(uint32_t ms) {
  for (uint32_t t = 0; t < ms; t += 20) {
    g_sim_ms += 20;
    if (g_sim_ms % 80 == 0) bmsd::app().loop();
    lv_timer_handler();
  }
  check_chars(lv_screen_active());
  check_chars(lv_layer_top());
}
static void tap(int x, int y) {
  touch_x = x; touch_y = y; touch_down = true; run(100);
  touch_down = false; run(200);
}
// Tap a Settings row, turning the page first if it's on the other one.
static void set_row(int row) {
  auto &a = bmsd::app();
  int page, x, y;
  bmsd::App::setting_xy_(row, page, x, y);
  if (a.set_page_ != page) {
    int px, py;
    bmsd::App::slot_xy_(1, 4, px, py);
    tap(px + 100, py + 20);
    CHECK(a.set_page_ == page);
  }
  tap(x + 100, y + 20);
}
static void shot(const char *name) {
  lv_obj_invalidate(lv_screen_active());
  lv_refr_now(nullptr);
  std::string path = outdir + "/" + name + ".ppm";
  FILE *f = std::fopen(path.c_str(), "wb");
  std::fprintf(f, "P6\n480 320\n255\n");
  for (int i = 0; i < 480 * 320; i++) {
    uint16_t v = fb[i];
    unsigned char rgb[3] = {(unsigned char) (((v >> 11) & 31) * 255 / 31), (unsigned char) (((v >> 5) & 63) * 255 / 63),
                            (unsigned char) ((v & 31) * 255 / 31)};
    std::fwrite(rgb, 1, 3, f);
  }
  std::fclose(f);
}
static std::vector<uint8_t> slurp(const char *p) {
  FILE *f = std::fopen(p, "rb");
  if (!f) { std::printf("missing font %s\n", p); std::exit(2); }
  std::vector<uint8_t> v;
  int c;
  while ((c = std::fgetc(f)) != EOF) v.push_back((uint8_t) c);
  std::fclose(f);
  return v;
}
static std::map<std::string, std::vector<uint8_t>> font_files;
static const lv_font_t *ttf(const std::string &file, int px) {
  auto &v = font_files[file];
  if (v.empty()) v = slurp(("../../firmware/fonts/" + file).c_str());
  return lv_tiny_ttf_create_data(v.data(), v.size(), px);
}

static bmsd::Fonts fonts() {
  bmsd::Fonts f;
  f.b112 = ttf("InterDisplay-Bold.otf", 112); f.b84 = ttf("InterDisplay-Bold.otf", 84);
  f.b48 = ttf("InterDisplay-Bold.otf", 48); f.b34 = ttf("InterDisplay-Bold.otf", 34);
  f.b28 = ttf("InterDisplay-Bold.otf", 28); f.b20 = ttf("InterDisplay-Bold.otf", 20);
  f.m16 = ttf("Inter-Medium.otf", 16);
  f.sb12 = ttf("Inter-SemiBold.otf", 12); f.sb13 = ttf("Inter-SemiBold.otf", 13);
  f.sb17 = ttf("Inter-SemiBold.otf", 17);
  auto y = yaml_chars();
  font_chars = {{f.b112, y["f_b112"]}, {f.b84, y["f_b84"]}, {f.b48, y["f_b48"]}, {f.b34, y["f_b34"]}, {f.b28, y["f_b28"]},
                {f.b20, y["f_b20"]}, {f.m16, y["f_m16"]}, {f.sb12, y["f_sb12"]}, {f.sb13, y["f_sb13"]}, {f.sb17, y["f_sb17"]}};
  for (auto &p : font_chars) CHECK(!p.second.empty());
  f.icon16 = &lv_font_montserrat_16; f.icon28 = &lv_font_montserrat_28;
  return f;
}

// A fresh boot: clears the screen and builds a new App in place (flash is kept).
static void boot(const char *mac = "00:00:00:00:00:00") {
  lv_obj_clean(lv_screen_active());
  lv_obj_clean(lv_layer_top());
  auto &a = bmsd::app();
  a.~App();
  new (&a) bmsd::App();
  a.hooks.backlight = [](float v) { last_backlight = v; };
  a.hooks.connect = [](uint64_t m, bmsd::Bms k) { last_connect = m; last_kind = k; };
  a.hooks.propane = [](uint64_t m) { last_propane = m; };
  a.setup(fonts(), mac, "JBD");
  run(200);
}
// A tap on a dimmed screen only wakes it, so wake first when needed.
static void wake() { if (last_backlight < 0.5f) tap(240, 300); }
static bool visible(lv_obj_t *o) { return o && !lv_obj_is_hidden(o); }

// Readings go in exactly as the firmware's YAML sends them, through put...().
static void feed_real(float soc, float amps, float cell_mv_low, float cell_mv_high, float temp_c) {
  auto &a = bmsd::app();
  using S = bmsd::Snapshot;
  auto k = a.connected_kind_;
  a.put(k, &S::soc, soc); a.put(k, &S::current, amps); a.put(k, &S::power, amps * 13.2f);
  a.put(k, &S::capacity_ah, 320); a.put(k, &S::remaining_ah, 320 * soc / 100);
  a.put(k, &S::temp1_c, temp_c); a.put(k, &S::temp2_c, temp_c); a.put(k, &S::mosfet_c, temp_c + 2);
  for (int i = 0; i < 4; i++)
    a.put_cell(k, i, (i == 0 ? cell_mv_low : (i == 3 ? cell_mv_high : (cell_mv_low + cell_mv_high) / 2)) / 1000.0f);
  a.put_cycles(k, 12);
  a.put_voltage(k, 13.2f);
}

int main(int argc, char **argv) {
  if (argc > 1) outdir = argv[1];
  lv_init();
  lv_tick_set_cb(tick_cb);
  lv_display_t *disp = lv_display_create(480, 320);
  static uint16_t buf[480 * 320];
  lv_display_set_buffers(disp, buf, nullptr, sizeof(buf), LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(disp, flush_cb);
  lv_indev_t *in = lv_indev_create();
  lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(in, touch_cb);
  auto &a = bmsd::app();
  using bmsd::Page;

  // ---- 1. First boot with no battery saved: the picker opens, and nothing connects.
  boot();
  CHECK(a.ui_.page == Page::Picker);
  CHECK(!visible(a.pick_back_));             // nowhere to go back to yet
  CHECK(last_connect == 0);
  shot("01_picker_empty");

  // Two batteries are heard; they list strongest first.
  a.heard(0xC8478C0000A1ull, "DP04S007L4S200A", -58, bmsd::Bms::JBD);
  a.heard(0xC8478C0000B2ull, "JK_B2A8S20P", -84, bmsd::Bms::JK);
  run(400);
  shot("02_picker_list");
  CHECK(visible(a.pick_row_[0]) && visible(a.pick_row_[1]) && !visible(a.pick_row_[2]));

  // Tap the first row: it starts a live preview of that battery.
  tap(12 + 100, 82 + 20);
  CHECK(a.picker_.previewing == 0xC8478C0000A1ull);
  CHECK(last_connect == 0xC8478C0000A1ull);
  CHECK(last_kind == bmsd::Bms::JBD);
  feed_real(76, -9.5f, 3301, 3312, 21);
  run(400);
  shot("03_picker_preview");

  // Save: it is stored, and the main screen opens on that battery.
  tap(282 + 60, 56 + 200);
  run(300);
  CHECK(bmsd::has_battery(a.saved_));
  CHECK(a.ui_.page == Page::Main);
  CHECK(esphome::g_sim_flash.data.count(0x42424154u) == 1);
  feed_real(76, -9.5f, 3301, 3312, 21);
  run(600);
  CHECK(a.screen_ == bmsd::Screen::Discharging);
  shot("04_main_live_discharging");

  // An idle brand's decoder says "unavailable": the live numbers must not change.
  a.put_voltage(bmsd::Bms::JK, NAN); a.put(bmsd::Bms::JK, &bmsd::Snapshot::soc, NAN); a.put_cell(bmsd::Bms::Daly, 0, NAN);
  CHECK(a.d.soc == 76 && a.d.voltage > 13 && a.d.cells[0] > 3);
  a.put(bmsd::Bms::JBD, &bmsd::Snapshot::soc, 75); CHECK(a.d.soc == 75);

  // ---- 2. Reboot: the saved battery survives and the picker does not open.
  boot();
  CHECK(a.ui_.page == Page::Main);
  CHECK(last_connect == 0xC8478C0000A1ull);
  run(31000);                                // no data for 30 s -> No connection
  CHECK(a.screen_ == bmsd::Screen::NoConnection);
  shot("05_no_connection_real");

  // Tap anywhere opens Details (screen is awake), Cells tab first.
  feed_real(76, -9.5f, 3301, 3348, 21);
  run(300);
  tap(240, 160);
  CHECK(a.ui_.page == Page::Cells);
  shot("06_details_cells");
  CHECK(visible(a.cell_tag_[0]) && visible(a.cell_tag_[3]));
  CHECK(std::string(lv_label_get_text(a.cells_head_)).find("ZOOMED") != std::string::npos);
  feed_real(76, -9.5f, 3294, 3296, 21); run(300);   // 2 mV, like the real battery: no tags
  for (int i = 0; i < 4; i++) CHECK(!visible(a.cell_tag_[i]));
  CHECK(std::string(lv_label_get_text(a.cells_head_)) == "4 CELLS  \xC2\xB7  BALANCED");
  shot("06b_details_cells_balanced");
  feed_real(76, -9.5f, 3301, 3348, 21); run(300);
  tap(12 + 132 + 60, 20);
  CHECK(a.ui_.page == Page::Battery);
  shot("07_details_battery");
  tap(12 + 264 + 60, 20);
  CHECK(a.ui_.page == Page::Settings);
  shot("08_details_settings");
  for (int i = 0; i < 13; i++) {                  // every row fits on the screen, none overlap the page button
    int page, x, y, px, py;
    bmsd::App::setting_xy_(i, page, x, y);
    bmsd::App::slot_xy_(1, 4, px, py);
    CHECK(y + bmsd::App::kSetRowH <= 318); CHECK(!(x == px && y == py));
    for (int j = 0; j < i; j++) { int pj, xj, yj; bmsd::App::setting_xy_(j, pj, xj, yj); CHECK(!(pj == page && xj == x && yj == y)); }
  }
  set_row(8); CHECK(a.ui_.page == Page::Picker); tap(372 + 48, 30); CHECK(a.ui_.page == Page::Settings);
  CHECK(a.set_page_ == 1);                        // back from the picker on the same page
  shot("08b_details_settings_page2");
  tap(480 - 40, 20); tap(240, 160); tap(12 + 264 + 60, 20); CHECK(a.set_page_ == 0);  // opens on page 1 again
  feed_real(76, -9.5f, 3301, 3348, 21); run(600);  // the picker dropped the readings
  // A battery with one probe (the real one) gets useful tiles instead of "--".
  a.d.temp2_c = a.d.mosfet_c = NAN;
  tap(12 + 132 + 60, 20); run(200);
  CHECK(std::string(lv_label_get_text(a.tile_lbl_[7])) == "CELL GAP");
  CHECK(std::string(lv_label_get_text(a.tile_val_[7])) == "47");
  shot("07b_details_battery_one_probe");
  tap(12 + 264 + 60, 20);
  // Open "Back to main after" and press + once: 30 s -> next step, kept after reboot.
  uint16_t before = a.s_.return_s;
  tap(12 + 100, 82 + 18);
  CHECK(a.edit_open_);
  shot("09_settings_edit");
  run(30000);                                // no auto-return while the editor is open
  CHECK(a.ui_.page == Page::Settings);
  // + button: find it by walking the popup (right side of row 0)
  tap(60 + 360 - 40, 46 + 70);
  CHECK(a.s_.return_s != before);
  uint16_t changed = a.s_.return_s;
  tap(60 + 180, 46 + 256 - 30);              // Done
  CHECK(!a.edit_open_);
  run(500);
  boot();
  CHECK(a.s_.return_s == changed);

  // Time left: a setting, 15 min unless changed, counting down to the low-charge warning.
  CHECK(a.s_.avg_min == 15);
  a.hist_.clear();
  for (int i = 0; i < 20 * 6; i++) { feed_real(76, -9.5f, 3301, 3312, 21); run(10000); }
  wake();
  CHECK(std::string(lv_label_get_text(a.head_)) == "TIME TO 20%");
  std::string steady = lv_label_get_text(a.t_h_);
  for (int i = 0; i < 3; i++) { feed_real(76, -90, 3301, 3312, 21); run(10000); }  // kettle for 30 s
  CHECK(std::atoi(lv_label_get_text(a.t_h_)) > std::atoi(steady.c_str()) * 2 / 3);
  for (int i = 0; i < 3; i++) { feed_real(76, 0, 3301, 3312, 21); run(10000); }    // resting: still an estimate
  CHECK(a.flow_ == bmsd::Flow::Resting); CHECK(visible(a.time_));
  shot("04b_main_resting_estimate");
  tap(240, 160); tap(12 + 264 + 60, 20); set_row(3);
  CHECK(a.edit_open_); CHECK(a.edit_id_ == bmsd::SettingId::TimeAvg);
  shot("09b_settings_time_left");
  tap(60 + 360 - 96, 46 + 70);                // minus: 15 min -> now
  CHECK(a.s_.avg_min == 0);
  tap(60 + 180, 46 + 256 - 30); run(500);
  a.open_(bmsd::Page::Main); run(300);
  CHECK(!visible(a.time_));                   // "now" while resting: nothing to estimate
  tap(240, 160); tap(12 + 264 + 60, 20); set_row(2);
  shot("09c_settings_brightness");
  tap(60 + 180, 46 + 256 - 30);
  boot();
  CHECK(a.s_.avg_min == 0);                   // kept after a reboot
  a.s_.avg_min = 15;

  // Auto-return to main after the return time with no touch.
  feed_real(76, -9.5f, 3301, 3312, 21);
  run(300);
  tap(240, 160);
  CHECK(a.ui_.page == Page::Cells);
  run((uint32_t) changed * 1000 + 1500);
  CHECK(a.ui_.page == Page::Main);

  // Dims after 2 minutes; the first tap only wakes it.
  for (int i = 0; i < 13; i++) { feed_real(76, -9.5f, 3301, 3312, 21); run(10000); }
  CHECK(last_backlight > 0 && last_backlight < 0.5f);
  tap(240, 160);
  CHECK(a.ui_.page == Page::Main);
  CHECK(last_backlight > 0.5f);

  // Phone app pause: Settings > Phone app drops the link for 5 minutes.
  tap(240, 160);
  CHECK(a.ui_.page == Page::Cells);
  tap(12 + 264 + 60, 20);
  set_row(9);
  run(300);
  CHECK(last_connect == 0);
  CHECK(a.screen_ == bmsd::Screen::Paused);
  shot("10_paused_for_app");
  run(5 * 60 * 1000 + 1000);
  CHECK(last_connect == 0xC8478C0000A1ull);

  // Live warnings turn the whole screen amber/red.
  feed_real(15, -9.5f, 3301, 3312, 21); run(600);
  CHECK(a.warn_.level == bmsd::Level::Amber);
  feed_real(76, -9.5f, 3301, 3312, -3); run(600);
  CHECK(a.screen_ == bmsd::Screen::Warning);

  // ---- Propane. With no sensor saved there is no trace of it outside its Settings row.
  const uint64_t GAS = 0xC8478CFACE01ull, GAS2 = 0xC8478CFACE02ull;
  auto label = [](lv_obj_t *l) { return std::string(lv_label_get_text(l)); };
  auto battery_ok = [&] { feed_real(76, -9.5f, 3301, 3312, 21); run(400); };
  auto gas_reads = [&](float pct, int quality) {  // one broadcast, the way the decoder passes it on
    if (last_propane != GAS) return;
    a.heard_propane(GAS, -66);
    a.put_propane_battery(88); a.put_propane_quality(quality);
    if (quality >= 2) a.put_propane_height(bmsd::propane_height(pct, a.tank));
    a.put_propane_temp(14);
  };
  battery_ok(); wake();
  CHECK(last_propane == 0); CHECK(!visible(a.mini_)); CHECK(a.warn_.propane == bmsd::Level::Ok);
  a.heard_propane(GAS, -66); a.put_propane_height(10); run(200);   // a neighbour's sensor changes nothing
  CHECK(std::isnan(a.gas_.mm)); CHECK(a.screen_ == bmsd::Screen::Discharging);
  tap(240, 160); CHECK(!visible(a.tab_btn_[2]));
  tap(12 + 264 + 60, 20); CHECK(a.ui_.page == Page::Settings);
  CHECK(label(a.set_val_[10]) == "Not set up");
  set_row(10);                                                     // Settings > Propane
  CHECK(a.ui_.page == Page::Picker); CHECK(a.pick_gas_); CHECK(last_connect == 0xC8478C0000A1ull);  // the battery stays connected
  shot("45_propane_picker_empty");
  a.heard_propane(GAS2, -88); a.heard_propane(GAS, -66); run(300);
  CHECK(visible(a.pick_row_[1])); CHECK(label(a.pick_name_[0]) == "Mopeka FACE01");
  tap(12 + 100, 82 + 20); CHECK(last_propane == GAS); CHECK(!visible(a.prev_save_));
  gas_reads(0, 1); run(200); CHECK(visible(a.prev_save_)); CHECK(label(a.prev_soc_) == "--");        // found, no echo yet
  gas_reads(62, 3); run(200); CHECK(label(a.prev_soc_) == "62%");
  shot("46_propane_picker_preview");
  tap(282 + 60, 56 + 200); battery_ok();                           // Save
  CHECK(a.ui_.page == Page::Main); CHECK(a.cfg_.mac == GAS); CHECK(visible(a.mini_)); CHECK(label(a.mini_val_) == "62%");
  shot("47_main_with_propane");
  boot(); CHECK(last_propane == GAS); CHECK(a.cfg_.mac == GAS); CHECK(visible(a.mini_)); CHECK(label(a.mini_val_) == "--");
  gas_reads(62, 3); battery_ok();
  tap(240, 160); CHECK(visible(a.tab_btn_[2]));
  tap(12 + 2 * 97 + 45, 20); CHECK(a.ui_.page == Page::Propane); run(200);
  CHECK(label(a.gas_pct_) == "62%"); CHECK(label(a.gas_val_[2]) == "Good"); CHECK(label(a.gas_val_[4]) == "88");
  shot("48_propane_tab");
  tap(480 - 40, 20);
  // Low: a full-screen warning, amber then red. The battery's own warning comes first.
  for (int i = 0; i < 3; i++) gas_reads(20, 3);
  battery_ok(); CHECK(a.screen_ == bmsd::Screen::Warning); CHECK(a.warn_.cause == bmsd::Cause::PropaneLow); CHECK(a.warn_.level == bmsd::Level::Amber);
  for (int i = 0; i < 3; i++) gas_reads(8, 3);
  battery_ok(); CHECK(a.warn_.level == bmsd::Level::Red);
  shot("49_propane_very_low_real");
  // Switch it off: no level, no tab, no warning, not listening. The sensor stays saved.
  auto propane_row = [&](int row) {
    wake(); tap(240, 160); tap(visible(a.tab_btn_[2]) ? 12 + 3 * 97 + 45 : 12 + 264 + 60, 20);
    CHECK(a.ui_.page == Page::Settings);
    set_row(10); CHECK(a.gas_pop_open_);
    if (row == 0) shot("50_settings_propane");
    tap(240, 46 + 40 + row * 52 + 22);
  };
  propane_row(0); CHECK(!a.cfg_.show);
  tap(60 + 180, 46 + 256 - 30); CHECK(!a.gas_pop_open_); CHECK(!visible(a.tab_btn_[2]));
  shot("51_settings_propane_off");
  tap(480 - 40, 20); battery_ok();
  CHECK(a.screen_ == bmsd::Screen::Discharging); CHECK(!visible(a.mini_)); CHECK(last_propane == 0);
  gas_reads(5, 3); battery_ok(); CHECK(a.screen_ == bmsd::Screen::Discharging);
  boot(); CHECK(last_propane == 0); CHECK(!a.cfg_.show); CHECK(a.cfg_.mac == GAS);                   // kept after a reboot
  battery_ok(); propane_row(0); CHECK(a.cfg_.show); CHECK(last_propane == GAS);                       // back on, no picking
  // Limits: amber 25 -> 30, kept.
  tap(240, 46 + 40 + 52 + 22); CHECK(a.edit_open_);
  tap(60 + 360 - 40, 46 + 70); CHECK(a.cfg_.amber == 30);
  shot("52_settings_propane_limits");
  tap(60 + 180, 46 + 256 - 30); CHECK(!a.edit_open_); CHECK(a.gas_pop_open_);
  tap(60 + 180, 46 + 256 - 30); CHECK(!a.gas_pop_open_);
  boot(); CHECK(a.cfg_.amber == 30); CHECK(a.cfg_.show);
  // Silent for 10 minutes: says so on the tab, never as an alarm. Poor echoes don't count as a reading.
  for (int i = 0; i < 3; i++) gas_reads(20, 3);
  battery_ok(); CHECK(a.screen_ == bmsd::Screen::Warning);
  for (int i = 0; i < 61; i++) { gas_reads(0, 1); feed_real(76, -9.5f, 3301, 3312, 21); run(10000); }
  CHECK(a.gas_.state == bmsd::PropaneState::NoReading); CHECK(a.screen_ == bmsd::Screen::Discharging); CHECK(label(a.mini_val_) == "--");
  wake(); tap(240, 160); tap(12 + 2 * 97 + 45, 20); run(200);
  CHECK(label(a.gas_status_).find("No propane reading") == 0); CHECK(label(a.gas_val_[2]) == "Poor");
  shot("53_propane_tab_no_reading");
  tap(480 - 40, 20);
  // Forget it: two taps, and the display is back to how it was.
  propane_row(2); CHECK(a.ui_.page == Page::Picker); CHECK(a.pick_gas_);
  shot("54_propane_picker_saved");
  tap(282 + 90, 56 + 195); CHECK(a.cfg_.mac == GAS); tap(282 + 90, 56 + 195); run(200);
  CHECK(a.cfg_.mac == 0); CHECK(last_propane == 0);
  tap(372 + 48, 30); CHECK(a.ui_.page == Page::Settings); CHECK(label(a.set_val_[10]) == "Not set up"); CHECK(!visible(a.tab_btn_[2]));
  tap(480 - 40, 20); battery_ok(); CHECK(!visible(a.mini_));
  boot(); CHECK(a.cfg_.mac == 0); battery_ok();

  // Forget: Settings > Battery > Forget (tap twice) -> picker, nothing saved.
  feed_real(76, -9.5f, 3301, 3312, 21); run(600);
  wake();
  tap(240, 160); tap(12 + 264 + 60, 20);
  set_row(8);
  CHECK(a.ui_.page == Page::Picker);
  CHECK(visible(a.pick_back_));
  shot("11_picker_from_settings");
  tap(282 + 90, 56 + 195);
  tap(282 + 90, 56 + 195);
  run(300);
  CHECK(!bmsd::has_battery(a.saved_));
  boot();
  CHECK(a.ui_.page == Page::Picker);

  // ---- 3. Demo: from the picker, no battery, no BLE; scenarios picked from the DEMO tag.
  tap(268 + 48, 10 + 20);
  CHECK(a.demo_on_);
  CHECK(last_connect == 0);
  CHECK(a.ui_.page == Page::Main);
  CHECK(visible(a.demo_tag_));
  const char *names[] = {"20_demo_on_battery", "21_demo_resting", "22_demo_charging", "23_demo_full", "24_demo_low",
                         "25_demo_very_low", "26_demo_too_cold", "27_demo_cells_uneven", "28_demo_no_connection",
                         "40_demo_propane", "41_demo_propane_low", "42_demo_propane_very_low", "43_demo_propane_none", "44_demo_propane_off"};
  bmsd::Screen want[] = {bmsd::Screen::Discharging, bmsd::Screen::Discharging, bmsd::Screen::Charging, bmsd::Screen::Full,
                         bmsd::Screen::Warning, bmsd::Screen::Warning, bmsd::Screen::Warning, bmsd::Screen::Warning,
                         bmsd::Screen::NoConnection, bmsd::Screen::Discharging, bmsd::Screen::Warning, bmsd::Screen::Warning,
                         bmsd::Screen::Discharging, bmsd::Screen::Discharging};
  for (int i = 0; i < (int) bmsd::DemoScene::Count; i++) {
    a.pick_scene_((bmsd::DemoScene) i);
    run(1500);
    CHECK(a.screen_ == want[i]);
    if (a.screen_ != want[i]) std::printf("  scene %d gave screen %d\n", i, (int) a.screen_);
    shot(names[i]);
  }
  // The demo stays on its scene (no auto-cycling).
  a.pick_scene_(bmsd::DemoScene::Charging);
  run(60000);
  CHECK(a.screen_ == bmsd::Screen::Charging);
  // Details work in the demo too.
  tap(240, 160);
  CHECK(a.ui_.page == Page::Cells);
  shot("29_demo_cells");
  tap(480 - 40, 20);                            // home
  CHECK(a.ui_.page == Page::Main);
  // DEMO tag opens the scenario picker.
  tap(480 - 42, 320 - 14);
  CHECK(a.demo_pop_open_);
  shot("30_demo_scenarios");
  // The propane switch works in the demo too, and the demo never touches what's saved.
  int saves = esphome::g_sim_flash.saves;
  a.pick_scene_(bmsd::DemoScene::PropaneOk); run(400);
  CHECK(visible(a.mini_)); CHECK(last_propane == 0);
  a.on_gas_row_(0); run(400); CHECK(!visible(a.mini_)); a.on_gas_row_(0); run(400); CHECK(visible(a.mini_));
  a.open_(Page::Propane); run(400); shot("55_demo_propane_tab");
  for (int i = 0; i < 20; i++) {                // built on opening, gone on closing
    tap(480 - 40, 20); CHECK(!a.tab_gas_); tap(240, 160); tap(12 + 2 * 97 + 45, 20); CHECK(a.tab_gas_);
    tap(480 - 42, 320 - 14); CHECK(a.demo_pop_open_); tap(40 + 206 + 88, 18 + 230 + 20); CHECK(!a.demo_pop_open_);
  }
  a.pick_scene_(bmsd::DemoScene::Discharging); run(400); CHECK(!visible(a.mini_));
  CHECK(esphome::g_sim_flash.saves == saves); CHECK(a.cfg_.mac == 0);
  // Demo is off after a reboot.
  boot();
  CHECK(!a.demo_on_);

  // Level: its tab shows once the sensor answers; Set level (in Settings) zeroes a crooked mount.
  {
    // The sensor as the case guide mounts it (+X to the screen's right, chip up), tipped
    // right end up by r degrees and near end up by n degrees; times g, like the MPU6050.
    auto feed_level = [&](float r, float n, float g = 1.0f) {
      float rr = r / 57.29578f, nn = n / 57.29578f;
      float x = -std::sin(rr), y = std::sin(nn), z = std::sqrt(1 - x * x - y * y);
      for (int i = 0; i < 40; i++) a.put_accel(x * 9.80665f * g, y * 9.80665f * g, z * 9.80665f * g);
      run(200);
    };
    auto open_level = [&]() {
      wake(); a.open_(Page::Cells); run(200);
      tap(lv_obj_get_x(a.tab_btn_[3]) + lv_obj_get_width(a.tab_btn_[3]) / 2, 32);
    };
    auto settings = [&]() { wake(); a.open_(Page::Settings); run(200); };
    auto txt = [](lv_obj_t *o) { return std::string(lv_label_get_text(o)); };
    feed_level(3, -2);
    feed_real(76, -9.5f, 3301, 3348, 21); run(400);
    CHECK(a.level_here_);
    open_level();
    CHECK(a.ui_.page == Page::Level); CHECK(a.tab_lvl_);
    shot("64_level_not_set");
    settings(); a.show_set_page_(1); feed_level(3, -2);
    shot("69_settings_level_rows");
    CHECK(txt(a.set_val_[11]) == "Rear"); CHECK(txt(a.set_val_[12]) == "Not set");
    set_row(12); CHECK(a.lvl_pop_);
    shot("65_level_set_confirm");
    tap(325, 228); CHECK(!a.lvl_pop_); CHECK(a.lvl_cal_.set);
    feed_level(3, -2);
    CHECK(txt(a.set_val_[12]) == "Set");
    CHECK(std::fabs(a.tilt_().side) < 0.05f); CHECK(std::fabs(a.tilt_().fore) < 0.05f);
    open_level(); feed_level(3, -2);
    shot("66_level_zeroed");
    CHECK(txt(a.lvl_deg_[0]) == "0"); CHECK(txt(a.lvl_word_[0]) == "Level");
    feed_level(4.2f, -2.8f); feed_level(4.2f, -2.8f);
    CHECK(std::fabs(a.tilt_().side - 1.2f) < 0.1f); CHECK(std::fabs(a.tilt_().fore - 0.8f) < 0.1f);
    CHECK(txt(a.lvl_deg_[0]) == "1"); CHECK(txt(a.lvl_word_[0]) == "Raise driver side");
    CHECK(txt(a.lvl_deg_[1]) == "2"); CHECK(txt(a.lvl_word_[1]) == "Raise back");
    CHECK(lv_obj_get_x(a.lvl_bub_[0]) > a.bubble_at_(0, 0));   // passenger high: bubble right
    CHECK(lv_obj_get_y(a.lvl_bub_[1]) < a.bubble_at_(1, 0));   // front high: bubble up
    shot("67_level_tilted");
    // way off: feet and inches, no "in" after, and it still fits the narrow panel
    feed_level(11, -8.5f); feed_level(11, -8.5f); feed_level(11, -8.5f);
    CHECK(txt(a.lvl_unit_[0]) == "in");
    CHECK(txt(a.lvl_deg_[1]).find('\'') != std::string::npos); CHECK(txt(a.lvl_unit_[1]) == "");
    lv_obj_update_layout(a.lvl_deg_[1]);
    { lv_area_t d, pnl; lv_obj_get_coords(a.lvl_deg_[1], &d); lv_obj_get_coords(lv_obj_get_parent(lv_obj_get_parent(a.lvl_deg_[1])), &pnl);
      CHECK(d.x2 <= pnl.x2 - 12); }
    shot("6a_level_feet");
    // past 90 degrees (board on its back) tan() turns negative: never a negative height
    feed_level(3 + 152, -2);
    CHECK(txt(a.lvl_deg_[0]) == "--"); CHECK(txt(a.lvl_unit_[0]) == ""); CHECK(txt(a.lvl_word_[0]) == "Too steep");
    // all five tabs: every name fits inside its button
    { auto was = a.cfg_; a.cfg_.show = true; a.cfg_.mac = 0x112233445566ULL; open_level();
      for (int i = 0; i < 5; i++) {
        lv_obj_update_layout(a.tab_btn_[i]);
        lv_area_t b, l; lv_obj_get_coords(a.tab_btn_[i], &b); lv_obj_get_coords(a.tab_lbl_[i], &l);
        lv_obj_t *m = lv_label_create(lv_screen_active()); lv_obj_set_style_text_font(m, a.F.sb17, 0);
        lv_label_set_text(m, lv_label_get_text(a.tab_lbl_[i])); lv_obj_update_layout(m);
        int tw = lv_obj_get_width(m); lv_obj_delete(m);
        CHECK(tw <= b.x2 - b.x1 + 1); (void) l;
      }
      shot("6b_level_five_tabs"); a.cfg_ = was; }
    settings(); set_row(11); CHECK(a.lvl_cal_.facing == (uint8_t) bmsd::Facing::Front);
    feed_level(4.2f, -2.8f);
    CHECK(std::fabs(a.tilt_().side + 1.2f) < 0.1f);    // your right is the driver side now
    set_row(11); set_row(11); set_row(11); CHECK(a.lvl_cal_.facing == (uint8_t) bmsd::Facing::Rear);
    // a shaking reading isn't taken
    float up2 = a.lvl_cal_.up[2];
    feed_level(0, 0, 1.4f); feed_level(0, 0, 1.4f);
    set_row(12); tap(325, 228); CHECK(a.lvl_pop_); CHECK(a.lvl_cal_.up[2] == up2);
    shot("68_level_moving");
    tap(155, 228); CHECK(!a.lvl_pop_);
    // stays on screen and awake while you work, as long as the sensor answers
    open_level();
    for (int i = 0; i < 40; i++) { g_sim_ms += 4000; feed_level(4.2f, -2.8f); }
    CHECK(a.ui_.page == Page::Level); CHECK(!a.ui_.dimmed);
    // kept through a restart
    boot(); feed_level(4.2f, -2.8f);
    CHECK(a.lvl_cal_.set); CHECK(std::fabs(a.tilt_().side - 1.2f) < 0.1f);
    // sensor goes quiet: the tab goes away, the screen goes home, Settings says so
    open_level();
    CHECK(a.ui_.page == Page::Level);
    g_sim_ms += 6000; run(200);
    CHECK(!a.level_here_); CHECK(a.ui_.page == Page::Main); CHECK(!a.tab_lvl_);
    settings(); CHECK(txt(a.set_val_[12]) == "No sensor");
    set_row(12); CHECK(a.lvl_pop_); tap(325, 228); CHECK(a.lvl_pop_);   // nothing to take
    tap(155, 228); CHECK(!a.lvl_pop_);
  }

  for (const auto &m : missing_chars) std::printf("FAIL font has no %s\n", m.c_str());
  CHECK(missing_chars.empty());
  std::printf("%d checks, %d failed\n", checks, fails);
  return fails ? 1 : 0;
}
