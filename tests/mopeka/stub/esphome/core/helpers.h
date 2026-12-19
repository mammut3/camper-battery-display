#pragma once
// Just enough of ESPHome's helpers to build its Bluetooth parser and Mopeka decoder on a PC.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>
#include <vector>
#define PACKED __attribute__((packed))
#define ESPDEPRECATED(msg, when)
namespace esphome {
template<typename T> using optional = std::optional<T>;
using std::nullopt;
constexpr size_t MAC_ADDRESS_SIZE = 6, MAC_ADDRESS_PRETTY_BUFFER_SIZE = 18;
inline uint16_t byteswap(uint16_t v) { return (uint16_t) ((v >> 8) | (v << 8)); }
constexpr uint16_t encode_uint16(uint8_t a, uint8_t b) { return (uint16_t) ((a << 8) | b); }
constexpr uint32_t encode_uint32(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
  return ((uint32_t) a << 24) | ((uint32_t) b << 16) | ((uint32_t) c << 8) | d;
}
template<typename T> T encode_value_le(const uint8_t *b) {
  T v = 0;
  for (size_t i = 0; i < sizeof(T); i++) v |= (T) ((T) b[i] << (8 * i));
  return v;
}
inline char format_hex_pretty_char(uint8_t v) { return v < 10 ? (char) ('0' + v) : (char) ('A' + v - 10); }
inline uint8_t parse_hex_char(char c) {
  return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 255;
}
template<typename T> optional<T> parse_hex(const char *s, size_t n) { return (T) std::strtoul(std::string(s, n).c_str(), nullptr, 16); }
constexpr size_t format_hex_pretty_size(size_t n) { return n * 3 + 1; }
inline char *format_hex_pretty_to(char *buf, const uint8_t *, size_t) { buf[0] = 0; return buf; }
inline char *format_mac_addr_upper(const uint8_t *m, char *buf) {
  std::snprintf(buf, 18, "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
  return buf;
}
}  // namespace esphome
