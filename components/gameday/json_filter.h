// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The calls a read's filter is written with. A filter is a JSON document with
// `true` at every field to keep; ArduinoJson skips the rest of what a site
// sends.
//
// Each is one function in flash, where a line like o["key"] = true compiles
// to code of its own: 3.4 KB for one game's fields, 0.6 KB as lists. Keys are
// string literals, so the filter points at them and copies nothing.
#pragma once

#include <ArduinoJson.h>

#include <initializer_list>

namespace espn {
namespace detail {

// Keeps these fields of o.
__attribute__((noinline)) inline void keep(JsonObject o, std::initializer_list<const char *> keys) {
  for (const char *key : keys)
    o[JsonString(key, true)] = true;
}

// The object at o[key], made when it isn't there. Not for a key already kept
// whole (`true`): it would keep only the fields added next.
__attribute__((noinline)) inline JsonObject keep_in(JsonObject o, const char *key) {
  JsonVariant v = o[JsonString(key, true)];
  return v.is<JsonObject>() ? v.as<JsonObject>() : o[JsonString(key, true)].to<JsonObject>();
}

// What to keep of every element of the list o[key], made when it isn't there.
// ArduinoJson filters a whole list by the filter's first element. A list or
// element already kept whole (`true`) stays whole: the object returned is null
// and takes no keys.
__attribute__((noinline)) inline JsonObject keep_each(JsonObject o, const char *key) {
  JsonVariant v = o[JsonString(key, true)];
  if (v == true)
    return JsonObject();
  JsonArray list = v;
  if (list.isNull())
    list = o[JsonString(key, true)].to<JsonArray>();
  return list.size() == 0 ? list.add<JsonObject>() : list[0].as<JsonObject>();
}

}  // namespace detail
}  // namespace espn
