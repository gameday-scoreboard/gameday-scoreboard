// Where the sun is (flights_sun.h), against places and times it is known for:
// the poles at the solstices and an equinox, where its height is the Earth's
// tilt or nothing, and the almanac's sunrise and sunset in Dallas.
#include "flights_scene_fixture.h"
#include "flights_sun.h"

using namespace fltest;

static bool near(float a, float b, float by) { return fabsf(a - b) <= by; }

int main() {
  // June solstice 2026, 08:24 UTC: 23.44 up at the north pole, whatever the longitude
  CHECK(near(fl_sun(90, 0, 1782030240).up_deg, 23.44f, 0.05f));
  CHECK(near(fl_sun(90, 120, 1782030240).up_deg, 23.44f, 0.05f));
  // December solstice 2026, 20:50 UTC: as far below it
  CHECK(near(fl_sun(90, 0, 1797886200).up_deg, -23.44f, 0.05f));
  CHECK(near(fl_sun(-90, 0, 1797886200).up_deg, 23.44f, 0.05f));
  // March equinox 2026, 14:46 UTC: on the horizon at the pole
  CHECK(near(fl_sun(90, 0, 1774017960).up_deg, 0.0f, 0.05f));
  // Noon in Greenwich, January 1, 2000: due south, 180, less the equation of
  // time (the sun runs 3.3 minutes late, 0.8 degrees), 90 - 51.48 - 23.03 up
  const FlSun g = fl_sun(51.48f, 0, 946728000);
  CHECK(near(g.up_deg, 15.5f, 0.1f));
  CHECK(near(g.az_deg, 179.2f, 0.3f));
  // Dallas, December 30, 2026. The sun's middle is 0.83 below the horizon when
  // the almanac says it rises (7:29 AM) and sets (5:30 PM), Central time
  CHECK(near(fl_sun(32.78f, -96.80f, 1798637340).up_deg, -0.83f, 0.4f));
  CHECK(near(fl_sun(32.78f, -96.80f, 1798673400).up_deg, -0.83f, 0.4f));
  // Rising south of east, setting south of west
  CHECK(near(fl_sun(32.78f, -96.80f, 1798637340).az_deg, 117.5f, 2.0f));
  CHECK(near(fl_sun(32.78f, -96.80f, 1798673400).az_deg, 242.5f, 2.0f));
  // South of the equator the noon sun is north: Sydney, noon in January
  const float az = fl_sun(-33.87f, 151.21f, 1798768800).az_deg;
  CHECK(az < 40 || az > 320);
  return done("flights_sun");
}
