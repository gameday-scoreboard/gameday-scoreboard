// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// Shared storage: a LittleFS area in the flash map that any feature can keep
// files in, each in a folder of its own (/storage/media for the picture
// library; later a logo cache or saved backups).
//
// Only the Waveshare build has the component (firmware/controllers/
// waveshare.yaml), and only a panel whose partition table has the area
// (firmware/partitions-waveshare.csv: new units, from the factory image) can
// mount it. A Waveshare panel still on the older map runs the same build and
// reports the area absent. Code that uses it checks `#ifdef USE_STORAGE` at
// build time and present() at run time, and hides itself when either says no.
//
// These declarations need no ESPHome header. Every function is safe from any
// task once the component's setup() has run (setup priority just after BUS, before the
// other components): setup() writes the area's state once, before it sets
// the flag present() reads, and LittleFS locks its own files.

#include <cstddef>

namespace esphome::storage {

// True once the area is mounted at root(). False on a build or a flash map
// without one, or when it couldn't be mounted or formatted.
bool present();

// The mount point, "/storage".
const char *root();

// Writes the path of a feature's folder ("/storage/<feature>") into out,
// making the folder if it isn't there yet. Feature names are lowercase
// letters, digits, '_' and '-' (storage_path.h). False when the area is
// absent, the name is bad, out is too small or the folder couldn't be made.
bool folder(const char *feature, char *out, size_t n);

// Bytes in use and the area's size, as LittleFS counts them (whole 4 KB
// blocks). Both are 0 when the area is absent.
size_t used();
size_t total();

}  // namespace esphome::storage
