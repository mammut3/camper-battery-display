// Camper battery display: the screens (LVGL), one ring that shows every state.
//
// ESPHome owns the hardware (display, touch, backlight, BLE, BMS decoder). This file
// builds every screen with the LVGL API and runs the display logic from bms_logic.h,
// which is plain C++ with host-run tests. The YAML wires the two together in on_boot
// and calls App::loop() from an interval.
//
// Strictly read-only: nothing here writes to the BMS.
#pragma once

#include <functional>
#include <cstring>
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"
#include "bms_logic.h"

namespace bmsd {

static const char *const TAG_UI = "bms_ui";
constexpr int W = 480, H = 320;

// ---------------------------------------------------------------- palette (mockups)
inline lv_color_t rgb(uint8_t r, uint8_t g, uint8_t b) { return lv_color_make(r, g, b); }
// True black, so the backlight shows as little as possible, and neutral greys rather than
// blue-greys: this panel already runs cool. The teal leans green for the same reason.
static const lv_color_t C_BG = lv_color_make(0, 0, 0), C_PANEL = lv_color_make(17, 17, 16),
                        C_PANEL2 = lv_color_make(26, 26, 24), C_LINE = lv_color_make(44, 43, 40),
                        C_TXT = lv_color_make(246, 243, 236), C_SEC = lv_color_make(172, 169, 160),
                        C_MUTED = lv_color_make(108, 106, 100), C_TEAL = lv_color_make(54, 232, 150),
                        C_BLUE = lv_color_make(51, 166, 255), C_GREEN = lv_color_make(62, 230, 122),
                        C_AMBER = lv_color_make(255, 176, 32), C_RED = lv_color_make(255, 59, 59),
                        C_WHITE = lv_color_make(255, 255, 255), C_GAS = lv_color_make(167, 139, 255);  // propane
// Dashboard style: controls (tabs, buttons, icons) are warm white, never a status color.
// Color only says something: green fine, amber and red warnings, blue charging, violet propane.
static const lv_color_t C_ACCENT = C_TXT, C_OK = lv_color_make(91, 214, 122), C_OK_LO = lv_color_make(22, 110, 52),
                        C_FULL_LO = lv_color_make(22, 110, 52);
inline lv_color_t mixc(lv_color_t a, lv_color_t b, float t) {
  uint8_t m = (uint8_t) (t <= 0 ? 0 : t >= 1 ? 255 : t * 255);
  return lv_color_mix(b, a, m);
}
inline bool same(lv_color_t a, lv_color_t b) { return a.red == b.red && a.green == b.green && a.blue == b.blue; }

struct Fonts {
  const lv_font_t *b112, *b84, *b48, *b34, *b28, *b20, *m16, *sb12, *sb13, *sb17, *icon16, *icon28;
};

// Things only the YAML can do (ESPHome components).
struct Hooks {
  std::function<void(float)> backlight;       // 0..1, 0 = off
  // Connect the client for this brand and switch the others off. MAC 0 = all off.
  std::function<void(uint64_t, Bms)> connect;
  std::function<void(uint64_t)> propane;      // listen for this propane sensor; 0 = don't
};

// ---------------------------------------------------------------- tiny LVGL helpers
inline lv_obj_t *box(lv_obj_t *p, int x, int y, int w, int h, lv_color_t bg, int radius = 0, int border_w = 0,
                     lv_color_t border = C_LINE, lv_opa_t opa = LV_OPA_COVER) {
  lv_obj_t *o = lv_obj_create(p);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_color(o, bg, 0);
  lv_obj_set_style_bg_opa(o, opa, 0);
  lv_obj_set_style_radius(o, radius, 0);
  if (border_w) {
    lv_obj_set_style_border_width(o, border_w, 0);
    lv_obj_set_style_border_color(o, border, 0);
  }
  lv_obj_set_clickable(o, false);
  lv_obj_set_scrollable(o, false);
  return o;
}
inline lv_obj_t *layer(lv_obj_t *p) {  // a transparent full-screen container
  lv_obj_t *o = box(p, 0, 0, W, H, C_BG, 0, 0, C_LINE, LV_OPA_TRANSP);
  return o;
}
inline lv_obj_t *text(lv_obj_t *p, const lv_font_t *f, lv_color_t c, int x, int y, const char *s, int space = 0) {
  lv_obj_t *l = lv_label_create(p);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, c, 0);
  if (space) lv_obj_set_style_text_letter_space(l, space, 0);
  lv_label_set_text(l, s);
  lv_obj_set_pos(l, x, y);
  return l;
}
// Centered on x (fixed width box, text centered inside).
inline lv_obj_t *ctext(lv_obj_t *p, const lv_font_t *f, lv_color_t c, int cx, int y, int w, const char *s, int space = 0) {
  lv_obj_t *l = text(p, f, c, cx - w / 2, y, s, space);
  lv_obj_set_width(l, w);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  return l;
}
inline lv_obj_t *rtext(lv_obj_t *p, const lv_font_t *f, lv_color_t c, int right, int y, int w, const char *s, int space = 0) {
  lv_obj_t *l = text(p, f, c, right - w, y, s, space);
  lv_obj_set_width(l, w);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_RIGHT, 0);
  return l;
}
inline lv_obj_t *poly(lv_obj_t *p, std::initializer_list<lv_point_precise_t> pts, lv_color_t c, int width) {
  auto *arr = new lv_point_precise_t[pts.size()];  // lv_line keeps the pointer
  int i = 0;
  for (auto &pt : pts) arr[i++] = pt;
  lv_obj_t *l = lv_line_create(p);
  lv_line_set_points(l, arr, (uint32_t) pts.size());
  lv_obj_set_style_line_color(l, c, 0);
  lv_obj_set_style_line_width(l, width, 0);
  lv_obj_set_style_line_rounded(l, true, 0);
  lv_obj_set_pos(l, 0, 0);
  return l;
}
// A row where several labels sit on one baseline (big number + small unit).
inline lv_obj_t *baseline_row(lv_obj_t *p, int x, int y, int gap) {
  lv_obj_t *r = box(p, x, y, LV_SIZE_CONTENT, LV_SIZE_CONTENT, C_BG, 0, 0, C_LINE, LV_OPA_TRANSP);
  lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  lv_obj_set_style_pad_column(r, gap, 0);
  return r;
}
inline lv_obj_t *row_part(lv_obj_t *row, const lv_font_t *f, const lv_font_t *biggest, lv_color_t c, const char *s) {
  lv_obj_t *l = lv_label_create(row);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, c, 0);
  lv_label_set_text(l, s);
  int pad = (int) biggest->base_line - (int) f->base_line;
  if (pad > 0) lv_obj_set_style_pad_bottom(l, pad, 0);
  return l;
}
// Setters that skip work when nothing changed (every change costs a redraw).
inline void set_text(lv_obj_t *l, const char *s) {
  if (std::strcmp(lv_label_get_text(l), s) != 0) lv_label_set_text(l, s);
}
inline void set_bg(lv_obj_t *o, lv_color_t c) {
  if (!same(lv_obj_get_style_bg_color(o, LV_PART_MAIN), c)) lv_obj_set_style_bg_color(o, c, 0);
}
inline void set_fg(lv_obj_t *o, lv_color_t c) {
  if (!same(lv_obj_get_style_text_color(o, LV_PART_MAIN), c)) lv_obj_set_style_text_color(o, c, 0);
}
inline void set_line(lv_obj_t *o, lv_color_t c) {
  if (!same(lv_obj_get_style_line_color(o, LV_PART_MAIN), c)) lv_obj_set_style_line_color(o, c, 0);
}
inline void set_border(lv_obj_t *o, lv_color_t c, int w) {
  if (!same(lv_obj_get_style_border_color(o, LV_PART_MAIN), c)) lv_obj_set_style_border_color(o, c, 0);
  if (lv_obj_get_style_border_width(o, LV_PART_MAIN) != w) lv_obj_set_style_border_width(o, w, 0);
}
inline void show(lv_obj_t *o, bool on) {
  bool hidden = lv_obj_is_hidden(o);
  if (on && hidden) lv_obj_set_hidden(o, false);
  if (!on && !hidden) lv_obj_set_hidden(o, true);
}
inline void set_h(lv_obj_t *o, int h) {
  if (lv_obj_get_height(o) != h) lv_obj_set_height(o, h);
}
inline void set_y(lv_obj_t *o, int y) {
  if (lv_obj_get_y(o) != y) lv_obj_set_y(o, y);
}

// A tappable box. `cb` gets the App via user data.
inline lv_obj_t *button(lv_obj_t *p, int x, int y, int w, int h, lv_color_t bg, lv_color_t border, int bw, int radius,
                        lv_event_cb_t cb, void *user) {
  lv_obj_t *b = box(p, x, y, w, h, bg, radius, bw, border);
  lv_obj_set_clickable(b, true);
  lv_obj_set_style_bg_color(b, mixc(bg, C_WHITE, 0.08f), LV_STATE_PRESSED);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
  return b;
}

// Formatting
inline void fmt_num(char *o, size_t n, float v, int dec) {
  if (std::isnan(v)) { std::snprintf(o, n, "--"); return; }
  std::snprintf(o, n, "%.*f", dec, (double) v);
  // real minus sign looks better in Inter
  if (o[0] == '-') {
    std::memmove(o + 3, o + 1, std::strlen(o));
    o[0] = '\xE2'; o[1] = '\x88'; o[2] = '\x92';
  }
}
inline void fmt_hm_inline(char *o, size_t n, const HM &t) {
  if (!t.valid) std::snprintf(o, n, "--");
  else if (t.over) std::snprintf(o, n, "99+ h");
  else if (t.h == 0) std::snprintf(o, n, "%d m", t.m);
  else std::snprintf(o, n, "%d h %d m", t.h, t.m);
}

// ======================================================================== the app
class App {
 public:
  Fonts F{};
  int note_y_ = 0;
  Hooks hooks{};

  // ---- live data from the BMS (the YAML fills these from sensor callbacks)
  Snapshot d;
  // Readings come in through these. Only the connected brand's decoder counts: the idle
  // ones publish "unavailable" now and then, and that must not wipe the live numbers.
  bool from(Bms b) const { return !demo_on_ && connected_mac_ != 0 && b == connected_kind_; }
  void put(Bms b, float Snapshot::*field, float v) { if (from(b)) d.*field = v; }
  void put(Bms b, bool Snapshot::*field, bool v) { if (from(b)) d.*field = v; }
  void put_voltage(Bms b, float v) {
    if (!from(b)) return;
    d.voltage = v;
    d.valid = !std::isnan(v);  // without this: no warnings, and everything looks like resting
    if (d.valid) note_data();
  }
  void put_cell(Bms b, int i, float v) { if (from(b) && i < kMaxCells) d.cells[i] = v; }
  void put_cycles(Bms b, float v) { if (from(b)) d.cycles = std::isnan(v) ? -1 : (int) v; }
  void put_errors(Bms b, const std::string &e) { if (from(b)) alarm_text(e.c_str(), d.alarms, sizeof(d.alarms)); }
  void note_data() {
    if (demo_on_) return;
    link_.note_data(esphome::millis());
  }
  // From esp32_ble_tracker: a BMS advertisement (the YAML filters with identify_bms).
  void heard(uint64_t mac, const std::string &name, int rssi, Bms kind) { picker_.heard(mac, name.c_str(), rssi, kind, esphome::millis()); }

  // ---- propane: the sensor broadcasts, so there is no connection to make
  PropaneTank tank;
  // From esp32_ble_tracker: any Mopeka Pro (the YAML filters with is_mopeka).
  void heard_propane(uint64_t mac, int rssi) {
    uint32_t now = esphome::millis();
    if (ui_.page == Page::Picker && pick_gas_) {
      char n[18];
      propane_name(mac, n, sizeof(n));
      gas_picker_.heard(mac, n, rssi, Bms::Unknown, now);
    }
    if (mac == gas_mac_ && gas_mac_) { gas_.rssi = rssi; gas_.note_heard(now); }
  }
  // From the decoder, which only passes on the sensor chosen with hooks.propane.
  void put_propane_height(float mm) { if (gas_mac_) gas_.level(mm, tank, esphome::millis()); }
  void put_propane_quality(float q) { if (gas_mac_) gas_.quality = std::isnan(q) ? -1 : (int) q; }
  void put_propane_battery(float pct) { if (gas_mac_) gas_.battery = pct; }
  void put_propane_temp(float c) { if (gas_mac_) gas_.temp_c = c; }
  // For firmware/propane-fake-test.yaml only: a made-up sensor that is never written to flash.
  void test_propane(uint64_t mac, bool on) {
    gas_test_ = true;
    if (cfg_.mac != mac) save_propane(cfg_, mac);
    cfg_.show = on;
    apply_propane_();
  }
  void test_open(Page p) { if (ui_.page != p) open_(p); }
  void log_propane() const {
    if (!propane_on(cfg_)) { ESP_LOGI(TAG_UI, "Propane: %s", cfg_.mac ? "off" : "no sensor"); return; }
    ESP_LOGI(TAG_UI, "Propane %.0f%% %.0fmm quality %s, sensor battery %.0f%%, %.0fC, %d dBm, %s, warning %d", gas_.live_pct(), gas_.mm,
             quality_text(gas_.quality), gas_.battery, gas_.temp_c, gas_.rssi,
             gas_.state == PropaneState::Ok ? "ok" : gas_.state == PropaneState::Waiting ? "waiting" : "no reading", (int) warn_.propane);
  }

  // Level sensor: how it sits in the case (from the YAML), and its readings in m/s².
  Vec3 level_right{1, 0, 0}, level_up{0, 0, 1};
  float truck_track_in = 68.3f, truck_wheelbase_in = 158.9f;  // for inches to raise
  void put_accel(float x, float y, float z) {
    if (std::isnan(x) || std::isnan(y) || std::isnan(z)) return;
    constexpr float g = 9.80665f;
    lvl_f_.add({x / g, y / g, z / g});
    lvl_ms_ = esphome::millis();
  }

  // One line for the serial log, once a minute.
  void log_status(uint32_t free_heap, uint32_t low_heap) const {
    ESP_LOGI(TAG_UI, "%s %.0f%% %.2fV %.1fA %.2fAh cells %.3f %.3f %.3f %.3f, %.1fC, %d cycles, memory free %u (lowest %u)",
             bms_name(connected_kind_), d.soc, d.voltage, d.current, d.remaining_ah, d.cells[0], d.cells[1], d.cells[2],
             d.cells[3], d.temp1_c, d.cycles, (unsigned) free_heap, (unsigned) low_heap);
    if (cfg_.mac) log_propane();
  }
  void setup(const Fonts &f, const char *compiled_mac, const char *compiled_kind) {
    F = f;
    compiled_kind_ = bms_from_name(compiled_kind);
    compiled_mac_ = compiled_kind_ == Bms::Unknown ? 0 : parse_mac(compiled_mac);
    boot_ms_ = esphome::millis();
    load_();
    root_ = lv_screen_active();
    lv_obj_set_style_bg_color(root_, C_BG, 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(root_, false);
    build_();
    apply_connection_();
    ui_.last_touch_ms = boot_ms_;
    if (boot_into_picker(saved_, compiled_mac_, false)) open_picker_(false);
    else open_(Page::Main);
    apply_backlight_(true);
    ready_ = true;
  }

  void loop() {
    if (!ready_) return;
    uint32_t now = esphome::millis();
    // touch activity anywhere counts (LVGL keeps the time since the last press)
    uint32_t idle = lv_display_get_inactive_time(nullptr);
    if (idle < now - ui_.last_touch_ms) ui_.last_touch_ms = now - idle;

    if (link_.tick_pause(now)) apply_connection_();
    tick_level_(now);
    if (demo_on_) {
      d = demo_snapshot(demo_scene_, now - demo_t0_);
      if (d.valid) link_.note_data(now);
      if (propane_on(demo_cfg_)) demo_gas_(now);
    }
    gas_.tick(now);
    if (gas_.state != gas_was_ && !demo_on_ && gas_mac_) {
      if (gas_.state != PropaneState::Waiting) ESP_LOGI(TAG_UI, "Propane readings %s", gas_.state == PropaneState::Ok ? "started" : "stopped");
      gas_was_ = gas_.state;
    }
    d.cell_count = 0;
    for (int i = 0; i < kMaxCells; i++) if (d.cells[i] > 0.5f) d.cell_count = i + 1;

    float fa = filt_.update(d.current, now);
    flow_ = classify_flow(d, flow_);
    if (demo_on_) demo_hist_.add(d.power, now);
    else if (connected_mac_ && link_.ever && now - link_.last_ms < 10000) hist_.add(d.power, now);
    const SavedPropane &pc = gas_cfg_();
    PropaneCheck gc{propane_on(pc) ? gas_.live_pct() : NAN, pc.amber, pc.red};
    warn_ = evaluate_warnings(d, s_, warn_, gc);
    bool fresh = link_.fresh(now, boot_ms_);
    bool reading = fresh && link_.ever;  // not just the grace period after boot
    if (reading != was_reading_ && !demo_on_) {
      was_reading_ = reading;
      ESP_LOGI(TAG_UI, "%s", reading ? "Readings started" : "Readings stopped");
    }
    screen_ = pick_screen(fresh, link_.paused, flow_, warn_);
    bool alert = screen_ == Screen::Warning || (screen_ == Screen::NoConnection && !link_.connecting(now, boot_ms_));
    bool editing = edit_open_ || ui_.page == Page::Picker || demo_pop_open_ || gas_pop_open_ || lvl_pop_;
    Page before = ui_.page;
    ui_.tick(now, s_, alert, editing);
    if (ui_.page != before) open_(ui_.page);
    show(shield_, ui_.dimmed);
    if (ui_.dimmed) lv_obj_move_foreground(shield_);
    apply_backlight_(false);
    show(demo_tag_, demo_on_);

    switch (ui_.page) {
      case Page::Main: draw_main_(now, fa); break;
      case Page::Cells: draw_cells_(); break;
      case Page::Battery: draw_battery_tab_(); break;
      case Page::Settings: draw_settings_(); break;
      case Page::Propane: draw_gas_tab_(now); break;
      case Page::Level: draw_level_tab_(); break;
      case Page::Picker: if (pick_gas_) draw_gas_picker_(now); else draw_picker_(now); break;
    }
    if (settings_dirty_ && !edit_open_) save_settings_();
    if (gas_dirty_ && !edit_open_) save_gas_();
  }

 private:
  // ---------------------------------------------------------------- state
  Settings s_;
  SavedBatteries saved_;
  Ui ui_;
  Link link_;
  Flow flow_ = Flow::Resting;
  Warnings warn_;
  Screen screen_ = Screen::NoConnection;
  CurrentFilter filt_;
  Picker picker_;
  // propane: the saved sensor, the demo's pretend one, and what it last said
  SavedPropane cfg_, demo_cfg_;
  PropaneSensor gas_;
  PropaneState gas_was_ = PropaneState::Waiting;
  Picker gas_picker_;
  uint64_t gas_mac_ = 0;        // the sensor listened to, 0 = none
  bool pick_gas_ = false, gas_dirty_ = false, gas_pop_open_ = false, gas_test_ = false;
  uint32_t demo_gas_ms_ = 0;
  SavedPropane &gas_cfg_() { return demo_on_ ? demo_cfg_ : cfg_; }
  uint64_t compiled_mac_ = 0, connected_mac_ = 0;
  bool was_reading_ = false;
  Bms compiled_kind_ = Bms::Unknown, connected_kind_ = Bms::Unknown;
  uint32_t boot_ms_ = 0, preview_t0_ = 0, forget_armed_ms_ = 0;
  bool ready_ = false, settings_dirty_ = false, picker_from_settings_ = false;
  bool demo_on_ = false, demo_pop_open_ = false, edit_open_ = false;
  LevelCal lvl_cal_;
  LevelFilter lvl_f_;
  uint32_t lvl_ms_ = 0;      // last reading
  bool level_here_ = false;  // the sensor is answering
  esphome::ESPPreferenceObject pref_level_;
  lv_obj_t *tab_lvl_{}, *lvl_bub_[2]{}, *lvl_deg_[2]{}, *lvl_unit_[2]{}, *lvl_head_[2]{}, *lvl_word_[2]{}, *lvl_note_{};
  lv_obj_t *lvl_pop_{}, *lvl_pop_msg_{};
  DemoScene demo_scene_ = DemoScene::Discharging;
  uint32_t demo_t0_ = 0;
  SettingId edit_id_ = SettingId::ReturnTime;
  int last_backlight_ = -1;
  esphome::ESPPreferenceObject pref_settings_, pref_batteries_, pref_gas_;

  // ---------------------------------------------------------------- objects
  lv_obj_t *root_{};
  // status bar
  lv_obj_t *bar_{}, *bar_dot_{}, *bar_state_{}, *bar_volts_{}, *bar_ble_{};
  lv_obj_t *bar_bg_{};
  // main screen
  lv_obj_t *main_{}, *ring_{}, *num_{}, *num_s_{}, *num_t_{}, *num_unit_{}, *ring_note_{}, *rune_obj_{}, *slash_{}, *hint_{};
  lv_obj_t *head_{}, *time_{}, *t_h_{}, *t_hu_{}, *t_m_{}, *t_mu_{}, *title_{}, *body_{}, *small_{}, *reconnect_{};
  lv_obj_t *met_lbl_[2]{}, *met_row_[2]{}, *met_val_[2]{}, *graph_{}, *graph_lbl_{}, *graph_peak_{}, *frame_[3]{};
  lv_color_t tick_[kRingTicks];
  Pulse pulse_;
  History hist_, demo_hist_;
  uint64_t hist_mac_ = 0;
  uint32_t graph_sum_ = 0;
  // details
  lv_obj_t *det_{}, *tab_btn_[5]{}, *tab_lbl_[5]{}, *tab_gas_{}, *tab_cells_{}, *tab_batt_{}, *tab_set_{};
  lv_obj_t *cells_head_{}, *cell_bar_[8]{}, *cell_bar_fill_[8]{}, *cell_val_[8]{}, *cell_name_[8]{}, *cell_tag_[8]{},
      *cell_tag_lbl_[8]{};
  lv_obj_t *delta_val_{}, *delta_unit_{}, *avg_val_{}, *bal_val_{}, *delta_note_{};
  lv_obj_t *tile_lbl_[9]{}, *tile_val_[9]{}, *tile_unit_[9]{}, *alarm_ring_{}, *alarm_check_{}, *alarm_bang_{}, *alarm_text_{},
      *alarm_dot_[3]{}, *alarm_line_[3]{};
  lv_obj_t *set_val_[13]{}, *set_pg_[2]{};
  int set_page_ = 0;
  lv_obj_t *mini_{}, *mini_val_{}, *mini_fill_{};  // propane under the ring
  lv_obj_t *gas_tank_{}, *gas_pct_{}, *gas_status_{}, *gas_val_[6]{}, *gas_unit_[6]{};
  int gas_drawn_px_ = -1;
  lv_color_t gas_col_ = C_GAS;
  lv_obj_t *gas_pop_{}, *gas_row_val_[3]{};
  // picker
  lv_obj_t *pick_{}, *pick_title_{}, *pick_status_{}, *pick_row_[4]{}, *pick_name_[4]{}, *pick_mac_[4]{}, *pick_bar_[4][4]{};
  lv_obj_t *pick_back_{}, *pick_demo_{}, *prev_hint_{}, *prev_label_{}, *prev_soc_{}, *prev_line_{}, *prev_save_{},
      *prev_save_lbl_{}, *prev_forget_{}, *prev_forget_lbl_{};
  uint64_t pick_row_mac_[4]{};
  // popups and top layer
  lv_obj_t *edit_{}, *edit_note_{}, *edit_title_{}, *edit_row_[2]{}, *edit_dot_[2]{}, *edit_lbl_[2]{}, *edit_val_[2]{};
  lv_obj_t *demo_tag_{}, *demo_pop_{}, *demo_btn_[(int) DemoScene::Count]{}, *shield_{};

  // ================================================================ persistence
  void load_() {
    pref_settings_ = esphome::global_preferences->make_preference<Settings>(0x42534554u, true);  // "BSET"
    pref_batteries_ = esphome::global_preferences->make_preference<SavedBatteries>(0x42424154u, true);  // "BBAT"
    Settings s;
    if (pref_settings_.load(&s)) s_ = sanitize(s);
    SavedBatteries b;
    if (pref_batteries_.load(&b)) saved_ = sanitize(b);
    pref_gas_ = esphome::global_preferences->make_preference<SavedPropane>(0x4250524Fu, true);  // "BPRO"
    SavedPropane g;
    if (pref_gas_.load(&g)) cfg_ = sanitize(g);
    pref_level_ = esphome::global_preferences->make_preference<LevelCal>(0x424C564Cu, true);  // "BLVL"
    LevelCal lc;
    if (pref_level_.load(&lc)) lvl_cal_ = sanitize(lc);
    ESP_LOGI(TAG_UI, "Saved battery: %s", has_battery(saved_) ? saved_.items[0].name : "none");
  }
  void save_settings_() {
    pref_settings_.save(&s_);
    esphome::global_preferences->sync();
    settings_dirty_ = false;
  }
  void save_gas_() {
    gas_dirty_ = false;
    if (demo_on_ || gas_test_) return;  // the demo's and the test build's sensor are pretend
    pref_gas_.save(&cfg_);
    esphome::global_preferences->sync();
  }
  void save_batteries_() {
    pref_batteries_.save(&saved_);
    esphome::global_preferences->sync();
  }

  // ================================================================ connection
  // Who the BLE client should talk to right now.
  uint64_t wanted_mac_() const {
    if (demo_on_ || link_.paused) return 0;
    if (ui_.page == Page::Picker && !pick_gas_) return picker_.previewing;
    return mac_to_use(saved_, compiled_mac_);
  }
  Bms kind_of_(uint64_t mac) const {
    if (!mac) return Bms::Unknown;
    if (has_battery(saved_) && saved_.items[0].mac == mac) return saved_.items[0].kind;
    const Found *f = picker_.find(mac);
    return f ? f->kind : compiled_kind_;
  }
  void apply_connection_() {
    uint64_t mac = wanted_mac_();
    if (mac != connected_mac_) {
      d = Snapshot{};
      link_.ever = false;
      boot_ms_ = esphome::millis();  // fresh grace for the new link
      filt_ = CurrentFilter{};
    }
    if (mac && mac != hist_mac_) { hist_.clear(); hist_mac_ = mac; }  // another battery: start its graph over
    connected_mac_ = mac;
    connected_kind_ = kind_of_(mac);
    if (hooks.connect) hooks.connect(mac, connected_kind_);
    apply_propane_();
  }
  // Which propane sensor to listen to: the one being previewed, or the saved one if it is shown.
  void apply_propane_() {
    uint64_t mac = 0;
    if (demo_on_) mac = 0;
    else if (ui_.page == Page::Picker && pick_gas_ && gas_picker_.previewing) mac = gas_picker_.previewing;
    else if (propane_on(cfg_)) mac = cfg_.mac;
    if (mac != gas_mac_) { gas_.reset(esphome::millis()); gas_was_ = PropaneState::Waiting; }
    gas_mac_ = mac;
    if (hooks.propane) hooks.propane(mac);
    layout_tabs_();
  }

  // ================================================================ backlight
  void apply_backlight_(bool force) {
    int pct = ui_.backlight_pct(s_);
    if (!force && pct == last_backlight_) return;
    last_backlight_ = pct;
    if (hooks.backlight) hooks.backlight(pct / 100.0f);
  }

  // ================================================================ navigation
  // Screens that are rarely open exist only while they are: LVGL objects cost a lot of
  // memory, and this board has little to spare. Deleted a moment later, because the tap
  // that closes one is usually on a button inside it.
  static void drop_(lv_obj_t *&o) {
    if (!o) return;
    show(o, false);
    lv_obj_delete_async(o);
    o = nullptr;
  }
  static App *self(lv_event_t *e) { return (App *) lv_event_get_user_data(e); }
  // The tabs in order. Propane is only there while a sensor is saved and shown,
  // Level only while the level sensor is answering.
  static Page tab_page_(int i) {
    static const Page pages[5] = {Page::Cells, Page::Battery, Page::Propane, Page::Level, Page::Settings};
    return pages[i];
  }
  bool tab_on_(int i) {
    if (i == 2) return propane_on(gas_cfg_());
    if (i == 3) return level_here_;
    return true;
  }
  void layout_tabs_() {
    if (!tab_btn_[0]) return;
    int n = 0;
    for (int i = 0; i < 5; i++) n += tab_on_(i);
    int w = n == 3 ? 124 : n == 4 ? 91 : 72, gap = n == 3 ? 8 : n == 4 ? 6 : 5, x = 12;
    for (int i = 0; i < 5; i++) {
      bool on = tab_on_(i);
      show(tab_btn_[i], on);
      if (!on) continue;
      lv_obj_set_x(tab_btn_[i], x);
      lv_obj_set_width(tab_btn_[i], w);
      lv_obj_set_x(tab_lbl_[i], w / 2 - 1 - 60);
      x += w + gap;
    }
  }
  void open_(Page p) {
    if (p == Page::Main) set_page_ = 0;  // Settings opens on its first page (it keeps its page through the picker)
    ui_.open(p, esphome::millis());
    show(main_, p == Page::Main);
    show(bar_, p == Page::Main);
    show(det_, p == Page::Cells || p == Page::Battery || p == Page::Settings || p == Page::Propane || p == Page::Level);
    show(pick_, p == Page::Picker);
    layout_tabs_();
    for (int i = 0; i < 5; i++) {
      bool on = p == tab_page_(i);
      set_bg(tab_btn_[i], on ? C_ACCENT : C_PANEL);
      set_border(tab_btn_[i], on ? C_ACCENT : C_LINE, 1);
      set_fg(tab_lbl_[i], on ? C_BG : C_SEC);
    }
    if (p == Page::Cells) { if (!tab_cells_) build_cells_tab_(); } else drop_(tab_cells_);
    if (p == Page::Battery) { if (!tab_batt_) build_batt_tab_(); } else drop_(tab_batt_);
    if (p == Page::Settings) { if (!tab_set_) build_set_tab_(); } else drop_set_tab_();
    if (p == Page::Propane) { if (!tab_gas_) build_gas_tab_(); } else drop_(tab_gas_);
    if (p == Page::Level) { if (!tab_lvl_) build_level_tab_(); } else drop_(tab_lvl_);
  }
  void open_picker_(bool from_settings, bool propane = false) {
    picker_from_settings_ = from_settings;
    pick_gas_ = propane;
    picker_.previewing = 0;
    gas_picker_.clear();
    forget_armed_ms_ = 0;
    open_(Page::Picker);
    apply_connection_();
  }
  void close_picker_() {
    if (pick_gas_) { gas_picker_.previewing = 0; open_(Page::Settings); apply_propane_(); return; }
    picker_.previewing = 0;
    bool any = has_battery(saved_) || compiled_mac_;
    open_(!any ? Page::Picker : picker_from_settings_ ? Page::Settings : Page::Main);  // back where it came from
    apply_connection_();
  }
  void start_demo_() {
    demo_on_ = true;
    demo_t0_ = esphome::millis();
    demo_history(demo_scene_, demo_hist_);
    demo_gas_start_();
    picker_.previewing = 0;
    link_.paused = false;
    open_(Page::Main);
    apply_connection_();
  }
  void stop_demo_() {
    demo_on_ = false;
    link_ = Link{};
    connected_mac_ = 1;  // force a reset of the data
    gas_mac_ = 1;
    apply_connection_();
    if (boot_into_picker(saved_, compiled_mac_, false)) open_picker_(false);
    else open_(Page::Main);
  }

  // ================================================================ build
  void build_() {
    build_main_();
    build_details_();
    build_picker_();
    build_top_();
  }

  // ---------------------------------------------------------------- the ring
  // One object that draws 56 ticks itself: far less RAM than 56 LVGL objects, and only
  // the ticks whose color changed get redrawn, so the moving pulse is cheap.
  static constexpr int kRingSize = 240, kRingR = 112, kRingW = 20, kRingStart = 130, kRingStep = 5, kRingArc = 3;
  void build_ring_(lv_obj_t *p) {
    ring_ = box(p, 12, 42, kRingSize, kRingSize, C_BG, 0, 0, C_LINE, LV_OPA_TRANSP);
    for (auto &c : tick_) c = C_PANEL2;
    lv_obj_add_event_cb(ring_, [](lv_event_t *e) { self(e)->paint_ring_(e); }, LV_EVENT_DRAW_MAIN, this);
  }
  void tick_area_(int i, lv_area_t *a) const {
    lv_area_t o;
    lv_obj_get_coords(ring_, &o);
    int s = kRingStart + i * kRingStep;
    lv_draw_arc_get_area(o.x1 + kRingSize / 2, o.y1 + kRingSize / 2, kRingR, s, s + kRingArc, kRingW, false, a);
  }
  void paint_ring_(lv_event_t *e) {
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t o;
    lv_obj_get_coords(ring_, &o);
    lv_draw_arc_dsc_t arc;
    lv_draw_arc_dsc_init(&arc);
    arc.center.x = o.x1 + kRingSize / 2;
    arc.center.y = o.y1 + kRingSize / 2;
    // thin guide line inside the ticks
    arc.radius = kRingR - kRingW - 7;
    arc.width = 1;
    arc.color = C_LINE;
    arc.start_angle = kRingStart;
    arc.end_angle = kRingStart + (kRingTicks - 1) * kRingStep + kRingArc;
    lv_draw_arc(layer, &arc);
    arc.radius = kRingR;
    arc.width = kRingW;
    for (int i = 0; i < kRingTicks; i++) {
      lv_area_t a;
      tick_area_(i, &a);
      const lv_area_t &c = layer->_clip_area;
      if (a.x2 < c.x1 || a.x1 > c.x2 || a.y2 < c.y1 || a.y1 > c.y2) continue;  // not in this strip
      arc.color = tick_[i];
      arc.start_angle = kRingStart + i * kRingStep;
      arc.end_angle = arc.start_angle + kRingArc;
      lv_draw_arc(layer, &arc);
    }
  }
  // `lo`..`hi` is the color blend along the lit part; the pulse brightens toward white.
  struct RingLook {
    float pct = 0;                // how much is lit
    lv_color_t lo, hi;
    float speed = 0;              // pulse, ticks per second; 0 = still
    bool out = false;             // pulse runs from the level down (energy leaving)
    bool sweep = false;           // nothing lit: the pulse searches the whole ring
  };
  void draw_ring_(const RingLook &r, uint32_t now) {
    bool still = r.speed <= 0 || ui_.dimmed;
    float lit = std::isnan(r.pct) ? 0 : r.pct / 100.0f * kRingTicks;
    float span = r.sweep ? kRingTicks : (r.out ? std::ceil(lit) : kRingTicks);
    if (!still) pulse_.update(now, r.speed, span);
    else pulse_.last_ms = now;
    for (int i = 0; i < kRingTicks; i++) {
      float f = r.sweep ? 0 : ring_fill(r.pct, i);
      lv_color_t off = mixc(C_PANEL2, r.hi, 0.06f);
      lv_color_t on = mixc(r.lo, r.hi, lit > 1 ? i / lit : 1);
      float g = still ? 0 : pulse_.glow(i, span, r.out);
      lv_color_t c = mixc(mixc(off, on, f), f > 0.5f ? C_WHITE : r.hi, g * (f > 0.5f || r.sweep ? 0.75f : 0.45f));
      if (same(c, tick_[i])) continue;
      tick_[i] = c;
      lv_area_t a;
      tick_area_(i, &a);
      lv_obj_invalidate_area(ring_, &a);
    }
  }

  // ---------------------------------------------------------------- the 2-hour graph
  static constexpr int kGraphW = kHistoryBars * 4, kGraphH = 54;
  void paint_graph_(lv_event_t *e) {
    lv_layer_t *layer = lv_event_get_layer(e);
    const History &h = demo_on_ ? demo_hist_ : hist_;
    lv_area_t o;
    lv_obj_get_coords(graph_, &o);
    lv_draw_fill_dsc_t f;
    lv_draw_fill_dsc_init(&f);
    f.opa = LV_OPA_COVER;
    int peak = h.peak();
    for (int i = 0; i < kHistoryBars; i++) {
      int bh = history_bar_h(h.watts[i], peak, kGraphH);
      // use is grey, charging blue; older bars fade back and the newest is brightest
      bool last = i == kHistoryBars - 1;
      lv_color_t c = h.watts[i] > 0 ? C_BLUE : (last ? C_TXT : C_SEC);
      f.color = bh ? mixc(C_BG, c, last ? 1.0f : 0.30f + 0.40f * i / kHistoryBars) : C_PANEL2;
      lv_area_t a = {o.x1 + i * 4, o.y2 - (bh ? bh : 1) + 1, o.x1 + i * 4 + 2, o.y2};
      lv_draw_fill(layer, &f, &a);
    }
  }
  void draw_graph_() {
    const History &h = demo_on_ ? demo_hist_ : hist_;
    uint32_t sum = 2166136261u ^ (uint32_t) demo_on_;
    for (int16_t w : h.watts) sum = (sum ^ (uint16_t) w) * 16777619u;
    if (sum != graph_sum_) { graph_sum_ = sum; lv_obj_invalidate(graph_); }
    char a[24];
    std::snprintf(a, sizeof(a), "PEAK %d W", h.peak());
    set_text(graph_peak_, h.peak() ? a : "");
  }

  // ---------------------------------------------------------------- main screen
  // Every state uses the same layout: the ring on the left with one big number, and what
  // it means on the right. Color says the state from across the camper.
  static constexpr int RX = 270, RW = kGraphW;  // right column
  void build_main_() {
    main_ = layer(root_);
    lv_obj_set_clickable(main_, true);
    lv_obj_add_event_cb(main_, [](lv_event_t *e) { self(e)->on_main_tap_(); }, LV_EVENT_CLICKED, this);
    // status bar; solid color during a warning
    bar_ = layer(root_);
    bar_bg_ = box(bar_, 0, 0, W, 34, C_BG);
    bar_dot_ = box(bar_, 16, 13, 9, 9, C_OK, LV_RADIUS_CIRCLE);
    bar_state_ = text(bar_, F.sb12, C_TXT, 33, 10, "", 2);
    bar_volts_ = rtext(bar_, F.sb12, C_SEC, W - 42, 10, 120, "", 1);
    bar_ble_ = text(bar_, F.icon16, C_OK, W - 30, 9, LV_SYMBOL_BLUETOOTH);

    build_ring_(main_);
    const int cx = 12 + kRingSize / 2, cy = 42 + kRingSize / 2;
    num_ = ctext(main_, F.b112, C_TXT, cx, cy - 78, 180, "--");
    num_s_ = ctext(main_, F.b84, C_TXT, cx, cy - 60, 190, "");
    num_t_ = ctext(main_, F.b48, C_TXT, cx, cy - 33, 190, "");
    num_unit_ = ctext(main_, F.b28, C_OK, cx, cy + 38, 120, "%");
    ring_note_ = ctext(main_, F.sb13, C_SEC, cx, cy + 84, 130, "");
    note_y_ = cy + 84;
    rune_obj_ = rune_(main_, cx, cy, 34, C_SEC, 5);
    slash_ = poly(main_, {{cx - 34, cy + 34}, {cx + 34, cy - 34}}, C_AMBER, 5);

    // right column
    head_ = text(main_, F.sb12, C_SEC, RX, 50, "", 2);
    time_ = baseline_row(main_, RX - 2, 62, 3);
    t_h_ = row_part(time_, F.b48, F.b48, C_TXT, "--");
    t_hu_ = row_part(time_, F.b20, F.b48, C_SEC, "h");
    t_m_ = row_part(time_, F.b48, F.b48, C_TXT, "");
    lv_obj_set_style_margin_left(t_m_, 7, 0);
    t_mu_ = row_part(time_, F.b20, F.b48, C_SEC, "m");
    title_ = text(main_, F.b28, C_TXT, RX, 46, "");
    body_ = text(main_, F.m16, C_SEC, RX, 86, "");
    lv_obj_set_width(body_, W - RX - 8);
    lv_label_set_long_mode(body_, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(body_, 3, 0);
    small_ = text(main_, F.sb12, C_MUTED, RX, 174, "", 1);
    static const char *units[2] = {"W", "A"};
    for (int i = 0; i < 2; i++) {
      int x = RX + i * 104;
      met_lbl_[i] = text(main_, F.sb12, C_SEC, x, 130, "", 1);
      met_row_[i] = baseline_row(main_, x, 143, 4);
      met_val_[i] = row_part(met_row_[i], F.b34, F.b34, C_TXT, "--");
      row_part(met_row_[i], F.sb17, F.b34, C_SEC, units[i]);
    }
    graph_lbl_ = text(main_, F.sb12, C_MUTED, RX, 200, "LAST 2 H", 1);
    graph_peak_ = rtext(main_, F.sb12, C_MUTED, RX + RW, 200, 110, "", 1);
    graph_ = box(main_, RX, 222, kGraphW, kGraphH, C_BG, 0, 0, C_LINE, LV_OPA_TRANSP);
    lv_obj_add_event_cb(graph_, [](lv_event_t *e) { self(e)->paint_graph_(e); }, LV_EVENT_DRAW_MAIN, this);

    reconnect_ = button(main_, RX, 222, RW, 46, C_PANEL2, C_ACCENT, 2, 14, [](lv_event_t *e) { self(e)->reconnect_now_(); }, this);
    ctext(reconnect_, F.sb17, C_TXT, RW / 2 - 2, 11, RW - 8, "Reconnect now");
    // No "tap for details": a tap anywhere opens them. This is only for "check the battery is on".
    hint_ = ctext(main_, F.sb12, C_MUTED, W / 2, 295, 440, "", 2);
    // propane, small, in the gap under the ring; shaped like the tank
    mini_ = box(main_, cx - 60, 266, 124, 40, C_BG, 0, 0, C_LINE, LV_OPA_TRANSP);
    text(mini_, F.sb12, C_SEC, 0, 4, "PROPANE", 1);
    mini_val_ = rtext(mini_, F.sb17, C_TXT, 121, 0, 50, "--");
    lv_obj_t *cap = box(mini_, 0, 23, 120, 14, C_PANEL2, 7, 1, C_LINE);
    mini_fill_ = box(cap, 2, 2, 0, 8, C_GAS, 4);
    show(mini_, false);
    // colored frame during a warning (four strips, so pulsing it redraws very little)
    frame_[0] = box(main_, 0, 34, 4, H - 34, C_AMBER);
    frame_[1] = box(main_, W - 4, 34, 4, H - 34, C_AMBER);
    frame_[2] = box(main_, 0, H - 4, W, 4, C_AMBER);
  }
  // The Bluetooth rune drawn with one line, centered on (cx, cy), half-height s.
  lv_obj_t *rune_(lv_obj_t *p, int cx, int cy, int s, lv_color_t c, int w) {
    using P = lv_value_precise_t;
    int h = s, q = s / 2;
    return poly(p, {{P(cx - q), P(cy - q)}, {P(cx + q), P(cy + q)}, {P(cx), P(cy + h)}, {P(cx), P(cy - h)},
                    {P(cx + q), P(cy - q)}, {P(cx - q), P(cy + q)}}, c, w);
  }
  void on_main_tap_() {
    if (ui_.on_touch(esphome::millis())) return;  // only woke it
    if (screen_ == Screen::Paused) return;         // its button does the work
    open_(Page::Cells);
  }
  void reconnect_now_() {
    link_.cancel_pause(esphome::millis());
    apply_connection_();
  }

  // solid = warning: the whole bar takes the color.
  void status_(const char *state, lv_color_t col, bool solid = false, bool hollow = false) {
    lv_color_t ink = solid ? C_BG : C_TXT;
    set_bg(bar_bg_, solid ? col : C_BG);
    set_text(bar_state_, state);
    set_fg(bar_state_, hollow ? C_SEC : ink);
    set_fg(bar_volts_, solid ? ink : C_SEC);
    set_fg(bar_ble_, solid ? ink : C_SEC);
    set_bg(bar_dot_, solid ? ink : (hollow ? C_BG : col));
    set_border(bar_dot_, col, hollow ? 2 : 0);
    char v[16], t[20];
    fmt_num(v, sizeof(v), d.voltage, 1);
    std::snprintf(t, sizeof(t), "%s V", v);
    set_text(bar_volts_, std::isnan(d.voltage) || screen_ == Screen::NoConnection || screen_ == Screen::Paused ? "" : t);
  }
  // The big number: the longer it is, the smaller the font, so it never touches the ring.
  void number_(const char *n, const char *unit, lv_color_t col, const char *note) {
    size_t len = std::strlen(n);
    lv_obj_t *use = len <= 2 ? num_ : (len == 3 ? num_s_ : num_t_);
    for (auto *o : {num_, num_s_, num_t_}) show(o, o == use);
    set_text(use, n);
    set_text(num_unit_, unit);
    set_fg(num_unit_, col);
    set_text(ring_note_, note);
  }
  void time_row_(const HM &t) {
    char a[8], b[8];
    bool two = t.valid && !t.over && t.h > 0;
    if (!t.valid) std::snprintf(a, sizeof(a), "--");
    else if (t.over) std::snprintf(a, sizeof(a), "99+");
    else std::snprintf(a, sizeof(a), "%d", t.h > 0 ? t.h : t.m);
    std::snprintf(b, sizeof(b), "%02d", two ? t.m : 0);
    set_text(t_h_, a);
    set_text(t_hu_, two || t.over ? "h" : "m");
    show(t_hu_, t.valid);
    set_text(t_m_, b);
    show(t_m_, two);
    show(t_mu_, two);
  }

  // The draw that time left is based on, in amps (negative = using): the average the
  // user picked, or the last few seconds.
  float use_amps_(float fa) const {
    if (!s_.avg_min || std::isnan(d.voltage) || d.voltage < 1) return fa;
    float w = (demo_on_ ? demo_hist_ : hist_).avg_use_w(s_.avg_min);
    return std::isnan(w) ? fa : -w / d.voltage;
  }

  lv_color_t gas_color_() const {
    return warn_.propane == Level::Red ? C_RED : warn_.propane == Level::Amber ? C_AMBER : C_GAS;
  }
  void draw_mini_() {
    // not during its own warning: the big ring shows it then
    bool on = propane_on(gas_cfg_()) && !(screen_ == Screen::Warning && warn_.cause == Cause::PropaneLow);
    show(mini_, on);
    if (!on) return;
    float p = gas_.live_pct();
    char a[12], v[8];
    fmt_num(v, sizeof(v), p, 0);
    std::snprintf(a, sizeof(a), std::isnan(p) ? "%s" : "%s%%", v);
    set_text(mini_val_, a);
    set_fg(mini_val_, std::isnan(p) ? C_SEC : C_TXT);
    int w = std::isnan(p) ? 0 : (int) std::lround(114 * p / 100);
    if (w > 0 && w < 4) w = 4;
    if (lv_obj_get_width(mini_fill_) != w) lv_obj_set_width(mini_fill_, w);
    set_bg(mini_fill_, gas_color_());
  }

  void draw_main_(uint32_t now, float fa) {
    Screen sc = screen_;
    bool live = sc != Screen::NoConnection && sc != Screen::Paused;
    bool warn = sc == Screen::Warning;
    float use = use_amps_(fa);
    // Resting still gets an estimate if enough was used lately (a fridge between cycles).
    bool using_ = flow_ == Flow::Discharging || (s_.avg_min && use <= -kFlowEnterA);
    bool timed = (sc == Screen::Discharging && using_) || sc == Screen::Charging;
    show(time_, timed);
    show(head_, live && !warn);
    show(title_, !timed);
    show(body_, !timed);
    show(small_, warn);
    show(graph_, live); show(graph_lbl_, live); show(graph_peak_, live);
    for (int i = 0; i < 2; i++) { show(met_lbl_[i], live && !warn); show(met_row_[i], live && !warn); }
    for (auto *f : frame_) show(f, warn);
    show(rune_obj_, sc == Screen::NoConnection);
    show(reconnect_, sc == Screen::Paused);
    show(hint_, sc == Screen::NoConnection);
    if (sc == Screen::NoConnection) { for (auto *o : {num_, num_s_, num_t_}) show(o, false); set_text(num_unit_, ""); set_text(ring_note_, ""); }
    bool connecting = link_.connecting(now, boot_ms_);
    show(slash_, sc == Screen::NoConnection && !connecting);
    set_y(title_, live ? (warn ? 46 : 70) : 92);
    set_y(body_, live ? (warn ? 84 : 102) : 134);
    set_fg(title_, C_TXT);

    char a[64], b[24], n[12];
    RingLook look;
    look.pct = d.soc;
    if (live) {
      draw_graph_();
      fmt_num(n, sizeof(n), d.soc, 0);
      if (!std::isnan(d.remaining_ah)) std::snprintf(b, sizeof(b), "%.0f AH", (double) d.remaining_ah);
      else b[0] = 0;
    }
    if (live && !warn) {
      fmt_num(a, sizeof(a), std::isnan(d.power) ? NAN : std::fabs(d.power), 0);
      set_text(met_val_[0], a);
      fmt_num(a, sizeof(a), std::isnan(d.current) ? NAN : std::fabs(d.current), 1);
      set_text(met_val_[1], a);
      set_text(met_lbl_[0], d.current > 0.05f ? "COMING IN" : "USING");
      set_text(met_lbl_[1], "CURRENT");
    }
    switch (sc) {
      case Screen::Discharging: {
        bool resting = flow_ == Flow::Resting;
        status_(resting ? "RESTING" : "ON BATTERY", C_OK);
        number_(n, "%", C_SEC, b);
        look.lo = C_OK_LO; look.hi = C_OK;
        look.out = true;
        look.speed = resting ? 0 : pulse_speed(d.power);
        int to = time_left_target(d.soc, s_);
        if (!timed) std::snprintf(a, sizeof(a), "BATTERY");
        else if (to) std::snprintf(a, sizeof(a), "TIME TO %d%%", to);
        else std::snprintf(a, sizeof(a), "TIME LEFT");
        set_text(head_, a);
        time_row_(time_left(d, use, to));
        set_text(title_, "Resting");
        set_text(body_, "");
        break;
      }
      case Screen::Charging: {
        status_("CHARGING", C_BLUE);
        number_(n, "%", C_BLUE, b);
        look.lo = rgb(112, 64, 255); look.hi = C_BLUE;
        look.speed = pulse_speed(d.power);
        set_text(head_, "FULL IN");
        time_row_(time_to_full(d, fa));
        break;
      }
      case Screen::Full: {
        status_("FULL", C_GREEN);
        number_("100", "%", C_GREEN, b);
        look.pct = 100;
        look.lo = C_FULL_LO; look.hi = C_GREEN;
        set_text(head_, "BATTERY");
        set_text(title_, "Full");
        set_text(body_, "");
        break;
      }
      case Screen::Warning: draw_warning_(now, fa, n, b, look); break;
      case Screen::NoConnection: {
        status_(connecting ? "CONNECTING" : "NO DATA", connecting ? C_OK : C_MUTED, false, true);
        look.sweep = true;
        look.lo = look.hi = connecting ? C_OK : C_SEC;
        look.speed = connecting ? 45 : 18;
        set_line(rune_obj_, connecting ? C_OK : C_SEC);
        set_text(title_, connecting ? "Connecting" : "No connection");
        if (connecting) set_text(body_, "Looking for your battery. This takes a few seconds.");
        else if (!link_.ever) set_text(body_, "No reading since start. Still trying.");
        else {
          age_text(link_.age_s(now), b, sizeof(b));
          std::snprintf(a, sizeof(a), "Last reading %s. Still trying.", b);
          set_text(body_, a);
        }
        break;
      }
      case Screen::Paused: {
        status_("PAUSED", C_OK);
        uint32_t left = link_.pause_left_s(now);
        mmss(left, a, sizeof(a));
        number_(a, "", C_OK, "");
        look.pct = left * 100000.0f / kAppPauseMs;
        look.lo = C_OK_LO; look.hi = C_OK;
        set_text(title_, "Phone's turn");
        set_text(body_, "Open your battery's app. The display reconnects after this.");
        break;
      }
    }
    draw_mini_();
    set_text(hint_, lv_obj_is_hidden(mini_) ? "CHECK THE BATTERY IS ON" : "");
    draw_ring_(look, now);
  }

  void draw_warning_(uint32_t now, float fa, const char *soc, const char *ah, RingLook &look) {
    bool red = warn_.level == Level::Red;
    lv_color_t col = red ? C_RED : C_AMBER;
    status_(red ? "ALERT" : "WARNING", col, true);
    look.lo = red ? rgb(130, 0, 40) : rgb(190, 70, 0);
    look.hi = col;
    look.out = d.current < 0;
    look.speed = flow_ == Flow::Discharging || flow_ == Flow::Charging ? pulse_speed(d.power) : 0;
    // the frame breathes: 1.6 s, between 35 % and full color
    float ph = 0.5f - 0.5f * std::cos((now % 1600) / 1600.0f * 2 * 3.14159265f);
    for (auto *f : frame_) set_bg(f, mixc(C_BG, col, ui_.dimmed ? 1.0f : 0.35f + 0.65f * ph));
    set_fg(title_, col);
    bool c = s_.units_c;
    char num[24], t[96], sm[48];
    const char *unit = "%", *note = ah;
    std::snprintf(num, sizeof(num), "%s", soc);
    CellStats cs = cell_stats(d);
    switch (warn_.cause) {
      case Cause::SocLow: {
        set_text(title_, red ? "Very low" : "Battery low");
        int to = time_left_target(d.soc, s_);
        HM left = flow_ == Flow::Charging ? HM{} : time_left(d, use_amps_(fa), to);
        if (left.valid && !left.over) {
          char hm[24];
          fmt_hm_inline(hm, sizeof(hm), left);
          if (to) std::snprintf(t, sizeof(t), "About %s until %d%%.", hm, to);
          else std::snprintf(t, sizeof(t), "About %s left.", hm);
        } else std::snprintf(t, sizeof(t), red ? "Charge now or cut the load." : "Charge it soon.");
        std::snprintf(sm, sizeof(sm), red ? "ALERT BELOW %d%%" : "WARNS BELOW %d%%", red ? s_.soc_red : s_.soc_amber);
        break;
      }
      case Cause::TooCold: {
        set_text(title_, "Too cold");
        std::snprintf(num, sizeof(num), "%d", temp_in_units(coldest_c(d), c));
        unit = unit_label(c); note = "BATTERY";
        std::snprintf(t, sizeof(t), "Battery is below %d%s. Don't charge until it warms.", limit_in_units(s_.temp_low_f, c),
                      unit_label(c));
        std::snprintf(sm, sizeof(sm), "CHARGE IS %s%%", soc);
        break;
      }
      case Cause::TooHot: {
        set_text(title_, "Too hot");
        std::snprintf(num, sizeof(num), "%d", temp_in_units(warmest_c(d), c));
        unit = unit_label(c); note = "BATTERY";
        std::snprintf(t, sizeof(t), "Battery is above %d%s. Ease the load and let it cool.",
                      limit_in_units(s_.temp_high_f, c), unit_label(c));
        std::snprintf(sm, sizeof(sm), "CHARGE IS %s%%", soc);
        break;
      }
      case Cause::PropaneLow: {
        set_text(title_, "Propane low");
        fmt_num(num, sizeof(num), gas_.live_pct(), 0);
        // Propane's own violet, so it can't be read as the battery's charge. Amber or red
        // stays on the bar, the frame and the title.
        note = "PROPANE";
        look.pct = gas_.live_pct();
        look.speed = 0;
        look.lo = mixc(C_BG, C_GAS, 0.4f);
        look.hi = C_GAS;
        std::snprintf(t, sizeof(t), "%s\nThe battery is at %s%%.", red ? "Refill it now." : "Refill it soon.", soc);
        std::snprintf(sm, sizeof(sm), red ? "ALERT BELOW %d%%" : "WARNS BELOW %d%%", red ? gas_cfg_().red : gas_cfg_().amber);
        break;
      }
      case Cause::CellGap: {
        set_text(title_, "Cells uneven");
        std::snprintf(num, sizeof(num), "%d", cs.delta_mv);
        unit = "mV"; note = "APART";
        std::snprintf(t, sizeof(t), "Cell %d is lowest. The balancer evens them out over time.", cs.low_index + 1);
        std::snprintf(sm, sizeof(sm), "CHARGE IS %s%%", soc);
        break;
      }
      default: {
        set_text(title_, "BMS alarm");
        std::snprintf(t, sizeof(t), "%s", d.alarms[0] ? d.alarms : "The BMS reports a problem.");
        std::snprintf(sm, sizeof(sm), "MORE IN THE PHONE APP");
      }
    }
    bool gas = warn_.cause == Cause::PropaneLow;
    number_(num, unit, gas ? C_GAS : col, note);
    set_fg(ring_note_, gas ? C_GAS : C_SEC);
    if (lv_obj_get_style_text_font(ring_note_, LV_PART_MAIN) != (gas ? F.b20 : F.sb13)) {
      lv_obj_set_style_text_font(ring_note_, gas ? F.b20 : F.sb13, 0);
      lv_obj_set_y(ring_note_, note_y_ - (gas ? 4 : 0));  // the bigger font sits a little higher
    }
    set_text(body_, t);
    set_text(small_, sm);
  }

  // ---------------------------------------------------------------- details
  void build_details_() {
    det_ = layer(root_);
    static const char *names[5] = {"Cells", "Battery", "Propane", "Level", "Settings"};
    for (int i = 0; i < 5; i++) {
      tab_btn_[i] = button(det_, 12 + i * 132, 10, 124, 44, C_PANEL, C_LINE, 1, 14, [](lv_event_t *e) {
        App *a = self(e);
        lv_obj_t *t = (lv_obj_t *) lv_event_get_target(e);
        for (int k = 0; k < 5; k++) if (a->tab_btn_[k] == t) a->open_(tab_page_(k));
      }, this);
      tab_lbl_[i] = ctext(tab_btn_[i], F.sb17, C_SEC, 61, 11, 120, names[i]);
    }
    lv_obj_t *home = button(det_, W - 12 - 60, 10, 60, 44, C_PANEL, C_LINE, 1, 14,
                            [](lv_event_t *e) { self(e)->open_(Page::Main); }, this);
    ctext(home, F.icon28, C_ACCENT, 29, 6, 50, LV_SYMBOL_HOME);
  }

  // Each tab is built when it's opened and deleted when it's left (about 15 KB each): with
  // all of them built at once, Bluetooth was short of memory to start.
  void build_cells_tab_() {
    tab_cells_ = layer(det_);
    cells_head_ = text(tab_cells_, F.sb12, C_MUTED, 24, 68, "", 1);
    for (int i = 0; i < 8; i++) {
      cell_bar_[i] = box(tab_cells_, 22, 92, 66, 154, C_PANEL, 10, 1, C_LINE);
      cell_bar_fill_[i] = box(cell_bar_[i], 0, -6, 54, 0, C_OK, 4);
      lv_obj_set_align(cell_bar_fill_[i], LV_ALIGN_BOTTOM_MID);
      lv_obj_set_style_bg_grad_dir(cell_bar_fill_[i], LV_GRAD_DIR_VER, 0);
      lv_obj_set_style_bg_grad_color(cell_bar_fill_[i], mixc(C_PANEL, C_OK, 0.35f), 0);
      cell_val_[i] = ctext(tab_cells_, F.b20, C_TXT, 55, 252, 84, "");
      cell_name_[i] = ctext(tab_cells_, F.sb12, C_SEC, 55, 276, 84, "", 1);
      cell_tag_[i] = box(tab_cells_, 0, 0, 44, 16, C_AMBER, 8);
      cell_tag_lbl_[i] = ctext(cell_tag_[i], F.sb12, C_BG, 22, 0, 44, "");
    }
    box(tab_cells_, 356, 68, W - 12 - 356, 222, C_PANEL, 14, 1, C_LINE);
    text(tab_cells_, F.sb12, C_SEC, 370, 80, "DELTA", 1);
    lv_obj_t *r = baseline_row(tab_cells_, 370, 96, 5);
    delta_val_ = row_part(r, F.b48, F.b48, C_GREEN, "--");
    delta_unit_ = row_part(r, F.sb13, F.b48, C_SEC, "mV");
    text(tab_cells_, F.sb12, C_SEC, 370, 162, "AVERAGE", 1);
    avg_val_ = text(tab_cells_, F.b20, C_TXT, 370, 178, "--");
    text(tab_cells_, F.sb12, C_SEC, 370, 214, "BALANCING", 1);
    bal_val_ = text(tab_cells_, F.b20, C_TXT, 370, 230, "--");
    delta_note_ = text(tab_cells_, F.sb12, C_MUTED, 370, 264, "", 1);
  }
  void build_batt_tab_() {
    tab_batt_ = layer(det_);
    static const char *labels[9] = {"VOLTAGE", "CURRENT", "POWER", "REMAINING", "CAPACITY", "CYCLES",
                                    "BATTERY T1", "BATTERY T2", "BMS (MOS)"};
    for (int i = 0; i < 9; i++) {
      int rr = i / 3, cc = i % 3, x = 12 + cc * 112, y = 66 + rr * 76;
      lv_obj_t *t = box(tab_batt_, x, y, 104, 70, C_PANEL, 12, 1, C_LINE);
      tile_lbl_[i] = text(t, F.sb12, C_SEC, 11, 8, labels[i], 1);
      lv_obj_t *row = baseline_row(t, 11, 26, 4);
      tile_val_[i] = row_part(row, F.b28, F.b28, i == 4 ? C_SEC : C_TXT, "--");
      tile_unit_[i] = row_part(row, F.sb13, F.b28, C_SEC, "");
    }
    int ax = 12 + 3 * 112;
    lv_obj_t *al = box(tab_batt_, ax, 66, W - 12 - ax, 222, C_PANEL, 12, 1, C_LINE);
    text(al, F.sb12, C_SEC, 13, 8, "BMS ALARMS", 1);
    alarm_ring_ = box(al, 60 - 26, 58 - 26, 52, 52, C_PANEL, LV_RADIUS_CIRCLE, 3, C_GREEN, LV_OPA_TRANSP);
    alarm_check_ = poly(al, {{49, 59}, {56, 66}, {71, 50}}, C_GREEN, 4);
    alarm_bang_ = ctext(al, F.b28, C_RED, 60, 40, 30, "!");
    alarm_text_ = text(al, F.b20, C_TXT, 13, 92, "None");
    lv_obj_set_width(alarm_text_, 98);
    lv_label_set_long_mode(alarm_text_, LV_LABEL_LONG_DOT);
    static const char *sw[3] = {"Charge", "Discharge", "Balancing"};
    for (int i = 0; i < 3; i++) {
      alarm_dot_[i] = box(al, 13, 140 + i * 24, 7, 7, C_GREEN, LV_RADIUS_CIRCLE);
      alarm_line_[i] = text(al, F.sb13, C_SEC, 26, 133 + i * 24, sw[i]);
    }
  }

  // Settings tab: two pages, so the rows can be big enough to hit on this resistive
    // screen (44 px). Page 1 is how it looks and warns, page 2 what it connects to.
  void build_set_tab_() {
    tab_set_ = layer(det_);
    static const char *heads[2][2] = {{"DISPLAY", "WARNINGS"}, {"BATTERY, PROPANE AND APP", "LEVEL"}};
    for (int p = 0; p < 2; p++) {
      set_pg_[p] = layer(tab_set_);
      text(set_pg_[p], F.sb12, C_SEC, 16, 62, heads[p][0], 2);
      text(set_pg_[p], F.sb12, C_SEC, 250, 62, heads[p][1], 2);
      // the last slot on the right turns the page
      int x, y;
      slot_xy_(1, 4, x, y);
      lv_obj_t *b = button(set_pg_[p], x, y, 222, kSetRowH, C_PANEL2, C_LINE, 1, 12, [](lv_event_t *e) {
        App *a = self(e);
        a->show_set_page_(1 - a->set_page_);
      }, this);
      text(b, F.sb13, C_TXT, 13, 13, p ? "Display and warnings" : "Battery, propane, level");
      rtext(b, F.icon16, C_ACCENT, 222 - 13, 12, 30, p ? LV_SYMBOL_LEFT : LV_SYMBOL_RIGHT);
    }
    static const char *rows[13] = {"Go back after", "Dim after", "Brightness", "Time left", "Units",
                                   "Low charge", "Cell delta", "Temperature", "Battery", "Phone app",
                                   "Propane", "Screen faces", "Set level"};
    for (int i = 0; i < 13; i++) {
      int page, x, y;
      setting_xy_(i, page, x, y);
      lv_obj_t *b = button(set_pg_[page], x, y, 222, kSetRowH, C_PANEL, C_LINE, 1, 12, [](lv_event_t *e) {
        App *a = self(e);
        a->on_setting_row_((int) (intptr_t) lv_obj_get_user_data((lv_obj_t *) lv_event_get_target(e)));
      }, this);
      lv_obj_set_user_data(b, (void *) (intptr_t) i);
      text(b, F.sb13, C_SEC, 13, 13, rows[i]);
      set_val_[i] = rtext(b, F.sb17, C_TXT, 222 - 13, 11, i == 8 ? 136 : 124, "");
      if (i == 8) {  // battery names can be long
        lv_obj_set_style_text_font(set_val_[i], F.sb13, 0);
        lv_obj_set_y(set_val_[i], 13);
        lv_label_set_long_mode(set_val_[i], LV_LABEL_LONG_DOT);
        lv_obj_set_height(set_val_[i], F.sb13->line_height);
      }
    }
    show_set_page_(set_page_);
  }
  void drop_set_tab_() {
    if (!tab_set_) return;
    drop_(tab_set_);
    set_pg_[0] = set_pg_[1] = nullptr;
  }
  static constexpr int kSetRowH = 44;
  static void slot_xy_(int col, int slot, int &x, int &y) { x = 12 + col * 234; y = 80 + slot * 48; }
  // Where each Settings row sits: page, then column and slot on it.
  static void setting_xy_(int row, int &page, int &x, int &y) {
    static const uint8_t where[13][3] = {{0, 0, 0}, {0, 0, 1}, {0, 0, 2}, {0, 0, 3}, {0, 0, 4},  // display
                                         {0, 1, 0}, {0, 1, 1}, {0, 1, 2},                        // warnings
                                         {1, 0, 0}, {1, 0, 2}, {1, 0, 1},                        // battery, app, propane
                                         {1, 1, 0}, {1, 1, 1}};                                  // level
    page = where[row][0];
    slot_xy_(where[row][1], where[row][2], x, y);
  }
  void show_set_page_(int p) {
    set_page_ = p;
    if (!set_pg_[0]) return;
    show(set_pg_[0], p == 0);
    show(set_pg_[1], p == 1);
  }

  void draw_cells_() {
    if (!tab_cells_) return;
    CellStats cs = cell_stats(d);
    int n = d.cell_count > 8 ? 8 : d.cell_count;
    char a[48];
    bool even = cells_balanced(cs);
    if (n && even) std::snprintf(a, sizeof(a), "%d CELLS  \xC2\xB7  BALANCED", d.cell_count);
    else if (n) std::snprintf(a, sizeof(a), "%d CELLS  \xC2\xB7  ZOOMED TO \xC2\xB1%.0f MV", d.cell_count, (double) cell_window_mv(cs));
    set_text(cells_head_, n ? a : "WAITING FOR CELL DATA");
    int pitch = n ? 336 / n : 84, bw = pitch - 18;
    if (bw > 66) bw = 66;
    for (int i = 0; i < 8; i++) {
      bool on = i < n;
      show(cell_bar_[i], on); show(cell_val_[i], on); show(cell_name_[i], on);
      bool tag = on && !even && (i == cs.low_index || i == cs.high_index);
      show(cell_tag_[i], tag);
      if (!on) continue;
      int x = 22 + i * pitch;
      if (lv_obj_get_x(cell_bar_[i]) != x || lv_obj_get_width(cell_bar_[i]) != bw) {
        lv_obj_set_pos(cell_bar_[i], x, 92);
        lv_obj_set_width(cell_bar_[i], bw);
        lv_obj_set_width(cell_bar_fill_[i], bw - 12);
        lv_obj_set_x(cell_val_[i], x + bw / 2 - 42);
        lv_obj_set_x(cell_name_[i], x + bw / 2 - 42);
      }
      float v = d.cells[i];
      float frac = cell_level(v, cs);
      int fh = (int) std::lround((154 - 12) * frac);
      set_h(cell_bar_fill_[i], fh);
      std::snprintf(a, sizeof(a), "%.3f", (double) v);
      set_text(cell_val_[i], a);
      std::snprintf(a, sizeof(a), n > 4 ? "%d" : "CELL %d", i + 1);
      set_text(cell_name_[i], a);
      bool hi = tag && i == cs.high_index;
      lv_color_t col = !tag || warn_.gap == Level::Ok ? C_OK : (hi ? C_AMBER : C_BLUE);
      set_bg(cell_bar_fill_[i], col);
      lv_color_t deep = mixc(C_PANEL, col, 0.30f);
      if (!same(lv_obj_get_style_bg_grad_color(cell_bar_fill_[i], LV_PART_MAIN), deep))
        lv_obj_set_style_bg_grad_color(cell_bar_fill_[i], deep, 0);
      if (tag) {
        set_bg(cell_tag_[i], hi ? C_AMBER : C_BLUE);
        set_text(cell_tag_lbl_[i], hi ? "HIGH" : "LOW");
        int ty = 92 + 154 - 6 - fh - 22;
        if (ty < 70) ty = 70;
        lv_obj_set_pos(cell_tag_[i], x + bw / 2 - 22, ty);
      }
    }
    Level gl = warn_.gap;
    set_fg(delta_val_, gl == Level::Red ? C_RED : gl == Level::Amber ? C_AMBER : C_GREEN);
    if (n) std::snprintf(a, sizeof(a), "%.0f", (double) cs.delta_mv);
    set_text(delta_val_, n ? a : "--");
    fmt_num(a, sizeof(a), n ? cs.avg : NAN, 3);
    set_text(avg_val_, a);
    set_text(bal_val_, d.balancing ? "On" : "Off");
    std::snprintf(a, sizeof(a), "OK < %d MV", s_.delta_amber_mv);
    set_text(delta_note_, a);
  }

  void draw_battery_tab_() {
    if (!tab_batt_) return;
    char v[24];
    bool c = s_.units_c;
    auto tile = [&](int i, const char *val, const char *unit) { set_text(tile_val_[i], val); set_text(tile_unit_[i], unit); };
    fmt_num(v, sizeof(v), d.voltage, 2); tile(0, v, "V");
    fmt_num(v, sizeof(v), d.current, 1); tile(1, v, "A");
    fmt_num(v, sizeof(v), std::isnan(d.power) ? NAN : std::fabs(d.power), 0); tile(2, v, "W");
    fmt_num(v, sizeof(v), d.remaining_ah, 0); tile(3, v, "Ah");
    fmt_num(v, sizeof(v), capacity_or_default(d), 0); tile(4, v, "Ah");
    if (d.cycles >= 0) std::snprintf(v, sizeof(v), "%d", d.cycles); else std::snprintf(v, sizeof(v), "--");
    tile(5, v, "");
    float temps[3] = {d.temp1_c, d.temp2_c, d.mosfet_c};
    for (int i = 0; i < 3; i++) {
      int t = temp_in_units(temps[i], c);
      if (t == INT32_MIN) std::snprintf(v, sizeof(v), "--");
      else fmt_num(v, sizeof(v), (float) t, 0);
      tile(6 + i, v, unit_label(c));
    }
    // Many BMSes have one probe. Show something useful instead of "--".
    bool one = link_.ever && std::isnan(d.temp2_c), no_mos = link_.ever && std::isnan(d.mosfet_c);
    CellStats cs = cell_stats(d);
    set_text(tile_lbl_[6], one ? "BATTERY" : "BATTERY T1");
    set_text(tile_lbl_[7], one ? "CELL GAP" : "BATTERY T2");
    set_text(tile_lbl_[8], no_mos ? "AVG CELL" : "BMS (MOS)");
    if (one) {
      if (cs.valid) std::snprintf(v, sizeof(v), "%d", cs.delta_mv); else std::snprintf(v, sizeof(v), "--");
      tile(7, v, "mV");
    }
    if (no_mos) { fmt_num(v, sizeof(v), cs.valid ? cs.avg : NAN, 2); tile(8, v, "V"); }
    bool alarm = d.alarms[0] != 0;
    set_border(alarm_ring_, alarm ? C_RED : C_GREEN, 3);
    show(alarm_check_, !alarm);
    show(alarm_bang_, alarm);
    set_text(alarm_text_, alarm ? d.alarms : (link_.ever ? "None" : "--"));
    bool st[3] = {d.charge_on, d.discharge_on, d.balancing};
    static const char *on_t[3] = {"Charge  on", "Discharge  on", "Balancing"};
    static const char *off_t[3] = {"Charge  off", "Discharge  off", "Not balancing"};
    for (int i = 0; i < 3; i++) {
      set_bg(alarm_dot_[i], st[i] ? C_GREEN : (i == 2 ? C_MUTED : C_AMBER));
      set_text(alarm_line_[i], st[i] ? on_t[i] : off_t[i]);
    }
  }

  // Settings rows 0..4 = display column, 5..9 = warnings & battery column, 10 = propane.
  static SettingId row_setting_(int row) {
    static const SettingId ids[8] = {SettingId::ReturnTime, SettingId::DimDelay, SettingId::Brightness, SettingId::TimeAvg,
                                     SettingId::Units, SettingId::SocLimits, SettingId::DeltaLimits, SettingId::TempLimits};
    return ids[row];
  }
  void draw_settings_() {
    if (gas_pop_open_) draw_gas_pop_();
    if (!tab_set_) return;
    char a[40];
    for (int i = 0; i < 8; i++) { setting_text(s_, row_setting_(i), a, sizeof(a)); set_text(set_val_[i], a); }
    set_text(set_val_[8], has_battery(saved_) ? (saved_.items[0].name[0] ? saved_.items[0].name : "Saved") : "None saved");
    set_text(set_val_[9], demo_on_ ? "Off in demo" : "Pause 5 min");
    const SavedPropane &pc = gas_cfg_();
    set_text(set_val_[10], !pc.mac ? "Not set up" : pc.show ? "On" : "Off");
    set_text(set_val_[11], facing_name((Facing) lvl_cal_.facing));
    set_text(set_val_[12], !level_here_ ? "No sensor" : lvl_cal_.set ? "Set" : "Not set");
  }
  void on_setting_row_(int row) {
    if (row < 8) { open_edit_(row_setting_(row)); return; }
    if (row == 8) { open_picker_(true); return; }
    if (row == 11) {
      lvl_cal_.facing = (uint8_t) next_facing((Facing) lvl_cal_.facing);
      save_level_();
      return;
    }
    if (row == 12) { open_level_pop_(); return; }
    if (row == 10) {
      if (gas_cfg_().mac) open_gas_pop_();
      else if (!demo_on_) open_picker_(true, true);
      return;
    }
    if (demo_on_) return;
    link_.start_pause(esphome::millis());
    apply_connection_();
    open_(Page::Main);
  }

  // ---------------------------------------------------------------- level
  // Two spirit levels, each drawn the way it runs: side to side is a horizontal tube
  // (driver left, passenger right), front to back a vertical one (front at the top).
  // The bubble floats to the high end; in the green band is level. The inches to raise
  // lead each panel. Screen faces and Set level are in Settings.
  static constexpr int kTubeT = 26, kTubeLen[2] = {248, 150}, kBubL = 40, kBubT = 20;
  static constexpr float kTubeFullDeg = 3.0f;  // the bubble reaches the end at 3 degrees
  static int bub_travel_(int i) { return (kTubeLen[i] - 8 - kBubL) / 2; }
  static int band_half_(int i) { return kBubL / 2 + (int) (kLevelOkDeg / kTubeFullDeg * bub_travel_(i)) + 2; }
  void tick_level_(uint32_t now) {
    bool here = lvl_ms_ && now - lvl_ms_ < 5000;
    if (here == level_here_) return;
    level_here_ = here;
    ESP_LOGI(TAG_UI, "Level sensor %s", here ? "answering" : "not answering");
    if (!here && ui_.page == Page::Level) open_(Page::Main);
    else layout_tabs_();
  }
  Tilt tilt_() const { return level_tilt(lvl_f_.v, lvl_cal_, level_right, level_up); }
  // Where the bubble's near edge sits along tube i (from its inside start) for this tilt.
  static int bubble_at_(int i, float deg) {
    float f = deg / kTubeFullDeg;
    if (f > 1) f = 1;
    if (f < -1) f = -1;
    return 2 + bub_travel_(i) + (int) std::lround(f * bub_travel_(i));
  }
  void build_level_tab_() {
    tab_lvl_ = layer(det_);
    static const char *heads[2] = {"SIDE TO SIDE", "FRONT TO BACK"};
    const int px[2] = {12, 300}, pw[2] = {280, 168};
    lv_color_t tube_bg = mixc(C_BG, C_PANEL, 0.3f), band = mixc(C_PANEL, C_OK_LO, 0.55f);
    for (int i = 0; i < 2; i++) {
      lv_obj_t *t = box(tab_lvl_, px[i], 66, pw[i], 242, C_PANEL, 12, 1, C_LINE);
      text(t, F.sb12, C_SEC, 16, 14, heads[i], 1);
      lvl_head_[i] = text(t, F.sb13, C_SEC, 16, 132, "");
      lv_obj_t *row = baseline_row(t, 16, 44, 4);
      lvl_deg_[i] = row_part(row, F.b48, F.b48, C_TXT, "--");
      lvl_unit_[i] = row_part(row, F.m16, F.b48, C_SEC, "in");
      lvl_word_[i] = text(t, F.m16, C_TXT, 16, 108, "");
      lv_obj_t *tube;
      int mid = kTubeLen[i] / 2, bh = band_half_(i);
      if (i == 0) {  // horizontal, along the bottom
        tube = box(t, 16, 168, kTubeLen[0], kTubeT, tube_bg, kTubeT / 2, 2, C_LINE);
        box(tube, mid - bh, 0, 2 * bh, kTubeT - 4, band, 4);
        lvl_bub_[i] = box(tube, bubble_at_(0, 0), (kTubeT - 4 - kBubT) / 2, kBubL, kBubT, C_OK, kBubT / 2);
        text(t, F.sb12, C_MUTED, 16, 204, "DRIVER", 1);
        rtext(t, F.sb12, C_MUTED, 16 + kTubeLen[0], 204, 120, "PASSENGER", 1);
      } else {       // vertical, down the right side
        int tx = pw[1] - 16 - kTubeT;
        tube = box(t, tx, 58, kTubeT, kTubeLen[1], tube_bg, kTubeT / 2, 2, C_LINE);
        box(tube, 0, mid - bh, kTubeT - 4, 2 * bh, band, 4);
        lvl_bub_[i] = box(tube, (kTubeT - 4 - kBubT) / 2, bubble_at_(1, 0), kBubT, kBubL, C_OK, kBubT / 2);
        ctext(t, F.sb12, C_MUTED, tx + kTubeT / 2, 40, 60, "FRONT", 1);
        ctext(t, F.sb12, C_MUTED, tx + kTubeT / 2, 58 + kTubeLen[1] + 6, 60, "REAR", 1);
      }
    }
    lvl_note_ = ctext(lv_obj_get_child(tab_lvl_, 0), F.sb12, C_AMBER, 140, 222, 260, "");
    draw_level_tab_();
  }
  void draw_level_tab_() {
    if (!tab_lvl_) return;
    Tilt t = tilt_();
    char a[40];
    // bubble: passenger high floats right (+x); front high floats up (-y, the front is on top)
    const float v[2] = {t.side, t.fore}, bub[2] = {t.side, -t.fore};
    const float between[2] = {truck_track_in, truck_wheelbase_in};
    for (int i = 0; i < 2; i++) {
      bool ok = std::fabs(v[i]) < kLevelOkDeg;
      set_text(lvl_unit_[i], raise_text(v[i], between[i], a, sizeof(a)));
      set_text(lvl_deg_[i], a);
      set_fg(lvl_deg_[i], ok ? C_OK : C_AMBER);
      tilt_deg_text(v[i], a, sizeof(a));
      std::strncat(a, " off level", sizeof(a) - std::strlen(a) - 1);
      set_text(lvl_head_[i], a);
      tilt_text(v[i], i == 0, a, sizeof(a));
      set_text(lvl_word_[i], a);
      int at = bubble_at_(i, ok ? 0 : bub[i]);
      if (i == 0) { if (lv_obj_get_x(lvl_bub_[0]) != at) lv_obj_set_x(lvl_bub_[0], at); }
      else if (lv_obj_get_y(lvl_bub_[1]) != at) lv_obj_set_y(lvl_bub_[1], at);
      set_bg(lvl_bub_[i], ok ? C_OK : C_AMBER);
    }
    set_text(lvl_note_, lvl_cal_.set ? "" : "Not set yet: Settings > Set level");
  }
  void save_level_() {
    pref_level_.save(&lvl_cal_);
    esphome::global_preferences->sync();
    draw_level_tab_();
  }
  void open_level_pop_() {
    if (lvl_pop_) return;
    lvl_pop_ = layer(lv_layer_top());
    lv_obj_set_style_bg_opa(lvl_pop_, LV_OPA_70, 0);
    lv_obj_set_clickable(lvl_pop_, true);
    lv_obj_t *pn = box(lvl_pop_, 60, 56, 360, 208, C_PANEL2, 18, 2, C_MUTED);
    ctext(pn, F.sb12, C_SEC, 180, 14, 340, "SET LEVEL", 2);
    lvl_pop_msg_ = text(pn, F.m16, C_TXT, 20, 42, "");
    lv_obj_set_width(lvl_pop_msg_, 320);
    lv_label_set_long_mode(lvl_pop_msg_, LV_LABEL_LONG_WRAP);
    set_text(lvl_pop_msg_, level_here_ ? "Is the camper level now? Check it with a bubble level first. "
                                         "This reading becomes zero from now on."
                                       : "The level sensor isn't answering. Check its cable to the I2C port.");
    lv_obj_t *no = button(pn, 20, 208 - 56, 150, 40, C_PANEL, C_LINE, 1, 12,
                          [](lv_event_t *e) { self(e)->close_level_pop_(); }, this);
    ctext(no, F.sb17, C_TXT, 75, 9, 140, "Cancel");
    lv_obj_t *yes = button(pn, 360 - 20 - 150, 208 - 56, 150, 40, C_ACCENT, C_ACCENT, 0, 12, [](lv_event_t *e) {
      App *a = self(e);
      if (!a->level_here_) return;
      if (!steady_reading(a->lvl_f_.v)) {
        set_text(a->lvl_pop_msg_, "The reading is moving. Wait until nothing is shaking, then try again.");
        set_fg(a->lvl_pop_msg_, C_AMBER);
        return;
      }
      set_level(a->lvl_cal_, a->lvl_f_.v);
      ESP_LOGI(TAG_UI, "Level set: up %.3f %.3f %.3f", a->lvl_cal_.up[0], a->lvl_cal_.up[1], a->lvl_cal_.up[2]);
      a->save_level_();
      a->close_level_pop_();
    }, this);
    ctext(yes, F.sb17, C_BG, 75, 9, 140, "Set level");
  }
  void close_level_pop_() {
    drop_(lvl_pop_);
    lvl_pop_msg_ = nullptr;
    ui_.open(ui_.page, esphome::millis());
  }

  // ---------------------------------------------------------------- propane
  // The tank seen from its end, filled to the real height, so it's clear why the middle
  // lasts longer than the top and bottom. Drawn line by line by one object.
  static constexpr int kTankR = 72;
  void build_gas_tab_() {
    tab_gas_ = layer(det_);
    gas_drawn_px_ = -1;
    lv_obj_t *p = box(tab_gas_, 12, 66, 220, 222, C_PANEL, 12, 1, C_LINE);
    gas_tank_ = box(p, 109 - kTankR - 4, 8, 2 * kTankR + 9, 2 * kTankR + 9, C_PANEL, 0, 0, C_LINE, LV_OPA_TRANSP);
    lv_obj_add_event_cb(gas_tank_, [](lv_event_t *e) { self(e)->paint_tank_(e); }, LV_EVENT_DRAW_MAIN, this);
    gas_pct_ = ctext(p, F.b48, C_TXT, 109, 12 + kTankR - 30, 140, "--");
    gas_status_ = ctext(p, F.m16, C_SEC, 109, 170, 206, "");
    static const char *labels[6] = {"HEIGHT", "TANK TEMP", "READ QUALITY", "SIGNAL", "SENSOR BATT", "WARNS AT"};
    for (int i = 0; i < 6; i++) {
      lv_obj_t *t = box(tab_gas_, 240 + i % 2 * 116, 66 + i / 2 * 76, 112, 70, C_PANEL, 12, 1, C_LINE);
      text(t, F.sb12, C_SEC, 11, 8, labels[i], i == 2 ? 0 : 1);
      lv_obj_t *row = baseline_row(t, 11, 26, 4);
      gas_val_[i] = row_part(row, F.b28, F.b28, C_TXT, "--");
      gas_unit_[i] = row_part(row, F.sb13, F.b28, C_SEC, "");
    }
  }
  void paint_tank_(lv_event_t *e) {
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t o;
    lv_obj_get_coords(gas_tank_, &o);
    int cx = o.x1 + kTankR + 4, cy = o.y1 + kTankR + 4;
    lv_draw_fill_dsc_t f;
    lv_draw_fill_dsc_init(&f);
    f.opa = LV_OPA_COVER;
    f.color = mixc(C_PANEL, gas_col_, 0.45f);
    const lv_area_t &c = layer->_clip_area;
    for (int k = 0; k < gas_drawn_px_; k++) {
      int y = cy + kTankR - k;
      if (y < c.y1 || y > c.y2) continue;
      int half = (int) std::sqrt((float) (kTankR * kTankR - (y - cy) * (y - cy)));
      if (half > 2) half -= 2;  // the wall hides the jagged ends
      if (k == gas_drawn_px_ - 1) f.color = gas_col_;  // the surface
      lv_area_t a = {cx - half, y, cx + half, y};
      lv_draw_fill(layer, &f, &a);
    }
    lv_draw_arc_dsc_t arc;
    lv_draw_arc_dsc_init(&arc);
    arc.center.x = cx;
    arc.center.y = cy;
    arc.radius = kTankR + 1;
    arc.width = 5;
    arc.color = C_MUTED;
    arc.start_angle = 0;
    arc.end_angle = 360;
    lv_draw_arc(layer, &arc);
  }
  void draw_gas_tab_(uint32_t now) {
    if (!propane_on(gas_cfg_())) { open_(Page::Settings); return; }
    float p = gas_.live_pct();
    bool ok = gas_.state == PropaneState::Ok;
    char a[64], v[16];
    int px = ok && !std::isnan(p) && tank.diameter_mm > 0 ? clampi((int) std::lround(gas_.mm / tank.diameter_mm * 2 * kTankR), 0, 2 * kTankR) : 0;
    lv_color_t col = gas_color_();
    if (px != gas_drawn_px_ || !same(col, gas_col_)) { gas_drawn_px_ = px; gas_col_ = col; lv_obj_invalidate(gas_tank_); }
    fmt_num(v, sizeof(v), p, 0);
    std::snprintf(a, sizeof(a), std::isnan(p) ? "%s" : "%s%%", v);
    set_text(gas_pct_, a);
    if (ok && std::isnan(p)) std::snprintf(a, sizeof(a), "Check the tank size\nin the setup file");
    else if (ok) { age_text((now - gas_.level_ms) / 1000, v, sizeof(v)); std::snprintf(a, sizeof(a), "Last reading\n%s", v); }
    else if (gas_.state == PropaneState::Waiting) std::snprintf(a, sizeof(a), "Listening for\nthe sensor...");
    else if (std::isnan(gas_.pct)) std::snprintf(a, sizeof(a), "No propane reading\nsince start");
    else { age_text((now - gas_.level_ms) / 1000, v, sizeof(v)); std::snprintf(a, sizeof(a), "No propane reading\nLast %.0f%%, %s", gas_.pct, v); }
    set_text(gas_status_, a);
    set_fg(gas_status_, gas_.state == PropaneState::NoReading ? C_AMBER : C_SEC);
    auto tile = [&](int i, const char *val, const char *unit) { set_text(gas_val_[i], val); set_text(gas_unit_[i], unit); };
    bool h = gas_.heard;  // "--" once the sensor itself has gone quiet
    fmt_num(v, sizeof(v), ok ? gas_.mm : NAN, 0); tile(0, v, "mm");
    int t = h ? temp_in_units(gas_.temp_c, s_.units_c) : INT32_MIN;
    fmt_num(v, sizeof(v), t == INT32_MIN ? NAN : (float) t, 0); tile(1, v, unit_label(s_.units_c));
    tile(2, h ? quality_text(gas_.quality) : "--", "");
    set_fg(gas_val_[2], h && (gas_.quality == 0 || gas_.quality == 1) ? C_AMBER : C_TXT);
    fmt_num(v, sizeof(v), h && gas_.rssi ? (float) gas_.rssi : NAN, 0); tile(3, v, "dBm");
    fmt_num(v, sizeof(v), h ? gas_.battery : NAN, 0); tile(4, v, "%");
    std::snprintf(v, sizeof(v), "%d", gas_cfg_().amber); tile(5, v, "%");
  }

  // Settings > Propane, once a sensor is saved.
  void build_gas_pop_(lv_obj_t *top) {
    gas_pop_ = layer(top);
    lv_obj_set_style_bg_opa(gas_pop_, LV_OPA_70, 0);
    lv_obj_set_clickable(gas_pop_, true);
    lv_obj_t *pn = box(gas_pop_, 60, 46, 360, 256, C_PANEL2, 18, 2, C_MUTED);
    ctext(pn, F.sb12, C_SEC, 178, 14, 340, "PROPANE", 2);
    static const char *names[3] = {"Show propane", "Low propane", "Sensor"};
    for (int i = 0; i < 3; i++) {
      lv_obj_t *b = button(pn, 16, 40 + i * 52, 324, 46, C_PANEL, C_LINE, 1, 12, [](lv_event_t *e) {
        App *a = self(e);
        a->on_gas_row_((int) (intptr_t) lv_obj_get_user_data((lv_obj_t *) lv_event_get_target(e)));
      }, this);
      lv_obj_set_user_data(b, (void *) (intptr_t) i);
      text(b, F.sb13, C_SEC, 14, 14, names[i]);
      gas_row_val_[i] = rtext(b, F.sb17, C_TXT, 324 - 14, 11, 190, "");
    }
    lv_obj_t *done = button(pn, 178 - 64, 256 - 52, 128, 40, C_ACCENT, C_ACCENT, 0, 12, [](lv_event_t *e) { self(e)->close_gas_pop_(); }, this);
    ctext(done, F.sb17, C_BG, 64, 9, 124, "Done");
  }
  void open_gas_pop_() {
    if (gas_pop_) return;
    gas_pop_open_ = true;
    build_gas_pop_(lv_layer_top());
    lv_obj_move_foreground(edit_);  // it opens over this one
    draw_gas_pop_();
  }
  void close_gas_pop_() {
    gas_pop_open_ = false;
    drop_(gas_pop_);
    ui_.open(ui_.page, esphome::millis());
  }
  void draw_gas_pop_() {
    if (!gas_pop_) return;
    const SavedPropane &pc = gas_cfg_();
    char a[24];
    set_text(gas_row_val_[0], pc.show ? "On" : "Off");
    set_fg(gas_row_val_[0], pc.show ? C_OK : C_SEC);
    std::snprintf(a, sizeof(a), "%d%% \xC2\xB7 %d%%", pc.amber, pc.red);
    set_text(gas_row_val_[1], a);
    propane_name(pc.mac, a, sizeof(a));
    set_text(gas_row_val_[2], demo_on_ ? "Off in demo" : a);
  }
  void on_gas_row_(int row) {
    if (row == 0) {
      gas_cfg_().show = !gas_cfg_().show;
      gas_dirty_ = true;
      if (demo_on_) demo_gas_ms_ = 0;
      apply_propane_();
      draw_gas_pop_();
    } else if (row == 1) {
      open_edit_(SettingId::PropaneLimits);
    } else if (!demo_on_) {
      close_gas_pop_();
      open_picker_(true, true);
    }
  }

  // ---- the demo's pretend sensor
  void demo_gas_start_() {
    uint32_t now = esphome::millis();
    demo_cfg_ = SavedPropane{};
    if (is_propane_scene(demo_scene_)) save_propane(demo_cfg_, 0xC8478C000001ull);
    if (demo_scene_ == DemoScene::PropaneOff) demo_cfg_.show = 0;
    gas_.reset(now);
    demo_gas_ms_ = 0;
    if (demo_scene_ == DemoScene::PropaneNone) {  // last heard 12 minutes ago
      gas_.level(propane_height(41, tank), tank, now - 12 * 60000);
      gas_.tick(now);
    }
    layout_tabs_();
  }
  void demo_gas_(uint32_t now) {
    if (demo_scene_ == DemoScene::PropaneNone || (demo_gas_ms_ && now - demo_gas_ms_ < 3000)) return;
    demo_gas_ms_ = now;
    // switched on by hand in the "Propane off" scene: show the normal level
    DemoScene sc = demo_scene_ == DemoScene::PropaneOff ? DemoScene::PropaneOk : demo_scene_;
    gas_.quality = 3; gas_.rssi = -64; gas_.battery = 88; gas_.temp_c = 14;
    gas_.level(propane_height(demo_propane_pct(sc, now - demo_t0_), tank), tank, now);
  }

  // ---------------------------------------------------------------- picker
  void build_picker_() {
    pick_ = layer(root_);
    pick_title_ = text(pick_, F.b28, C_TXT, 16, 12, "Pick your battery");
    pick_demo_ = button(pick_, 268, 10, 96, 40, C_PANEL, C_LINE, 1, 12, [](lv_event_t *e) { self(e)->start_demo_(); }, this);
    ctext(pick_demo_, F.sb17, C_TXT, 47, 9, 92, "Demo");
    pick_back_ = button(pick_, 372, 10, 96, 40, C_PANEL, C_LINE, 1, 12, [](lv_event_t *e) { self(e)->close_picker_(); }, this);
    ctext(pick_back_, F.sb17, C_TXT, 47, 9, 92, "Back");
    pick_status_ = text(pick_, F.m16, C_SEC, 16, 56, "");
    for (int i = 0; i < 4; i++) {
      pick_row_[i] = button(pick_, 12, 82 + i * 52, 258, 46, C_PANEL, C_LINE, 1, 12, [](lv_event_t *e) {
        App *a = self(e);
        a->on_pick_row_((int) (intptr_t) lv_obj_get_user_data((lv_obj_t *) lv_event_get_target(e)));
      }, this);
      lv_obj_set_user_data(pick_row_[i], (void *) (intptr_t) i);
      pick_name_[i] = text(pick_row_[i], F.sb17, C_TXT, 13, 3, "");
      pick_mac_[i] = text(pick_row_[i], F.sb12, C_MUTED, 13, 25, "", 1);
      for (int k = 0; k < 4; k++) {
        int h = 6 + k * 4;
        pick_bar_[i][k] = box(pick_row_[i], 258 - 44 + k * 7, 30 - h, 4, h, C_LINE, 1);
      }
    }
    lv_obj_t *pv = box(pick_, 282, 56, W - 12 - 282, 232, C_PANEL, 14, 1, C_LINE);
    prev_hint_ = text(pv, F.m16, C_SEC, 14, 14, "");
    lv_obj_set_width(prev_hint_, 156);
    lv_label_set_long_mode(prev_hint_, LV_LABEL_LONG_WRAP);
    prev_label_ = text(pv, F.sb12, C_SEC, 14, 14, "CHARGE", 1);
    prev_soc_ = text(pv, F.b48, C_TXT, 12, 30, "--");
    prev_line_ = text(pv, F.m16, C_SEC, 14, 96, "");
    lv_obj_set_width(prev_line_, 156);
    lv_label_set_long_mode(prev_line_, LV_LABEL_LONG_WRAP);
    prev_save_ = button(pv, 10, 172, 164, 46, C_ACCENT, C_ACCENT, 0, 12, [](lv_event_t *e) { self(e)->on_save_(); }, this);
    prev_save_lbl_ = ctext(prev_save_, F.sb17, C_BG, 82, 12, 160, "Save");
    prev_forget_ = button(pv, 10, 172, 164, 46, C_PANEL, C_RED, 2, 12, [](lv_event_t *e) { self(e)->on_forget_(); }, this);
    prev_forget_lbl_ = ctext(prev_forget_, F.sb17, C_RED, 80, 12, 160, "Forget");
  }
  void on_pick_row_(int i) {
    uint64_t mac = pick_row_mac_[i];
    if (!mac) return;
    if (pick_gas_) { gas_picker_.previewing = mac; forget_armed_ms_ = 0; apply_propane_(); return; }
    if (demo_on_) { demo_on_ = false; link_ = Link{}; gas_mac_ = 1; }
    picker_.previewing = mac;
    preview_t0_ = esphome::millis();
    forget_armed_ms_ = 0;
    apply_connection_();
  }
  void on_save_() {
    if (pick_gas_) {
      save_propane(cfg_, gas_picker_.previewing);
      save_gas_();
      ESP_LOGI(TAG_UI, "Saved the propane sensor");
      gas_picker_.previewing = 0;
      open_(Page::Main);
      apply_propane_();  // the same sensor: keeps the reading
      return;
    }
    uint64_t mac = picker_.previewing;
    if (!mac) return;
    const Found *f = picker_.find(mac);
    Bms kind = kind_of_(mac);
    const char *name = f && f->name[0] ? f->name : bms_name(kind);
    if (save_battery(saved_, mac, name, kind)) {
      save_batteries_();
      ESP_LOGI(TAG_UI, "Saved battery %s", name);
    }
    picker_.previewing = 0;
    open_(Page::Main);
    connected_mac_ = mac;  // already talking to it: keep the data
    apply_connection_();
  }
  void on_forget_() {
    uint32_t now = esphome::millis();
    if (!forget_armed_ms_ || now - forget_armed_ms_ > 4000) { forget_armed_ms_ = now; return; }  // second tap confirms
    if (pick_gas_) {
      forget_propane(cfg_);
      save_gas_();
      forget_armed_ms_ = 0;
      gas_picker_.previewing = 0;
      apply_propane_();
      ESP_LOGI(TAG_UI, "Forgot the propane sensor");
      return;
    }
    forget_battery(saved_);
    save_batteries_();
    forget_armed_ms_ = 0;
    picker_.previewing = 0;
    apply_connection_();
    ESP_LOGI(TAG_UI, "Forgot the saved battery");
  }
  void draw_pick_rows_(const Picker &p, uint64_t saved_mac) {
    char a[64], m[18];
    for (int i = 0; i < 4; i++) {
      bool on = i < p.count;
      show(pick_row_[i], on);
      pick_row_mac_[i] = on ? p.items[i].mac : 0;
      if (!on) continue;
      const Found &f = p.items[i];
      bool sel = f.mac == p.previewing;
      set_bg(pick_row_[i], sel ? C_PANEL2 : C_PANEL);
      set_border(pick_row_[i], sel ? C_ACCENT : C_LINE, sel ? 2 : 1);
      std::snprintf(a, sizeof(a), "%s%s", f.name[0] ? f.name : bms_name(f.kind), f.mac == saved_mac ? "  (saved)" : "");
      set_text(pick_name_[i], a);
      format_mac(f.mac, m);
      if (f.kind == Bms::Unknown) std::snprintf(a, sizeof(a), "%s", m);  // a propane sensor
      else std::snprintf(a, sizeof(a), "%s  \xC2\xB7  %s", bms_name(f.kind), m);
      set_text(pick_mac_[i], a);
      int bars = signal_bars(f.rssi);
      for (int k = 0; k < 4; k++) set_bg(pick_bar_[i][k], k < bars ? C_ACCENT : C_LINE);
    }
  }
  // Same panel as the battery's: a live reading with Save, or the saved one with Forget.
  void draw_gas_picker_(uint32_t now) {
    gas_picker_.expire(now, 60000);  // these sensors speak up less often
    set_text(pick_title_, "Propane sensor");
    show(pick_demo_, false);
    show(pick_back_, true);
    char a[64], m[20];
    if (gas_picker_.count == 0) std::snprintf(a, sizeof(a), "Looking for sensors...");
    else std::snprintf(a, sizeof(a), "%d found. Tap one to check it.", gas_picker_.count);
    set_text(pick_status_, a);
    draw_pick_rows_(gas_picker_, cfg_.mac);
    uint64_t pre = gas_picker_.previewing;
    bool reading = pre && gas_.heard, show_saved = !pre && cfg_.mac;
    show(prev_label_, reading || show_saved);
    show(prev_soc_, reading);
    show(prev_line_, reading || show_saved);
    show(prev_hint_, !reading && !show_saved);
    show(prev_save_, reading && pre != cfg_.mac);
    show(prev_forget_, show_saved || (reading && pre == cfg_.mac));
    set_text(prev_forget_lbl_, forget_armed_ms_ && now - forget_armed_ms_ < 4000 ? "Tap again" : "Forget");
    if (reading) {
      float p = gas_.live_pct();
      char v[8];
      fmt_num(v, sizeof(v), p, 0);
      std::snprintf(a, sizeof(a), std::isnan(p) ? "%s" : "%s%%", v);
      set_text(prev_label_, "PROPANE");
      set_text(prev_soc_, a);
      if (std::isnan(p)) std::snprintf(a, sizeof(a), "Found, but no clear\necho from the tank.");
      else std::snprintf(a, sizeof(a), "%.0f mm high\nRead quality: %s", gas_.mm, quality_text(gas_.quality));
      set_text(prev_line_, a);
      set_y(prev_line_, 96);
    } else if (show_saved) {
      set_text(prev_label_, "SAVED SENSOR");
      propane_name(cfg_.mac, m, sizeof(m));
      char mac[18];
      format_mac(cfg_.mac, mac);
      std::snprintf(a, sizeof(a), "%s\n%s", m, mac);
      set_text(prev_line_, a);
      set_y(prev_line_, 34);
    } else {
      set_text(prev_hint_, pre ? "Waiting for it to send a reading." : "Tap a sensor on the left to see its reading before you save it.");
    }
  }
  void draw_picker_(uint32_t now) {
    picker_.expire(now);
    set_text(pick_title_, "Pick your battery");
    show(pick_demo_, true);
    show(pick_back_, picker_from_settings_ || has_battery(saved_));
    char a[64], m[18];
    if (picker_.count == 0) std::snprintf(a, sizeof(a), "Looking for batteries...");
    else std::snprintf(a, sizeof(a), "%d found. Tap one to check it.", picker_.count);
    set_text(pick_status_, a);
    uint64_t saved_mac = has_battery(saved_) ? saved_.items[0].mac : 0;
    draw_pick_rows_(picker_, saved_mac);
    // preview panel
    bool previewing = picker_.previewing != 0;
    bool reading = previewing && link_.ever && link_.last_ms >= preview_t0_;
    bool show_saved = !previewing && saved_mac;
    show(prev_label_, reading || show_saved);
    show(prev_soc_, reading);
    show(prev_line_, reading || show_saved);
    show(prev_hint_, !reading && !show_saved);
    show(prev_save_, reading && picker_.previewing != saved_mac);
    show(prev_forget_, show_saved || (reading && picker_.previewing == saved_mac));
    bool armed = forget_armed_ms_ && now - forget_armed_ms_ < 4000;
    set_text(prev_forget_lbl_, armed ? "Tap again" : "Forget");
    if (reading) {
      set_text(prev_label_, "CHARGE");
      char v[16], i[16];
      fmt_num(v, sizeof(v), d.soc, 0);
      std::snprintf(a, sizeof(a), "%s%%", v);
      set_text(prev_soc_, a);
      fmt_num(v, sizeof(v), d.voltage, 2);
      fmt_num(i, sizeof(i), d.current, 1);
      const Found *pf = picker_.find(picker_.previewing);
      std::snprintf(a, sizeof(a), "%s V  \xC2\xB7  %s A\n%s", v, i, pf ? pf->name : "");
      set_text(prev_line_, a);
      set_text(prev_save_lbl_, "Save");
    } else if (show_saved) {
      set_text(prev_label_, "SAVED BATTERY");
      format_mac(saved_mac, m);
      std::snprintf(a, sizeof(a), "%s\n%s", saved_.items[0].name[0] ? saved_.items[0].name : bms_name(saved_.items[0].kind), m);
      set_text(prev_line_, a);
      set_y(prev_line_, 34);
    } else {
      set_text(prev_hint_, previewing ? "Connecting to it. This takes a few seconds."
                                      : "Tap a battery on the left to see its reading before you save it.");
    }
    if (reading) set_y(prev_line_, 96);
  }

  // ---------------------------------------------------------------- top layer
  void build_top_() {
    lv_obj_t *top = lv_layer_top();
    // setting edit popup
    edit_ = layer(top);
    lv_obj_set_style_bg_opa(edit_, LV_OPA_70, 0);
    lv_obj_set_clickable(edit_, true);  // eats taps outside the panel
    lv_obj_t *pn = box(edit_, 60, 46, 360, 256, C_PANEL2, 18, 2, C_MUTED);
    edit_title_ = ctext(pn, F.sb12, C_SEC, 178, 14, 340, "", 2);
    for (int i = 0; i < 2; i++) {
      edit_row_[i] = box(pn, 16, 40 + i * 72, 324, 62, C_PANEL, 14, 1, C_LINE);
      edit_dot_[i] = box(edit_row_[i], 13, 26, 8, 8, C_AMBER, LV_RADIUS_CIRCLE);
      edit_lbl_[i] = text(edit_row_[i], F.sb12, C_SEC, 29, 22, "", 1);
      edit_val_[i] = text(edit_row_[i], F.b28, C_TXT, 110, 13, "");
      for (int k = 0; k < 2; k++) {
        lv_obj_t *b = button(edit_row_[i], 324 - 12 - 48 - 8 - 48 + k * 56, 6, 48, 48, C_PANEL2, C_LINE, 1, 12,
                             [](lv_event_t *e) {
                               App *a = self(e);
                               int code = (int) (intptr_t) lv_obj_get_user_data((lv_obj_t *) lv_event_get_target(e));
                               a->on_step_(code / 2, code % 2 ? +1 : -1);
                             }, this);
        lv_obj_set_user_data(b, (void *) (intptr_t) (i * 2 + k));
        ctext(b, F.b28, C_TXT, 23, 5, 44, k ? "+" : "\xE2\x88\x92");
      }
    }
    lv_obj_t *done = button(pn, 178 - 64, 256 - 52, 128, 40, C_ACCENT, C_ACCENT, 0, 12,
                            [](lv_event_t *e) { self(e)->close_edit_(); }, this);
    ctext(done, F.sb17, C_BG, 64, 9, 124, "Done");
    edit_note_ = text(pn, F.m16, C_SEC, 20, 116, "Your average use over this time.\nLonger is steadier. Shorter reacts faster.");
    show(edit_, false);

    // DEMO tag (always shown in demo mode); tap it to pick the situation
    demo_tag_ = button(top, W - 12 - 60, H - 24, 60, 20, C_PANEL2, C_AMBER, 1, 10,
                       [](lv_event_t *e) { self(e)->open_demo_pop_(); }, this);
    lv_obj_set_ext_click_area(demo_tag_, 12);
    ctext(demo_tag_, F.sb12, C_AMBER, 29, 2, 56, "DEMO", 2);
    show(demo_tag_, false);

    // wake shield: when dimmed, the first tap only wakes the screen
    shield_ = layer(top);
    lv_obj_set_clickable(shield_, true);
    lv_obj_add_event_cb(shield_, [](lv_event_t *e) {
      App *a = self(e);
      a->ui_.on_touch(esphome::millis());
      show(a->shield_, false);
      a->apply_backlight_(false);
    }, LV_EVENT_PRESSED, this);
    show(shield_, false);
  }

  void open_edit_(SettingId id) {
    edit_id_ = id;
    edit_open_ = true;
    show(edit_, true);
    draw_edit_();
  }
  void close_edit_() {
    edit_open_ = false;
    show(edit_, false);
    ui_.open(ui_.page, esphome::millis());
  }
  void on_step_(int which, int dir) {
    if (edit_id_ == SettingId::PropaneLimits) {
      step_low_pair(gas_cfg_().amber, gas_cfg_().red, which, dir);
      gas_dirty_ = true;
      draw_edit_();
      return;
    }
    step_setting(s_, edit_id_, which, dir);
    settings_dirty_ = true;
    draw_edit_();
    apply_backlight_(false);  // brightness changes show at once
  }
  void draw_edit_() {
    static const char *titles[] = {"BACK TO MAIN SCREEN AFTER", "DIM THE SCREEN AFTER", "BRIGHTNESS", "TIME LEFT IS BASED ON",
                                   "LOW CHARGE WARNING", "CELL DELTA WARNING", "TEMPERATURE WARNING", "UNITS", "", "LOW PROPANE WARNING"};
    set_text(edit_title_, titles[(int) edit_id_]);
    bool two = is_pair(edit_id_);
    show(edit_note_, edit_id_ == SettingId::TimeAvg);
    show(edit_row_[1], two);
    bool c = s_.units_c;
    for (int i = 0; i < (two ? 2 : 1); i++) {
      char v[24], l[16];
      int val = edit_id_ == SettingId::PropaneLimits ? (i ? gas_cfg_().red : gas_cfg_().amber) : get_value(s_, edit_id_, i);
      lv_color_t dot = C_OK;
      switch (edit_id_) {
        case SettingId::ReturnTime: case SettingId::DimDelay: duration_text(val, v, sizeof(v)); std::snprintf(l, sizeof(l), "AFTER"); break;
        case SettingId::Brightness: if (val) std::snprintf(v, sizeof(v), "%d%%", val); else std::snprintf(v, sizeof(v), "Off");
          std::snprintf(l, sizeof(l), i ? "DIMMED" : "AWAKE"); break;
        case SettingId::TimeAvg: if (val) std::snprintf(v, sizeof(v), "%d min", val); else std::snprintf(v, sizeof(v), "Now");
          std::snprintf(l, sizeof(l), val ? "LAST" : "USE"); break;
        case SettingId::Units: std::snprintf(v, sizeof(v), "%s", unit_label(val)); std::snprintf(l, sizeof(l), "SHOW"); break;
        case SettingId::SocLimits: case SettingId::PropaneLimits: std::snprintf(v, sizeof(v), "%d%%", val); std::snprintf(l, sizeof(l), i ? "RED" : "AMBER");
          dot = i ? C_RED : C_AMBER; break;
        case SettingId::DeltaLimits: std::snprintf(v, sizeof(v), "%d mV", val); std::snprintf(l, sizeof(l), i ? "RED" : "AMBER");
          dot = i ? C_RED : C_AMBER; break;
        case SettingId::TempLimits: std::snprintf(v, sizeof(v), "%d%s", limit_in_units(val, c), unit_label(c));
          std::snprintf(l, sizeof(l), i ? "TOO HOT" : "TOO COLD"); dot = i ? C_RED : C_BLUE; break;
        default: v[0] = l[0] = 0;
      }
      set_text(edit_val_[i], v);
      set_text(edit_lbl_[i], l);
      set_bg(edit_dot_[i], dot);
      lv_obj_set_x(edit_val_[i], edit_id_ == SettingId::TempLimits ? 120 : 110);
    }
  }

  void build_demo_pop_() {
    // demo situation picker
    demo_pop_ = layer(lv_layer_top());
    lv_obj_set_style_bg_opa(demo_pop_, LV_OPA_70, 0);
    lv_obj_set_clickable(demo_pop_, true);
    lv_obj_t *dp = box(demo_pop_, 40, 18, 400, 284, C_PANEL2, 18, 2, C_AMBER);
    ctext(dp, F.sb12, C_SEC, 198, 12, 380, "DEMO  \xC2\xB7  PICK A SITUATION", 2);
    for (int i = 0; i < (int) DemoScene::Count; i++) {
      int rr = i / 3, cc = i % 3;
      demo_btn_[i] = button(dp, 14 + cc * 124, 34 + rr * 38, 116, 34, C_PANEL, C_LINE, 1, 12, [](lv_event_t *e) {
        App *a = self(e);
        a->pick_scene_((DemoScene) (int) (intptr_t) lv_obj_get_user_data((lv_obj_t *) lv_event_get_target(e)));
      }, this);
      lv_obj_set_user_data(demo_btn_[i], (void *) (intptr_t) i);
      ctext(demo_btn_[i], F.sb12, C_TXT, 57, 8, 112, demo_scene_name((DemoScene) i));
    }
    lv_obj_t *stop = button(dp, 14, 230, 184, 42, C_PANEL, C_RED, 2, 12, [](lv_event_t *e) {
      App *a = self(e);
      a->close_demo_pop_();
      a->stop_demo_();
    }, this);
    ctext(stop, F.sb17, C_RED, 90, 9, 176, "Stop demo");
    lv_obj_t *close = button(dp, 206, 230, 176, 42, C_ACCENT, C_ACCENT, 0, 12,
                             [](lv_event_t *e) { self(e)->close_demo_pop_(); }, this);
    ctext(close, F.sb17, C_BG, 88, 9, 170, "Close");
  }
  void open_demo_pop_() {
    if (demo_pop_) return;
    demo_pop_open_ = true;
    build_demo_pop_();
    for (int i = 0; i < (int) DemoScene::Count; i++) {
      bool sel = (int) demo_scene_ == i;
      set_border(demo_btn_[i], sel ? C_AMBER : C_LINE, sel ? 2 : 1);
      set_bg(demo_btn_[i], sel ? C_PANEL2 : C_PANEL);
    }
  }
  void close_demo_pop_() {
    demo_pop_open_ = false;
    drop_(demo_pop_);
    ui_.open(ui_.page, esphome::millis());
  }
  void pick_scene_(DemoScene s) {
    demo_scene_ = s;
    demo_t0_ = esphome::millis();
    demo_history(s, demo_hist_);
    demo_gas_start_();
    link_ = Link{};
    boot_ms_ = demo_t0_ - kNoDataGraceMs;  // "No connection" shows at once, as if the grace had run out
    filt_ = CurrentFilter{};
    flow_ = Flow::Resting;
    warn_ = Warnings{};
    close_demo_pop_();
    open_(Page::Main);
  }
};

inline App &app() {
  static App a;
  return a;
}

}  // namespace bmsd
