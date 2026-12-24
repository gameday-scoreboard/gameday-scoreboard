// Stand-in for the part of LVGL that components/gameday/board_text.h uses.
// An object keeps what it was given, so a test can read it back. A font is a
// fixed cell, as the Spleen fonts are, and text wraps by the rules LVGL 9.6's
// lv_text.c has: a line may be exactly as wide as it is given, the space at
// its end counts for nothing, and a word wider than a whole line is cut.
#pragma once

#include <cstdint>
#include <string>

struct lv_point_t {
  int32_t x, y;
};
struct lv_font_t {
  int32_t cell_w, line_h;
};
struct lv_obj_t {
  int32_t x, y, w, h;
  const lv_font_t *font;
  std::string text;
  bool rolls;
};
struct lv_display_t {
  int32_t w, h;
};
struct lv_anim_t {
  lv_obj_t *obj;
  int32_t from, to;
};
using lv_anim_exec_xcb_t = void (*)(void *, int32_t);

static constexpr int32_t LV_COORD_MAX = (1 << 29) - 1;
static constexpr int LV_TEXT_FLAG_NONE = 0;
#define LV_TXT_BREAK_CHARS " ,.;:-_)]}"  // LVGL's default, which the build keeps
static constexpr uint32_t LV_ANIM_REPEAT_INFINITE = 0xFFFFFFFF;

inline lv_display_t stub_display{128, 64};
inline lv_display_t *lv_display_get_default() { return &stub_display; }
inline int32_t lv_display_get_horizontal_resolution(const lv_display_t *d) { return d->w; }
inline int32_t lv_display_get_vertical_resolution(const lv_display_t *d) { return d->h; }

inline void lv_text_get_size(lv_point_t *out, const char *text, const lv_font_t *font, int32_t, int32_t,
                             int32_t max_w, int) {
  const size_t cols = (size_t) (max_w / font->cell_w);
  const std::string t = text;
  size_t i = 0, lines = 0, widest = 0;
  do {
    size_t end = t.find('\n', i);  // this line's hard end
    if (end == std::string::npos)
      end = t.size();
    size_t stop = end, next = end + 1;
    if (end - i > cols) {
      // The last space the line reaches, the one just past its edge included.
      const size_t sp = t.rfind(' ', i + cols);
      const bool cut = sp == std::string::npos || sp <= i;
      stop = cut ? i + cols : sp;
      next = cut ? stop : sp + 1;
    }
    widest = stop - i > widest ? stop - i : widest;
    lines++;
    i = next;
  } while (i < t.size());
  out->x = (int32_t) widest * font->cell_w;
  out->y = (int32_t) lines * font->line_h;
}

inline void lv_obj_set_size(lv_obj_t *o, int32_t w, int32_t h) {
  o->w = w;
  o->h = h;
}
inline void lv_obj_set_width(lv_obj_t *o, int32_t w) { o->w = w; }
inline void lv_obj_set_x(lv_obj_t *o, int32_t x) { o->x = x; }
inline void lv_obj_set_y(lv_obj_t *o, int32_t y) { o->y = y; }
inline void lv_obj_set_style_text_font(lv_obj_t *o, const lv_font_t *f, int) { o->font = f; }
inline void lv_label_set_text(lv_obj_t *o, const char *text) { o->text = text; }

inline void lv_anim_delete(lv_obj_t *o, lv_anim_exec_xcb_t) { o->rolls = false; }
inline void lv_anim_init(lv_anim_t *a) { *a = {}; }
inline void lv_anim_set_var(lv_anim_t *a, lv_obj_t *o) { a->obj = o; }
inline void lv_anim_set_exec_cb(lv_anim_t *, lv_anim_exec_xcb_t) {}
inline void lv_anim_set_values(lv_anim_t *a, int32_t from, int32_t to) {
  a->from = from;
  a->to = to;
}
inline void lv_anim_set_duration(lv_anim_t *, uint32_t) {}
inline void lv_anim_set_delay(lv_anim_t *, uint32_t) {}
inline void lv_anim_set_repeat_delay(lv_anim_t *, uint32_t) {}
inline void lv_anim_set_repeat_count(lv_anim_t *, uint32_t) {}
inline void lv_anim_start(lv_anim_t *a) { a->obj->rolls = true; }
