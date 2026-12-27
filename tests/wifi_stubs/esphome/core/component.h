// Host stand-in for ESPHome's Component: timers run when the test moves
// fake_clock::now_ms with run_until().
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "esphome/core/hal.h"

namespace esphome {

namespace setup_priority {
inline constexpr float WIFI = 250.0f;
}

class Component {
 public:
  virtual ~Component() = default;
  virtual void setup() {}
  virtual void dump_config() {}
  virtual float get_setup_priority() const { return 0.0f; }

  // Runs everything due up to then, in the order it is due. Times are
  // compared as differences, so a run across millis()'s wrap keeps working
  // as ESPHome's own timers do; then is less than 2^31 ms ahead.
  void run_until(uint32_t then) {
    while (true) {
      size_t next = this->timers_.size();
      for (size_t i = 0; i < this->timers_.size(); i++)
        if ((int32_t) (this->timers_[i].at - then) <= 0 &&
            (next == this->timers_.size() || (int32_t) (this->timers_[i].at - this->timers_[next].at) < 0))
          next = i;
      if (next == this->timers_.size())
        break;
      Timer t = std::move(this->timers_[next]);
      this->timers_.erase(this->timers_.begin() + next);
      fake_clock::now_ms = t.at;
      if (t.every != 0)
        this->timers_.push_back({t.name, t.at + t.every, t.f, t.every});
      t.f();
    }
    fake_clock::now_ms = then;
  }

 protected:
  void set_timeout(const char *name, uint32_t ms, std::function<void()> &&f) {
    this->cancel_timeout(name);
    this->timers_.push_back({name, fake_clock::now_ms + ms, std::move(f)});
  }
  void set_interval(const char *name, uint32_t ms, std::function<void()> &&f) {
    this->cancel_timeout(name);
    this->timers_.push_back({name, fake_clock::now_ms + ms, std::move(f), ms});
  }
  bool cancel_timeout(const char *name) {
    for (size_t i = 0; i < this->timers_.size(); i++) {
      if (this->timers_[i].name == name) {
        this->timers_.erase(this->timers_.begin() + i);
        return true;
      }
    }
    return false;
  }
  void defer(std::function<void()> &&f) { this->timers_.push_back({"", fake_clock::now_ms, std::move(f)}); }

 private:
  struct Timer {
    std::string name;
    uint32_t at;
    std::function<void()> f;
    uint32_t every{0};  // 0 for a timeout
  };
  std::vector<Timer> timers_;
};

}  // namespace esphome
