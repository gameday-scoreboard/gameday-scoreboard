// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// GET and POST /gameday/library: the media library's list, files, uploads,
// renames and deletes (media_store.h). In a file of its own so gameday.cpp's
// literal pool stays in range.
//
//   GET  /gameday/library             {"present":bool,"used","total","max","w","h","frames","items":[...]}
//   GET  /gameday/library?file=<id>   the file as uploaded
//   POST /gameday/library?name=<n>    the body is a GIF or PNG: {"ok":true,"id":N} or {"error":...}
//   POST /gameday/library?set=<id>&name=<n>   renames
//   POST /gameday/library?delete=<id>,<id>    {"ok":true,"deleted":N}, or 500 with
//                                             {"error","deleted","kept"} when a save failed
//   POST /gameday/library?play=<id>           Show now: over any page, for the picture's time
//
// An upload's body must not be form-typed (ESPHome's web server answers a
// form body over 1 KB with 400 before any handler); the device page sends
// the file's own type.
#include "esphome/core/defines.h"  // USE_STORAGE, from the storage component
#include "gameday.h"

#include <cstdio>
#include <cstdlib>
#include <new>

#include <esp_heap_caps.h>
#include <esp_http_server.h>

#include "esphome/core/log.h"

#ifdef USE_STORAGE
#include "esphome/components/storage/storage.h"
#endif

namespace esphome::gameday {

static const char *const TAG = "gameday.library";

#ifdef USE_STORAGE

namespace {

size_t storage_free() {
  const size_t total = storage::total(), used = storage::used();
  return total > used ? total - used : 0;
}

bool send_chunk(void *ctx, const uint8_t *data, size_t len) {
  return httpd_resp_send_chunk(static_cast<httpd_req_t *>(ctx), reinterpret_cast<const char *>(data), len) == ESP_OK;
}

struct ListOut {
  ::espn::PsString *out;
  bool first;
};

void list_item(void *ctx, const ::espn::LibItem &it) {
  auto *l = static_cast<ListOut *>(ctx);
  char buf[160];
  // Names never hold a quote, a backslash or a control character
  // (lib_set_name), so they go out as they are.
  snprintf(buf, sizeof(buf), "%s{\"id\":%u,\"n\":\"%s\",\"k\":\"%s\",\"w\":%u,\"h\":%u,\"f\":%u,\"b\":%u,\"ms\":%u}",
           l->first ? "" : ",", (unsigned) it.id, it.name, ::espn::pic_kind_name((::espn::PicKind) it.kind), it.w,
           it.h, it.frames, (unsigned) it.bytes, (unsigned) it.loop_ms);
  *l->out += buf;
  l->first = false;
}

uint32_t arg_id(AsyncWebServerRequest *request, const char *name) {
  return (uint32_t) strtoul(request->arg(name).c_str(), nullptr, 10);
}

}  // namespace

void GamedayComponent::library_setup_() {
  char dir[32];
  if (!storage::present() || !storage::folder("media", dir, sizeof(dir)))
    return;
  // Lives as long as the firmware; in PSRAM, so the component's own size
  // in internal RAM grows by one pointer.
  void *mem = ::espn::psram_alloc(sizeof(MediaStore));
  this->media_ = new (mem) MediaStore();
  if (!this->media_->setup(dir, storage_free, pic_png_ok)) {
    ESP_LOGW(TAG, "The picture library didn't start in %s", dir);
    return;
  }
  this->library_start_();  // media_card.cpp
}

void GamedayComponent::library_body_(const uint8_t *data, size_t len, size_t index, size_t total) {
  if (this->media_ == nullptr)
    return;
  if (index == 0)
    this->media_->begin(total);
  this->media_->append(data, len);
}

void GamedayComponent::handle_library_(AsyncWebServerRequest *request) {
  MediaStore *store = this->media_ != nullptr && this->media_->ready() ? this->media_ : nullptr;
  if (request->method() == HTTP_GET && request->hasParam("file")) {
    ::espn::LibItem it;
    if (store == nullptr || !store->find(arg_id(request, "file"), it)) {
      request->send(404, "application/json", "{\"error\":\"no picture there\"}");
      return;
    }
    httpd_req_t *req = *request;
    httpd_resp_set_type(req, ::espn::pic_mime((::espn::PicKind) it.kind));
    // Ids are never reused while the library lives, and a fresh library
    // starts from a random one, so a browser may keep a file a day.
    httpd_resp_set_hdr(req, "Cache-Control", "max-age=86400");
    if (store->send(it.id, send_chunk, req))
      httpd_resp_send_chunk(req, nullptr, 0);
    else
      ESP_LOGW(TAG, "Picture %u didn't finish sending", (unsigned) it.id);
    return;
  }
  if (request->method() == HTTP_GET) {
    // Built in PSRAM: up to 200 items of about 110 bytes.
    ::espn::PsString out;
    const int count = store != nullptr ? store->count() : 0;
    out.reserve(160 + (size_t) count * 120);
    char head[160];
    snprintf(head, sizeof(head),
             "{\"present\":%s,\"used\":%u,\"total\":%u,\"max\":%u,\"w\":%d,\"h\":%d,\"frames\":%u,\"items\":[",
             store != nullptr ? "true" : "false", (unsigned) (store != nullptr ? storage::used() : 0),
             (unsigned) (store != nullptr ? storage::total() : 0), (unsigned) ::espn::kLibMaxBytes, ::espn::kPicMaxW,
             ::espn::kPicMaxH, (unsigned) ::espn::kLibMaxFrames);
    out += head;
    if (store != nullptr) {
      ListOut l{&out, true};
      store->each(list_item, &l);
    }
    out += "]}";
    request->send(request->beginResponse(200, "application/json", reinterpret_cast<const uint8_t *>(out.data()),
                                          out.size()));
    return;
  }
  if (request->method() != HTTP_POST) {
    request->send(400, "application/json", "{\"error\":\"GET or POST\"}");
    return;
  }
  if (store == nullptr) {
    request->send(404, "application/json", "{\"error\":\"This panel has no room set aside for a picture library.\"}");
    return;
  }
  if (request->hasParam("delete") || request->hasParam("set"))
    store->abort();  // a body sent along with them is no upload
  if (request->hasParam("delete")) {
    const std::string list = request->arg("delete");
    // In groups, one save of the list each, so a delete of the whole
    // library holds the main loop's reads up for ten saves, not 200.
    int deleted = 0, kept = 0;
    uint32_t batch[::espn::kLibRemoveBatch];
    const char *p = list.c_str();
    for (bool more = true; more;) {
      int n = 0;
      while (n < ::espn::kLibRemoveBatch) {
        char *end = nullptr;
        const uint32_t id = (uint32_t) strtoul(p, &end, 10);
        if (end == p) {
          more = false;
          break;
        }
        batch[n++] = id;
        p = *end == ',' ? end + 1 : end;
      }
      if (n == 0)
        break;
      bool saved = true;
      const int went = store->remove_many(batch, n, &saved);
      deleted += went;
      if (!saved) {
        ::espn::LibItem it;
        for (int i = 0; i < n; i++)
          if (store->find(batch[i], it))
            kept++;  // on the panel, but the list couldn't be saved
      }
    }
    char buf[160];
    if (kept > 0) {
      // Some may have gone before the save failed: the count says how many,
      // and the page reloads the list either way.
      snprintf(buf, sizeof(buf),
               "{\"error\":\"The panel couldn't save its list of pictures. Try again.\",\"deleted\":%d,\"kept\":%d}",
               deleted, kept);
      request->send(500, "application/json", buf);
      return;
    }
    snprintf(buf, sizeof(buf), "{\"ok\":true,\"deleted\":%d}", deleted);
    request->send(200, "application/json", buf);
    return;
  }
  if (request->hasParam("play")) {
    // Show now: over whatever page is up, for the picture's time (media_card.cpp).
    store->abort();
    ::espn::LibItem it;
    const uint32_t id = arg_id(request, "play");
    if (!store->find(id, it)) {
      request->send(404, "application/json", "{\"error\":\"no picture there\"}");
      return;
    }
    // The same room MediaStore::read asks for, checked before the page is
    // told the picture is on its way; a load that fails after this is
    // logged as "didn't load".
    if (heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) < (size_t) it.bytes + 1024) {
      request->send(500, "application/json",
                    "{\"error\":\"The panel is short of memory right now. Try again in a minute.\"}");
      return;
    }
    this->defer([this, id]() { this->library_now_(id); });
    request->send(200, "application/json", "{\"ok\":true}");
    return;
  }
  const std::string name = request->arg("name");
  if (request->hasParam("set")) {
    const uint32_t id = arg_id(request, "set");
    ::espn::LibItem it;
    if (!store->find(id, it)) {
      request->send(404, "application/json", "{\"error\":\"no picture there\"}");
      return;
    }
    if (!store->rename(id, name.c_str())) {
      request->send(500, "application/json", "{\"error\":\"The panel couldn't save its list of pictures. Try again.\"}");
      return;
    }
    request->send(200, "application/json", "{\"ok\":true}");
    return;
  }
  // An upload: library_body_ wrote it to a file as it arrived.
  uint32_t id = 0;
  char error[128];
  if (!store->commit(name.c_str(), id, error, sizeof(error))) {
    ESP_LOGW(TAG, "Picture refused: %s", error);
    char buf[160];
    // The store's own sentences, none with a quote in it.
    snprintf(buf, sizeof(buf), "{\"error\":\"%s\"}", error);
    request->send(400, "application/json", buf);
    return;
  }
  char buf[48];
  snprintf(buf, sizeof(buf), "{\"ok\":true,\"id\":%u}", (unsigned) id);
  request->send(200, "application/json", buf);
}

#else  // no storage area in this build (MoonHub75)

void GamedayComponent::library_setup_() {}
void GamedayComponent::library_body_(const uint8_t *, size_t, size_t, size_t) {}

void GamedayComponent::handle_library_(AsyncWebServerRequest *request) {
  if (request->method() == HTTP_GET && !request->hasParam("file")) {
    request->send(200, "application/json", "{\"present\":false,\"items\":[]}");
    return;
  }
  request->send(404, "application/json", "{\"error\":\"This panel has no room set aside for a picture library.\"}");
}

#endif

}  // namespace esphome::gameday
