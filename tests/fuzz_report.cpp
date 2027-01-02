// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Mutated log lines through the problem report's path (GET /gameday/report):
// the log ring, the network name and address scrubbers and the JSON escaper.
// The input's first line is a Wi-Fi network name, the rest log lines. Checks
// that nothing reads or writes out of bounds (the sanitizers), that the
// scrubbers never make text longer, and that the escaped text is a valid
// JSON string body.
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "log_ring.h"
#include "report.h"

static void expect(bool ok) {
  if (!ok)
    abort();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  const char *in = reinterpret_cast<const char *>(data);
  const char *nl = static_cast<const char *>(memchr(in, '\n', size));
  char name[33] = "";
  size_t pos = 0;
  if (nl != nullptr) {
    size_t n = (size_t) (nl - in);
    memcpy(name, in, n < 32 ? n : 32);
    pos = n + 1;
  }
  // A small ring, so the input wraps it.
  static char ring_buf[512];
  log_ring::LogRing ring;
  ring.attach(ring_buf, sizeof(ring_buf));
  uint32_t up = 0;
  while (pos < size) {
    const char *end = static_cast<const char *>(memchr(in + pos, '\n', size - pos));
    const size_t len = end != nullptr ? (size_t) (end - (in + pos)) : size - pos;
    ring.add(up++, in + pos, len);
    pos += len + 1;
  }
  static char log[sizeof(ring_buf)];
  size_t n = ring.copy(log, sizeof(log));
  expect(n <= sizeof(log));
  const size_t before = n;
  // The name, and its second half as another network's: names that overlap
  n = espn::scrub_names(log, n, [&](auto scrub) {
    scrub(name);
    scrub(name + strlen(name) / 2);
  });
  expect(n <= before);
  const size_t named = n;
  n = espn::scrub_patterns(log, n);
  expect(n <= named);

  static char out[2 * sizeof(ring_buf)];
  const size_t w = espn::json_escape(out, sizeof(out), log, n);
  expect(w == espn::ReportWriter::escaped_size(log, n));
  for (size_t i = 0; i < w; i++) {
    const unsigned char c = (unsigned char) out[i];
    expect(c >= 0x20 && c != 0x7F);
    if (c == '\\') {
      expect(i + 1 < w);
      const char e = out[++i];
      expect(e == '"' || e == '\\' || e == 'n' || e == 't');
    } else {
      expect(c != '"');
    }
  }
  return 0;
}
