// Host tests for board_text.h: the font and line width a message on a
// full-screen box gets. Expected values are the Spleen cells worked out by
// hand (32 px tall letters are 16 wide, 16 px 8 wide, 12 px 6 wide), against
// the stand-in LVGL in lvgl_stubs/.
// Build with `make` in tests/.
#include <cstdio>
#include <cstring>
#include <string>

#include "board_text.h"

using esphome::gameday::board_label_text;
using esphome::gameday::board_same_text;
using esphome::gameday::board_text;
using esphome::gameday::board_words_fit;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                          \
  do {                                                       \
    checks++;                                                \
    if (!(cond)) {                                           \
      failures++;                                            \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                        \
  } while (0)

static const lv_font_t f32{16, 32}, f16{8, 16}, f12{6, 12}, f8{5, 8};
static const lv_font_t *const kMessage[3] = {&f32, &f16, &f12};  // gd_update's message
static const lv_font_t *const kCard[3] = {&f16, &f12, &f8};      // the banner and the message card

struct Laid {
  lv_obj_t box{}, label{};
  uint32_t roll_ms = 0;
};

static Laid lay(const char *text, const lv_font_t *const *fonts, int32_t h, int32_t w, bool whole_words) {
  Laid l;
  l.roll_ms = board_text(&l.box, &l.label, text, fonts, 3, h, w, whole_words);
  return l;
}

// The lines the label draws, with a "|" between them.
static std::string drawn(const lv_obj_t &label) {
  std::string out;
  for (size_t i = 0; i < label.text.size();) {
    size_t next;
    const size_t end = stub_line_end(label.text, i, (size_t) (label.w / label.font->cell_w), &next);
    out += (i ? "|" : "") + label.text.substr(i, end - i);
    i = next;
  }
  return out;
}

// What LVGL does with a time by itself, as seen on a panel: 15 letters to a
// 126 px line, 7 to a 62 px one.
static void test_stub_wraps_like_lvgl() {
  lv_obj_t l{0, 0, 126, 0, &f16, "Trivia night 7:30", false};
  CHECK(drawn(l) == "Trivia night 7:|30");
  l.text = "Dinner is at 6:30";
  CHECK(drawn(l) == "Dinner is at 6:|30");
  l.text = "Boston won 110-98";
  CHECK(drawn(l) == "Boston won 110-|98");
  l.text = "Wing night, $5.50";
  CHECK(drawn(l) == "Wing night, $5.|50");
  l.text = "All wings at $5.50";  // "$5" is letters 14 and 15, with no room for the "."
  CHECK(drawn(l) == "All wings at|$5.50");
  l.w = 62;
  l.text = "Happy hour 5:30";
  CHECK(drawn(l) == "Happy|hour 5:|30");
}

static void test_words_fit() {
  // "upcoming" is 8 letters: 128 px in the big letters, the line's own width.
  CHECK(board_words_fit("No upcoming game", &f32, 128));
  CHECK(!board_words_fit("No upcoming game", &f32, 127));
  CHECK(!board_words_fit("No upcoming game", &f32, 126));
  // A 9 letter word is 144 px, at the start, the end or after a line break.
  CHECK(!board_words_fit("Wednesday game", &f32, 128));
  CHECK(!board_words_fit("On Wednesday", &f32, 128));
  CHECK(!board_words_fit("On\nWednesday", &f32, 143));
  CHECK(board_words_fit("On\nWednesday", &f32, 144));
  // LVGL wraps after a hyphen, a comma or a period and leaves it on the line:
  // "volley-" is 7 letters, 56 px in 8 px cells, and "volleyball," 11, 88 px.
  CHECK(board_words_fit("volley-ball", &f16, 56));
  CHECK(!board_words_fit("volley-ball", &f16, 55));
  CHECK(board_words_fit("volleyball,soccer", &f16, 88));
  CHECK(!board_words_fit("volleyball,soccer", &f16, 87));
  // A number is one word: 110-98 is 6 letters, 48 px, and "$1,250.00" 9, 72 px.
  CHECK(board_words_fit("Final 110-98", &f16, 48));
  CHECK(!board_words_fit("Final 110-98", &f16, 47));
  CHECK(board_words_fit("$1,250.00", &f16, 72));
  CHECK(!board_words_fit("$1,250.00", &f16, 71));
  // Its longest part is "250.", 4 letters, when it may wrap inside.
  CHECK(board_words_fit("$1,250.00", &f16, 32, true, false));
  // Numbers alone: "volleyball" isn't looked at, and "Sat," ends a word.
  CHECK(board_words_fit("volleyball Sat,7:30", &f16, 32, false));
  CHECK(!board_words_fit("volleyball Sat,7:30", &f16, 31, false));
  // Nothing to cut.
  CHECK(board_words_fit("", &f32, 1));
  CHECK(board_words_fit("  \n ", &f32, 1));
  // The longest word the copy holds is 47 letters.
  char word[49];
  memset(word, 'a', sizeof(word));
  word[47] = '\0';
  CHECK(board_words_fit(word, &f8, 1000));
  word[47] = 'a';
  word[48] = '\0';
  CHECK(!board_words_fit(word, &f8, 1000));
}

static void test_square_message() {
  // 128x128: No / upcoming / game, 3 lines of 32 px in the middle of 128. The
  // line is the box's whole width, so the label starts at its left edge.
  Laid l = lay("No upcoming game", kMessage, 128, 128, true);
  CHECK(l.label.font == &f32);
  CHECK(l.label.w == 128);
  CHECK(l.label.x == 0);
  CHECK(l.label.y == 16);
  CHECK(l.box.w == 128 && l.box.h == 128);
  CHECK(l.roll_ms == 0 && !l.label.rolls);
  // "internet" is 8 letters too: 2 lines.
  l = lay("No internet", kMessage, 128, 128, true);
  CHECK(l.label.font == &f32 && l.label.w == 128 && l.label.x == 0 && l.label.y == 32);
  // Words that fit a pixel short of each side keep that line.
  l = lay("Today's NFL scores", kMessage, 128, 128, true);
  CHECK(l.label.font == &f32 && l.label.w == 126 && l.label.x == 1 && l.label.y == 16);
  // 9 letters don't fit either way: one line of 14 letters, 112 px, in 16 px.
  l = lay("Wednesday game", kMessage, 128, 128, true);
  CHECK(l.label.font == &f16 && l.label.w == 126 && l.label.x == 1 && l.label.y == 56);
}

static void test_wide_message() {
  // 256x64: "No upcoming" is 176 px, so two lines of 32 px with room beside
  // them. The whole message is 256 px and isn't put on one edge to edge.
  Laid l = lay("No upcoming game", kMessage, 64, 256, true);
  CHECK(l.label.font == &f32 && l.label.w == 254 && l.label.x == 1 && l.label.y == 0);
  CHECK(l.roll_ms == 0);
}

static void test_too_tall_on_the_full_line() {
  // 4 lines of 32 px don't fit 64 px of height, so the next font down, back
  // on the shorter line: No upcoming / game tonight.
  Laid l = lay("No upcoming game tonight", kMessage, 64, 128, true);
  CHECK(l.label.font == &f16 && l.label.w == 126 && l.label.x == 1 && l.label.y == 16);
}

static void test_banner_on_one_panel() {
  // 64x64, a 62 px line. "volleyball" is 80 px in 16 px letters and 60 px in
  // 12 px letters: NCAA / volleyball / is over, 36 px in the middle of 64.
  Laid l = lay("NCAA volleyball is over", kCard, 64, 64, true);
  CHECK(l.label.font == &f12 && l.label.w == 62 && l.label.x == 1 && l.label.y == 14);
  CHECK(l.roll_ms == 0);
  // "football" is 64 px, the panel's whole width: NCAA / football / is over.
  l = lay("NCAA football is over", kCard, 64, 64, true);
  CHECK(l.label.font == &f16 && l.label.w == 64 && l.label.x == 0 && l.label.y == 8);
  // Short words keep the biggest letters.
  l = lay("Live games", kCard, 64, 64, true);
  CHECK(l.label.font == &f16 && l.label.w == 62 && l.label.x == 1 && l.label.y == 16);
  // Under a playlist's icon there are 51 px: NCAA / volleyball, 24 px.
  l = lay("NCAA volleyball", kCard, 51, 64, true);
  CHECK(l.label.font == &f12 && l.label.y == 13 && l.roll_ms == 0);
  // 16 letters are 80 px in the smallest letters, so they wrap there, 12 to
  // a line: 2 lines of 8 px, standing still.
  l = lay("Congratulations!", kCard, 64, 64, true);
  CHECK(l.label.font == &f8 && l.label.w == 62 && l.label.y == 24 && l.roll_ms == 0);
  CHECK(l.label.text == "Congratulations!");
}

static void test_banner_on_two_panels() {
  // 128x64, a 126 px line: the same letters and line as without whole words
  // when nothing is cut, a wrap at a hyphen or a comma included.
  for (const char *text : {"NCAA volleyball is over", "Happy birthday, Sam!", "Championship-Saturday", "Burgers,wings,nachos"}) {
    const Laid was = lay(text, kCard, 64, 128, false), l = lay(text, kCard, 64, 128, true);
    CHECK(was.label.font == &f16 && l.label.font == &f16);
    CHECK(l.label.w == 126 && l.label.x == 1 && l.label.y == was.label.y);
  }
  // 17 letters are 136 px in 16 px letters and 102 px in 12 px letters.
  Laid l = lay("Thanksgivingweek!", kCard, 64, 128, true);
  CHECK(l.label.font == &f12 && l.label.w == 126 && l.label.y == 26);
}

static void test_other_cards_keep_their_line() {
  // The message card, the news card and the Smart board don't ask for whole
  // words: 16 letters are 128 px in 16 px letters, over the 126 px
  // line, so two lines, and a long word is still cut.
  Laid l = lay("No upcoming game", kCard, 64, 128, false);
  CHECK(l.label.font == &f16 && l.label.w == 126 && l.label.x == 1 && l.label.y == 16);
  l = lay("Congratulations!", kCard, 64, 128, false);
  CHECK(l.label.font == &f16 && l.label.w == 126 && l.label.x == 1 && l.label.y == 16);
  // The width left out is the card's: 128 on any bigger screen, 64 on one panel.
  stub_display = {256, 64};
  l = lay("Hi", kCard, 64, 0, false);
  CHECK(l.box.w == 128 && l.label.w == 126 && l.label.x == 1 && l.label.y == 24);
  stub_display = {64, 64};
  l = lay("Hi", kCard, 64, 0, false);
  CHECK(l.box.w == 64 && l.label.w == 62 && l.label.x == 1);
  stub_display = {128, 64};
}

static void test_numbers_stay_whole() {
  // The banner, on 128x64 and on one panel.
  CHECK(drawn(lay("Trivia night 7:30", kCard, 64, 128, true).label) == "Trivia night|7:30");
  CHECK(drawn(lay("Dinner is at 6:30", kCard, 64, 128, true).label) == "Dinner is at|6:30");
  CHECK(drawn(lay("Happy hour 5:30", kCard, 64, 128, true).label) == "Happy hour 5:30");
  CHECK(drawn(lay("Trivia night 7:30", kCard, 64, 64, true).label) == "Trivia|night|7:30");
  CHECK(drawn(lay("Dinner is at 6:30", kCard, 64, 64, true).label) == "Dinner|is at|6:30");
  Laid l = lay("Happy hour 5:30", kCard, 64, 64, true);
  CHECK(drawn(l.label) == "Happy|hour|5:30");
  // Still the biggest letters: 3 lines, 48 px in the middle of 64.
  CHECK(l.label.font == &f16 && l.label.y == 8 && l.roll_ms == 0);
  // The message and news cards too, which don't ask for whole words.
  for (bool whole_words : {false, true}) {
    CHECK(drawn(lay("Wing night, $5.50", kCard, 64, 128, whole_words).label) == "Wing night,|$5.50");
    CHECK(drawn(lay("Boston won 110-98", kCard, 64, 128, whole_words).label) == "Boston won|110-98");
    CHECK(drawn(lay("We raised $1,250.00", kCard, 64, 128, whole_words).label) == "We raised|$1,250.00");
    CHECK(drawn(lay("Batting over .300", kCard, 64, 128, whole_words).label) == "Batting over|.300");
    CHECK(drawn(lay("Low tonight is -5", kCard, 64, 128, whole_words).label) == "Low tonight is|-5");
    // With no space before it, after the comma.
    CHECK(drawn(lay("Next Saturday,7:30", kCard, 64, 128, whole_words).label) == "Next Saturday,|7:30");
    // "6:30-8:30" is 72 px in 16 px letters and 54 px in 12 px ones.
    l = lay("Open 6:30-8:30", kCard, 64, 64, whole_words);
    CHECK(l.label.font == &f12 && drawn(l.label) == "Open|6:30-8:30");
    // 13 letters are 65 px in the smallest letters. No size holds it, so it
    // keeps the big ones and wraps.
    l = lay("192.168.1.100", kCard, 64, 64, whole_words);
    CHECK(l.label.font == &f16 && l.label.text == "192.168.1.100");
  }
  // Hyphens and commas between words still wrap.
  CHECK(drawn(lay("Championship-Saturday", kCard, 64, 128, true).label) == "Championship-|Saturday");
  CHECK(drawn(lay("Championship-Saturday", kCard, 64, 128, false).label) == "Championship-|Saturday");
  CHECK(drawn(lay("Burgers,wings,nachos", kCard, 64, 128, true).label) == "Burgers,wings,|nachos");
  // The owner's own line breaks stay, and a text that fits is left alone.
  CHECK(lay("Tacos\n7:30", kCard, 64, 128, false).label.text == "Tacos\n7:30");
  CHECK(lay("7:30", kCard, 64, 128, false).label.text == "7:30");
  // Each number is looked at with the ones before it in place.
  CHECK(drawn(lay("Doors are open 6:30 band is up at 8:15", kCard, 64, 128, false).label) ==
        "Doors are open|6:30 band is up|at 8:15");
}

static void test_label_text() {
  // The no-game message on 128x64: 21 letters to a 128 px line.
  lv_obj_t l{0, 0, 128, 0, &f12, "", false};
  const char *next = "Next: SF at KC Thu 6:00 PM";
  board_label_text(&l, next, 128);
  CHECK(drawn(l) == "Next: SF at KC Thu|6:00 PM");
  CHECK(board_same_text(l.text.c_str(), next));
  CHECK(!board_same_text(l.text.c_str(), "Next: SF at KC Thu 6:00 AM"));
  CHECK(!board_same_text(l.text.c_str(), "Next: SF at KC Thu 6:00"));
  CHECK(!board_same_text(l.text.c_str(), "Next: SF at KC Thu 6:00 PM ET"));
  // A break put in where there was no space, and the text's own.
  CHECK(board_same_text("Sat,\n7:30", "Sat,7:30"));
  CHECK(board_same_text("Rose Bowl\nFri", "Rose Bowl\nFri"));
  CHECK(!board_same_text("Rose Bowl Fri", "Rose Bowl\nFri"));
  CHECK(board_same_text("", "") && !board_same_text("", "a") && !board_same_text("a", ""));
}

static void test_rolls_past_the_smallest() {
  // 30 words of 4 letters in 6 px cells: 4 to a 126 px line (19 cells), so 8
  // lines of 12 px, 32 px past a 64 px box, at 12 px a second with 2 s holds.
  std::string text;
  for (int i = 0; i < 30; i++)
    text += i ? " word" : "word";
  Laid l = lay(text.c_str(), kMessage, 64, 128, true);
  CHECK(l.label.font == &f12 && l.label.w == 126 && l.label.y == 0 && l.label.rolls);
  CHECK(l.roll_ms == 2000 + 2666 + 2000);
}

int main() {
  test_stub_wraps_like_lvgl();
  test_words_fit();
  test_square_message();
  test_wide_message();
  test_too_tall_on_the_full_line();
  test_banner_on_one_panel();
  test_banner_on_two_panels();
  test_other_cards_keep_their_line();
  test_numbers_stay_whole();
  test_label_text();
  test_rolls_past_the_smallest();
  printf("board text: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
