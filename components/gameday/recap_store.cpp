// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.

// recap_merge and recap_absorb for gameday.cpp, built here so their sort
// (std::stable_sort's merge sort over the finals) is instantiated outside
// it. In gameday.cpp that instance's literal pool landed out of reach and
// the link failed ("l32r: literal target out of range", xtensa GCC 14.2 in
// ESPHome 2026.11.2), as the problem report page did (report_page.cpp).
// The host tests call recap.h's inline versions directly.

#include "recap.h"

namespace espn {

void recap_merge_days(std::vector<RecapDay> &days, RecapDay fresh) { recap_merge(days, std::move(fresh)); }

void recap_absorb_days(std::vector<RecapDay> &days, const FinalList &finals, const PendingList &pending,
                       int64_t now) {
  recap_absorb(days, finals, pending, now);
}

}  // namespace espn
