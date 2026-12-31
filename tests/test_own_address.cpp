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
  } kClean[] = {{"scoreboard", "scoreboard"},   {"  Scoreboard ", "scoreboard"}, {"Den-Scoreboard.local", "den-scoreboard"},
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

// The panel leaves the network, or the change doesn't reach flash, or a
// restart comes before the answer.
static void trouble() {
  OwnAddress a;
  addr_copy(a.saved, "den");
  a.answering = true;
  addr_left(a);
  check(!a.answering && is(a.saved, "den") && is(addr_note(a), "checking") && is(addr_to_ask(a, 1000), "den"),
        "on another network the saved name is asked about before the panel answers to it");
  ask(a, 1000);
  check(addr_heard(a, true, 3000) == AddrStep::NOTHING && is(addr_note(a), "taken"), "and left alone when it is taken there");
  addr_left(a);
  check(is(addr_to_ask(a, 3001), "den"), "taken on one network: asked at once on the next");
  // A new name refused on the first network isn't saved by surprise on the next.
  addr_want(a, "scoreboard", NAME);
  ask(a, 1000);
  addr_heard(a, true, 1000);
  addr_left(a);
  check(is(addr_to_ask(a, 1001), "den"), "a refused new name isn't asked again on another network");

  OwnAddress b;
  addr_copy(b.saved, "den");
  b.answering = true;
  addr_want(b, "scoreboard", NAME);
  ask(b, 0);
  check(addr_heard(b, false, 2000) == AddrStep::SAVE && is(b.saved, "den") && b.answering && is(addr_note(b), "checking"),
        "a free name leaves the old one answering until the new one is registered");
  check(is(addr_to_ask(b, 4000), "scoreboard"), "and is asked again if it couldn't be");
  b.unsaved = true;
  check(is(addr_note(b), "unsaved") && is(addr_to_ask(b, 9000), "") && is(b.saved, "den"), "not saved: said, and not tried again");
  check(is(addr_pending(b), ""), "nor kept for the next start");
  addr_want(b, "scoreboard", NAME);
  check(is(addr_note(b), "checking") && is(addr_to_ask(b, 9000), "scoreboard"), "until the owner asks again");

  // A restored backup that restarts the panel for its size, 1 s in.
  OwnAddress c;
  check(is(addr_pending(c), ""), "nothing to keep with no name asked for");
  addr_want(c, "scoreboard", NAME);
  ask(c, 0);
  char kept[kAddrMax + 1];
  addr_copy(kept, addr_pending(c));
  OwnAddress d;
  addr_resume(d, kept);
  check(is(addr_note(d), "checking") && is(addr_to_ask(d, 0), "scoreboard") && d.saved[0] == '\0',
        "a name being checked at a restart is checked after it, not saved unchecked");
  ask(d, 0);
  check(addr_heard(d, false, 2000) == AddrStep::SAVE, "and saved once it is free");
  addr_want(c, "scoreboard", NAME);
  ask(c, 0);
  addr_heard(c, true, 2000);
  check(is(addr_pending(c), ""), "a refused name isn't kept");
  OwnAddress e;
  addr_copy(e.saved, "den");
  addr_resume(e, "den");
  addr_resume(e, "gameday-2f6a70");
  addr_resume(e, "Bad name");
  check(e.wanted[0] == '\0', "a kept name that is saved already, or no good, is dropped");
}

// Two panels with the same saved name start together: each asks before the
// other answers, so both find it free.
static void together() {
  OwnAddress a, b;  // a has the lower IP address
  for (OwnAddress *p : {&a, &b}) {
    addr_copy(p->saved, "den");
    ask(*p, 0);
    check(addr_heard(*p, false, 2000) == AddrStep::ANSWER, "both find it free");
    addr_answers(*p, 2000);
    check(is(addr_to_ask(*p, 2000 + kAddrCheckMs - 1), "") && is(addr_to_ask(*p, 2000 + kAddrCheckMs), "den"),
          "each asks once more a few seconds after it began to answer");
    ask(*p, 2000 + kAddrCheckMs);
  }
  check(addr_heard(b, true, 9000, false) == AddrStep::GIVE_UP && !b.answering && is(b.saved, "den") &&
            is(addr_note(b), "taken"),
        "the higher address gives the name up, and says so");
  check(is(addr_to_ask(b, 9000 + FIVE_MIN - 1), "") && is(addr_to_ask(b, 9000 + FIVE_MIN), "den"),
        "and asks again in five minutes, as for any taken name");
  check(addr_heard(a, true, 9000, true) == AddrStep::NOTHING && a.answering && is(addr_note(a), ""),
        "the lower one goes on answering");
  check(is(addr_to_ask(a, 9000 + 2 * FIVE_MIN), ""), "and doesn't ask again");

  // Nobody else has it
  OwnAddress c;
  addr_copy(c.saved, "den");
  addr_answers(c, 0xFFFFFF00u);
  check(is(addr_to_ask(c, 0xFFFFFF00u + kAddrCheckMs), "den"), "past the clock's turn too");
  ask(c, 0xFFFFFF00u + kAddrCheckMs);
  check(addr_heard(c, false, 2000) == AddrStep::NOTHING && c.answering && is(addr_to_ask(c, 1000000), ""), "free: once is enough");
  // A new name asked for meanwhile goes first, and the answer for it isn't the check's.
  addr_answers(c, 0);
  addr_want(c, "scoreboard", NAME);
  ask(c, kAddrCheckMs);
  check(is(c.asked, "scoreboard") && addr_heard(c, true, 9000) == AddrStep::NOTHING && c.answering,
        "another name being taken doesn't take this one off");
  addr_left(c);
  check(!c.check_due, "off the network there is nothing to check");
}

// mDNS had no memory to take a name off.
static void not_dropped() {
  OwnAddress a;
  check(is(addr_to_drop(a), ""), "nothing to take off");
  addr_copy(a.gone, "den");  // renamed from den
  addr_copy(a.saved, "scoreboard");
  addr_answers(a, 0);
  check(is(addr_to_drop(a), "den"), "the name before is still to go");
  addr_copy(a.saved, "den");  // and back again before it went
  addr_answers(a, 0);
  check(is(addr_to_drop(a), "") && a.gone[0] == '\0', "the name it answers to again stays");
  addr_copy(a.gone, "attic");  // checked, then the flash didn't take it
  a.unsaved = true;
  check(is(addr_to_drop(a), "attic"), "one that wasn't saved is to go too");
}

int main() {
  names();
  saving();
  removing();
  starting();
  trouble();
  together();
  not_dropped();
  printf("own_address: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
