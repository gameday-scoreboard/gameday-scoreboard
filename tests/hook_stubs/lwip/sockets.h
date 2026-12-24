// A stand-in for lwIP's sockets: what a webhook post reads comes from a
// script, on a clock that only the script and the test move.
#pragma once

#include <sys/time.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

constexpr int SOL_SOCKET = 0xfff, SO_RCVTIMEO = 0x1006;

struct FakeWire {
  // The listener sends `bytes` this long after its last step; no bytes is it
  // hanging up. After the last step it stays connected and silent.
  struct Step {
    uint32_t after;
    std::string bytes;
  };
  std::vector<Step> steps;
  uint32_t clock{0};    // ms
  uint32_t wait_ms{0};  // SO_RCVTIMEO; 0 waits for good
  bool stuck{false};    // a read waited for good on a silent listener
};
inline FakeWire wire;

inline int setsockopt(int, int level, int name, const void *value, size_t) {
  const auto *wait = static_cast<const timeval *>(value);
  if (level == SOL_SOCKET && name == SO_RCVTIMEO)
    wire.wait_ms = (uint32_t) (wait->tv_sec * 1000 + wait->tv_usec / 1000);
  return 0;
}

inline int recv(int, void *out, size_t size, int) {
  if (wire.steps.empty() || (wire.wait_ms != 0 && wire.steps[0].after > wire.wait_ms)) {
    wire.stuck = wire.stuck || wire.wait_ms == 0;
    wire.clock += wire.wait_ms;
    if (!wire.steps.empty())
      wire.steps[0].after -= wire.wait_ms;
    return -1;
  }
  FakeWire::Step &step = wire.steps[0];
  wire.clock += step.after;
  step.after = 0;
  if (step.bytes.empty())
    return 0;
  const size_t n = step.bytes.size() < size ? step.bytes.size() : size;
  memcpy(out, step.bytes.data(), n);
  step.bytes.erase(0, n);
  if (step.bytes.empty())
    wire.steps.erase(wire.steps.begin());
  return (int) n;
}
