// Fuzz target: POST /gameday/preview (preview.h). The input says how the
// request arrives: the body, and the pieces the web server hands it over in.
// Then it runs the handler's checks (gameday.cpp handle_preview_) and the
// loop's frame pick. Checks what the panel relies on: the kept body is the
// bytes sent, a body that passed gdpv_check has every frame inside it on a
// 16-byte boundary, and the frame to show is always one of its frames.
//
// Input, all numbers little endian:
//   byte 0   bit 0 two panels (128x64), else one (64x64)
//            bit 1 size the body from its header: the body is the header,
//                  then the rest of the input repeated to the length the
//                  header asks for, plus byte 1 (a signed nudge)
//            bit 2 the upload breaks off after the listed pieces
//            bit 3 no PSRAM block for the body (preview_alloc fails)
//   byte 1   the nudge, -128 to 127
//   byte 2   how many pieces are listed, then 3 bytes each: the piece's
//            length (u16) and what it does (low 3 bits):
//              0 to 3  the next piece, in order
//              4       the next piece, its length not cut to what's left of
//                      the body (zeros past the end)
//              5       starts at the wrong offset (the rest of the byte past 1)
//              6       says a different total (the rest of the byte plus 1 more)
//              7       starts over at offset 0
//   the rest the body. Unless it breaks off, what's left of it goes as one
//            last piece.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "preview.h"

using namespace espn;

namespace {

void require(bool ok, const char *what) {
  if (ok)
    return;
  fprintf(stderr, "preview_check: %s\n", what);
  abort();
}

// The most a body grows to: past kPreviewMaxBytes nothing is kept, so a
// little past it is enough to take that path.
constexpr size_t kBodyCap = kPreviewMaxBytes + 64;

std::vector<uint8_t> make_body(const uint8_t *rest, size_t rest_size, bool fit, int8_t nudge) {
  if (!fit || rest_size < kGdpvHeaderBytes)
    return std::vector<uint8_t>(rest, rest + rest_size);
  const size_t w = gdpv_u16(rest + 5), h = gdpv_u16(rest + 7), frames = gdpv_u16(rest + 9);
  // Up to 65535^3 * 2, well inside 64 bits.
  size_t want = kGdpvHeaderBytes + w * h * 2 * frames;
  if (want > kBodyCap)
    want = kBodyCap;
  if (nudge < 0 && (size_t) -nudge > want)
    want = 0;
  else
    want = want + nudge > kBodyCap ? kBodyCap : want + nudge;
  std::vector<uint8_t> body(want);
  if (want == 0)
    return body;
  const size_t head = want < kGdpvHeaderBytes ? want : kGdpvHeaderBytes;
  memcpy(body.data(), rest, head);
  const uint8_t *fill = rest + kGdpvHeaderBytes;
  const size_t fill_size = rest_size - kGdpvHeaderBytes;
  if (fill_size == 0 || head == want)
    return body;
  // The fill once, then the filled part copied after itself until it's long
  // enough: a byte at a time is most of a run's time at 256 KB.
  size_t done = want - head < fill_size ? want - head : fill_size;
  memcpy(body.data() + head, fill, done);
  while (head + done < want) {
    const size_t n = done < want - head - done ? done : want - head - done;
    memcpy(body.data() + head + done, body.data() + head, n);
    done += n;
  }
  return body;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  if (size < 3)
    return 0;
  const uint8_t flags = data[0];
  const bool two = flags & 1, fit = flags & 2, breaks_off = flags & 4, no_psram = flags & 8;
  const int8_t nudge = (int8_t) data[1];
  size_t pos = 3;
  const size_t listed = data[2];
  const size_t script = pos;
  size_t n = 0;
  while (n < listed && pos + 3 <= size) {
    pos += 3;
    n++;
  }
  // The copy makes ASan catch a read past the body's end.
  const std::vector<uint8_t> body = make_body(data + pos, size - pos, fit, nudge);
  const size_t total = body.size();
  // A piece always points at real bytes, as the web server's do.
  static const uint8_t kNone = 0;
  auto at = [&](size_t index) { return index < total ? body.data() + index : &kNone; };
  auto room = [&](size_t index, size_t len) { return index < total ? (len < total - index ? len : total - index) : 0; };

  preview_alloc_fail = no_psram;
  PreviewBody pb;
  size_t sent = 0;
  bool in_order = true;
  for (size_t i = 0; i < n; i++) {
    const uint8_t *s = data + script + 3 * i;
    const size_t len = gdpv_u16(s);
    const uint8_t op = s[2] & 7, arg = s[2] >> 3;
    if (op == 4 && len > room(sent, len)) {
      std::vector<uint8_t> piece(len);
      memcpy(piece.data(), at(sent), room(sent, len));
      pb.add(piece.data(), len, sent, total);
      in_order = false;
      continue;
    }
    if (op == 5) {
      const size_t index = sent + 1 + arg;
      pb.add(at(index), room(index, len), index, total);
      in_order = false;
      continue;
    }
    if (op == 6) {
      pb.add(at(sent), room(sent, len), sent, total + 1 + arg);
      in_order = false;
      continue;
    }
    if (op == 7)
      sent = 0;
    const size_t l = room(sent, len);
    pb.add(at(sent), l, sent, total);
    sent += l;
  }
  if (!breaks_off && (sent < total || total == 0)) {
    pb.add(at(sent), total - sent, sent, total);
    sent = total;
  }
  preview_alloc_fail = false;

  require(pb.size() <= kPreviewMaxBytes, "kept past the cap");
  if (pb.data() != nullptr) {
    require(((uintptr_t) (pb.data() + kGdpvHeaderBytes) & (kPreviewAlign - 1)) == 0, "pixels off a 16-byte boundary");
    require(pb.size() <= total, "kept more than was sent");
    require(pb.size() == 0 || memcmp(pb.data(), body.data(), pb.size()) == 0, "kept bytes differ from the body");
  } else {
    require(pb.size() == 0, "a size with nothing kept");
  }
  const bool keepable = total > 0 && total <= kPreviewMaxBytes;
  // In order, the first piece starts the body, and that's when the block is asked for.
  if (no_psram && keepable && in_order && (n > 0 || !breaks_off))
    require(pb.no_room() && pb.data() == nullptr, "no PSRAM and no_room() not set");
  if (in_order && keepable && !no_psram && sent == total) {
    require(pb.data() != nullptr && pb.size() == total && !pb.partial(), "a whole body in order wasn't kept");
    require(preview_body_missing(pb, total) == nullptr, "a whole body reads as missing");
  }

  // The handler, in its order. Its reason goes in what's left of a 128-byte
  // reply after {"error":" and the closing "}.
  const uint16_t w = two ? 128 : 64, h = 64;
  char err[128 - 10 - 3];
  err[0] = '\0';
  GdpvInfo info;
  bool ok;
  const char *reason = err;
  if (total > kPreviewMaxBytes) {
    ok = gdpv_check(nullptr, total, w, h, info, err, sizeof(err));
    require(!ok, "a body past the cap passed");
  } else if (pb.no_room()) {
    return 0;  // the handler's own reason
  } else if (const char *missing = preview_body_missing(pb, total)) {
    reason = missing;
    ok = false;
  } else {
    ok = gdpv_check(pb.data(), pb.size(), w, h, info, err, sizeof(err));
  }
  if (!ok) {
    require(reason[0] != '\0', "refused with no reason");
    // A reason that fills the room was cut short.
    require(strlen(reason) < sizeof(err) - 1, "the reason doesn't fit the reply");
    return 0;
  }
  require(err[0] == '\0', "passed with a reason");
  require(info.w == w && info.h == h, "passed at another size");
  require(info.frames >= 1 && info.frame_ms >= kPreviewMinFrameMs, "passed with no frames or too fast");
  require(pb.size() == kGdpvHeaderBytes + info.frame_bytes() * info.frames, "length isn't the frames'");
  require(memcmp(body.data(), "GDPV\x01", 5) == 0, "passed without the GDPV header");

  // Handed to the loop the way the handler does, then played from there.
  PreviewBody now;
  now.swap(pb);
  require(pb.data() == nullptr, "the handed-over body is still here");
  const uint8_t *start = now.data() + kGdpvHeaderBytes, *end = now.data() + now.size();
  for (uint16_t i = 0; i < info.frames; i++) {
    const uint8_t *f = now.frame(info, i);
    require(f >= start && f + info.frame_bytes() <= end, "a frame outside the body");
    require(((uintptr_t) f & (kPreviewAlign - 1)) == 0, "a frame off a 16-byte boundary");
    require(memcmp(f, body.data() + kGdpvHeaderBytes + info.frame_bytes() * i, info.frame_bytes()) == 0,
            "a frame isn't its bytes in the file");
  }
  // Frame k shows from k frame times in, and it loops.
  const uint32_t loop = (uint32_t) info.frame_ms * info.frames;
  for (uint32_t k = 0; k < info.frames; k++) {
    require(preview_frame_at(info, k * info.frame_ms) == k, "frame k isn't up at k frame times");
    require(preview_frame_at(info, loop + k * info.frame_ms + info.frame_ms - 1) == k, "the loop is off");
  }
  uint32_t ms = 0;
  memcpy(&ms, data + size - (size < 4 ? size : 4), size < 4 ? size : 4);
  require(preview_frame_at(info, ms) < info.frames, "a frame past the last");
  require(preview_frame_at(info, UINT32_MAX) < info.frames, "a frame past the last at the clock's end");
  return 0;
}
