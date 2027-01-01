// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The flash side of moved_settings.h, in a file of its own: gameday.cpp's
// literal pool is at its limit (scroll_scale.cpp has the link error).

#include "esphome/core/defines.h"

#include "moved_settings.h"

#ifdef USE_ESP32

#include <cinttypes>
#include <cstdio>

#include <esp_app_desc.h>
#include <esp_ota_ops.h>
#include <nvs.h>

#include "esphome/components/text/text.h"
#include "esphome/core/entity_base.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"

namespace esphome {
namespace gameday {

static const char *const TAG = "gameday";

// Where ESPHome keeps its settings (esp32/preferences.cpp, ESPHome
// 2026.12.3): the "esphome" namespace, each key the number in decimal.
static const char *const SETTINGS_NAMESPACE = "esphome";

// Room for the largest old copy: the screen's is the light's saved state
// (light_state.h, LightStateRTCState, nine floats and a few small fields in
// ESPHome 2026.12.3), and the remote's address is 18 bytes.
static constexpr size_t OLD_COPY_MAX = 96;

struct MovedKeys {
  uint32_t old_key;
  uint32_t new_key;
};

// An entity's two keys, as ESPHome 2026.12.3 works them out
// (core/entity_base.h): the old one from the name as an object id, the new
// one the entity's key. add is what the entity's own code adds to both.
static MovedKeys keys_of(const EntityBase *e, uint32_t add) {
  char name[ENTITY_NAME_BUF_SIZE];
  const size_t len = e->write_name_to(name, sizeof(name));
  return MovedKeys{fnv1_hash_object_id(name, len, e->has_own_name()) + add, e->get_entity_key() + add};
}

// The mark of the old copy in flash, 0 when there is none. False when the
// read failed for any other reason: the caller keeps the mark it had, since
// a 0 saved for a copy that is there would make it win at the next start.
static bool old_mark(nvs_handle_t h, uint32_t key, uint32_t *mark) {
  char name[12];
  snprintf(name, sizeof(name), "%" PRIu32, key);
  uint8_t data[OLD_COPY_MAX];
  size_t len = 0;
  *mark = 0;
  esp_err_t err = nvs_get_blob(h, name, nullptr, &len);
  if (err == ESP_ERR_NVS_NOT_FOUND)
    return true;
  if (err != ESP_OK)
    return false;
  if (len == 0)
    return true;
  if (len > sizeof(data)) {
    // Longer than any of the three saves today, so it can't be read whole:
    // its length stands in, which still tells a copy from none.
    *mark = ::espn::moved_mark(reinterpret_cast<const uint8_t *>(&len), sizeof(len));
    return true;
  }
  if (nvs_get_blob(h, name, data, &len) != ESP_OK)
    return false;
  *mark = ::espn::moved_mark(data, len);
  return true;
}

void settle_moved_settings(EntityBase *screen, EntityBase *scroll, text::Text *remote) {
  MovedKeys keys[::espn::kMovedSettings] = {};
  bool has[::espn::kMovedSettings] = {};
  if (screen != nullptr) {
    keys[0] = keys_of(screen, 0);
    has[0] = true;
  }
  if (scroll != nullptr) {
    keys[1] = keys_of(scroll, 0);
    has[1] = true;
  }
  if (remote != nullptr) {
    // What a template text adds to its key (template_text.cpp, ESPHome 2026.12.3).
    const uint32_t add = (remote->traits.get_min_length() << 2) + (remote->traits.get_max_length() << 4) +
                         (fnv1_hash(remote->traits.get_pattern_c_str()) << 6);
    keys[2] = keys_of(remote, add);
    has[2] = true;
  }

  ESPPreferenceObject pref = global_preferences->make_preference<::espn::MovedSeen>(fnv1_hash("gameday_moved_seen_v1"));
  ::espn::MovedSeen seen{};
  const bool has_seen = pref.load(&seen);
  if (!has_seen)
    seen = ::espn::MovedSeen{};

  // Only on the first start with no marks: what the panel ran before this.
  bool from_old_keys = false;
  if (!has_seen) {
    // The other slot is what ran before only when this build came by an
    // update: then the OTA data names the running slot. Installed over USB,
    // the OTA data is blank (ESP-IDF 6.1, esp_ota_get_state_partition answers
    // ESP_ERR_NOT_FOUND) and the other slot is whatever was left there, so
    // the newer copy stays.
    const esp_partition_t *running = esp_ota_get_running_partition();
    const esp_partition_t *other = esp_ota_get_next_update_partition(nullptr);
    esp_ota_img_states_t state;
    esp_app_desc_t desc{};
    const bool updated = running != nullptr && esp_ota_get_state_partition(running, &state) == ESP_OK;
    const bool read = other != nullptr && esp_ota_get_partition_description(other, &desc) == ESP_OK;
    if (updated && read)
      from_old_keys = ::espn::saved_under_old_keys(desc.idf_ver);
    ESP_LOGI(TAG, "First start with moved settings: %s, the firmware before was on ESP-IDF %s, so %s copies win",
             updated ? "updated over the air" : "not an update", read ? desc.idf_ver : "(unread)",
             from_old_keys ? "its" : "the newer");
  }

  nvs_handle_t h = 0;
  if (nvs_open(SETTINGS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) {
    ESP_LOGW(TAG, "Can't open the saved settings to check for ones an older release changed");
    return;
  }
  ::espn::MovedSeen now{};
  bool erased = false;
  for (size_t i = 0; i < ::espn::kMovedSettings; i++) {
    if (!has[i] || keys[i].old_key == keys[i].new_key) {
      now.mark[i] = seen.mark[i];
      continue;
    }
    if (!old_mark(h, keys[i].old_key, &now.mark[i])) {
      ESP_LOGW(TAG, "Setting %u: its older copy can't be read, left as it is", (unsigned) i);
      now.mark[i] = seen.mark[i];
      continue;
    }
    ESP_LOGD(TAG, "Setting %u: old key %" PRIu32 " (%s), new key %" PRIu32, (unsigned) i, keys[i].old_key,
             now.mark[i] != 0 ? "saved" : "none", keys[i].new_key);
    if (!::espn::old_copy_wins(has_seen, seen.mark[i], now.mark[i], from_old_keys))
      continue;
    char name[12];
    snprintf(name, sizeof(name), "%" PRIu32, keys[i].new_key);
    const esp_err_t err = nvs_erase_key(h, name);
    if (err == ESP_OK) {
      erased = true;
      ESP_LOGI(TAG, "Setting %u was changed on an older release: taking that value", (unsigned) i);
    } else if (err == ESP_ERR_NVS_NOT_FOUND) {
      // Right for a panel that never ran a build with the new keys, and for
      // a setting that had no old copy at the last start (ESPHome copied
      // nothing). One that had an old copy then got its newer one from it:
      // if that isn't there, ESPHome may have changed how it names the keys.
      if (has_seen && seen.mark[i] != 0)
        ESP_LOGW(TAG, "Setting %u has no newer copy under key %s: check the key names against ESPHome", (unsigned) i,
                 name);
    } else {
      // The newer build's value stays, and the mark is left as it was so the
      // next start tries again.
      ESP_LOGW(TAG, "Setting %u was changed on an older release, but its newer copy won't erase (%s)", (unsigned) i,
               esp_err_to_name(err));
      now.mark[i] = seen.mark[i];
    }
  }
  if (erased && nvs_commit(h) != ESP_OK)
    ESP_LOGW(TAG, "The settings taken from an older release may not have been written");
  nvs_close(h);

  bool changed = !has_seen;
  for (size_t i = 0; i < ::espn::kMovedSettings; i++)
    changed = changed || now.mark[i] != seen.mark[i];
  // Written now, not at ESPHome's next save a minute on: without the marks
  // the next start would decide all this again.
  if (changed && !(pref.save(&now) && pref.sync()))
    ESP_LOGW(TAG, "Can't save what the older copies of the moved settings hold; the next start checks again");
}

}  // namespace gameday
}  // namespace esphome

#endif  // USE_ESP32
