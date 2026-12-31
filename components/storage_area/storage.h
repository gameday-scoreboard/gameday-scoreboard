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
// moves itself to this one (storage_move.cpp), after which it has the area.
// Code that uses it checks `#ifdef USE_STORAGE_AREA` at build time and
// present() at run time, and hides itself when either says no.
//
// These declarations need no ESPHome header. Every function is safe from any
// task once the component's setup() has run (setup priority just after BUS, before the
// other components): setup() writes the area's state once, before it sets
// the flag present() reads, and LittleFS locks its own files.

#include <cstddef>
#include <cstdint>

namespace esphome::storage_area {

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
// every file for it, holding its lock (1.25 s measured with 164 pictures,
// 7.9 MB), so every other file call waits, the main loop's picture reads
// included. Read it once and keep the figure, as the picture library does
// (media_store.h); never per request.
bool space(size_t &total, size_t &used);

// The same figures alone, 0 when space() would say false. For display only.
size_t used();
size_t total();

// For Factory Reset, before it erases NVS: erases the area's superblocks,
// mounted or not, so no file in it can be found again and the next start
// formats it (storage_path.h erase_for_reset). Files open in another task
// fail from here on, so the caller restarts the panel right after. True when
// they were erased, or the panel has no area. Main loop only.
bool erase_for_reset();

// For Factory Reset, after it erased NVS and opened it again: writes the
// note that has the next start empty the area once more, for a superblock
// that wouldn't erase or that another task wrote meanwhile. Main loop only.
void note_after_reset();

// True while a panel on the older map is moving to the one with the area, or
// is about to (storage_move.cpp): it must keep its power. The panel's screen
// says so. Main loop only.
bool moving();
// Whether that move stopped with the panel as it was, and what tries it again.
enum class MoveStopped : uint8_t {
  NO,
  NEXT_START,   // an error; the next start tries again
  NEXT_UPDATE,  // this firmware has used all its tries, at this start or before it
};
MoveStopped move_stopped();  // main loop only
// True while a move waits to begin, so hold_move() still counts. Main loop only.
bool move_waiting();
// Keeps a move from beginning while its warning couldn't be seen or its
// restart would be in the way. Held from the start until the first call with
// false. A move that has begun to write carries on. Main loop only.
void hold_move(bool hold);

}  // namespace esphome::storage_area
