// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once
// The pixel art the golf moment films (golf_films_draw.h) are made of: the
// golfer in a pose or mid swing, the crowd, the trophy, the crown, the eagle,
// the pin, confetti and fireworks. Everything paints into a RaceCanvas
// (golf_race_draw.h), so the page hands it its LVGL canvas buffer and the
// host tests a plain array.
//
// The art is written below as the design mockup's ASCII rows and packed at
// compile time into palette indices, 2 or 4 bits a pixel: 153 bytes for the
// body, the walking legs, both eagle frames, the trophy and the crown. The
// ASCII itself is only read by the compiler. The crowd, the confetti and the
// fireworks come from a seed, so the same seed paints the same pixels with
// nothing stored. Pure, no ESPHome or LVGL includes, no allocation.
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "golf_race_draw.h"

namespace golf {

// ---------------------------------------------------------------- packing

// The palette index of an art character: '.' (or anything not in keys) is
// 0, transparent; keys[i] is i + 1.
constexpr int art_index(char ch, const char *keys) {
  for (int i = 0; keys[i] != '\0'; i++)
    if (keys[i] == ch) return i + 1;
  return 0;
}

constexpr size_t art_bytes(int w, int h, int bpp) { return (static_cast<size_t>(w) * h * bpp + 7) / 8; }

// Packs W x H characters of art, row by row from the top left, into BPP-bit
// palette indices, the first pixel in the low bits of the first byte.
template<int W, int H, int BPP>
constexpr std::array<uint8_t, art_bytes(W, H, BPP)> pack_art(const char *art, const char *keys) {
  std::array<uint8_t, art_bytes(W, H, BPP)> out{};
  for (int i = 0; i < W * H; i++) {
    int bit = i * BPP;
    out[bit / 8] = static_cast<uint8_t>(out[bit / 8] | (art_index(art[i], keys) << (bit % 8)));
  }
  return out;
}

struct Sprite {
  uint8_t w, h, bpp;
  const uint8_t *px;
};

// The palette index at (x, y), 0 outside the sprite.
inline int sprite_index(const Sprite &s, int x, int y) {
  if (x < 0 || y < 0 || x >= s.w || y >= s.h) return 0;
  int bit = (y * s.w + x) * s.bpp;
  return (s.px[bit / 8] >> (bit % 8)) & ((1 << s.bpp) - 1);
}

// Paints a sprite with its top left at (x, y), each art pixel a scale x
// scale block. pal[i - 1] is the colour of index i.
inline void draw_sprite(RaceCanvas &c, const Sprite &s, int x, int y, const uint32_t *pal, int scale = 1) {
  for (int r = 0; r < s.h; r++)
    for (int col = 0; col < s.w; col++) {
      int i = sprite_index(s, col, r);
      if (i == 0) continue;
      draw_race_rect(c, x + col * scale, y + r * scale, x + col * scale + scale - 1, y + r * scale + scale - 1,
                     pal[i - 1]);
    }
}

// ---------------------------------------------------------------- the art

// The golfer facing right, 8 x 15: H cap, B brim, S skin, T shirt, P pants,
// W shoes.
constexpr int kBodyW = 8;
constexpr int kBodyH = 15;
constexpr char kBodyArt[] =
    "..HHH..."
    ".HHHHBB."
    "..SSS..."
    "..SSS..."
    "..TTT..."
    ".TTTTT.."
    ".TTTTT.."
    ".TTTTT.."
    "..PPP..."
    "..PPP..."
    "..P.P..."
    ".PP.PP.."
    ".P...P.."
    ".P...P.."
    "WW...WW.";
static_assert(sizeof(kBodyArt) == kBodyW * kBodyH + 1, "body art is 8 x 15");
enum BodyIndex : uint8_t { kBodyCap = 1, kBodyBrim, kBodySkin, kBodyShirt, kBodyPants, kBodyShoes };
inline constexpr auto kBodyPx = pack_art<kBodyW, kBodyH, 4>(kBodyArt, "HBSTPW");

// The legs while walking, two frames that replace the body's bottom 7 rows.
constexpr int kWalkH = 7;
constexpr int kWalkTop = kBodyH - kWalkH;
constexpr char kWalkArt0[] =
    "..PPP..."
    "..PPP..."
    "..P.P..."
    ".PP..P.."
    ".P...P.."
    "P....P.."
    "WW...WW.";
constexpr char kWalkArt1[] =
    "..PPP..."
    "..PPP..."
    "..PP...."
    "..PP...."
    "..P.P..."
    "..P.P..."
    ".WW.WW..";
static_assert(sizeof(kWalkArt0) == kBodyW * kWalkH + 1 && sizeof(kWalkArt1) == kBodyW * kWalkH + 1,
              "walk art is 8 x 7");
inline constexpr std::array<std::array<uint8_t, art_bytes(kBodyW, kWalkH, 2)>, 2> kWalkPx = {
    pack_art<kBodyW, kWalkH, 2>(kWalkArt0, "PW"), pack_art<kBodyW, kWalkH, 2>(kWalkArt1, "PW")};

// The eagle, two 11 x 7 frames: wings up, wings down. W wing, H white head
// and tail (the mockup's T, the same white), Y beak.
constexpr int kBirdW = 11;
constexpr int kBirdH = 7;
constexpr char kBirdArt0[] =
    "..........."
    "W.........W"
    "WW.......WW"
    ".WWW.H.WWW."
    "..WWWWWWWY."
    "....WWW...."
    ".....H.....";
constexpr char kBirdArt1[] =
    "..........."
    "..........."
    ".....H....."
    "..WWWWWWWY."
    ".WWWWWWW..."
    "WW...H...WW"
    "W.........W";
static_assert(sizeof(kBirdArt0) == kBirdW * kBirdH + 1 && sizeof(kBirdArt1) == kBirdW * kBirdH + 1,
              "bird art is 11 x 7");
inline constexpr std::array<std::array<uint8_t, art_bytes(kBirdW, kBirdH, 2)>, 2> kBirdPx = {
    pack_art<kBirdW, kBirdH, 2>(kBirdArt0, "WHY"), pack_art<kBirdW, kBirdH, 2>(kBirdArt1, "WHY")};
constexpr uint32_t kBirdPalette[3] = {0x965A28, 0xF5F5F5, 0xFFC800};

// The trophy, 9 x 9: G gold, Y light gold, B the wooden base.
constexpr int kTrophyW = 9;
constexpr int kTrophyH = 9;
constexpr char kTrophyArt[] =
    "G.GGGGG.G"
    "G.GYYYG.G"
    ".GGYYYGG."
    "...GYG..."
    "....G...."
    "....G...."
    "...GGG..."
    "..BBBBB.."
    "..BBBBB..";
static_assert(sizeof(kTrophyArt) == kTrophyW * kTrophyH + 1, "trophy art is 9 x 9");
enum TrophyIndex : uint8_t { kTrophyGold = 1, kTrophyLight, kTrophyBase };
inline constexpr auto kTrophyPx = pack_art<kTrophyW, kTrophyH, 2>(kTrophyArt, "GYB");
constexpr uint32_t kTrophyPalette[3] = {0xFFB000, 0xFFE678, 0x78461E};
constexpr uint32_t kTrophyGlint = 0xFFFFDC;

// The crown, 5 x 3: G gold, Y its red jewels.
constexpr int kCrownW = 5;
constexpr int kCrownH = 3;
constexpr char kCrownArt[] =
    "G.G.G"
    "GGGGG"
    "GYGYG";
static_assert(sizeof(kCrownArt) == kCrownW * kCrownH + 1, "crown art is 5 x 3");
inline constexpr auto kCrownPx = pack_art<kCrownW, kCrownH, 2>(kCrownArt, "GY");
constexpr uint32_t kCrownPalette[2] = {0xFFB000, 0xFF3C3C};

// Every packed byte of art, for the size report.
constexpr size_t kSpriteArtBytes = sizeof(kBodyPx) + sizeof(kWalkPx) + sizeof(kBirdPx) + sizeof(kTrophyPx) +
                                   sizeof(kCrownPx);

inline Sprite body_sprite() { return Sprite{kBodyW, kBodyH, 4, kBodyPx.data()}; }
inline Sprite walk_sprite(int frame) { return Sprite{kBodyW, kWalkH, 2, kWalkPx[frame & 1].data()}; }
inline Sprite bird_sprite(int frame) { return Sprite{kBirdW, kBirdH, 2, kBirdPx[frame & 1].data()}; }
inline Sprite trophy_sprite() { return Sprite{kTrophyW, kTrophyH, 2, kTrophyPx.data()}; }
inline Sprite crown_sprite() { return Sprite{kCrownW, kCrownH, 2, kCrownPx.data()}; }

// ---------------------------------------------------------------- colours

constexpr uint32_t kSkin = 0xECB284;   // (236, 178, 132)
constexpr uint32_t kSkinDark = 0x6E4628;  // (110, 70, 40)
constexpr uint32_t kPants = 0x464650;  // (70, 70, 80)
constexpr uint32_t kShoes = 0xEBEBEB;  // (235, 235, 235)
constexpr uint32_t kClub = 0xAAAAB4;   // (170, 170, 180)
constexpr uint32_t kClubHead = 0xDCDCE6;  // (220, 220, 230)
constexpr uint32_t kGold = 0xFFB000;
constexpr uint32_t kFilmWhite = 0xE1E1E1;  // the mockup's text white, (225, 225, 225)

// rgb with each channel times k (0 to 1), as the mockup's scale_c.
inline uint32_t scale_rgb(uint32_t rgb, float k) {
  if (k <= 0.0f) return 0;
  if (k > 1.0f) k = 1.0f;
  uint32_t r = static_cast<uint32_t>(((rgb >> 16) & 0xFF) * k);
  uint32_t g = static_cast<uint32_t>(((rgb >> 8) & 0xFF) * k);
  uint32_t b = static_cast<uint32_t>((rgb & 0xFF) * k);
  return (r << 16) | (g << 8) | b;
}

// The colour a fraction t of the way from a to b, channel by channel.
inline uint32_t lerp_rgb(uint32_t a, uint32_t b, float t) {
  t = clamp01(t);
  uint32_t out = 0;
  for (int sh = 16; sh >= 0; sh -= 8) {
    float ca = static_cast<float>((a >> sh) & 0xFF);
    float cb = static_cast<float>((b >> sh) & 0xFF);
    out |= static_cast<uint32_t>(ca + (cb - ca) * t) << sh;
  }
  return out;
}

// Floor of a float pixel coordinate, so sprites slide in from the left
// edge a pixel at a time instead of sticking at 0.
inline int px_floor(float v) { return static_cast<int>(std::floor(v)); }

// A line `width` pixels thick: a width x width block at each step.
inline void draw_thick_line(RaceCanvas &c, int x0, int y0, int x1, int y1, uint32_t rgb, int width) {
  if (width <= 1) {
    draw_race_line(c, x0, y0, x1, y1, rgb);
    return;
  }
  int dx = x1 > x0 ? x1 - x0 : x0 - x1;
  int dy = y1 > y0 ? y0 - y1 : y1 - y0;
  int sx = x0 < x1 ? 1 : -1;
  int sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  int off = (width - 1) / 2;
  for (;;) {
    draw_race_rect(c, x0 - off, y0 - off, x0 - off + width - 1, y0 - off + width - 1, rgb);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) {
      err += dy;
      x0 += sx;
    }
    if (e2 <= dx) {
      err += dx;
      y0 += sy;
    }
  }
}

// ---------------------------------------------------------------- the golfer

// The body's six colours: the cap in the shirt's colour unless given, the
// brim at 70% of the cap.
inline std::array<uint32_t, 6> body_palette(uint32_t shirt, uint32_t cap = 0) {
  if (cap == 0) cap = shirt;
  return {cap, scale_rgb(cap, 0.7f), kSkin, shirt, kPants, kShoes};
}

enum class Pose : uint8_t { kStand, kArmsUp, kFist, kWalk };

// The body alone, feet on row y_feet, left edge x. The walk swaps in the
// legs for frame int(t * 6) % 2. Returns the top of the head.
inline int draw_body(RaceCanvas &c, int x, int y_feet, uint32_t shirt, int scale, bool walk = false, float t = 0.0f,
                     uint32_t cap = 0) {
  std::array<uint32_t, 6> pal = body_palette(shirt, cap);
  int top = y_feet - kBodyH * scale + 1;
  Sprite body = body_sprite();
  if (!walk) {
    draw_sprite(c, body, x, top, pal.data(), scale);
    return top;
  }
  // The top 8 rows, then the legs.
  for (int r = 0; r < kWalkTop; r++)
    for (int col = 0; col < kBodyW; col++) {
      int i = sprite_index(body, col, r);
      if (i)
        draw_race_rect(c, x + col * scale, top + r * scale, x + col * scale + scale - 1, top + r * scale + scale - 1,
                       pal[i - 1]);
    }
  int frame = static_cast<int>(t * 6.0f) % 2;
  if (frame < 0) frame = -frame;
  // The legs use P (1) and W (2): pants and shoes.
  const uint32_t legs[2] = {kPants, kShoes};
  draw_sprite(c, walk_sprite(frame), x, top + kWalkTop * scale, legs, scale);
  return top;
}

// The club's width at a scale, as the mockup draws it: 1 at scale 1, 2 at 2.
inline int club_width(int scale) { return scale > 1 ? scale / 2 + 1 : 1; }

// The golfer in a pose, feet on row y_feet, left edge x: standing with
// arms down, both arms up waving with the club held high, a fist pump, or
// walking. t is the pose's own clock. Returns the top of the head.
inline int draw_posed(RaceCanvas &c, int x, int y_feet, uint32_t shirt, Pose pose, float t, int scale = 1,
                      uint32_t cap = 0) {
  int top = draw_body(c, x, y_feet, shirt, scale, pose == Pose::kWalk, t, cap);
  int sx = x + 2 * scale, sy = top + 5 * scale;  // left shoulder
  int rx = x + 5 * scale;                        // right shoulder
  int arm = 4 * scale;
  switch (pose) {
    case Pose::kArmsUp: {
      int wave = static_cast<int>(std::lround(std::sin(t * 10.0f) * scale));
      draw_thick_line(c, sx, sy, sx - 2 * scale, sy - arm + wave, kSkin, scale);
      int hx = rx + 2 * scale, hy = sy - arm - wave;
      draw_thick_line(c, rx, sy, hx, hy, kSkin, scale);
      draw_thick_line(c, hx, hy, hx + 3 * scale, hy - 7 * scale, kClub, club_width(scale));
      break;
    }
    case Pose::kFist: {
      int lift = static_cast<int>(arm * std::fabs(std::sin(t * 7.0f)));
      int hx = rx + 2 * scale;
      draw_thick_line(c, rx, sy, hx, sy - lift, kSkin, scale);
      draw_race_rect(c, hx - scale / 2, sy - lift - scale, hx + scale / 2, sy - lift, kSkin);
      draw_thick_line(c, sx, sy, sx, sy + arm, kSkin, scale);
      break;
    }
    default:
      draw_thick_line(c, sx, sy, sx + scale, sy + arm, kSkin, scale);
      draw_thick_line(c, rx, sy, rx, sy + arm, kSkin, scale);
      break;
  }
  return top;
}

// Swing angles in degrees on screen (y down): 0 points right, 90 straight
// down, 215 up and behind. Impact is at kImpactT of the swing. The films'
// swing: the hole cam keeps the same four numbers (golf_holecam.h
// kSwingAddress and on) with its own easing, so change both together.
constexpr float kAddress = 78.0f;
constexpr float kSwingTop = 215.0f;
constexpr float kFinish = -115.0f;
constexpr float kImpactT = 0.62f;

// The club's angle through a full swing, t from 0 to 1: still at address,
// a slow takeaway to the top, fast down to the ball, through to the finish.
inline float swing_angle(float t) {
  if (t < 0.12f) return kAddress;
  if (t < 0.5f) return kAddress + (kSwingTop - kAddress) * ease((t - 0.12f) / 0.38f);
  if (t < kImpactT) return kSwingTop + (kAddress - kSwingTop) * ((t - 0.5f) / (kImpactT - 0.5f));
  if (t < 0.82f) return kAddress + (kFinish - kAddress) * ease_out((t - kImpactT) / (0.82f - kImpactT));
  return kFinish;
}

// The golfer mid swing, feet on row y_feet, left edge x: the body, the
// arm from the shoulder at `angle` degrees, the club and its head on from
// the hands. Returns the x where the ball sits.
inline int draw_golfer_swing(RaceCanvas &c, int x, int y_feet, uint32_t shirt, float angle, int scale = 1,
                             int club_len = 9, int arm_len = 4) {
  int top = draw_body(c, x, y_feet, shirt, scale);
  float sx = static_cast<float>(x + 3 * scale + scale / 2);
  float sy = static_cast<float>(top + 5 * scale);
  float a = angle * 3.14159265f / 180.0f;
  float ca = std::cos(a), sa = std::sin(a);
  float hx = sx + ca * arm_len * scale, hy = sy + sa * arm_len * scale;
  draw_thick_line(c, px_floor(sx), px_floor(sy), px_floor(hx), px_floor(hy), kSkin, scale);
  float cx = hx + ca * club_len * scale, cy = hy + sa * club_len * scale;
  draw_thick_line(c, px_floor(hx), px_floor(hy), px_floor(cx), px_floor(cy), kClub, club_width(scale));
  int hcx = px_floor(cx), hcy = px_floor(cy);
  draw_race_rect(c, hcx - scale / 2, hcy - scale / 2, hcx + scale / 2, hcy + scale / 2, kClubHead);
  return x + 6 * scale;
}

// ---------------------------------------------------------------- the pin

// The pin from the cup at (x, y): a pole h pixels up and a flag `fw` wide
// and 3 tall off its top, to the right (dir 1) or the left (-1), flapping
// with `wave`.
inline void draw_pin(RaceCanvas &c, int x, int y, int h, int wave, int fw = 4, int dir = 1, int fh = 3) {
  for (int yy = y - h; yy <= y; yy++) c.put(x, yy, kRacePole);
  for (int i = 0; i < fw; i++) {
    int yy = y - h + (((i + wave) % 4 + 4) % 4 >= 2 ? 1 : 0);
    for (int k = 0; k < fh; k++) c.put(x + dir * (1 + i), yy + k, kRaceFlag);
  }
}

// ---------------------------------------------------------------- seeded randomness

// A small, fixed random stream: the same seed gives the same numbers on
// every build (xorshift32 after a splitmix-style scramble of the seed).
struct FilmRandom {
  uint32_t s;
  explicit FilmRandom(uint32_t seed) {
    uint32_t z = seed * 0x9E3779B9u + 0x7F4A7C15u;
    z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
    z = (z ^ (z >> 13)) * 0xC2B2AE35u;
    z ^= z >> 16;
    s = z ? z : 0x6D2B79F5u;
  }
  uint32_t next() {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
  }
  // A float in [0, 1).
  float unit() { return static_cast<float>(next() >> 8) * (1.0f / 16777216.0f); }
};

// One number in [0, 1) for item i, draw k of a seed, without a stream: the
// confetti and fireworks look up any particle without storing any.
inline float seeded_unit(uint32_t seed, uint32_t i, uint32_t k) {
  uint32_t z = seed * 0x9E3779B9u ^ (i + 1) * 0x85EBCA6Bu ^ (k + 1) * 0xC2B2AE35u;
  z ^= z >> 16;
  z *= 0x7FEB352Du;
  z ^= z >> 15;
  z *= 0x846CA68Bu;
  z ^= z >> 16;
  return static_cast<float>(z >> 8) * (1.0f / 16777216.0f);
}

// ---------------------------------------------------------------- the crowd

constexpr uint32_t kCrowdShirts[8] = {0xC82828, 0x285AC8, 0xE6E6E6, 0xE6B400,
                                      0x28A050, 0xA03CAA, 0xF0781E, 0x5A5A5A};

// People behind a green or a tee from x0 up to x1, rows 3 px apart from
// row y: a head and a shirt, two pixels a person, 2 or 3 px apart. Who
// stands where and in what shirt comes from the seed. excite 0 is everyone
// still, 1 everyone jumping 2 px; over 0.3 their arms go up and down too.
inline void draw_crowd(RaceCanvas &c, int x0, int x1, int y, float t, float excite, int rows, uint32_t seed) {
  FilmRandom r(seed);
  for (int row = 0; row < rows; row++) {
    int yy = y + row * 3;
    for (int x = x0 + (row % 2); x < x1;) {
      uint32_t shirt = kCrowdShirts[r.next() % 8];
      float phase = r.unit() * 6.28f;
      bool dark = r.unit() >= 0.8f;
      int jump = static_cast<int>(std::lround(excite * 2.0f * std::fabs(std::sin(t * 9.0f + phase))));
      c.put(x, yy - jump, dark ? kSkinDark : kSkin);
      c.put(x, yy + 1 - jump, shirt);
      if (excite > 0.3f && static_cast<int>(t * 8.0f + phase) % 2 == 0) {
        c.put(x - 1, yy - 1 - jump, kSkin);
        c.put(x + 1, yy - 1 - jump, kSkin);
      }
      x += 2 + (r.unit() < 0.3f ? 1 : 0);
    }
  }
}

// ---------------------------------------------------------------- trophy, crown, eagle

// The trophy with its top left at (x, y): a glint runs down and across
// the gold, lighting every seventh diagonal eight steps a second.
inline void draw_trophy(RaceCanvas &c, int x, int y, int scale, float t) {
  Sprite s = trophy_sprite();
  int step = static_cast<int>(t * 8.0f);
  for (int r = 0; r < s.h; r++)
    for (int col = 0; col < s.w; col++) {
      int i = sprite_index(s, col, r);
      if (i == 0) continue;
      uint32_t rgb = kTrophyPalette[i - 1];
      if (i == kTrophyGold && (col + r + step) % 7 == 0) rgb = kTrophyGlint;
      draw_race_rect(c, x + col * scale, y + r * scale, x + col * scale + scale - 1, y + r * scale + scale - 1, rgb);
    }
}

inline void draw_crown(RaceCanvas &c, int x, int y) { draw_sprite(c, crown_sprite(), x, y, kCrownPalette, 1); }

inline void draw_bird(RaceCanvas &c, int x, int y, int frame, int scale = 1) {
  draw_sprite(c, bird_sprite(frame), x, y, kBirdPalette, scale);
}

// ---------------------------------------------------------------- confetti and fireworks

constexpr uint32_t kPartyColours[6] = {0xFFB000, 0xFF2828, 0x468CFF, 0x3CDC5A, 0xE1E1E1, 0xFF50DC};

struct Speck {
  int x, y;
  uint32_t rgb;
  bool visible;
};

// Confetti piece i of a seed at t seconds on a w x h panel: it starts
// somewhere across the top up to a screen above it, falls 6 to 18 px a
// second, drifts up to 4 px a second either way and flutters 1.5 px.
inline Speck confetti_speck(uint32_t seed, int i, int w, int h, float t) {
  float x = seeded_unit(seed, i, 0) * w;
  float y = -seeded_unit(seed, i, 1) * h;
  float vy = 6.0f + 12.0f * seeded_unit(seed, i, 2);
  float vx = -4.0f + 8.0f * seeded_unit(seed, i, 3);
  uint32_t rgb = kPartyColours[static_cast<int>(seeded_unit(seed, i, 4) * 6.0f) % 6];
  float yy = y + vy * t;
  Speck s{px_floor(x + vx * t + std::sin(t * 3.0f + x) * 1.5f), px_floor(yy), rgb, yy >= 0.0f && yy < h};
  return s;
}

inline void draw_confetti(RaceCanvas &c, uint32_t seed, int n, float t) {
  for (int i = 0; i < n; i++) {
    Speck s = confetti_speck(seed, i, c.w, c.h, t);
    if (s.visible) c.put(s.x, s.y, s.rgb);
  }
}

// One firework at (cx, cy), t from 0 to 1 of its life: n sparks fly out to
// r pixels, easing off, falling a little and fading to 20%; an inner ring
// at 70% of the way follows at half the brightness.
inline void draw_burst(RaceCanvas &c, float cx, float cy, float t, uint32_t rgb, int n = 12, float r = 18.0f) {
  if (t <= 0.0f || t > 1.0f) return;
  float rr = ease_out(t) * r;
  uint32_t col = scale_rgb(rgb, 1.0f - t * 0.8f);
  uint32_t dim = scale_rgb(col, 0.5f);
  for (int i = 0; i < n; i++) {
    float a = i * 6.2831853f / n;
    float ca = std::cos(a), sa = std::sin(a);
    c.put(px_floor(cx + ca * rr), px_floor(cy + sa * rr + t * t * 6.0f), col);
    c.put(px_floor(cx + ca * rr * 0.7f), px_floor(cy + sa * rr * 0.7f + t * t * 4.0f), dim);
  }
}

struct Firework {
  float cx, cy, start;
  uint32_t rgb;
};

// Firework i of a seed: across the middle 76% of the width, in the top
// third, going off 0.45 s after the one before (give or take 0.2 s).
inline Firework firework(uint32_t seed, int i, int w, int h) {
  Firework f;
  f.cx = (0.12f + 0.76f * seeded_unit(seed, i, 10)) * w;
  f.cy = (0.12f + 0.2f * seeded_unit(seed, i, 11)) * h;
  f.start = i * 0.45f + 0.2f * seeded_unit(seed, i, 12);
  f.rgb = kPartyColours[static_cast<int>(seeded_unit(seed, i, 13) * 6.0f) % 6];
  return f;
}

// `count` fireworks of a seed, s seconds in. Each lasts 1.2 s; 16 sparks,
// 16 px out at 128 wide and 10 px at 64.
inline void draw_fireworks(RaceCanvas &c, uint32_t seed, int count, float s) {
  float r = c.w >= 128 ? 16.0f : 10.0f;
  for (int i = 0; i < count; i++) {
    Firework f = firework(seed, i, c.w, c.h);
    draw_burst(c, f.cx, f.cy, (s - f.start) / 1.2f, f.rgb, 16, r);
  }
}

}  // namespace golf
