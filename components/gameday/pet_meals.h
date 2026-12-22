// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Fed the dog: whether somebody already fed the dog (or the cat, or the
// fish), and when. One press of a WiZmote button, or a tap on the device
// page, marks the meal the time of day asks for. A second press changes
// nothing and says ALREADY FED with the time, which is the question it is
// there to answer. Every day starts over at 4 AM. pet_meals_draw.h draws it
// and pet_screen.cpp runs it.
//
// The remote and the device page's POST /gameday/pet both come through here,
// so they can't disagree about which meal a press is. Pure, with no ESPHome
// includes, so the host tests compile it directly.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "keep_score.h"  // keep_name, keep_int: names as the panel can draw them

namespace espn {

constexpr int kPetMealsMax = 3;
constexpr int kPetDayStart = 4 * 60;     // a midnight snack is still last night's
constexpr uint32_t kPetShowMs = 8000;    // the answer to a press
constexpr int kPetEveryMin = 2;          // its turn between games
// A next meal this close counts for a press once the last one is this old: a
// 1:30 PM dinner is dinner, not a second breakfast.
constexpr int kPetEarlyMin = 60, kPetApartMin = 180;

// Saved in flash. at is the minute of the day each meal was given, plus one;
// 0 for not yet.
struct PetMeals {
  char name[kKeepNameMax + 1];
  uint8_t on;     // set up, or a button for it was pressed
  uint8_t meals;  // a day, 1 to kPetMealsMax
  uint8_t spare[3];
  uint32_t day;  // the day at[] is about, 20261222
  uint16_t at[kPetMealsMax];
  uint16_t spare2[3];
};
static_assert(sizeof(PetMeals) == 32,
              "PetMeals is saved: a new size needs a new preference key or a migration, not a new number");

// What a press did, for the panel to say.
enum class PetSay : uint8_t { NONE = 0, FED, ALREADY, NO_CLOCK };

// The time as the panel has it. day turns over at kPetDayStart.
struct PetClock {
  bool ok{false};
  uint32_t day{0};
  int minute{0};  // of the day, 0 at midnight
};

inline void pet_defaults(PetMeals &g) {
  memset(&g, 0, sizeof(g));
  memcpy(g.name, "DOG", 4);
  g.meals = 2;
}

inline bool pet_valid(const PetMeals &g) {
  if (g.on > 1 || g.meals < 1 || g.meals > kPetMealsMax || g.name[0] == '\0' || g.name[kKeepNameMax] != '\0')
    return false;
  for (uint16_t at : g.at)
    if (at > 1440)
      return false;
  return true;
}

// The meal's name, for a day of `meals`.
inline const char *pet_meal_name(int meals, int meal) {
  static const char *const two[] = {"Breakfast", "Dinner"}, *const three[] = {"Breakfast", "Lunch", "Dinner"};
  if (meal < 0 || meal >= meals)
    return "";
  return meals == 1 ? "Today" : meals == 2 ? two[meal] : three[meal];
}

// When a meal's time starts, in minutes after kPetDayStart.
inline int pet_meal_start(int meals, int meal) {
  if (meal <= 0)
    return 0;
  return (meals == 2 ? 14 * 60 : meal == 1 ? 11 * 60 : 16 * 60) - kPetDayStart;
}

inline int pet_since_start(int minute) { return (minute - kPetDayStart + 1440) % 1440; }

// The meal it is time for.
inline int pet_meal_now(int meals, int minute) {
  const int t = pet_since_start(minute);
  int meal = 0;
  while (meal + 1 < meals && t >= pet_meal_start(meals, meal + 1))
    meal++;
  return meal;
}

// The meal a press is for: the one it is time for, or the next one when that
// one was given a while ago and the next is about due.
inline int pet_meal_press(const PetMeals &g, int minute) {
  const int meal = pet_meal_now(g.meals, minute), t = pet_since_start(minute);
  if (g.at[meal] != 0 && meal + 1 < g.meals && t >= pet_meal_start(g.meals, meal + 1) - kPetEarlyMin &&
      t - pet_since_start(g.at[meal] - 1) >= kPetApartMin)
    return meal + 1;
  return meal;
}

// A new day starts with nothing given. True when it did.
inline bool pet_roll(PetMeals &g, const PetClock &c) {
  if (!c.ok || g.day == c.day)
    return false;
  g.day = c.day;
  memset(g.at, 0, sizeof(g.at));
  return true;
}

// Marks a meal given now; -1 for the one it is time for.
inline PetSay pet_feed(PetMeals &g, int meal, const PetClock &c) {
  g.on = 1;
  if (!c.ok)
    return PetSay::NO_CLOCK;
  pet_roll(g, c);
  if (meal < 0 || meal >= g.meals)
    meal = pet_meal_press(g, c.minute);
  if (g.at[meal] != 0)
    return PetSay::ALREADY;
  g.at[meal] = (uint16_t) (c.minute + 1);
  return PetSay::FED;
}

// "7:12 AM"
inline void pet_time(char *out, size_t size, int minute) {
  const int h = minute / 60 % 24;
  snprintf(out, size, "%d:%02d %s", h % 12 == 0 ? 12 : h % 12, minute % 60, h < 12 ? "AM" : "PM");
}

// ---- What a phone sends ----

struct PetArgs {
  const char *act{nullptr};  // do=
  const char *name{nullptr}, *meals{nullptr}, *meal{nullptr};
};

// Does what a POST asks. Null when it did, else why not, in words the owner
// can be shown; a refused request changes nothing.
//   do=fed    the meal it is time for, or meal= 0 to 2
//   do=undo   takes meal= back
//   do=set    name= and meals=
//   do=off    puts it away: no card, nothing remembered but the name
inline const char *pet_request(PetMeals &g, const PetArgs &a, const PetClock &c, PetSay &say) {
  say = PetSay::NONE;
  const char *act = a.act == nullptr ? "" : a.act;
  auto is = [act](const char *s) { return strcmp(act, s) == 0; };
  int meal = -1, meals = g.meals;
  if (a.meal != nullptr && !keep_int(a.meal, 0, g.meals - 1, meal))
    return "That isn't one of the day's meals.";
  if (a.meals != nullptr && !keep_int(a.meals, 1, kPetMealsMax, meals))
    return "1 to 3 meals a day.";
  if (is("fed")) {
    if (!c.ok)
      return "The panel doesn't know the time yet.";
    say = pet_feed(g, meal, c);
    return nullptr;
  }
  if (is("undo")) {
    if (meal < 0)
      return "meal is required";
    pet_roll(g, c);
    g.at[meal] = 0;
    return nullptr;
  }
  if (is("set")) {
    g.on = 1;
    pet_roll(g, c);
    if (a.name != nullptr)
      keep_name(g.name, a.name);
    if (meals != g.meals) {
      // Each meal already given keeps its time, under the name it now has.
      uint16_t was[kPetMealsMax];
      memcpy(was, g.at, sizeof(was));
      memset(g.at, 0, sizeof(g.at));
      g.meals = (uint8_t) meals;
      for (uint16_t at : was)
        if (at != 0 && g.at[pet_meal_now(meals, at - 1)] == 0)
          g.at[pet_meal_now(meals, at - 1)] = at;
    }
    return nullptr;
  }
  if (is("off")) {
    g.on = 0;
    memset(g.at, 0, sizeof(g.at));
    return nullptr;
  }
  return act[0] == '\0' ? "do is required" : "unknown do";
}

// "pet" in /gameday/state, GET /gameday/pet and every POST's answer. A meal's
// at is the minute of the day it was given, -1 for not yet; now is the meal it
// is time for, -1 while the panel doesn't know the time. 176 bytes at most.
constexpr size_t kPetJsonMax = 200;
inline size_t pet_json(char *out, size_t size, PetMeals g, const PetClock &c) {
  pet_roll(g, c);
  char name[2 * kKeepNameMax + 1];
  size_t n = 0;
  for (const char *p = g.name; *p != '\0'; p++) {
    if (*p == '"' || *p == '\\')
      name[n++] = '\\';
    name[n++] = *p;
  }
  name[n] = '\0';
  int len = snprintf(out, size, "{\"on\":%s,\"name\":\"%s\",\"now\":%d,\"meals\":[", g.on ? "true" : "false", name,
                     c.ok ? pet_meal_now(g.meals, c.minute) : -1);
  for (int i = 0; i < g.meals; i++)
    len += snprintf(out + len, size - len, "%s{\"name\":\"%s\",\"at\":%d}", i ? "," : "", pet_meal_name(g.meals, i),
                    (int) g.at[i] - 1);
  len += snprintf(out + len, size - len, "]}");
  return (size_t) len;
}

}  // namespace espn
