// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The board's cards at halftime and the final take turns: the board, the line
// score, the game leaders and the win chance chart, 10 seconds each. Each game
// remembers the card it was at, so with two finals taking turns every 10
// seconds a game's next turn carries on with its next card. Pure, with no
// ESPHome includes, so the host tests compile it directly.
#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "sport_turn.h"

namespace espn {

enum BoardCard : uint8_t { CARD_BOARD, CARD_LINE, CARD_LEADERS, CARD_CHART, CARD_COUNT };
constexpr uint8_t board_bit(BoardCard c) { return (uint8_t) (1u << c); }

// Asked once a second, so this comes out at 10 s give or take half of one.
constexpr uint32_t kCardTurnMs = 9500;
// Up at least this long, a card had its turn when another game takes the
// board. One seen for less comes up again. Under the shortest Switch every
// (5 s, startup.h), whose turns lose a moment to the next board's draw.
constexpr uint32_t kCardSeenMs = 3000;
// The halftime leaders card comes up once, so it needs half its turn to count.
constexpr uint32_t kLeadersSeenMs = kCardTurnMs / 2;

// A game id as a number that is never 0 (FNV-1a), 0 for no id.
inline uint32_t card_event(const std::string &id) {
  if (id.empty())
    return 0;
  uint32_t h = 2166136261u;
  for (char c : id)
    h = (h ^ (uint8_t) c) * 16777619u;
  return h == 0 ? 1 : h;
}

// What may be over the board, for the turns' covered.
struct BoardOver {
  Showing showing{Showing::BOARD};  // the page under Showing
  SportUp page{SportUp::NONE};      // a sport's page, or two or four games
  bool dark{false};                 // the light is off, by hand or for the night
  bool keep{false};                 // Keep score
  bool leaving{false};              // the page before is still up while the board waits for its read
  bool overlay{false};              // full screen: setup, a preview, a banner, a picture, a rare plane, a replay
  bool card{false};                 // a countdown, the weather or a card between games
};

inline bool board_covered(const BoardOver &o) {
  return !board_page_up(o.showing, o.page) || o.dark || o.keep || o.leaving || o.overlay || o.card;
}

struct BoardTurns {
  struct Game {
    uint32_t event{0};  // card_event, 0 for a free place
    uint32_t used{0};   // which game left the board last, for the place to give up
    bool final{false};  // halftime and the final each start on the board
    bool seen{false};   // the card had its turn: the next one is due
    BoardCard card{CARD_BOARD};
  };
  std::array<Game, 16> games;
  uint32_t order{0};
  Game up;              // the game on the board
  uint32_t since{0};    // when its card came up, millis(), later by any time it was covered
  uint32_t asked{0};    // the last call, millis()
  uint32_t leaders{0};  // the game whose leaders card just had its turn, until the caller clears it

  // The card to show. ready: a board_bit for each card the game has. plain: a
  // loss or a tie has its plain board first. ending: another game is about to
  // take the board, so no new card comes up for its last moment. No event with
  // cards ready: the next game is being read and the last one is still drawn,
  // so its card stays (a board drawn with no game has none ready). covered:
  // nobody can see the board (board_covered), so its card's time stops.
  BoardCard show(uint32_t event, bool final, uint8_t ready, bool plain, bool ending, bool covered, uint32_t now) {
    if (covered)
      this->since += now - this->asked;
    this->asked = now;
    if (event == 0 && (ready & ~board_bit(CARD_BOARD)) != 0)
      return this->up.card;
    if (event != this->up.event || final != this->up.final) {
      this->leave_(now);
      this->up = this->kept_(event, final);
      if (plain)
        this->up.card = CARD_BOARD;
      else if (this->up.seen || !has_(ready, this->up.card))
        this->up.card = next_(ready, this->up.card);
      this->up.seen = false;
      this->since = now;
    } else if (!has_(ready, this->up.card)) {
      this->ended_(now);
      this->up.card = CARD_BOARD;
      this->since = now;
    } else if ((ready & ~board_bit(CARD_BOARD)) == 0) {
      this->since = now;  // no cards yet: the board's own turn starts with the first
    } else if (now - this->since >= kCardTurnMs && !plain && !ending) {
      this->ended_(now);
      this->up.card = next_(ready, this->up.card);
      this->since = now;
    }
    return this->up.card;
  }

 protected:
  static bool has_(uint8_t ready, BoardCard c) { return c == CARD_BOARD || (ready & board_bit(c)) != 0; }

  static BoardCard next_(uint8_t ready, BoardCard c) {
    do {
      c = (BoardCard) ((c + 1) % CARD_COUNT);
    } while (!has_(ready, c));
    return c;
  }

  bool ended_(uint32_t now) {
    const uint32_t shown = now - this->since;
    if (shown >= kLeadersSeenMs && this->up.card == CARD_LEADERS)
      this->leaders = this->up.event;
    return shown >= kCardSeenMs;
  }

  // The game on the board makes way: keep its card, in its own place, a free
  // one or that of the game that left longest ago.
  void leave_(uint32_t now) {
    if (this->up.event == 0)
      return;
    this->up.seen = this->ended_(now);
    this->up.used = ++this->order;
    Game *to = &this->games[0];
    for (Game &g : this->games) {
      if (g.event == this->up.event) {
        to = &g;
        break;
      }
      if (g.used < to->used)
        to = &g;
    }
    *to = this->up;
  }

  Game kept_(uint32_t event, bool final) const {
    Game out;
    out.event = event;
    out.final = final;
    for (const Game &g : this->games)
      if (event != 0 && g.event == event && g.final == final)
        out = g;
    return out;
  }
};

}  // namespace espn
