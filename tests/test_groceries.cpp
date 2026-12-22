// Host tests for the grocery list: what a phone types, one item twice, a full
// list, the order it shows in (components/gameday/groceries.h) and what is
// drawn on every screen size (groceries_draw.h). Build with `make` in tests/.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "ArduinoJson.h"
#include "groceries.h"
#include "groceries_draw.h"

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

static bool same(const char *a, const char *b) { return a != nullptr && strcmp(a, b) == 0; }

static Groceries fresh() {
  Groceries g;
  grocery_defaults(g);
  return g;
}

// As the panel does it: add and set through a copy.
static const char *post(Groceries &g, const char *act, const char *text = nullptr, const char *id = nullptr,
                        const char *title = nullptr) {
  const GroceryArgs a{act, text, id, title};
  if (grocery_adds(act)) {
    Groceries next;
    const char *why = grocery_change(g, next, a);
    if (why == nullptr)
      g = next;
    return why;
  }
  bool show;
  return grocery_request(g, a, show);
}

// "Milk Eggs* " in the order it shows, * for crossed off.
static std::string shown(const Groceries &g) {
  std::string s;
  for (int i = 0; i < g.count; i++) {
    const GroceryItem *it = grocery_shown(g, i);
    s += std::string(i == 0 ? "" : "|") + it->text + (it->done ? "*" : "");
  }
  CHECK(grocery_shown(g, g.count) == nullptr);
  CHECK(grocery_valid(g));
  return s;
}

static std::string clean(const char *in) {
  char out[kGroceryTextMax + 1];
  return grocery_clean(out, in, in + strlen(in)) ? out : "(nothing)";
}

static void test_clean() {
  CHECK(clean("  Whole   milk ") == "Whole milk");
  CHECK(clean("Jalape\xC3\xB1os") == "Jalapenos");
  CHECK(clean("Cr\xC3\xA8me fra\xC3\xAE""che") == "Creme fraiche");
  CHECK(clean("\xC3\x89""clairs") == "Eclairs");
  CHECK(clean("Reese\xE2\x80\x99s") == "Reese's");
  CHECK(clean("\xF0\x9F\x8D\x8E Apples") == "Apples");
  CHECK(clean("\xF0\x9F\x8D\x8E") == "(nothing)");
  CHECK(clean("") == "(nothing)" && clean("   ") == "(nothing)");
  CHECK(clean("12345678901234567890X") == "12345678901234567890");
  CHECK(clean("1234567890123456789 X") == "1234567890123456789");
  // Cut off in the middle of a letter
  CHECK(clean("Pur\xC3") == "Pur" && clean("It\xE2\x80") == "It" && clean("a\xC3\xC3\xA9") == "ae");
}

static void test_list() {
  Groceries g = fresh();
  CHECK(post(g, "add", "Milk, Eggs\nBananas\r\nDog food,,") == nullptr);
  CHECK(shown(g) == "Milk|Eggs|Bananas|Dog food" && grocery_left(g) == 4);
  CHECK(post(g, "done", nullptr, "1") == nullptr);
  CHECK(post(g, "done", nullptr, "1") == nullptr);  // twice is once
  CHECK(shown(g) == "Eggs|Bananas|Dog food|Milk*" && grocery_left(g) == 3);
  // Wanted again, whatever its capitals: back in its place, not twice
  CHECK(post(g, "add", "MILK") == nullptr);
  CHECK(shown(g) == "Milk|Eggs|Bananas|Dog food");
  CHECK(post(g, "remove", nullptr, "2") == nullptr);
  CHECK(shown(g) == "Milk|Bananas|Dog food");
  CHECK(same(post(g, "done", nullptr, "2"), "That isn't on the list any more."));
  post(g, "done", nullptr, "3");
  post(g, "done", nullptr, "1");
  CHECK(post(g, "undo", nullptr, "1") == nullptr);
  CHECK(shown(g) == "Milk|Dog food|Bananas*");
  CHECK(post(g, "clear") == nullptr && shown(g) == "Milk|Dog food");
  CHECK(post(g, "add", "Tea") == nullptr && g.items[2].id == 5);  // an id isn't used twice

  CHECK(post(g, "title", nullptr, nullptr, "Hardware store") == nullptr && same(g.title, "HARDWARE S"));
  bool show = false;
  CHECK(grocery_request(g, {"show"}, show) == nullptr && show);
}

static void test_set() {
  Groceries g = fresh();
  post(g, "add", "Milk,Eggs,Tea");
  post(g, "done", nullptr, "2");
  // A list kept somewhere else: what stays keeps its id and its cross
  CHECK(post(g, "set", "Bread\neggs\nMilk") == nullptr);
  CHECK(shown(g) == "Bread|Milk|eggs*");
  CHECK(g.items[1].id == 2 && g.items[2].id == 1 && g.items[0].id > 3);
  CHECK(post(g, "set", "") == nullptr && g.count == 0);
  CHECK(shown(g).empty());
}

static void test_full() {
  Groceries g = fresh();
  std::string all;
  for (int i = 1; i <= kGroceryMax; i++)
    all += "Item " + std::to_string(i) + "\n";
  CHECK(post(g, "add", all.c_str()) == nullptr && g.count == kGroceryMax);
  const Groceries was = g;
  CHECK(same(post(g, "add", "One more"), "The list is full. It holds 40."));
  CHECK(same(post(g, "set", (all + "One more").c_str()), "The list is full. It holds 40."));
  CHECK(memcmp(&g, &was, sizeof(g)) == 0);
  CHECK(post(g, "add", "item 7") == nullptr);  // already on it
  // A crossed off one makes way.
  post(g, "done", nullptr, "9");
  post(g, "done", nullptr, "5");
  CHECK(post(g, "add", "One more") == nullptr && g.count == kGroceryMax);
  CHECK(shown(g).find("Item 5*") == std::string::npos && shown(g).find("Item 9*") != std::string::npos);
  // The id after the last one there is
  g.next_id = 0xFFFF;
  CHECK(post(g, "add", "Last") == nullptr && g.items[g.count - 1].id == 0xFFFF && g.next_id == 1);
}

static void test_refused() {
  Groceries g = fresh();
  post(g, "add", "Milk");
  const Groceries was = g;
  CHECK(same(post(g, ""), "do is required") && same(post(g, "Add", "Tea"), "unknown do"));
  for (const char *t : {"", " , ,\n", "\xF0\x9F\x8D\x8E"})
    CHECK(same(post(g, "add", t), "Type something to add."));
  for (const char *id : {"0", "-1", "x", "", "65536", "1.5"})
    CHECK(same(post(g, "done", nullptr, id), "id is required"));
  CHECK(same(post(g, "remove"), "id is required") && same(post(g, "title"), "title is required"));
  CHECK(memcmp(&g, &was, sizeof(g)) == 0);
  // Flash that makes no sense isn't a list.
  Groceries bad = was;
  bad.count = 41;
  CHECK(!grocery_valid(bad));
  bad = was;
  bad.items[0].text[kGroceryTextMax] = 'x';
  CHECK(!grocery_valid(bad));
  CHECK(!grocery_valid(Groceries{}));
}

static void test_json() {
  Groceries g = fresh();
  snprintf(g.title, sizeof(g.title), "\"\"\"\"\"\"\"\"\"\"");
  for (int i = 0; i < kGroceryMax; i++) {
    g.items[i].id = (uint16_t) (65000 + i);
    snprintf(g.items[i].text, sizeof(g.items[i].text), "\\\\\\\\\\\\\\\\\\\\\"\"\"\"\"\"\"\"\"\"");
  }
  g.count = kGroceryMax;
  std::vector<char> out(kGroceryJsonMax);
  const size_t n = grocery_json(out.data(), out.size(), g);
  CHECK(n + 1 < kGroceryJsonMax);
  JsonDocument doc;
  CHECK(deserializeJson(doc, out.data()) == DeserializationError::Ok);
  CHECK(doc["items"].size() == 40 && doc["left"] == 40 && doc["max"] == 40);
  CHECK(strlen(doc["items"][39]["text"]) == 20 && doc["items"][39]["id"] == 65039);
  char state[kGroceryStateMax];
  grocery_state_json(state, sizeof(state), g);
  JsonDocument s;
  CHECK(deserializeJson(s, state) == DeserializationError::Ok && s["rev"] == doc["rev"] && s["count"] == 40);
  // The longest state: a name that is all quotes, and the longest numbers.
  Groceries q = g;
  memset(q.title, '"', sizeof(q.title) - 1);
  q.title[sizeof(q.title) - 1] = '\0';
  grocery_state_json(state, sizeof(state), q);
  CHECK(deserializeJson(s, state) == DeserializationError::Ok && s["title"] == "\"\"\"\"\"\"\"\"\"\"" && s["left"] == 40);
  const uint32_t rev = grocery_rev(g);
  g.items[3].done = 1;
  CHECK(grocery_rev(g) != rev && rev <= 0x7FFFFFFF);
}

static void test_draw() {
  const int sizes[][2] = {{64, 64}, {128, 64}, {192, 64}, {256, 64}, {128, 128}};
  // Rows by hand: 53 pixels under the bar at 9 each, 49 at 12, 108 at 18
  const int rows[] = {5, 4, 8, 8, 6};
  for (int k = 0; k < 5; k++) {
    const int w = sizes[k][0], h = sizes[k][1], stride = w + 3, guard = 4;
    CHECK(grocery_rows(w, h) == rows[k]);
    for (int count : {0, 1, 4, 5, 9, 40})
      for (int done : {0, 1, 40})
        for (int page = 0; page < 9; page++) {
          Groceries g = fresh();
          snprintf(g.title, sizeof(g.title), "WWWWWWWWWW");
          for (int i = 0; i < count; i++) {
            g.items[i].id = (uint16_t) (i + 1);
            g.items[i].done = i < done;
            snprintf(g.items[i].text, sizeof(g.items[i].text), "WWWWWWWWWWWWWWWWWWWW");
          }
          g.count = (uint8_t) count;
          std::vector<uint16_t> px((size_t) stride * (h + 2 * guard), 0xBEEF);
          CelebFrame f;
          f.px = px.data() + guard * stride;
          f.w = w;
          f.h = h;
          f.stride = stride;
          grocery_draw(f, g, page);
          bool out = false;
          int ink = 0;
          for (int y = 0; y < h + 2 * guard; y++)
            for (int x = 0; x < stride; x++) {
              const uint16_t p = px[y * stride + x];
              if (y < guard || y >= h + guard || x >= w)
                out = out || p != 0xBEEF;
              else
                ink += p != 0;
            }
          CHECK(!out);
          CHECK(ink > w * 8);
        }
  }
  Groceries g = fresh();
  CHECK(grocery_pages(g, 4) == 1);
  post(g, "add", "1,2,3,4");
  CHECK(grocery_pages(g, 4) == 1);
  post(g, "add", "5");
  CHECK(grocery_pages(g, 4) == 2);
  post(g, "done", nullptr, "1");
  CHECK(grocery_pages(g, 4) == 1);  // the crossed off one takes no page
}

int main() {
  test_clean();
  test_list();
  test_set();
  test_full();
  test_refused();
  test_json();
  test_draw();
  printf("groceries: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
