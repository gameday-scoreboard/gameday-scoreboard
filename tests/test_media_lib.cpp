// Host tests for the media library's rules (components/gameday/media_lib.h)
// and the upload check with the library's limits (picture.h). Build with
// `make` in tests/.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "media_lib.h"
#include "picture.h"

using namespace espn;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                                            \
  do {                                                                         \
    checks++;                                                                  \
    if (!(cond)) {                                                             \
      failures++;                                                              \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                   \
    }                                                                          \
  } while (0)

static LibItem item(uint32_t id, uint8_t rules) {
  LibItem it;
  it.id = id;
  it.rules = rules;
  return it;
}

static std::vector<uint8_t> load(const char *name) {
  std::ifstream f(std::string("fixtures/pictures/") + name, std::ios::binary);
  std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  if (d.empty())
    printf("FAIL missing fixture %s\n", name);
  return d;
}

static void test_names() {
  LibItem it;
  lib_set_name(it, "Fireworks");
  CHECK(std::strcmp(it.name, "Fireworks") == 0);
  // Quotes, backslashes and control characters go; the JSON list never needs escaping.
  lib_set_name(it, "Go \"team\"\\\n!");
  CHECK(std::strcmp(it.name, "Go team!") == 0);
  // Cut to 31 characters and the terminating zero.
  lib_set_name(it, "abcdefghijklmnopqrstuvwxyz0123456789");
  CHECK(std::strlen(it.name) == 31);
  CHECK(std::strcmp(it.name, "abcdefghijklmnopqrstuvwxyz01234") == 0);
  // Nothing left: a plain name.
  lib_set_name(it, "\"\"");
  CHECK(std::strcmp(it.name, "Picture") == 0);
  lib_set_name(it, nullptr);
  CHECK(std::strcmp(it.name, "Picture") == 0);
}

static void test_clean_rules() {
  LibItem it = item(1, 0xFF);
  it.tod = 1500;
  it.month = 2;
  it.day = 29;  // a leap day is a date someone has a birthday on
  it.keep = 7;
  lib_clean_rules(it);
  CHECK(it.rules == 63);  // the two unused bits go
  CHECK(it.tod == 0);
  CHECK(it.month == 2 && it.day == 29);
  CHECK(it.keep == 1);
  it.rules = LIB_DATE | LIB_BETWEEN;
  it.month = 4;
  it.day = 31;  // April has 30
  lib_clean_rules(it);
  CHECK(it.rules == LIB_BETWEEN);
  CHECK(it.month == 0 && it.day == 0);
  it.rules = LIB_DATE;
  it.month = 13;
  it.day = 1;
  lib_clean_rules(it);
  CHECK(it.rules == 0);
  it.rules = LIB_DATE;
  it.month = 12;
  it.day = 31;
  lib_clean_rules(it);
  CHECK(it.rules == LIB_DATE && it.month == 12 && it.day == 31);
}

static void test_turns() {
  LibNow now;
  now.clock_ok = true;
  now.month = 6;
  now.day = 14;
  now.minute = 9 * 60;
  // 0 between, 1 win only, 2 morning only, 3 between, 4 dated today, 5 dated another day
  LibItem items[6] = {item(10, LIB_BETWEEN), item(11, LIB_WIN),     item(12, LIB_MORNING),
                      item(13, LIB_BETWEEN), item(14, LIB_DATE),    item(15, LIB_DATE)};
  items[4].month = 6;
  items[4].day = 14;
  items[5].month = 6;
  items[5].day = 15;
  // The picture dated today comes first, every turn.
  CHECK(lib_next_turn(items, 6, -1, now) == 4);
  CHECK(lib_next_turn(items, 6, 4, now) == 4);
  // With no date today: the between-games ones in order, round the end.
  now.day = 1;
  CHECK(lib_next_turn(items, 6, -1, now) == 0);
  CHECK(lib_next_turn(items, 6, 0, now) == 3);
  CHECK(lib_next_turn(items, 6, 3, now) == 0);
  // A game day morning adds the morning one.
  now.morning = true;
  CHECK(lib_next_turn(items, 6, 0, now) == 2);
  CHECK(lib_next_turn(items, 6, 2, now) == 3);
  now.morning = false;
  // No clock, no dates.
  LibNow noclock;
  noclock.month = 6;
  noclock.day = 14;
  CHECK(lib_next_turn(items, 6, -1, noclock) == 0);
  // Nothing takes turns: none.
  LibItem only_win[2] = {item(1, LIB_WIN), item(2, LIB_TIME)};
  CHECK(lib_next_turn(only_win, 2, -1, now) == -1);
  CHECK(lib_next_turn(only_win, 0, -1, now) == -1);
  // A place past the end of a list that shrank starts over.
  CHECK(lib_next_turn(items, 6, 40, now) == 0);
}

static void test_pins_and_rules() {
  LibItem items[4] = {item(1, LIB_BETWEEN), item(2, LIB_WIN | LIB_PIN), item(3, LIB_WIN), item(4, LIB_PIN)};
  CHECK(lib_pinned(items, 4) == 1);
  CHECK(lib_pinned(items, 1) == -1);
  CHECK(lib_next_with(items, 4, -1, LIB_WIN) == 1);
  CHECK(lib_next_with(items, 4, 1, LIB_WIN) == 2);
  CHECK(lib_next_with(items, 4, 2, LIB_WIN) == 1);
  CHECK(lib_next_with(items, 4, -1, LIB_MORNING) == -1);
}

static void test_time_due() {
  LibItem items[3] = {item(1, LIB_TIME), item(2, LIB_BETWEEN), item(3, LIB_TIME)};
  items[0].tod = 7 * 60 + 30;  // 7:30 AM
  items[1].tod = 7 * 60 + 30;  // no time rule: never due
  items[2].tod = 18 * 60;      // 6:00 PM
  uint16_t fired[3] = {0xFFFF, 0xFFFF, 0xFFFF};
  LibNow now;
  now.clock_ok = true;
  now.month = 3;
  now.day = 2;
  now.minute = 7 * 60 + 29;
  const uint16_t today = 3 * 32 + 2;
  CHECK(lib_time_due(items, 3, now, fired, today) == -1);
  now.minute = 7 * 60 + 30;
  CHECK(lib_time_due(items, 3, now, fired, today) == 0);
  fired[0] = today;  // shown: not again today
  CHECK(lib_time_due(items, 3, now, fired, today) == -1);
  CHECK(lib_time_due(items, 3, now, fired, today + 1) == 0);  // the next day it is due again
  now.minute = 18 * 60;
  CHECK(lib_time_due(items, 3, now, fired, today) == 2);
  now.clock_ok = false;
  CHECK(lib_time_due(items, 3, now, fired, today) == -1);
}

static void test_page_time() {
  CHECK(lib_page_ms(0) == 10000);       // a still picture
  CHECK(lib_page_ms(3000) == 12000);    // four passes of a 3 s loop reach 10 s
  CHECK(lib_page_ms(10000) == 10000);
  CHECK(lib_page_ms(45000) == 45000);   // one pass of a long GIF
  CHECK(lib_page_ms(150000) == 60000);  // capped at a minute
}

static void test_fits() {
  // A 75 KB GIF takes 19 blocks plus 2: 86,016 bytes, and 64 KB stays free.
  CHECK(lib_fits(75 * 1024, 86016 + 65536));
  CHECK(!lib_fits(75 * 1024, 86016 + 65535));
  CHECK(!lib_fits(1, 0));
  // The whole 11.5 MiB area takes a 1 MB file with room to spare.
  CHECK(lib_fits(kLibMaxBytes, 11776u * 1024u));
}

static void test_check_limits() {
  // The picture card keeps its own limits; the library takes a bigger file.
  std::vector<uint8_t> big(70 * 1024, 0);
  std::memcpy(big.data(), "GIF89a", 6);
  CHECK(pic_check(big.data(), big.size()).error == "That file is too big; a picture can be up to 64 KB.");
  // Past the size check with the library's limits: then it's a damaged GIF.
  CHECK(pic_check(big.data(), big.size(), kLibMaxBytes, kLibMaxFrames).error == "That GIF file is damaged.");
  std::vector<uint8_t> huge(kLibMaxBytes + 1, 0);
  CHECK(pic_check(huge.data(), huge.size(), kLibMaxBytes, kLibMaxFrames).error ==
        "That file is too big; a picture can be up to 1024 KB.");
  // A good GIF passes both ways, and a frame limit below its frames refuses it.
  std::vector<uint8_t> gif = load("box_d2.gif");
  PicCheck ok = pic_check(gif.data(), gif.size(), kLibMaxBytes, kLibMaxFrames);
  CHECK(ok.error.empty());
  CHECK(ok.info.frames >= 2);
  if (ok.info.frames >= 2) {
    PicCheck few = pic_check(gif.data(), gif.size(), kLibMaxBytes, ok.info.frames - 1);
    char want[80];
    snprintf(want, sizeof(want), "That GIF has too many frames; it can have up to %u.", ok.info.frames - 1);
    CHECK(few.error == want);
  }
}

int main() {
  test_names();
  test_clean_rules();
  test_turns();
  test_pins_and_rules();
  test_time_due();
  test_page_time();
  test_fits();
  test_check_limits();
  printf("test_media_lib: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
