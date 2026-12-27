// Host tests for own_address.h: which names the panel takes for its own
// address, and what it does while it asks the network whether one is free.
// Build with `make` in tests/.
#include <cstdio>
#include <string>

#include "own_address.h"

using namespace espn;

static int failures = 0;
static int checks = 0;

static void check(bool ok, const std::string &what) {
  checks++;
  if (!ok) {
    failures++;
    printf("FAIL: %s\n", what.c_str());
  }
}

static const char NAME[] = "gameday-2f6a70";
static constexpr uint32_t FIVE_MIN = 300000;

static void ask(OwnAddress &a, uint32_t now) { addr_copy(a.asked, addr_to_ask(a, now)); }

static bool is(const char *got, const char *want) { return std::string(got) == want; }

static void names() {
  const struct {
    const char *typed, *name;
  } kClean[] = {{"scoreboard", "scoreboard"},   {"  Scoreboard ", "scoreboard"}, {"Brandon-Scoreboard.local", "brandon-scoreboard"},
                {"DEN.LOCAL", "den"},           {".local", ""},                  {"\t", ""},
                {"local", "local"},             {"den.local.local", "den.local"}, {"", ""},
                {"den tv", "den tv"}};
  for (const auto &c : kClean)
    check(addr_clean(c.typed) == c.name, std::string("cleaned: ") + c.typed);

  for (const char *yes : {"scoreboard", "brandon-scoreboard", "a", "7", "den2", "2nd-floor", "a--b", "gameday",
                          "gameday-den", "gameday-2f6a7", "gameday-2f6a700", "gameday-2f6a7g",
                          "abcdefghijklmnopqrstuvwxyz01234"})  // 31
    check(addr_ok(yes), std::string("takes ") + yes);
  for (const char *no : {"", "-den", "den-", "-", "den tv", "den_tv", "den.tv", "Den", "d\xc3\xa9n", "den/", "den:80",
                         "abcdefghijklmnopqrstuvwxyz012345",         // 32
                         "gameday-2f6a70", "gameday-61dc8c"})        // panels' hostnames
    check(!addr_ok(no), std::string("refuses ") + no);
}

// A new name: checked, then saved.
static void saving() {
  OwnAddress a;
  check(is(addr_to_ask(a, 1000), "") && is(addr_note(a), ""), "nothing to ask with no name");
  check(!addr_want(a, "scoreboard", NAME) && a.saved[0] == '\0', "a name isn't saved before it's checked");
  check(is(addr_note(a), "checking") && is(addr_to_ask(a, 1000), "scoreboard"), "it is asked about");
  ask(a, 1000);
  check(addr_heard(a, false, 3000) == AddrStep::SAVE, "a free name is saved");

  // Taken: the saved name stays, and the note is about the one refused.
  OwnAddress b;
  addr_copy(b.saved, "den");
  b.answering = true;
  check(!addr_want(b, "scoreboard", NAME), "the saved name stays while another is checked");
  ask(b, 1000);
  check(addr_heard(b, true, 3000) == AddrStep::NOTHING, "a taken name is not saved");
  check(is(b.saved, "den") && b.answering && is(b.wanted, "scoreboard") && is(addr_note(b), "taken"), "and says so");
  check(is(addr_to_ask(b, 3000), "") && is(addr_to_ask(b, 3000 + 2 * FIVE_MIN), ""), "a taken new name isn't asked again");
  check(!addr_want(b, "scoreboard", NAME) && is(addr_to_ask(b, 4000), "scoreboard"), "until it is saved again");

  // The saved name put back takes the refused one away.
  check(!addr_want(b, "den", NAME) && b.wanted[0] == '\0' && is(addr_note(b), "") && is(addr_to_ask(b, 5000), ""),
        "its own name again changes nothing");
}

static void removing() {
  OwnAddress a;
  check(!addr_want(a, "", NAME), "nothing to erase with no name");
  addr_copy(a.saved, "den");
  a.answering = true;
  check(addr_want(a, "", NAME), "an empty name erases the saved one");
  check(addr_want(a, NAME, NAME), "and so does the panel's own hostname");
  // Removed while it is being checked.
  OwnAddress b;
  addr_want(b, "scoreboard", NAME);
  ask(b, 0);
  addr_want(b, "", NAME);
  check(addr_heard(b, false, 2000) == AddrStep::NOTHING && is(addr_note(b), ""), "a name taken back isn't saved");
  // Another name while the first is being checked: the first answer is not for it.
  addr_want(b, "scoreboard", NAME);
  ask(b, 0);
  addr_want(b, "den", NAME);
  check(addr_heard(b, false, 2000) == AddrStep::NOTHING && is(addr_note(b), "checking") && is(addr_to_ask(b, 2000), "den"),
        "the answer for one name isn't used for another");
  check(addr_heard(b, true, 2000) == AddrStep::NOTHING && is(addr_note(b), "checking"), "nor a taken one");
}

// A saved name after a start.
static void starting() {
  OwnAddress a;
  addr_copy(a.saved, "den");
  check(is(addr_note(a), "checking") && is(addr_to_ask(a, 0), "den"), "a saved name is checked at the start");
  ask(a, 0);
  check(addr_heard(a, false, 2000) == AddrStep::ANSWER, "free: the panel answers to it");

  check(addr_heard(a, true, 0xFFFFFF00u) == AddrStep::NOTHING && is(a.saved, "den") && is(addr_note(a), "taken"),
        "taken: it stays saved, and the note says so");
  check(is(addr_to_ask(a, 0xFFFFFF00u + FIVE_MIN - 1), "") && is(addr_to_ask(a, 0xFFFFFF00u + FIVE_MIN), "den"),
        "and is asked again five minutes on, past the clock's turn");
  // Both taken: the refused new name doesn't make it ask without a pause.
  addr_want(a, "scoreboard", NAME);
  ask(a, 1000);
  addr_heard(a, true, 1000);
  check(is(addr_note(a), "taken") && is(addr_to_ask(a, 1001), ""), "two taken names wait too");
  ask(a, 1001 + FIVE_MIN);
  check(is(a.asked, "den") && addr_heard(a, false, 1001 + FIVE_MIN) == AddrStep::ANSWER, "the saved one comes back");
  a.answering = true;
  check(is(addr_note(a), "taken") && is(a.wanted, "scoreboard"), "the note stays about the new one");
  // Saved again by hand: now, not in five minutes.
  OwnAddress b;
  addr_copy(b.saved, "den");
  ask(b, 0);
  addr_heard(b, true, 2000);
  check(!addr_want(b, "den", NAME) && is(addr_to_ask(b, 2001), "den"), "Save on a taken name asks at once");
}

int main() {
  names();
  saving();
  removing();
  starting();
  printf("own_address: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
