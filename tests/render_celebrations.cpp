// Renders every celebration (components/gameday/celebrate_fx.h) on the host
// to raw RGB565 frames, one file a show, with a JSON sidecar saying its size,
// frame count, words and where the words go. render_celebrations.py turns
// them into GIFs that look like the panel. `make celebrate-gifs` in tests/.
// Usage: render_celebrations <out dir> [width] [height]
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "celebrate.h"
#include "celebrate_fx.h"

using namespace espn;

struct Show {
  const char *name;
  CelebKind kind;
  const char *text;
  const char *line2;
  uint32_t color;
};

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: render_celebrations <out dir> [width] [height]\n");
    return 2;
  }
  const std::string out = argv[1];
  const int w = argc > 2 ? atoi(argv[2]) : 128, h = argc > 3 ? atoi(argv[3]) : 64, fps = 30;
  const Show shows[] = {
      {"touchdown", CelebKind::TOUCHDOWN, "TOUCHDOWN!", "", 0xE31837},
      {"field-goal", CelebKind::WAVE, "FIELD GOAL!", "", 0x002244},
      {"home-run", CelebKind::HOME_RUN, "HOME RUN!", "", 0x0C2340},
      {"goal-soccer", CelebKind::GOAL_NET, "GOAL!", "", 0xEF0107},
      {"brace", CelebKind::BRACE, "BRACE!", "SAKA", 0xEF0107},
      {"hat-trick", CelebKind::SOCCER_HAT_TRICK, "HAT TRICK!", "ALAN PATRICK", 0xEF0107},
      {"penalty", CelebKind::PENALTY, "PENALTY!", "", 0xEF0107},
      {"late-goal", CelebKind::LATE_GOAL, "LATE GOAL!", "89'", 0xEF0107},
      {"goal-hockey", CelebKind::GOAL_LAMP, "GOAL!", "", 0xFCB514},
      {"three", CelebKind::THREE, "THREE!", "", 0x1D428A},
      {"win", CelebKind::WIN, "KC WINS!", "24-17", 0xE31837},
      {"flash", CelebKind::FLASH, "EXTRA POINT!", "", 0xE31837},
      {"muted", CelebKind::MUTED, "BUF TOUCHDOWN", "", 0x00338D},
      {"dunk", CelebKind::DUNK, "DUNK!", "", 0xC4CED4},
      {"alley-oop", CelebKind::ALLEY_OOP, "ALLEY-OOP!", "", 0xE03A3E},
      {"interception", CelebKind::INTERCEPTION, "INTERCEPTION!", "", 0x00338D},
      {"pick-six", CelebKind::PICK_SIX, "PICK SIX!", "", 0x00338D},
      {"fumble", CelebKind::FUMBLE, "FUMBLE!", "", 0xE31837},
      {"sack", CelebKind::SACK, "SACK!", "", 0xE31837},
      {"grand-slam", CelebKind::GRAND_SLAM, "GRAND SLAM!", "", 0x002D72},
      {"walk-off", CelebKind::WALK_OFF, "WALK-OFF!", "", 0x005A9C},
#if SPORT_LACROSSE()
      {"goal-lacrosse", CelebKind::LAX_GOAL, "GOAL!", "", 0xFF671F},
#endif
  };
  std::vector<uint16_t> buf((size_t) w * h);
  for (const Show &s : shows) {
    CelebPlan p;
    p.kind = s.kind;
    p.color = s.kind == CelebKind::MUTED ? celeb_dim(celeb_bright(s.color)) : celeb_bright(s.color);
    p.alt = celeb_alt_for(p.color);
    p.text = s.text;
    p.line2 = s.line2;
    switch (s.kind) {
      case CelebKind::TOUCHDOWN: p.duration_ms = kCelebTouchdownMs; break;
      case CelebKind::WAVE: p.duration_ms = kCelebWaveMs; break;
      case CelebKind::HOME_RUN: p.duration_ms = kCelebHomeRunMs; break;
      case CelebKind::GOAL_NET:
      case CelebKind::GOAL_LAMP: p.duration_ms = kCelebGoalMs; break;
      case CelebKind::THREE: p.duration_ms = kCelebThreeMs; break;
      case CelebKind::WIN: p.duration_ms = kCelebWinMs; break;
      case CelebKind::MUTED: p.duration_ms = kCelebMutedMs; break;
      case CelebKind::BRACE:
      case CelebKind::SOCCER_HAT_TRICK: p.duration_ms = kCelebBraceMs; break;
      case CelebKind::PENALTY: p.duration_ms = kCelebPenaltyMs; break;
      case CelebKind::LATE_GOAL: p.duration_ms = kCelebLateGoalMs; break;
      case CelebKind::DUNK: p.duration_ms = kCelebDunkMs; break;
      case CelebKind::ALLEY_OOP: p.duration_ms = kCelebAlleyOopMs; break;
      case CelebKind::INTERCEPTION: p.duration_ms = kCelebInterceptionMs; break;
      case CelebKind::PICK_SIX: p.duration_ms = kCelebPickSixMs; break;
      case CelebKind::FUMBLE: p.duration_ms = kCelebFumbleMs; break;
      case CelebKind::SACK: p.duration_ms = kCelebSackMs; break;
      case CelebKind::GRAND_SLAM: p.duration_ms = kCelebGrandSlamMs; break;
      case CelebKind::WALK_OFF: p.duration_ms = kCelebWalkOffMs; break;
#if SPORT_LACROSSE()
      case CelebKind::LAX_GOAL: p.duration_ms = kCelebLaxGoalMs; break;
#endif
      default: p.duration_ms = kCelebFlashMs; break;
    }
    Celebration c;
    c.start(p, w, h, 0xC0FFEE);
    CelebFrame f{buf.data(), w, h, w};
    std::string base = out + "/" + s.name + "-" + std::to_string(w) + (h != 64 ? "x" + std::to_string(h) : "");
    FILE *bin = fopen((base + ".rgb565").c_str(), "wb");
    if (bin == nullptr) {
      fprintf(stderr, "cannot write %s\n", base.c_str());
      return 1;
    }
    int frames = 0;
    for (;;) {
      c.step(1.0f / fps);
      c.render(f);
      fwrite(buf.data(), 2, buf.size(), bin);
      frames++;
      if (!c.running())
        break;
    }
    fclose(bin);
    // The words as the page's label has them; a tall screen's come in
    // lines of their own, the win's score included ("\n" in the JSON's text).
    const CelebLabel label = celeb_label(s.kind, s.text, s.line2, w, h);
    const CelebTextPlace &t = label.place;
    const bool tall = celeb_tall(w, h);
    const std::string text = tall ? label.words : s.text, line2 = tall ? "" : s.line2;
    std::string text_js;
    for (char ch : text)
      text_js += ch == '\n' ? std::string("\\n") : std::string(1, ch);
    const bool white = !celeb_animated(s.kind) || s.kind == CelebKind::WAVE || s.kind == CelebKind::GOAL_LAMP ||
                       s.kind == CelebKind::WIN;
    FILE *js = fopen((base + ".json").c_str(), "w");
    fprintf(js,
            "{\"w\": %d, \"h\": %d, \"fps\": %d, \"frames\": %d, \"text\": \"%s\", \"line2\": \"%s\", "
            "\"text_y\": %d, \"line2_y\": %d, \"font\": %d, \"text_color\": \"%06X\"}\n",
            w, h, fps, frames, text_js.c_str(), line2.c_str(), t.y, t.line2_y, t.font, white ? 0xFFFFFFu : p.color);
    fclose(js);
    printf("%s: %d frames\n", base.c_str(), frames);
  }
  return 0;
}
