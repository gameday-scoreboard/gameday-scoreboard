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

// The area's size and the bytes in use, as LittleFS counts them (whole 4 KB
// blocks). False, with both 0, when the area is absent or LittleFS couldn't
// read them: a caller working out free space checks this, so a read that
// failed isn't taken for a full area. Slow: LittleFS walks every block of
// every file for it, holding its lock (184 ms measured on a filling picture
// library), so every other file call waits, the main loop's picture reads
// included. Read it once and keep the figure, as the picture library does
// (media_store.h); never per request.
bool space(size_t &total, size_t &used);

// The same figures alone, 0 when space() would say false. For display only.
size_t used();
size_t total();

// For Factory Reset, right after it erased NVS and opened it again: writes
// back the area's note (storage_path.h MountedBefore). A mounted area gets
// "has mounted", so a start after the reset where it doesn't mount leaves
// the owner's files as they are. An area that isn't mounted gets "may
// format", so a reset is the way back for one that won't mount
// (format_after_failed_mount). True when the note was written. Main loop
// only.
bool note_after_reset();

}  // namespace esphome::storage
