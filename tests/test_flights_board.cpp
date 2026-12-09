// Host tests for the Flights page's board look (components/gameday/flights_board.h)
// at each screen size. Build with `make` in tests/.
#include "flights_scene_fixture.h"
#include "flights_board.h"

using namespace fltest;

// The look is told which plane it is about, and names it.
static void test_names_the_plane() {
  const int sizes[4][2] = {{64, 64}, {128, 64}, {256, 64}, {128, 128}};
  for (const auto &wh : sizes) {
    Scene sc;
    scene(sc);
    F1Frame f = frame(wh[0], wh[1]);
    fl_board(f, sc.s);
    CHECK(text(f, "SWA1555") != nullptr);
  }
}

int main() {
  test_names_the_plane();
  return done("test_flights_board");
}
