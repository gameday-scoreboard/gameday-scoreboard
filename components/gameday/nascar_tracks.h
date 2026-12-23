#pragma once
#include "racing_page.h"
#if LEAGUE_NASCAR()
namespace espn {
inline constexpr const char *kTrackRaces[] = {"TALLADEGA"};
inline F1Outline nascar_track(const char *, bool &road) {
  road = false;
  static const uint8_t k[][2] = {{128, 200}, {200, 176}, {240, 150}, {250, 120}, {236, 88}, {204, 70}, {52, 70}, {20, 88}, {6, 120}, {16, 150}, {56, 176}};
  return {k, sizeof(k) / 2};
}
}
#endif
