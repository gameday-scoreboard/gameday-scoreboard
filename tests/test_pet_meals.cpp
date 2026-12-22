// Host tests for Fed the dog: which meal a press is, the second press, the
// new day, the requests a phone sends (components/gameday/pet_meals.h) and
// what is drawn on every screen size (pet_meals_draw.h).
// Build with `make` in tests/.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "ArduinoJson.h"
#include "pet_meals.h"
#include "pet_meals_draw.h"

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

static PetClock at(int h, int m, uint32_t day = 20261222) { return {true, day, h * 60 + m}; }

static PetMeals dog(int meals = 2) {
  PetMeals g;
  pet_defaults(g);
  g.meals = (uint8_t) meals;
  return g;
}

static void test_which_meal() {
  // One meal a day: always it.
  for (int m = 0; m < 1440; m += 30)
    CHECK(pet_meal_now(1, m) == 0);
  // Two: dinner from 2 PM until the day turns over at 4 AM.
  CHECK(pet_meal_now(2, 4 * 60) == 0 && pet_meal_now(2, 7 * 60) == 0 && pet_meal_now(2, 13 * 60 + 59) == 0);
  CHECK(pet_meal_now(2, 14 * 60) == 1 && pet_meal_now(2, 23 * 60 + 59) == 1);
  CHECK(pet_meal_now(2, 0) == 1 && pet_meal_now(2, 3 * 60 + 59) == 1);
  // Three: lunch from 11 AM, dinner from 4 PM.
  CHECK(pet_meal_now(3, 10 * 60 + 59) == 0 && pet_meal_now(3, 11 * 60) == 1);
  CHECK(pet_meal_now(3, 15 * 60 + 59) == 1 && pet_meal_now(3, 16 * 60) == 2 && pet_meal_now(3, 1 * 60) == 2);
}

static void test_presses() {
  PetMeals g = dog();
  CHECK(!g.on);
  CHECK(pet_feed(g, -1, at(7, 12)) == PetSay::FED && g.on);
  CHECK(g.at[0] == 7 * 60 + 12 + 1 && g.at[1] == 0);
  // Somebody else an hour later: told, and the time stays the first one's.
  CHECK(pet_feed(g, -1, at(8, 20)) == PetSay::ALREADY && g.at[0] == 7 * 60 + 13);
  // Noon is still breakfast's time, so it isn't dinner.
  CHECK(pet_feed(g, -1, at(12, 30)) == PetSay::ALREADY && g.at[1] == 0);
  // 1:30 PM is close enough to dinner, with breakfast six hours ago.
  CHECK(pet_feed(g, -1, at(13, 30)) == PetSay::FED && g.at[1] == 13 * 60 + 31);
  CHECK(pet_feed(g, -1, at(18, 0)) == PetSay::ALREADY && g.at[1] == 13 * 60 + 31);
  // A late breakfast at noon, asked about at 1:15 PM: breakfast, not dinner.
  g = dog();
  CHECK(pet_feed(g, -1, at(12, 0)) == PetSay::FED && pet_feed(g, -1, at(13, 15)) == PetSay::ALREADY && g.at[1] == 0);
  // Breakfast nobody marked: a press in the evening is dinner.
  g = dog();
  CHECK(pet_feed(g, -1, at(18, 5)) == PetSay::FED && g.at[0] == 0 && g.at[1] == 18 * 60 + 6);
  // Midnight itself is a time, not "not yet".
  g = dog();
  CHECK(pet_feed(g, -1, at(0, 0)) == PetSay::FED && g.at[1] == 1);
  CHECK(pet_feed(g, -1, at(0, 5)) == PetSay::ALREADY);
}

static void test_new_day() {
  PetMeals g = dog();
  pet_feed(g, -1, at(7, 0));
  pet_feed(g, -1, at(18, 0));
  CHECK(!pet_roll(g, at(23, 59)));
  // The panel gives 3:59 AM last night's day, and 4 AM the new one.
  CHECK(!pet_roll(g, at(3, 59)) && g.at[1] == 18 * 60 + 1);
  CHECK(pet_roll(g, at(4, 0, 20261223)) && g.at[0] == 0 && g.at[1] == 0);
  CHECK(!pet_roll(g, at(4, 1, 20261223)));
  // No clock changes nothing: a panel that just started keeps what it had.
  pet_feed(g, -1, at(7, 0, 20261223));
  CHECK(!pet_roll(g, PetClock{}) && g.at[0] == 7 * 60 + 1);
  CHECK(pet_feed(g, -1, PetClock{}) == PetSay::NO_CLOCK && g.at[0] == 7 * 60 + 1);
}

static void test_requests() {
  PetMeals g = dog();
  PetSay say;
  const PetClock morning = at(7, 12);
  auto ask = [&](PetArgs a, PetClock c) { return pet_request(g, a, c, say); };
  CHECK(ask({"set", "Biscuit", "3"}, morning) == nullptr && g.on && g.meals == 3 && !strcmp(g.name, "BISCUIT"));
  CHECK(say == PetSay::NONE);
  CHECK(ask({"fed"}, morning) == nullptr && say == PetSay::FED && g.at[0] == 433);
  CHECK(ask({"fed", nullptr, nullptr, "0"}, at(9, 0)) == nullptr && say == PetSay::ALREADY && g.at[0] == 433);
  // A meal named is that meal, whatever the time.
  CHECK(ask({"fed", nullptr, nullptr, "2"}, at(9, 0)) == nullptr && say == PetSay::FED && g.at[2] == 541);
  CHECK(ask({"undo", nullptr, nullptr, "2"}, at(9, 0)) == nullptr && g.at[2] == 0 && g.at[0] == 433 && say == PetSay::NONE);

  // Refused, and nothing changed.
  const PetMeals was = g;
  const PetArgs bad[] = {{}, {"dance"}, {"undo"}, {"fed", nullptr, nullptr, "3"}, {"fed", nullptr, nullptr, "x"},
                         {"set", "Rex", "0"}, {"set", "Rex", "4"}, {"set", "Rex", "two"}, {"undo", nullptr, nullptr, "-1"}};
  for (const PetArgs &a : bad)
    CHECK(ask(a, morning) != nullptr && memcmp(&was, &g, sizeof(g)) == 0);
  CHECK(ask({"fed"}, PetClock{}) != nullptr && g.at[0] == 433);

  // Fewer meals a day: each time goes to the meal it now is.
  ask({"fed", nullptr, nullptr, "1"}, at(12, 0));
  ask({"fed", nullptr, nullptr, "2"}, at(18, 0));
  CHECK(ask({"set", nullptr, "2"}, at(18, 1)) == nullptr && g.at[0] == 433 && g.at[1] == 18 * 60 + 1 && g.at[2] == 0);
  CHECK(ask({"set", nullptr, "1"}, at(18, 1)) == nullptr && g.at[0] == 433 && g.at[1] == 0);
  // A name with nothing the panel can draw keeps the old one.
  CHECK(ask({"set", "\xF0\x9F\x90\xB6"}, morning) == nullptr && !strcmp(g.name, "BISCUIT"));
  CHECK(ask({"off"}, morning) == nullptr && !g.on && g.at[0] == 0 && !strcmp(g.name, "BISCUIT"));
}

static void test_json() {
  PetMeals g = dog(3);
  keep_name(g.name, "\"\"\"\"\\\\\\\\\\\\");
  char out[kPetJsonMax];
  pet_feed(g, 0, at(23, 59));
  pet_feed(g, 1, at(23, 59));
  pet_feed(g, 2, at(23, 59));
  const size_t n = pet_json(out, sizeof(out), g, at(23, 59));
  CHECK(n == strlen(out) && n < sizeof(out) - 1);
  JsonDocument doc;
  CHECK(deserializeJson(doc, out) == DeserializationError::Ok);
  CHECK(!strcmp(doc["name"], "\"\"\"\"\\\\\\\\\\\\") && doc["meals"].size() == 3 && doc["now"] == 2 && doc["on"] == true);
  CHECK(!strcmp(doc["meals"][1]["name"], "Lunch") && doc["meals"][1]["at"] == 1439);
  // Asked for after 4 AM, before the panel's own loop has turned the day over.
  pet_json(out, sizeof(out), g, at(4, 0, 20261223));
  deserializeJson(doc, out);
  CHECK(doc["meals"][0]["at"] == -1 && doc["now"] == 0);
  pet_json(out, sizeof(out), dog(), PetClock{});
  deserializeJson(doc, out);
  CHECK(doc["now"] == -1 && doc["on"] == false && doc["meals"].size() == 2);
}

static void test_saved() {
  PetMeals g = dog();
  CHECK(pet_valid(g));
  g.meals = 0;
  CHECK(!pet_valid(g));
  g = dog();
  g.at[2] = 1441;
  CHECK(!pet_valid(g));
  g = dog();
  memset(g.name, 'A', sizeof(g.name));
  CHECK(!pet_valid(g));
}

static void test_times() {
  char s[12];
  const std::pair<int, const char *> t[] = {{0, "12:00 AM"}, {7 * 60 + 5, "7:05 AM"}, {12 * 60, "12:00 PM"}, {23 * 60 + 59, "11:59 PM"}};
  for (const auto &p : t) {
    pet_time(s, sizeof(s), p.first);
    CHECK(!strcmp(s, p.second));
  }
}

// Every picture on every screen: the longest name and times, nothing drawn
// outside the frame, and nothing cut at its sides.
static void test_draw(bool write) {
  const int sizes[][2] = {{64, 64}, {128, 64}, {192, 64}, {256, 64}, {128, 128}};
  for (const auto &z : sizes) {
    const int w = z[0], h = z[1], guard = 4;
    for (int meals = 1; meals <= 3; meals++)
      for (int fed = 0; fed <= meals; fed++)
        for (int say = 0; say <= 3; say++)
          for (int clock = 0; clock < 2; clock++) {
            PetMeals g = dog(meals);
            keep_name(g.name, "WWWWWWWWWW");
            for (int i = 0; i < fed; i++)
              g.at[i] = 12 * 60 + 58 + 1;
            std::vector<uint16_t> px((size_t) (w + guard) * (h + 2 * guard), 0xDEAD);
            CelebFrame f;
            f.px = px.data() + (size_t) guard * (w + guard);
            f.w = w;
            f.h = h;
            f.stride = w + guard;
            const PetClock c = clock ? at(18, 0) : PetClock{};
            pet_draw(f, g, c, (PetSay) say, 5000);
            int spilled = 0, edge = 0, lit = 0;
            for (int y = -guard; y < h + guard; y++)
              for (int x = 0; x < w + guard; x++) {
                const uint16_t p = f.px[y * f.stride + x];
                if (y < 0 || y >= h || x >= w)
                  spilled += p != 0xDEAD;
                else if (p != 0 && y > h / 2)
                  lit++;
              }
            CHECK(spilled == 0 && lit > 20);
            // Under the bar the first and last columns are only the rules between rows
            const uint16_t rule = f.px[0 * f.stride];  // the bar's own color
            for (int y = (h >= 128 ? 20 : w >= 128 ? 15 : 11); y < h; y++)
              for (int x : {0, w - 1})
                edge += f.px[y * f.stride + x] != 0;
            CHECK(edge <= 2 * (meals - 1));
            CHECK(rule != 0);
          }
  }
  // The bar: amber until the meal it is time for was given, then green; red
  // for a press that came second.
  uint16_t px[128 * 64];
  CelebFrame f;
  f.px = px;
  f.w = f.stride = 128;
  f.h = 64;
  auto bar = [&](const PetMeals &g, PetClock c, PetSay say, uint32_t ms = 5000) {
    pet_draw(f, g, c, say, ms);
    return px[0];
  };
  PetMeals g = dog();
  CHECK(bar(g, at(7, 0), PetSay::NONE) == rgb565(kPetAmber));
  pet_feed(g, -1, at(7, 0));
  CHECK(bar(g, at(7, 1), PetSay::NONE) == rgb565(kPetGreen));
  CHECK(bar(g, at(7, 1), PetSay::ALREADY) == rgb565(kPetRed));
  CHECK(bar(g, at(15, 0), PetSay::NONE) == rgb565(kPetAmber));  // dinner's time
  CHECK(bar(g, at(7, 1), PetSay::FED, 100) == rgb565(kPetGreen) && bar(g, at(7, 1), PetSay::FED, 300) == 0xFFFF);
  // The key moves with each thing that changes the picture by itself.
  CHECK(pet_picture_key(at(13, 59), g, PetSay::NONE, 9000) != pet_picture_key(at(14, 0), g, PetSay::NONE, 9000));
  CHECK(pet_picture_key(at(8, 0), g, PetSay::FED, 100) != pet_picture_key(at(8, 0), g, PetSay::FED, 300));
  CHECK(pet_picture_key(at(8, 0), g, PetSay::FED, 5000) == pet_picture_key(at(8, 0), g, PetSay::FED, 7000));

  if (!write)
    return;
  // ./build/test_pet_meals pictures: a PPM of each, to look at.
  for (const auto &z : sizes)
    for (int meals = 1; meals <= 3; meals++)
      for (int say = 0; say <= 2; say += 2) {
        PetMeals d = dog(meals);
        keep_name(d.name, "Biscuit");
        pet_feed(d, 0, at(7, 12));
        std::vector<uint16_t> buf((size_t) z[0] * z[1]);
        CelebFrame p;
        p.px = buf.data();
        p.w = p.stride = z[0];
        p.h = z[1];
        pet_draw(p, d, say ? at(9, 0) : at(17, 0), (PetSay) say, 5000);
        const std::string name = "build/pet-" + std::to_string(z[0]) + "x" + std::to_string(z[1]) + "-" +
                                 std::to_string(meals) + (say ? "-already" : "") + ".ppm";
        FILE *o = fopen(name.c_str(), "wb");
        fprintf(o, "P6 %d %d 255\n", z[0], z[1]);
        for (uint16_t v : buf) {
          const uint8_t rgb[3] = {(uint8_t) ((v >> 11) * 255 / 31), (uint8_t) (((v >> 5) & 63) * 255 / 63), (uint8_t) ((v & 31) * 255 / 31)};
          fwrite(rgb, 1, 3, o);
        }
        fclose(o);
      }
}

int main(int argc, char **argv) {
  test_which_meal();
  test_presses();
  test_new_day();
  test_requests();
  test_json();
  test_saved();
  test_times();
  test_draw(argc > 1 && !strcmp(argv[1], "pictures"));
  printf("Fed the dog: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
