// bms_logic.h - everything the battery display decides, with no hardware in it.
//
// The ESPHome firmware (bms_ui.h) feeds this file numbers from the BMS and the
// clock, and draws whatever it returns. Because nothing here touches LVGL, BLE or
// ESPHome, the whole file is unit-tested on a normal computer (see tests/).
//
// Units: volts, amps (+ = charging, - = discharging), watts, amp-hours, degrees C
// from the BMS, milliseconds for time. Limits the user edits are stored in the unit
// he reads them in (percent, millivolts, degrees F).
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

namespace bmsd {

// ---------------------------------------------------------------------------
// Data from the BMS
// ---------------------------------------------------------------------------
constexpr int kMaxCells = 16;

struct Snapshot {
  bool valid = false;           // false = no data (used by demo mode for "No connection")
  float soc = NAN;              // %
  float voltage = NAN;          // V
  float current = NAN;          // A, + charging, - discharging
  float power = NAN;            // W, signed like current
  float remaining_ah = NAN;     // Ah left
  float capacity_ah = NAN;      // Ah when full (BMS setting)
  float temp1_c = NAN, temp2_c = NAN, mosfet_c = NAN;
  int cell_count = 0;
  float cells[kMaxCells] = {};
  bool balancing = false;
  bool charge_on = true, discharge_on = true, balancer_on = true;
  int cycles = -1;
  char alarms[64] = "";         // BMS error text, "" when none
};

// ---------------------------------------------------------------------------
// Settings the user can change on the Settings tab (kept in flash)
// ---------------------------------------------------------------------------
struct Settings {
  uint16_t version = 2;         // 2 = has avg_min
  uint16_t return_s = 30;       // Details -> main screen after no touch (0 = never)
  uint16_t dim_s = 120;         // dim after no touch (0 = never)
  uint8_t brightness = 80;      // % when awake
  uint8_t dim_level = 20;       // % when dimmed (0 = backlight off)
  uint8_t soc_amber = 20, soc_red = 10;          // %
  uint16_t delta_amber_mv = 30, delta_red_mv = 50;
  int16_t temp_low_f = 32, temp_high_f = 113;
  uint8_t units_c = 0;          // 0 = F, 1 = C
  uint8_t avg_min = 15;         // time left uses the average of this many minutes (0 = right now)
};
static_assert(sizeof(Settings) == 20, "a new size would lose the settings already saved in flash");

enum class SettingId : uint8_t { ReturnTime, DimDelay, Brightness, TimeAvg, SocLimits, DeltaLimits, TempLimits, Units, Count,
                                PropaneLimits };  // kept with the saved propane sensor, not in Settings
inline bool is_pair(SettingId id) {
  return id == SettingId::PropaneLimits || id == SettingId::Brightness || id == SettingId::SocLimits || id == SettingId::DeltaLimits || id == SettingId::TempLimits;
}

// Each row's allowed range and step. "a" is the first value of a pair, "b" the second.
struct Range { int min, max, step; };
inline Range range_of(SettingId id, int which) {
  switch (id) {
    case SettingId::ReturnTime: return {0, 300, 10};
    case SettingId::DimDelay: return {0, 1800, 30};
    case SettingId::Brightness: return which == 0 ? Range{20, 100, 10} : Range{0, 60, 5};  // awake, dimmed
    case SettingId::TimeAvg: return {0, 120, 15};
    case SettingId::SocLimits: return which == 0 ? Range{10, 50, 5} : Range{5, 40, 5};
    case SettingId::DeltaLimits: return which == 0 ? Range{10, 150, 5} : Range{20, 250, 5};
    case SettingId::TempLimits: return which == 0 ? Range{14, 50, 1} : Range{86, 131, 1};
    case SettingId::Units: return {0, 1, 1};
    default: return {0, 0, 1};
  }
}

inline int get_value(const Settings &s, SettingId id, int which) {
  switch (id) {
    case SettingId::ReturnTime: return s.return_s;
    case SettingId::DimDelay: return s.dim_s;
    case SettingId::Brightness: return which == 0 ? s.brightness : s.dim_level;
    case SettingId::TimeAvg: return s.avg_min;
    case SettingId::SocLimits: return which == 0 ? s.soc_amber : s.soc_red;
    case SettingId::DeltaLimits: return which == 0 ? s.delta_amber_mv : s.delta_red_mv;
    case SettingId::TempLimits: return which == 0 ? s.temp_low_f : s.temp_high_f;
    case SettingId::Units: return s.units_c;
    default: return 0;
  }
}

inline void set_raw(Settings &s, SettingId id, int which, int v) {
  switch (id) {
    case SettingId::ReturnTime: s.return_s = (uint16_t) v; break;
    case SettingId::DimDelay: s.dim_s = (uint16_t) v; break;
    case SettingId::Brightness: (which == 0 ? s.brightness : s.dim_level) = (uint8_t) v; break;
    case SettingId::TimeAvg: s.avg_min = (uint8_t) v; break;
    case SettingId::SocLimits: (which == 0 ? s.soc_amber : s.soc_red) = (uint8_t) v; break;
    case SettingId::DeltaLimits: (which == 0 ? s.delta_amber_mv : s.delta_red_mv) = (uint16_t) v; break;
    case SettingId::TempLimits: (which == 0 ? s.temp_low_f : s.temp_high_f) = (int16_t) v; break;
    case SettingId::Units: s.units_c = (uint8_t) v; break;
    default: break;
  }
}

inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Puts every value back inside its range and keeps the pairs in order
// (red charge level below amber, red cell gap above amber, cold below hot, dimmed below awake).
inline Settings sanitize(Settings s) {
  if (s.version == 1) { s.version = 2; s.avg_min = Settings{}.avg_min; }  // saved before avg_min existed
  if (s.version != 2) return Settings{};
  for (int i = 0; i < (int) SettingId::Count; i++) {
    auto id = (SettingId) i;
    int pairs = is_pair(id) ? 2 : 1;
    for (int w = 0; w < pairs; w++) {
      Range r = range_of(id, w);
      set_raw(s, id, w, clampi(get_value(s, id, w), r.min, r.max));
    }
  }
  if (s.soc_red >= s.soc_amber) s.soc_red = (uint8_t) (s.soc_amber - 5);
  if (s.delta_red_mv <= s.delta_amber_mv) s.delta_red_mv = (uint16_t) (s.delta_amber_mv + 5);
  if (s.dim_level > s.brightness) s.dim_level = s.brightness;
  return s;
}

// The two limits of a "low" warning, one press on either. Red always stays below amber.
// Shared by battery charge and propane.
inline void step_low_pair(uint8_t &amber, uint8_t &red, int which, int dir) {
  Range r = range_of(SettingId::SocLimits, which);
  uint8_t &v = which == 0 ? amber : red;
  v = (uint8_t) clampi(v + dir * r.step, r.min, r.max);
  if (red >= amber) {
    if (which == 0) red = (uint8_t) clampi(amber - 5, 5, 40);
    else amber = (uint8_t) clampi(red + 5, 10, 50);
  }
}

// One press of - (dir = -1) or + (dir = +1). Returns the new value. Pushes the
// partner value along when needed, so amber and red never cross.
inline int step_setting(Settings &s, SettingId id, int which, int dir) {
  if (id == SettingId::SocLimits) { step_low_pair(s.soc_amber, s.soc_red, which, dir); return get_value(s, id, which); }
  Range r = range_of(id, which);
  int v = clampi(get_value(s, id, which) + dir * r.step, r.min, r.max);
  if (id == SettingId::Units) v = get_value(s, id, which) ? 0 : 1;  // toggles
  set_raw(s, id, which, v);
  if (id == SettingId::DeltaLimits) {
    if (which == 0 && s.delta_red_mv <= s.delta_amber_mv) s.delta_red_mv = (uint16_t) clampi(s.delta_amber_mv + 5, 20, 250);
    if (which == 1 && s.delta_red_mv <= s.delta_amber_mv) s.delta_amber_mv = (uint16_t) clampi(s.delta_red_mv - 5, 10, 150);
  }
  if (id == SettingId::Brightness && s.dim_level > s.brightness) s.dim_level = s.brightness;
  return get_value(s, id, which);
}

// ---------------------------------------------------------------------------
// Temperatures
// ---------------------------------------------------------------------------
inline float c_to_f(float c) { return c * 9.0f / 5.0f + 32.0f; }
inline float f_to_c(float f) { return (f - 32.0f) * 5.0f / 9.0f; }
// Whole degrees in the unit the user picked. NAN stays NAN.
inline int temp_in_units(float c, bool units_c) {
  if (std::isnan(c)) return INT32_MIN;
  return (int) std::lround(units_c ? c : c_to_f(c));
}
inline int limit_in_units(int f, bool units_c) { return units_c ? (int) std::lround(f_to_c((float) f)) : f; }
inline const char *unit_label(bool units_c) { return units_c ? "\xC2\xB0" "C" : "\xC2\xB0" "F"; }

// Battery temperature for warnings: coldest and warmest of the two pack sensors
// (the MOSFET sensor measures the BMS board, not the cells, so it is left out).
inline float coldest_c(const Snapshot &d) {
  if (std::isnan(d.temp1_c)) return d.temp2_c;
  if (std::isnan(d.temp2_c)) return d.temp1_c;
  return std::fmin(d.temp1_c, d.temp2_c);
}
inline float warmest_c(const Snapshot &d) {
  if (std::isnan(d.temp1_c)) return d.temp2_c;
  if (std::isnan(d.temp2_c)) return d.temp1_c;
  return std::fmax(d.temp1_c, d.temp2_c);
}

// ---------------------------------------------------------------------------
// Cells
// ---------------------------------------------------------------------------
struct CellStats {
  bool valid = false;
  int count = 0, low_index = -1, high_index = -1;
  float low = NAN, high = NAN, avg = NAN;
  int delta_mv = 0;
};

inline CellStats cell_stats(const Snapshot &d) {
  CellStats st;
  float sum = 0;
  for (int i = 0; i < d.cell_count && i < kMaxCells; i++) {
    float v = d.cells[i];
    if (std::isnan(v) || v <= 0.5f) continue;  // missing or not connected
    if (st.low_index < 0 || v < st.low) { st.low = v; st.low_index = i; }
    if (st.high_index < 0 || v > st.high) { st.high = v; st.high_index = i; }
    sum += v;
    st.count++;
  }
  if (st.count == 0) return st;
  st.valid = true;
  st.avg = sum / st.count;
  st.delta_mv = (int) std::lround((st.high - st.low) * 1000.0f);
  if (st.delta_mv == 0) st.low_index = st.high_index = -1;  // no tags when all equal
  return st;
}

// The Cells tab zooms in around the average: half height = average, and the scale is
// at least +-30 mV so a healthy pack looks level. 0..1.
inline float cell_window_mv(const CellStats &cs) {
  if (!cs.valid) return 30;
  float far = std::fmax(cs.high - cs.avg, cs.avg - cs.low) * 1000.0f * 1.25f;
  return far < 30 ? 30 : far;
}
// HIGH and LOW tags only once the spread means something. Below this the cells are
// balanced, and tagging a 2 mV difference only makes a healthy battery look wrong.
constexpr int kCellTagMv = 10;
inline bool cells_balanced(const CellStats &cs) { return cs.valid && cs.delta_mv < kCellTagMv; }
inline float cell_level(float v, const CellStats &cs) {
  if (!cs.valid || std::isnan(v)) return 0;
  float f = 0.5f + (v - cs.avg) * 1000.0f / (2 * cell_window_mv(cs));
  return f < 0 ? 0 : (f > 1 ? 1 : f);
}

// ---------------------------------------------------------------------------
// What the battery is doing (with hysteresis so the screen doesn't flicker)
// ---------------------------------------------------------------------------
enum class Flow : uint8_t { Resting, Discharging, Charging, Full };

constexpr float kFlowEnterA = 0.5f;   // |current| to count as charging / discharging
constexpr float kFlowLeaveA = 0.3f;   // ... and to stop counting
constexpr float kFullEnterSoc = 99.5f;
constexpr float kFullLeaveSoc = 98.0f;

inline Flow classify_flow(const Snapshot &d, Flow prev) {
  if (!d.valid || std::isnan(d.current)) return Flow::Resting;
  float i = d.current;
  bool dis = prev == Flow::Discharging ? i < -kFlowLeaveA : i <= -kFlowEnterA;
  bool chg = prev == Flow::Charging || prev == Flow::Full ? i > kFlowLeaveA : i >= kFlowEnterA;
  // Full = topped off and not being drawn down. The BMS can't tell "on shore power at
  // 100%" from "resting at 100%", so both read as Full.
  if (!dis && !std::isnan(d.soc)) {
    if (d.soc >= kFullEnterSoc || (prev == Flow::Full && d.soc >= kFullLeaveSoc)) return Flow::Full;
  }
  if (dis) return Flow::Discharging;
  if (chg) return Flow::Charging;
  return Flow::Resting;
}

// ---------------------------------------------------------------------------
// Warnings
// ---------------------------------------------------------------------------
enum class Level : uint8_t { Ok, Amber, Red };
enum class Cause : uint8_t { None, BmsAlarm, TooHot, TooCold, SocLow, PropaneLow, CellGap };

struct Warnings {
  Level soc = Level::Ok, gap = Level::Ok, hot = Level::Ok, cold = Level::Ok, bms = Level::Ok, propane = Level::Ok;
  Level level = Level::Ok;
  Cause cause = Cause::None;
};

constexpr float kSocClearPct = 2.0f;  // propane too
constexpr float kGapClearMv = 5.0f;
constexpr float kTempClearF = 2.0f;

// "Low is bad": value at or below a limit trips it; it clears only once the value is
// `clear` above the limit.
inline Level low_is_bad(float v, float amber, float red, float clear, Level prev) {
  if (std::isnan(v)) return Level::Ok;
  if (v <= red || (prev == Level::Red && v <= red + clear)) return Level::Red;
  if (v <= amber || (prev != Level::Ok && v <= amber + clear)) return Level::Amber;
  return Level::Ok;
}
inline Level high_is_bad(float v, float amber, float red, float clear, Level prev) {
  if (std::isnan(v)) return Level::Ok;
  if (v >= red || (prev == Level::Red && v >= red - clear)) return Level::Red;
  if (v >= amber || (prev != Level::Ok && v >= amber - clear)) return Level::Amber;
  return Level::Ok;
}

// What the warnings need to know about propane. NAN = no sensor, turned off, or no reading.
struct PropaneCheck { float pct = NAN; uint8_t amber = 25, red = 10; };

inline Warnings evaluate_warnings(const Snapshot &d, const Settings &s, const Warnings &prev, const PropaneCheck &p = {}) {
  Warnings w;
  if (!d.valid) return w;
  w.soc = low_is_bad(d.soc, s.soc_amber, s.soc_red, kSocClearPct, prev.soc);
  CellStats cs = cell_stats(d);
  w.gap = cs.valid ? high_is_bad((float) cs.delta_mv, s.delta_amber_mv, s.delta_red_mv, kGapClearMv, prev.gap) : Level::Ok;
  // Temperature has one limit each way; past it is red (too cold to charge / too hot).
  float cold_f = std::isnan(coldest_c(d)) ? NAN : c_to_f(coldest_c(d));
  float hot_f = std::isnan(warmest_c(d)) ? NAN : c_to_f(warmest_c(d));
  w.cold = low_is_bad(cold_f, (float) s.temp_low_f, (float) s.temp_low_f, kTempClearF, prev.cold);
  w.hot = high_is_bad(hot_f, (float) s.temp_high_f, (float) s.temp_high_f, kTempClearF, prev.hot);
  w.propane = low_is_bad(p.pct, p.amber, p.red, kSocClearPct, prev.propane);
  w.bms = d.alarms[0] ? Level::Red : Level::Ok;
  // Most serious first: red beats amber; within a colour, BMS alarm > hot > cold > charge > propane > cell gap.
  const struct { Level l; Cause c; } order[] = {
      {w.bms, Cause::BmsAlarm}, {w.hot, Cause::TooHot}, {w.cold, Cause::TooCold}, {w.soc, Cause::SocLow},
      {w.propane, Cause::PropaneLow}, {w.gap, Cause::CellGap}};
  for (Level want : {Level::Red, Level::Amber}) {
    for (auto &o : order) {
      if (o.l == want) { w.level = want; w.cause = o.c; return w; }
    }
  }
  return w;
}

inline const char *cause_title(Cause c) {
  switch (c) {
    case Cause::BmsAlarm: return "BMS alarm";
    case Cause::TooHot: return "Too hot";
    case Cause::TooCold: return "Too cold";
    case Cause::SocLow: return "Battery low";
    case Cause::PropaneLow: return "Propane low";
    case Cause::CellGap: return "Cells uneven";
    default: return "";
  }
}

// ---------------------------------------------------------------------------
// Time left / time to full
// ---------------------------------------------------------------------------
// Current smoothed over ~30 s so the estimate doesn't jump every time the pump runs.
struct CurrentFilter {
  float value = NAN;
  uint32_t last_ms = 0;
  float tau_s = 30.0f;
  float update(float amps, uint32_t now_ms) {
    if (std::isnan(amps)) return value;
    if (std::isnan(value) || (amps > 0) != (value > 0)) {  // first reading or direction changed
      value = amps;
    } else {
      float dt = (now_ms - last_ms) / 1000.0f;
      float a = dt <= 0 ? 0 : 1.0f - std::exp(-dt / tau_s);
      value += a * (amps - value);
    }
    last_ms = now_ms;
    return value;
  }
};

struct HM {
  bool valid = false;  // false = show a dash
  bool over = false;   // true = more than 99 h
  int h = 0, m = 0;
};

inline HM hours_to_hm(float hours) {
  HM r;
  if (std::isnan(hours) || hours < 0 || std::isinf(hours)) return r;
  r.valid = true;
  long mins = std::lround(hours * 60.0f);
  if (mins > 99 * 60 + 59) { r.over = true; r.h = 99; r.m = 59; return r; }
  r.h = (int) (mins / 60);
  r.m = (int) (mins % 60);
  return r;
}

constexpr float kDefaultCapacityAh = 320.0f;  // used if the BMS hasn't sent its capacity yet

inline float capacity_or_default(const Snapshot &d) {
  if (!std::isnan(d.capacity_ah) && d.capacity_ah >= 1) return d.capacity_ah;
  // Daly doesn't send it: work it out from the charge, when there's enough to be accurate.
  if (d.remaining_ah >= 1 && d.soc >= 10) return d.remaining_ah * 100.0f / d.soc;
  return kDefaultCapacityAh;
}

// Time left counts down to the next warning, not to empty: first amber, then red, then 0 %.
inline int time_left_target(float soc, const Settings &s) {
  if (std::isnan(soc) || soc > s.soc_amber) return s.soc_amber;
  return soc > s.soc_red ? s.soc_red : 0;
}

constexpr float kMinUseA = 0.1f;
// Hours until the charge drops to to_pct at this draw (negative = using). Invalid when nothing is used.
inline HM time_left(const Snapshot &d, float use_a, int to_pct) {
  if (std::isnan(use_a) || use_a > -kMinUseA) return HM{};
  float ah = d.remaining_ah;
  if (std::isnan(ah) && !std::isnan(d.soc)) ah = capacity_or_default(d) * d.soc / 100.0f;
  if (std::isnan(ah)) return HM{};
  ah -= capacity_or_default(d) * to_pct / 100.0f;
  return hours_to_hm((ah < 0 ? 0 : ah) / -use_a);
}

// Hours until full. LiFePO4 takes in charge at nearly full rate to ~95 %, so a
// straight line is close; the last few percent are slower, shown as a little extra.
inline HM time_to_full(const Snapshot &d, float filtered_a) {
  if (std::isnan(filtered_a) || filtered_a < kFlowEnterA) return HM{};
  float cap = capacity_or_default(d);
  float ah = d.remaining_ah;
  if (std::isnan(ah) && !std::isnan(d.soc)) ah = cap * d.soc / 100.0f;
  if (std::isnan(ah)) return HM{};
  float missing = cap - ah;
  if (missing < 0) missing = 0;
  float hours = missing / filtered_a;
  float soc = std::isnan(d.soc) ? ah / cap * 100.0f : d.soc;
  if (soc < 97.0f) hours += 0.25f;  // absorption tail
  return hours_to_hm(hours);
}

// ---------------------------------------------------------------------------
// The charge ring: 56 ticks, with a pulse of light that shows energy moving
// ---------------------------------------------------------------------------
constexpr int kRingTicks = 56;
constexpr int kPulseTail = 12;  // ticks
// How lit tick i is (0 = empty end), 0..1, so the last lit tick shows the exact level.
inline float ring_fill(float pct, int i) {
  if (std::isnan(pct)) return 0;
  float f = pct / 100.0f * kRingTicks - i;
  return f < 0 ? 0 : (f > 1 ? 1 : f);
}
// Ticks per second: more watts, faster pulse. Nothing moving = no pulse.
inline float pulse_speed(float watts) {
  if (std::isnan(watts)) return 0;
  float v = 10.0f + std::fabs(watts) / 15.0f;
  return v > 60.0f ? 60.0f : v;
}
// The pulse runs `span` ticks, then rests a moment before the next one.
struct Pulse {
  float pos = 0;
  uint32_t last_ms = 0;
  void update(uint32_t now, float speed, float span) {
    float dt = (now - last_ms) / 1000.0f;
    last_ms = now;
    if (dt > 0.25f) dt = 0.25f;  // after a pause, carry on instead of jumping
    pos += speed * dt;
    if (pos > span + kPulseTail + 10) pos = 0;
  }
  // Brightness of tick i, 0..1. `out` = energy leaving: the pulse runs from the level down.
  float glow(int i, float span, bool out) const {
    float at = out ? span - 1 - i : (float) i;
    if (at < 0 || at > span) return 0;
    float behind = pos - at;
    if (behind < 0 || behind >= kPulseTail) return 0;
    float g = 1.0f - behind / kPulseTail;
    return g * g;
  }
};

// ---------------------------------------------------------------------------
// Power over the last two hours, for the graph on the main screen
// ---------------------------------------------------------------------------
constexpr int kHistoryBars = 48;
constexpr uint32_t kHistoryBarMs = 150000;  // 2.5 min a bar = 2 h
constexpr int16_t kNoReading = INT16_MIN;
constexpr int16_t kIdleW = 7;  // up to this much coming in still counts as resting

struct History {
  int16_t watts[kHistoryBars];  // oldest first; the last one is still filling
  History() { clear(); }
  void clear() {
    for (auto &w : watts) w = kNoReading;
    started_ = false; sum_ = 0; n_ = 0;
  }
  void add(float w, uint32_t now) {
    if (!started_) { started_ = true; bar_start_ = now; }
    last_ms_ = now;
    uint32_t steps = (now - bar_start_) / kHistoryBarMs;
    if (steps) {
      bar_start_ += steps * kHistoryBarMs;
      for (uint32_t k = 0; k < steps && k < (uint32_t) kHistoryBars; k++) push_(kNoReading);
      sum_ = 0; n_ = 0;
    }
    if (std::isnan(w)) return;
    sum_ += w; n_++;
    float avg = sum_ / n_;
    watts[kHistoryBars - 1] = (int16_t) std::lround(avg > 32000 ? 32000 : (avg < -32000 ? -32000 : avg));
  }
  // Average use in W over the last minutes, or as much of that as there is. NAN = no readings.
  // Resting counts as 0 (a fridge that cycles). Charging is left out: it says nothing about use.
  float avg_use_w(int minutes) const {
    int bars = (int) (minutes * 60000u / kHistoryBarMs);
    float part = started_ ? (last_ms_ - bar_start_) / (float) kHistoryBarMs : 0;  // how full the last bar is
    part = part < 0.01f ? 0.01f : (part > 1 ? 1 : part);
    float sum = 0, weight = 0;
    for (int k = 0; k <= bars && k < kHistoryBars; k++) {
      int16_t w = watts[kHistoryBars - 1 - k];
      if (w == kNoReading || w > kIdleW) continue;
      float f = k == 0 ? part : (k == bars ? 1.0f - part : 1.0f);  // slides smoothly, no jump at each bar
      sum += f * (w < 0 ? -w : 0);
      weight += f;
    }
    return weight > 0 ? sum / weight : NAN;
  }
  int peak() const {  // largest use or charge, W
    int p = 0;
    for (int16_t w : watts) if (w != kNoReading && std::abs((int) w) > p) p = std::abs((int) w);
    return p;
  }

 private:
  void push_(int16_t v) {
    for (int i = 1; i < kHistoryBars; i++) watts[i - 1] = watts[i];
    watts[kHistoryBars - 1] = v;
  }
  bool started_ = false;
  uint32_t bar_start_ = 0, last_ms_ = 0;
  float sum_ = 0;
  int n_ = 0;
};
// Bar height in px. Small loads still get 2 px, and the scale never zooms in past 60 W.
inline int history_bar_h(int16_t w, int peak, int max_h) {
  if (w == kNoReading) return 0;
  int top = peak < 60 ? 60 : peak;
  int h = (int) std::lround(std::abs((int) w) * (float) max_h / top);
  return h < 2 ? 2 : (h > max_h ? max_h : h);
}

// ---------------------------------------------------------------------------
// Link to the BMS: grace period, "paused for the phone app" countdown
// ---------------------------------------------------------------------------
constexpr uint32_t kNoDataGraceMs = 30000;
constexpr uint32_t kAppPauseMs = 5 * 60 * 1000;

struct Link {
  bool ever = false;          // any reading since boot
  uint32_t last_ms = 0;       // time of the last reading
  bool paused = false;
  uint32_t pause_until_ms = 0;

  void note_data(uint32_t now) { ever = true; last_ms = now; }
  // Seconds since the last reading (for "Last reading 2 min ago").
  uint32_t age_s(uint32_t now) const { return ever ? (now - last_ms) / 1000 : 0; }
  bool fresh(uint32_t now, uint32_t boot_ms) const {
    if (!ever) return now - boot_ms < kNoDataGraceMs;  // still connecting: give it the grace too
    return now - last_ms < kNoDataGraceMs;
  }
  bool connecting(uint32_t now, uint32_t boot_ms) const { return !ever && now - boot_ms < kNoDataGraceMs; }
  void start_pause(uint32_t now) { paused = true; pause_until_ms = now + kAppPauseMs; }
  void cancel_pause(uint32_t now) {
    paused = false;
    last_ms = now;  // a fresh grace period while it reconnects
  }
  // Returns true on the call where the pause ends (time to reconnect).
  bool tick_pause(uint32_t now) {
    if (paused && (int32_t) (now - pause_until_ms) >= 0) { cancel_pause(now); return true; }
    return false;
  }
  uint32_t pause_left_s(uint32_t now) const {
    if (!paused) return 0;
    int32_t left = (int32_t) (pause_until_ms - now);
    return left <= 0 ? 0 : (uint32_t) (left + 999) / 1000;
  }
};

// ---------------------------------------------------------------------------
// Screen timers: dim, wake, back to main
// ---------------------------------------------------------------------------
enum class Page : uint8_t { Main, Cells, Battery, Settings, Picker, Propane, Level };

struct Ui {
  Page page = Page::Main;
  bool dimmed = false;
  uint32_t last_touch_ms = 0;

  // Returns true when the touch only woke the screen (it must not press anything).
  bool on_touch(uint32_t now) {
    last_touch_ms = now;
    if (dimmed) { dimmed = false; return true; }
    return false;
  }
  void open(Page p, uint32_t now) { page = p; last_touch_ms = now; }
  // Call often. `alert` = a warning or no-connection screen is up: those never dim
  // and a new one wakes the screen.
  // `editing` = a value popup or the battery picker is open: no auto-return then.
  // The Level page neither dims nor goes home: you're outside watching it while you level.
  void tick(uint32_t now, const Settings &s, bool alert, bool editing) {
    if (page == Page::Level) { dimmed = false; return; }
    if (alert) { dimmed = false; }
    else if (s.dim_s > 0 && now - last_touch_ms >= (uint32_t) s.dim_s * 1000u) dimmed = true;
    if (page != Page::Main && !editing && s.return_s > 0 && now - last_touch_ms >= (uint32_t) s.return_s * 1000u) page = Page::Main;
  }
  uint8_t backlight_pct(const Settings &s) const { return dimmed ? s.dim_level : s.brightness; }
};

// ---------------------------------------------------------------------------
// Which main screen to show
// ---------------------------------------------------------------------------
enum class Screen : uint8_t { Discharging, Charging, Full, Warning, NoConnection, Paused };

inline Screen pick_screen(bool data_fresh, bool paused, Flow flow, const Warnings &w) {
  if (paused) return Screen::Paused;
  if (!data_fresh) return Screen::NoConnection;
  if (w.level != Level::Ok) return Screen::Warning;
  if (flow == Flow::Charging) return Screen::Charging;
  if (flow == Flow::Full) return Screen::Full;
  return Screen::Discharging;  // discharging and resting share this screen
}

// ---------------------------------------------------------------------------
// Which brand of BMS is it? Told from its Bluetooth advertisement.
// ---------------------------------------------------------------------------
// Saved in flash: never renumber these.
enum class Bms : uint8_t { Unknown = 0, JBD = 1, JK = 2, Daly = 3 };
inline const char *bms_name(Bms b) {
  switch (b) {
    case Bms::JBD: return "JBD";
    case Bms::JK: return "JK";
    case Bms::Daly: return "Daly";
    default: return "?";
  }
}
inline Bms bms_from_name(const char *s) {  // for the YAML's bms_type
  for (Bms b : {Bms::JBD, Bms::JK, Bms::Daly}) if (s && !std::strcmp(s, bms_name(b))) return b;
  return Bms::Unknown;
}
// The IDs that matter. Service 0xFFE0 alone is not enough for a JK: many cheap
// Bluetooth modules use it, so JK's company ID must come with it.
constexpr uint16_t kJbdService = 0xFF00, kJkService = 0xFFE0, kJkCompany = 0x0B65;
struct Advert {
  bool jbd_service = false, jk_service = false, jk_company = false;
  const char *name = "";
};
inline bool starts_with(const char *s, const char *prefix) {  // ignores case
  if (!s) return false;
  for (; *prefix; s++, prefix++) {
    char a = *s, b = *prefix;
    if (a >= 'a' && a <= 'z') a = (char) (a - 32);
    if (b >= 'a' && b <= 'z') b = (char) (b - 32);
    if (a != b) return false;
  }
  return true;
}
inline Bms identify_bms(const Advert &a) {
  if (starts_with(a.name, "JK_") || starts_with(a.name, "JK-") || (a.jk_service && a.jk_company)) return Bms::JK;
  if (starts_with(a.name, "DL-") || starts_with(a.name, "JHB-")) return Bms::Daly;
  if (a.jbd_service || starts_with(a.name, "JBD") || starts_with(a.name, "xiaoxiang")) return Bms::JBD;
  return Bms::Unknown;
}

// JK only: which of its two decoders fits, from the software version it reports.
// 11.x and newer = 32S, older = 24S. 0 = can't tell.
inline int jk_cell_layout(const char *software) {
  if (!software) return 0;
  while (*software == 'V' || *software == 'v' || *software == ' ') software++;
  int n = std::atoi(software);
  return n <= 0 ? 0 : (n >= 11 ? 32 : 24);
}

// What to show as a BMS alarm. Daly mixes early warnings ("Warning: ...") with real
// faults ("Critical: ..."); this display has its own early warnings, so only faults count.
inline void alarm_text(const char *in, char *out, size_t n) {
  size_t o = 0;
  while (in && *in) {
    while (*in == ';' || *in == ' ') in++;
    const char *end = in;
    while (*end && *end != ';') end++;
    if (end > in && !starts_with(in, "Warning:") && !starts_with(in, "Offline")) {
      if (starts_with(in, "Critical: ")) in += 10;
      if (o && o + 2 < n) { out[o++] = ';'; out[o++] = ' '; }
      while (in < end && o + 1 < n) out[o++] = *in++;
    }
    in = end;
  }
  if (n) out[o < n ? o : n - 1] = 0;
}

// ---------------------------------------------------------------------------
// The saved battery (kept in flash). One today; the list has room for more later.
// ---------------------------------------------------------------------------
constexpr int kMaxBatteries = 1;
struct SavedBattery {
  uint64_t mac = 0;
  char name[18] = "";  // the BMS's Bluetooth name, for the Battery screen
  Bms kind = Bms::Unknown;
};
struct SavedBatteries {
  uint16_t version = 3;  // 3 = has the brand; 2 = always a JBD; 1 = old, dropped
  uint8_t count = 0;
  SavedBattery items[kMaxBatteries];
};

// "C8:47:80:12:34:56" (or with dashes, any case) -> 0xC84780123456. 0 = not valid.
inline uint64_t parse_mac(const char *s) {
  if (!s) return 0;
  uint64_t v = 0;
  int digits = 0;
  for (; *s; s++) {
    char c = *s;
    int n;
    if (c >= '0' && c <= '9') n = c - '0';
    else if (c >= 'a' && c <= 'f') n = c - 'a' + 10;
    else if (c >= 'A' && c <= 'F') n = c - 'A' + 10;
    else if (c == ':' || c == '-') continue;
    else return 0;
    v = (v << 4) | (uint64_t) n;
    if (++digits > 12) return 0;
  }
  return digits == 12 ? v : 0;
}
inline void format_mac(uint64_t mac, char out[18]) {
  std::snprintf(out, 18, "%02X:%02X:%02X:%02X:%02X:%02X", (unsigned) (mac >> 40) & 0xFF, (unsigned) (mac >> 32) & 0xFF,
                (unsigned) (mac >> 24) & 0xFF, (unsigned) (mac >> 16) & 0xFF, (unsigned) (mac >> 8) & 0xFF, (unsigned) mac & 0xFF);
}
inline bool is_placeholder_mac(uint64_t mac) { return mac == 0 || mac == 0xFFFFFFFFFFFFull; }

// Repairs what was read from flash (blank or from an older layout -> nothing saved).
inline SavedBatteries sanitize(SavedBatteries b) {
  if ((b.version != 2 && b.version != 3) || b.count > kMaxBatteries) return SavedBatteries{};
  for (int i = 0; i < b.count; i++) {
    if (is_placeholder_mac(b.items[i].mac)) return SavedBatteries{};
    b.items[i].name[sizeof(b.items[i].name) - 1] = 0;
    if (b.version == 2) b.items[i].kind = Bms::JBD;
    if (b.items[i].kind == Bms::Unknown || b.items[i].kind > Bms::Daly) return SavedBatteries{};
  }
  b.version = 3;
  return b;
}
// Saves the battery he picked (replaces the old one while only one is allowed).
inline bool save_battery(SavedBatteries &b, uint64_t mac, const char *name, Bms kind) {
  if (is_placeholder_mac(mac) || kind == Bms::Unknown) return false;
  int slot = 0;
  for (int i = 0; i < b.count; i++) if (b.items[i].mac == mac) slot = i;
  SavedBattery &it = b.items[slot];
  it.mac = mac;
  it.kind = kind;
  std::snprintf(it.name, sizeof(it.name), "%s", name ? name : "");
  if (b.count == 0) b.count = 1;
  return true;
}
inline void forget_battery(SavedBatteries &b) { b = SavedBatteries{}; }
inline bool has_battery(const SavedBatteries &b) { return b.version == 3 && b.count > 0 && !is_placeholder_mac(b.items[0].mac); }
// What to connect to: the saved battery, else the MAC compiled in from the YAML (an
// optional default; the placeholder 00:00:00:00:00:00 means none). 0 = nothing.
inline uint64_t mac_to_use(const SavedBatteries &b, uint64_t compiled) {
  if (has_battery(b)) return b.items[0].mac;
  return is_placeholder_mac(compiled) ? 0 : compiled;
}
// ---------------------------------------------------------------------------
// Battery picker (Settings > Battery, and the first screen when nothing is saved)
// ---------------------------------------------------------------------------
constexpr int kPickerMax = 6;
constexpr uint32_t kPickerForgetMs = 20000;  // drop a BMS not heard for 20 s

struct Found {
  uint64_t mac = 0;
  char name[18] = "";
  int8_t rssi = -127;
  uint32_t seen_ms = 0;
  Bms kind = Bms::Unknown;
};

struct Picker {
  Found items[kPickerMax];
  int count = 0;
  uint64_t previewing = 0;  // the BMS shown in the preview (connected temporarily), 0 = none

  // A BMS advertisement was heard. Keeps the list sorted, strongest signal first.
  void heard(uint64_t mac, const char *name, int rssi, Bms kind, uint32_t now) {
    int i = 0;
    while (i < count && items[i].mac != mac) i++;
    if (i == count) {
      if (count < kPickerMax) count++;
      else {  // full: replace the weakest if this one is stronger
        i = count - 1;
        if (rssi <= items[i].rssi) return;
      }
      items[i] = Found{};
      items[i].mac = mac;
    }
    if (name && name[0]) std::snprintf(items[i].name, sizeof(items[i].name), "%s", name);
    items[i].rssi = (int8_t) (rssi < -127 ? -127 : (rssi > 0 ? 0 : rssi));
    items[i].seen_ms = now;
    items[i].kind = kind;
    sort();
  }
  void expire(uint32_t now, uint32_t forget_ms = kPickerForgetMs) {
    int j = 0;
    for (int i = 0; i < count; i++)
      if (now - items[i].seen_ms < forget_ms || items[i].mac == previewing) items[j++] = items[i];
    count = j;
  }
  void sort() {
    for (int i = 1; i < count; i++)
      for (int k = i; k > 0 && items[k].rssi > items[k - 1].rssi; k--) { Found t = items[k]; items[k] = items[k - 1]; items[k - 1] = t; }
  }
  const Found *find(uint64_t mac) const {
    for (int i = 0; i < count; i++) if (items[i].mac == mac) return &items[i];
    return nullptr;
  }
  void clear() { count = 0; previewing = 0; }
};

// Signal strength as 0..4 bars for the list.
inline int signal_bars(int rssi) {
  if (rssi >= -60) return 4;
  if (rssi >= -70) return 3;
  if (rssi >= -80) return 2;
  if (rssi >= -90) return 1;
  return 0;
}

// The first screen after boot: the picker when no battery is saved (unless demo
// mode is on), otherwise the main battery screen.
inline bool boot_into_picker(const SavedBatteries &b, uint64_t compiled_mac, bool demo) {
  return !demo && mac_to_use(b, compiled_mac) == 0;
}

// ---------------------------------------------------------------------------
// Propane: one Mopeka Pro Check under a horizontal tank. Checked on a real tank.
// ---------------------------------------------------------------------------
// The sensor measures the height of the liquid. A lying-down cylinder holds far more per
// inch in the middle than at the top or bottom, so height is turned into volume.
// The rounded ends are ignored: they change the result by a percent or two.
struct PropaneTank {
  float diameter_mm = 305;  // inside
  float empty_mm = 0;       // height that counts as 0 %
  float full_mm = 0;        // height that counts as 100 %; 0 = 80 % of the tank, the legal fill
};
constexpr float kPropaneLegalFill = 0.80f;

// Part of a horizontal cylinder's volume below height h, 0..1.
inline float cylinder_fill(float h, float diameter) {
  if (std::isnan(h) || !(diameter > 0)) return NAN;
  if (h <= 0) return 0;
  if (h >= diameter) return 1;
  float r = diameter / 2, up = r - h;
  return (r * r * std::acos(up / r) - up * std::sqrt(2 * r * h - h * h)) / (3.14159265f * r * r);
}
// The other way around: the height at which the cylinder is this full.
inline float cylinder_height(float fill, float diameter) {
  float lo = 0, hi = diameter;
  for (int i = 0; i < 24; i++) {
    float mid = (lo + hi) / 2;
    (cylinder_fill(mid, diameter) < fill ? lo : hi) = mid;
  }
  return (lo + hi) / 2;
}
inline float propane_pct(float mm, const PropaneTank &t) {
  float empty = cylinder_fill(t.empty_mm, t.diameter_mm);
  float full = t.full_mm > 0 ? cylinder_fill(t.full_mm, t.diameter_mm) : kPropaneLegalFill;
  float now = cylinder_fill(mm, t.diameter_mm);
  if (std::isnan(now) || !(full > empty)) return NAN;  // NAN = the tank numbers make no sense
  float p = (now - empty) / (full - empty) * 100;
  return p < 0 ? 0 : (p > 100 ? 100 : p);
}
inline float propane_height(float pct, const PropaneTank &t) {
  float empty = cylinder_fill(t.empty_mm, t.diameter_mm);
  float full = t.full_mm > 0 ? cylinder_fill(t.full_mm, t.diameter_mm) : kPropaneLegalFill;
  return cylinder_height(empty + (full - empty) * pct / 100, t.diameter_mm);
}

// Is this advertisement from a Mopeka Pro that ESPHome's decoder can read?
constexpr uint16_t kMopekaService = 0xFEE5, kMopekaCompany = 0x0059;
inline bool is_mopeka(bool service, bool company, const uint8_t *data, size_t n) {
  if (!service || !company || !data || n != 10) return false;
  return data[0] == 0x03 || data[0] == 0x06 || data[0] == 0x08 || data[0] == 0x0C;  // the bottom-up models
}

// The saved sensor and its settings. Kept apart from Settings, which has no room left:
// growing that one would lose what is already saved.
struct SavedPropane {
  uint64_t mac = 0;      // 0 = none saved
  uint16_t version = 1;
  uint8_t show = 1;      // the "Show propane" switch
  uint8_t amber = 25, red = 10;
};
inline SavedPropane sanitize(SavedPropane p) {
  if (p.version != 1) return SavedPropane{};
  if (is_placeholder_mac(p.mac)) p.mac = 0;
  p.show = p.show ? 1 : 0;
  p.amber = (uint8_t) clampi(p.amber, 10, 50);
  p.red = (uint8_t) clampi(p.red, 5, 40);
  if (p.red >= p.amber) p.red = (uint8_t) (p.amber - 5);
  return p;
}
// Everything propane hangs on this: tile, tab, warnings and listening for the sensor.
inline bool propane_on(const SavedPropane &p) { return p.mac != 0 && p.show; }
inline void save_propane(SavedPropane &p, uint64_t mac) {  // the limits are kept
  if (is_placeholder_mac(mac)) return;
  p.mac = mac;
  p.show = 1;
}
inline void forget_propane(SavedPropane &p) { p.mac = 0; p.show = 1; }
inline void propane_name(uint64_t mac, char *out, size_t n) {  // the last 3 bytes, like Mopeka's app
  std::snprintf(out, n, "Mopeka %02X%02X%02X", (unsigned) (mac >> 16) & 0xFF, (unsigned) (mac >> 8) & 0xFF, (unsigned) mac & 0xFF);
}

constexpr uint32_t kPropaneStaleMs = 10u * 60u * 1000u;
enum class PropaneState : uint8_t { Waiting, Ok, NoReading };

// What the sensor last said.
struct PropaneSensor {
  float mm = NAN, pct = NAN;          // the last good level, kept after it goes stale
  float temp_c = NAN, battery = NAN;
  int quality = -1;                   // 0..3, -1 = not heard
  int rssi = 0;                       // 0 = not heard
  bool heard = false;                 // anything at all in the last 10 minutes
  PropaneState state = PropaneState::Waiting;
  uint32_t level_ms = 0, heard_ms = 0, start_ms = 0;

  void reset(uint32_t now) { *this = PropaneSensor{}; start_ms = now; }
  void note_heard(uint32_t now) { heard = true; heard_ms = now; }
  // A good height from the decoder (it drops the poor ones). The middle one of the last
  // five counts, so one bad echo or a slosh can't set off a warning.
  void level(float height_mm, const PropaneTank &t, uint32_t now) {
    if (std::isnan(height_mm)) return;
    if (state == PropaneState::NoReading) n_ = 0;  // old heights mean nothing: the tank may have been swapped
    if (n_ == 5) { for (int i = 1; i < 5; i++) last_[i - 1] = last_[i]; n_ = 4; }
    last_[n_++] = height_mm;
    float s[5];
    for (int i = 0; i < n_; i++) {
      int k = i;
      for (; k > 0 && s[k - 1] > last_[i]; k--) s[k] = s[k - 1];
      s[k] = last_[i];
    }
    mm = s[n_ / 2];
    pct = propane_pct(mm, t);
    level_ms = now;
    state = PropaneState::Ok;
    note_heard(now);
  }
  void tick(uint32_t now) {
    if (state == PropaneState::Ok && now - level_ms >= kPropaneStaleMs) state = PropaneState::NoReading;
    if (state == PropaneState::Waiting && now - start_ms >= kPropaneStaleMs) state = PropaneState::NoReading;
    if (heard && now - heard_ms >= kPropaneStaleMs) heard = false;
  }
  float live_pct() const { return state == PropaneState::Ok ? pct : NAN; }

 private:
  float last_[5] = {};
  int n_ = 0;
};
inline const char *quality_text(int q) {
  static const char *t[] = {"None", "Poor", "Fair", "Good"};
  return q < 0 || q > 3 ? "--" : t[q];
}

// ---------------------------------------------------------------------------
// Demo mode: a pretend battery, no BLE. He picks the situation (tap the DEMO tag);
// the numbers drift the way a real battery's would, and every screen, tap, timer and
// setting works exactly as with the real one. Nothing cycles on its own.
// ---------------------------------------------------------------------------
enum class DemoScene : uint8_t { Discharging, Resting, Charging, Full, Low, VeryLow, Cold, CellsUneven, NoConnection,
                                PropaneOk, PropaneLow, PropaneVeryLow, PropaneNone, PropaneOff, Count };
inline bool is_propane_scene(DemoScene s) { return s >= DemoScene::PropaneOk && s < DemoScene::Count; }

inline const char *demo_scene_name(DemoScene s) {
  static const char *names[] = {"On battery", "Resting", "Charging", "Full", "Battery low",
                                "Battery very low", "Too cold", "Cells uneven", "No connection",
                                "Propane", "Propane low", "Propane very low", "No propane data", "Propane off"};
  return (int) s < (int) DemoScene::Count ? names[(int) s] : "";
}

// t_ms = time since this situation was picked. Values move slowly and smoothly,
// and stay inside the situation (charge level drifts, then holds).
inline Snapshot demo_snapshot(DemoScene sc, uint32_t t_ms) {
  Snapshot d;
  float mins = t_ms / 60000.0f;
  float wob = std::sin(t_ms / 7000.0f) * 0.6f + std::sin(t_ms / 2300.0f) * 0.3f;  // load wobble, -0.9..0.9
  d.valid = sc != DemoScene::NoConnection;
  d.capacity_ah = 320;
  d.temp1_c = 17.8f + 0.2f * std::sin(t_ms / 60000.0f); d.temp2_c = d.temp1_c - 0.6f; d.mosfet_c = 21.5f;
  d.cycles = 37;
  d.cell_count = 4;
  float cell = 3.30f, amps = -8.0f, soc = 78;
  float spread[4] = {0.002f, -0.002f, 0.005f, -0.001f};
  auto drift = [&](float start, float per_min, float stop) {
    float v = start + per_min * mins;
    return per_min < 0 ? std::fmax(v, stop) : std::fmin(v, stop);
  };
  switch (sc) {
    case DemoScene::PropaneOk: case DemoScene::PropaneLow: case DemoScene::PropaneVeryLow: case DemoScene::PropaneNone:
    case DemoScene::PropaneOff:
    case DemoScene::Discharging: soc = drift(78, -0.5f, 40); amps = -8.0f + 1.5f * wob; cell = 3.26f + soc * 0.0005f; break;
    case DemoScene::Resting: soc = 76; amps = 0.1f * wob; cell = 3.305f; break;
    case DemoScene::Charging: soc = drift(62, 1.0f, 98); amps = 41.0f + 1.0f * wob; cell = 3.36f + soc * 0.0004f; break;
    case DemoScene::Full: soc = 100; amps = 0.2f + 0.1f * wob; cell = 3.375f; break;
    case DemoScene::Low: soc = drift(18, -0.1f, 12); amps = -8.0f + 1.5f * wob; cell = 3.205f; break;
    case DemoScene::VeryLow: soc = drift(9, -0.1f, 5); amps = -11.0f + 2.0f * wob; cell = 3.10f; break;
    case DemoScene::Cold: soc = 64; amps = -2.0f + 0.5f * wob; cell = 3.29f;
      d.temp1_c = -2.2f + 0.3f * std::sin(t_ms / 50000.0f); d.temp2_c = d.temp1_c + 0.6f; break;
    case DemoScene::CellsUneven: soc = drift(55, -0.2f, 45); amps = -6.0f + 1.0f * wob; cell = 3.285f;
      spread[1] = -0.036f; spread[2] = 0.004f; d.balancing = true; break;
    default: break;
  }
  d.soc = soc;
  d.current = amps;
  for (int i = 0; i < 4; i++) d.cells[i] = cell + spread[i];
  d.voltage = d.cells[0] + d.cells[1] + d.cells[2] + d.cells[3];
  d.power = d.voltage * amps;
  d.remaining_ah = 320 * soc / 100.0f;
  return d;
}

// The propane scenes' level. The demo turns it into a height, so the tank formula runs too.
inline float demo_propane_pct(DemoScene sc, uint32_t t_ms) {
  float mins = t_ms / 60000.0f;
  switch (sc) {
    case DemoScene::PropaneOk: return std::fmax(62 - 0.1f * mins, 45);
    case DemoScene::PropaneLow: return std::fmax(18 - 0.05f * mins, 14);
    case DemoScene::PropaneVeryLow: return std::fmax(7 - 0.02f * mins, 5);
    default: return NAN;
  }
}

// Two made-up hours for the demo's graph: a fridge cycling, then the scene's own power.
inline void demo_history(DemoScene sc, History &h) {
  h.clear();
  float end = demo_snapshot(sc, 0).power;
  for (int i = 0; i < kHistoryBars - 1; i++) {
    float w = (i % 9 < 4 ? -95.0f : -38.0f) - 14.0f * std::sin(i * 1.7f);
    if (i > 15 && i < 19) w -= 130;  // kettle
    if (i > 30) w = end * (0.9f + 0.1f * std::sin(i * 2.1f));
    h.watts[i] = (int16_t) std::lround(w);
  }
}

// ---------------------------------------------------------------------------
// Small text helpers shared by the screens
// ---------------------------------------------------------------------------
// "2 min ago", "45 s ago", "3 h ago"
inline void age_text(uint32_t s, char *out, size_t n) {
  if (s < 60) std::snprintf(out, n, "%u s ago", (unsigned) s);
  else if (s < 3600) std::snprintf(out, n, "%u min ago", (unsigned) (s / 60));
  else std::snprintf(out, n, "%u h ago", (unsigned) (s / 3600));
}
// "4:59" for the app pause countdown
inline void mmss(uint32_t s, char *out, size_t n) { std::snprintf(out, n, "%u:%02u", (unsigned) (s / 60), (unsigned) (s % 60)); }
// "30 s", "2 min", "Never"
inline void duration_text(int s, char *out, size_t n) {
  if (s == 0) std::snprintf(out, n, "Never");
  else if (s < 60) std::snprintf(out, n, "%d s", s);
  else if (s % 60 == 0) std::snprintf(out, n, "%d min", s / 60);
  else std::snprintf(out, n, "%d min %d s", s / 60, s % 60);
}
// Text for each Settings row's value.
inline void setting_text(const Settings &s, SettingId id, char *out, size_t n) {
  bool c = s.units_c;
  switch (id) {
    case SettingId::ReturnTime: duration_text(s.return_s, out, n); break;
    case SettingId::DimDelay: duration_text(s.dim_s, out, n); break;
    case SettingId::Brightness: if (s.dim_level) std::snprintf(out, n, "%d%% \xC2\xB7 %d%%", s.brightness, s.dim_level);
      else std::snprintf(out, n, "%d%% \xC2\xB7 Off", s.brightness);
      break;
    case SettingId::TimeAvg: if (s.avg_min) std::snprintf(out, n, "%d min avg", s.avg_min); else std::snprintf(out, n, "Use now"); break;
    case SettingId::SocLimits: std::snprintf(out, n, "%d%% \xC2\xB7 %d%%", s.soc_amber, s.soc_red); break;
    case SettingId::DeltaLimits: std::snprintf(out, n, "%d \xC2\xB7 %d mV", s.delta_amber_mv, s.delta_red_mv); break;
    case SettingId::TempLimits:
      std::snprintf(out, n, "%d\xE2\x80\x93%d%s", limit_in_units(s.temp_low_f, c), limit_in_units(s.temp_high_f, c), unit_label(c)); break;
    case SettingId::Units: std::snprintf(out, n, "%s", unit_label(c)); break;
    default: if (n) out[0] = 0;
  }
}

// ---------------------------------------------------------------- level
// An MPU6050 in the case reads which way is up (its accelerometer, in g). "Set level"
// stores that direction while the camper has been levelled by hand; from then on the
// tilt is measured from it, so the wall, the case and the sensor needn't be straight.
//
// Which way the screen faces (where you stand to read it) turns the screen's left/right
// and in/out into the camper's side to side and front to back. Driver = left (US).
enum class Facing : uint8_t { Rear, Front, Driver, Passenger };  // Rear: on a front wall, read facing forward
inline const char *facing_name(Facing f) {
  switch (f) {
    case Facing::Rear: return "Rear";
    case Facing::Front: return "Front";
    case Facing::Driver: return "Driver side";
    default: return "Passenger side";
  }
}
inline Facing next_facing(Facing f) { return (Facing) (((int) f + 1) % 4); }

struct Vec3 {
  float x = 0, y = 0, z = 0;
};
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(Vec3 a) { return std::sqrt(dot(a, a)); }
inline Vec3 scaled(Vec3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline Vec3 minus(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 unit(Vec3 a) { float l = length(a); return l > 1e-6f ? scaled(a, 1 / l) : Vec3{}; }

// Saved in flash on its own, like SavedPropane.
struct LevelCal {
  uint16_t version = 1;
  uint8_t set = 0;     // 1 once "Set level" has been pressed
  uint8_t facing = 0;  // Facing
  float up[3] = {0, 0, 1};  // up, in the sensor's axes, when the camper was level
};
inline LevelCal sanitize(LevelCal c) {
  if (c.version != 1) return LevelCal{};
  if (c.facing > 3) c.facing = 0;
  Vec3 u{c.up[0], c.up[1], c.up[2]};
  float l = length(u);
  if (!(l > 0.5f && l < 1.5f)) { c.set = 0; c.up[0] = 0; c.up[1] = 0; c.up[2] = 1; return c; }
  u = unit(u);
  c.up[0] = u.x; c.up[1] = u.y; c.up[2] = u.z;
  c.set = c.set ? 1 : 0;
  return c;
}
// Only take "Set level" from a steady reading: about 1 g, so nothing is moving.
inline bool steady_reading(Vec3 a) { float l = length(a); return l > 0.85f && l < 1.15f; }
inline void set_level(LevelCal &c, Vec3 a) {
  Vec3 u = unit(a);
  c.up[0] = u.x; c.up[1] = u.y; c.up[2] = u.z;
  c.set = 1;
}

// Degrees each way. side > 0: passenger side high. fore > 0: front high.
struct Tilt {
  float side = 0, fore = 0;
};
// right_axis: the screen's right, in the sensor's axes (how the sensor is mounted).
// default_up: up in the sensor's axes before "Set level" (the case hanging straight).
inline Tilt level_tilt(Vec3 a, const LevelCal &c, Vec3 right_axis, Vec3 default_up) {
  Vec3 up = c.set ? Vec3{c.up[0], c.up[1], c.up[2]} : unit(default_up);
  Vec3 r = unit(minus(right_axis, scaled(up, dot(right_axis, up))));  // square to up
  Vec3 out = cross(r, up);                                             // out of the screen
  float h = dot(a, up);
  constexpr float kDeg = 57.29578f;
  // Raising the right end tips "up" toward the left, so a reads negative along r.
  float right_high = std::atan2(-dot(a, r), h) * kDeg;
  float near_high = std::atan2(-dot(a, out), h) * kDeg;  // the end you stand at
  Tilt t;
  switch ((Facing) c.facing) {
    case Facing::Rear: t.side = right_high; t.fore = -near_high; break;
    case Facing::Front: t.side = -right_high; t.fore = near_high; break;
    case Facing::Driver: t.side = -near_high; t.fore = -right_high; break;
    case Facing::Passenger: t.side = near_high; t.fore = right_high; break;
  }
  return t;
}
// Smooths the shaking out: about a second to settle at 10 readings a second.
struct LevelFilter {
  Vec3 v;
  bool primed = false;
  void add(Vec3 a, float k = 0.2f) {
    if (!primed) { v = a; primed = true; return; }
    v = {v.x + (a.x - v.x) * k, v.y + (a.y - v.y) * k, v.z + (a.z - v.z) * k};
  }
};
constexpr float kLevelOkDeg = 0.3f;  // within this counts as level
// Past this no blocks will do (12 in side to side, 28 in front to back on the default truck),
// and past 90 degrees tan() would even turn the height negative.
constexpr float kLevelMaxDeg = 10.0f;
// "Raise driver side" / "Level": which wheels go up on blocks.
inline void tilt_text(float deg, bool side, char *out, size_t n) {
  if (std::fabs(deg) < kLevelOkDeg) { std::snprintf(out, n, "Level"); return; }
  if (std::fabs(deg) > kLevelMaxDeg) { std::snprintf(out, n, "Too steep"); return; }
  const char *low = side ? (deg > 0 ? "Raise driver side" : "Raise passenger side") : (deg > 0 ? "Raise back" : "Raise front");
  std::snprintf(out, n, "%s", low);
}
// How far to raise the low wheels, in inches: the distance between the wheels that pivot
// (track width side to side, wheelbase front to back) times the slope.
inline float raise_in(float deg, float between_in) {
  return between_in * std::tan(std::fabs(deg) / 57.29578f);
}
// Whole inches ("3"), then feet and inches from 12: "1' 6\"". Not level shows at least 1,
// so it never says 0 beside "Raise...". Returns the unit to show after it: "in", or ""
// once the feet and inches carry their own marks.
inline const char *raise_text(float deg, float between_in, char *out, size_t n) {
  if (std::fabs(deg) < kLevelOkDeg) { std::snprintf(out, n, "0"); return "in"; }
  if (std::fabs(deg) > kLevelMaxDeg) { std::snprintf(out, n, "--"); return ""; }
  long whole = std::lround(raise_in(deg, between_in));
  if (whole < 1) whole = 1;
  if (whole >= 12) { std::snprintf(out, n, "%ld' %ld\"", whole / 12, whole % 12); return ""; }
  std::snprintf(out, n, "%ld", whole);
  return "in";
}
inline void tilt_deg_text(float deg, char *out, size_t n) {
  float a = std::fabs(deg);
  if (a >= 9.95f) std::snprintf(out, n, "%.0f\xC2\xB0", (double) a);
  else std::snprintf(out, n, "%.1f\xC2\xB0", (double) a);
}

}  // namespace bmsd
