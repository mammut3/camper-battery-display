#pragma once
#include <string>
namespace esphome {
class StringRef {
 public:
  StringRef(const char *s, size_t n) : s_(s), n_(n) {}
  const char *c_str() const { return s_; }
  operator std::string() const { return std::string(s_, n_); }
 private:
  const char *s_;
  size_t n_;
};
}  // namespace esphome
