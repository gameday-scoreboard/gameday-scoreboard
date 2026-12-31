// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// GET and POST /gameday/library: the media library's list, files, uploads,
// changes and deletes (media_store.h). In a file of its own so gameday.cpp's
// literal pool stays in range.
//
//   GET  /gameday/library             {"present":bool,"used","total","max","w","h","frames","rules","items":[...]}
//                                     (lib_head_json and lib_item_json in media_lib.h)
//   GET  /gameday/library?file=<id>   the file as uploaded; 500 when it couldn't be read
//   POST /gameday/library?name=<n>    the body is a GIF or PNG: {"ok":true,"id":N} or {"error":...}
//   POST /gameday/library?set=<id>&name=<n>&r=<rules>&m=<month>&d=<day>&t=<minute of the day>
//                                             changes what it carries (lib_change): 400
//                                             with {"error"} for a rule or date refused
//   POST /gameday/library?delete=<id>,<id>    {"ok":true,"deleted":N}, or 500 with
//                                             {"error","deleted","kept"} when a save failed
//   POST /gameday/library?play=<id>           Show now: over any page, for the picture's time
//
// An upload's body must not be form-typed (ESPHome's web server answers a
// form body over 1 KB with 400 before any handler); the device page sends
// the file's own type.
#include "esphome/core/defines.h"  // USE_STORAGE_AREA, from the storage_area component
#include "gameday.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include <esp_heap_caps.h>
#include <esp_http_server.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "esphome/core/log.h"

#ifdef USE_STORAGE_AREA
#include "esphome/components/storage_area/storage.h"
#include "esphome/components/web_server_idf/utils.h"  // url_decode, query_has_key
#endif

namespace esphome::gameday {

static const char *const TAG = "gameday.library";

#ifdef USE_STORAGE_AREA

namespace {

// The request's query and one value from it. ESPHome's hasParam() and arg()
// copy each value they find into a new std::string (hasParam keeps it in a
// new AsyncWebParameter too), so this handler reads the query itself. The
// web server's task has 5,632 bytes of stack (web_stack.h), and an upload
// leaves about 1 KB of it free, too little for two 512-byte buffers, so
// they are taken from PSRAM once at setup; the server runs one
// handler at a time, so one pair serves every request.
struct QueryScratch {
  char query[512];  // the server refuses an address past 512 characters
  char value[512];
};
QueryScratch *g_scratch = nullptr;

class Query {
 public:
  explicit Query(httpd_req_t *req) {
    if (g_scratch != nullptr && httpd_req_get_url_query_str(req, g_scratch->query, sizeof(g_scratch->query)) == ESP_OK)
      this->len_ = strlen(g_scratch->query);
  }
  bool has(const char *key) const {
    return this->len_ > 0 && web_server_idf::query_has_key(g_scratch->query, this->len_, key);
  }
  // The key's value, decoded, or "" when it isn't there. It lives in the one
  // value buffer, so the next get() replaces it.
  const char *get(const char *key) const {
    if (this->len_ == 0)
      return "";
    if (httpd_query_key_value(g_scratch->query, key, g_scratch->value, sizeof(g_scratch->value)) != ESP_OK)
      g_scratch->value[0] = '\0';
    web_server_idf::url_decode(g_scratch->value);
    return g_scratch->value;
  }
  uint32_t id(const char *key) const { return (uint32_t) strtoul(this->get(key), nullptr, 10); }

 private:
  size_t len_{0};
};

// One picture file going out. The headers go with the first piece, so a
// file that fails before any byte can still be answered with an error.
struct FileOut {
  httpd_req_t *req;
  uint8_t kind;
  size_t sent;
  bool send_failed;  // a send to the client failed, so a stop isn't the file's fault
};

bool send_chunk(void *ctx, const uint8_t *data, size_t len) {
  auto *f = static_cast<FileOut *>(ctx);
  if (f->sent == 0) {
    httpd_resp_set_type(f->req, ::espn::pic_mime((::espn::PicKind) f->kind));
    // Ids are never reused while the library lives, and a fresh library
    // starts from a random one, so a browser may keep a file a day.
    httpd_resp_set_hdr(f->req, "Cache-Control", "max-age=86400");
  }
  if (httpd_resp_send_chunk(f->req, reinterpret_cast<const char *>(data), len) != ESP_OK) {
    f->send_failed = true;
    return false;
  }
  f->sent += len;
  return true;
}

// The library's work (an upload's writes and check, sending a file, a
// delete, a change) runs below the main loop. The web server's task sits
// above it (priority 5 to the loop's 1) and lands on the loop's core, so
// an upload's flash writes, the free-space read and the list's save held
// the screen for as long as they took, up to a second on a fuller library.
// The flash code waits on the chip in the calling task, so at the idle
// priority the main loop takes the core back whenever it has work, and
// the library gets the time the loop and the network leave.
class BelowMainLoop {
 public:
  BelowMainLoop() : was_(uxTaskPriorityGet(nullptr)) { vTaskPrioritySet(nullptr, tskIDLE_PRIORITY); }
  ~BelowMainLoop() { vTaskPrioritySet(nullptr, this->was_); }
  BelowMainLoop(const BelowMainLoop &) = delete;
  BelowMainLoop &operator=(const BelowMainLoop &) = delete;

 private:
  UBaseType_t was_;
};

struct ListOut {
  ::espn::PsString *out;
  bool first;
};

void list_item(void *ctx, const ::espn::LibItem &it) {
  auto *l = static_cast<ListOut *>(ctx);
  char buf[192];
  ::espn::lib_item_json(buf, sizeof(buf), it, ::espn::pic_kind_name((::espn::PicKind) it.kind), l->first);
  *l->out += buf;
  l->first = false;
}

}  // namespace

void GamedayComponent::library_setup_() {
  char dir[32];
  if (!storage_area::present() || !storage_area::folder("media", dir, sizeof(dir)))
    return;
  g_scratch = static_cast<QueryScratch *>(::espn::psram_alloc(sizeof(QueryScratch)));
  // Lives as long as the firmware; in PSRAM, so the component's own size
  // in internal RAM grows by one pointer.
  void *mem = ::espn::psram_alloc(sizeof(MediaStore));
  this->media_ = new (mem) MediaStore();
  if (!this->media_->setup(dir, storage_area::space, pic_png_ok)) {
    ESP_LOGW(TAG, "The picture library didn't start in %s", dir);
    return;
  }
  this->library_start_();  // media_card.cpp
}

void GamedayComponent::library_body_(const uint8_t *data, size_t len, size_t index, size_t total) {
  if (this->media_ == nullptr)
    return;
  const BelowMainLoop below;
  if (index == 0)
    this->media_->begin(total);
  this->media_->append(data, len);
}

void GamedayComponent::handle_library_(AsyncWebServerRequest *request) {
  MediaStore *store = this->media_ != nullptr && this->media_->ready() ? this->media_ : nullptr;
  httpd_req_t *req = *request;
  const Query query(req);
  const BelowMainLoop below;
  if (store != nullptr) {
    // Files a delete couldn't remove while the main loop read them go
    // now, before the list's free space is read.
    store->retry_removes();
    // An upload's body and its POST run in one handler call, so an upload
    // still open at a GET is one that broke off: its file goes.
    if (request->method() == HTTP_GET)
      store->drop_broken_upload();
  }
  if (request->method() == HTTP_GET && query.has("file")) {
    ::espn::LibItem it;
    if (store == nullptr || !store->find(query.id("file"), it)) {
      request->send(404, "application/json", "{\"error\":\"no picture there\"}");
      return;
    }
    FileOut f{req, it.kind, 0, false};
    const FileSendEnd end = file_send_end(store->send(it.id, send_chunk, &f), f.send_failed, f.sent);
    if (end == FileSendEnd::SENT) {
      httpd_resp_send_chunk(req, nullptr, 0);
      return;
    }
    if (end == FileSendEnd::UNREAD) {
      ESP_LOGW(TAG, "Picture %u couldn't be read", (unsigned) it.id);
      request->send(500, "application/json", "{\"error\":\"The panel couldn't read that picture.\"}");
      return;
    }
    // A client that went away (a tab closed mid-load) is no fault of the
    // panel's, so it is logged at INFO, out of the problem report's
    // warnings.
    if (end == FileSendEnd::CLIENT_GONE)
      ESP_LOGI(TAG, "Picture %u: the client went away after %u bytes", (unsigned) it.id, (unsigned) f.sent);
    else
      ESP_LOGW(TAG, "Picture %u stopped after %u bytes", (unsigned) it.id, (unsigned) f.sent);
    // Closed without the last chunk, so the browser takes it as a failed
    // download and doesn't keep half a picture for a day.
    const esp_err_t closed = httpd_sess_trigger_close(req->handle, httpd_req_to_sockfd(req));
    if (closed != ESP_OK)
      ESP_LOGW(TAG, "Couldn't close the reply for picture %u (%s); it may stay open until the browser drops it",
               (unsigned) it.id, esp_err_to_name(closed));
    return;
  }
  if (request->method() == HTTP_GET) {
    // Built in PSRAM: up to 200 items of about 110 bytes.
    ::espn::PsString out;
    const int count = store != nullptr ? store->count() : 0;
    out.reserve(160 + (size_t) count * 120);
    // The store's kept figure: no walk of the storage area per list.
    size_t total = 0, used = 0;
    if (store == nullptr || !store->space(total, used))
      total = used = 0;
    char head[192];
    ::espn::lib_head_json(head, sizeof(head), store != nullptr, used, total, ::espn::kPicMaxW, ::espn::kPicMaxH);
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
  if (query.has("delete") || query.has("set"))
    store->abort();  // a body sent along with them is no upload
  if (query.has("delete")) {
    // In groups, one save of the list each, so a delete of the whole
    // library holds the main loop's reads up for ten saves, not 200.
    int deleted = 0, kept = 0;
    uint32_t batch[::espn::kLibRemoveBatch];
    const char *p = query.get("delete");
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
  if (query.has("play")) {
    // Show now: over whatever page is up, for the picture's time (media_card.cpp).
    store->abort();
    ::espn::LibItem it;
    const uint32_t id = query.id("play");
    if (!store->find(id, it)) {
      request->send(404, "application/json", "{\"error\":\"no picture there\"}");
      return;
    }
    // As the preview does: a picture played on a dark screen would end
    // before anyone saw it. 400, since the server sends a code it has no
    // name for as 500.
    if (this->preview_dark_.load()) {
      request->send(400, "application/json",
                    "{\"error\":\"The panel's screen is dark right now, so there's nothing to see.\"}");
      return;
    }
    // The same room MediaStore::load_start asks for, checked before the page
    // is told the picture is on its way; a load that fails after this is
    // logged as "didn't load". A load going (an earlier tap's, or a turn's)
    // frees its block before this one is taken, so that block counts too:
    // a rough figure, since the two may not sit side by side.
    const size_t free_block = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
    if (free_block + this->library_load_held_() < (size_t) it.bytes + 1024) {
      request->send(500, "application/json",
                    "{\"error\":\"The panel is short of memory right now. Try again in a minute.\"}");
      return;
    }
    // The main loop takes it on its next pass (library_tick_). Taps before
    // then, or while its file is read, make one load: the last one wins.
    this->now_want_.store(id);
    request->send(200, "application/json", "{\"ok\":true}");
    return;
  }
  if (query.has("set")) {
    const uint32_t id = query.id("set");
    // Each field only when the request carries it: name, r (the rules,
    // LibRule switches), m and d (On a date's month and day), t (A time
    // of day's minute of the day).
    ::espn::LibChange c;
    if (query.has("r")) {
      c.has_rules = true;
      if (!::espn::lib_parse_byte(query.get("r"), c.rules)) {
        request->send(400, "application/json", "{\"error\":\"r is a number from 0 to 255\"}");
        return;
      }
    }
    if (query.has("m") || query.has("d")) {
      c.has_date = true;
      if (!::espn::lib_parse_byte(query.get("m"), c.month) || !::espn::lib_parse_byte(query.get("d"), c.day)) {
        request->send(400, "application/json", "{\"error\":\"m and d are a month and a day, as numbers\"}");
        return;
      }
    }
    if (query.has("t")) {
      c.has_tod = true;
      if (!::espn::lib_parse_minute(query.get("t"), c.tod)) {
        request->send(400, "application/json", "{\"error\":\"t is a time of day, in minutes from 0 to 1439\"}");
        return;
      }
    }
    // Last: the name stays in the query's one value buffer, which each get() reuses.
    if (query.has("name"))
      c.name = query.get("name");
    const char *why = "";
    switch (store->change(id, c, &why)) {
      case MediaStore::Change::SAVED:
        request->send(200, "application/json", "{\"ok\":true}");
        return;
      case MediaStore::Change::NO_PICTURE:
        request->send(404, "application/json", "{\"error\":\"no picture there\"}");
        return;
      case MediaStore::Change::REFUSED: {
        char buf[160];
        snprintf(buf, sizeof(buf), "{\"error\":\"%s\"}", why);
        request->send(400, "application/json", buf);
        return;
      }
      case MediaStore::Change::NOT_SAVED:
        break;
    }
    request->send(500, "application/json", "{\"error\":\"The panel couldn't save its list of pictures. Try again.\"}");
    return;
  }
  // An upload: library_body_ wrote it to a file as it arrived.
  uint32_t id = 0;
  char error[128];
  if (!store->commit(query.get("name"), id, error, sizeof(error))) {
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
  // Only the bare list answers here; any query (?file=) is a picture this
  // panel can't have.
  if (request->method() == HTTP_GET && httpd_req_get_url_query_len(*request) == 0) {
    request->send(200, "application/json", "{\"present\":false,\"items\":[]}");
    return;
  }
  request->send(404, "application/json", "{\"error\":\"This panel has no room set aside for a picture library.\"}");
}

#endif

}  // namespace esphome::gameday
