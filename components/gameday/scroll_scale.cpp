// Moving a Scroll Speed saved on the old 1 to 10 scale, in a file of its own:
// gameday.cpp's literal pool is at its limit, and these lines there failed the
// link ("l32r: literal target out of range", xtensa GCC 14.2 in ESPHome
// 2026.11.2, an early test board's build and the Waveshare build in CI).

#include "gameday.h"

#include <cmath>

#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"

namespace esphome {
namespace gameday {

static const char *const TAG = "gameday";

// Scroll Speed ran 1 to 10 before it became 1 to 20, with 10 where the old
// 1 was (scroll_speed.h). A number saved on the old scale means something
// else on the new one, so the first start on this firmware sets it to 10,
// once; the number saves that itself, and the mark keeps the owner's later
// choices. The number has loaded its value by now (it sets up earlier).
void GamedayComponent::move_scroll_scale_() {
  if (this->scroll_number_ == nullptr)
    return;
  ESPPreferenceObject pref = global_preferences->make_preference<uint8_t>(fnv1_hash("gameday_scroll20_v1"));
  uint8_t moved = 0;
  if (pref.load(&moved) && moved == 1)
    return;
  const float was = this->scroll_number_->has_state() ? this->scroll_number_->state : NAN;
  ESP_LOGI(TAG, "Scroll Speed is 1 to 20 now: %.0f set to %d", was, ::espn::kScrollDefault);
  this->scroll_number_->make_call().set_value((float) ::espn::kScrollDefault).perform();
  moved = 1;
  pref.save(&moved);
}

}  // namespace gameday
}  // namespace esphome
