#include <cstdio>
#include "team_up.h"
#include "best_game.h"
#include "poll_timing.h"
using namespace espn;
int main(){ int bad=0;
#define C(x) do{ if(!(x)){bad++; printf("FAIL %s\n",#x);} }while(0)
 C(parse_retry_after_ms("90")==90000u); C(parse_retry_after_ms("12x")==0u); C(parse_retry_after_ms("-5")==0u); C(parse_retry_after_ms("999999")==999999000u);
 LiveGame v{}; v.league=(uint8_t)League::WCVB; v.period=3; v.clock_s=-1; v.home_score=2; C(late_in_game(v)); v.home_score=0; v.away_score=2; C(late_in_game(v)); v.away_score=1; C(!late_in_game(v));
 C(clock_seconds("END")==-1); C(clock_seconds("9:05")==545); C(clock_seconds(":30")==-1);
 for(auto k:{CelebKind::TOUCHDOWN,CelebKind::HOME_RUN,CelebKind::GOAL_NET,CelebKind::GOAL_LAMP,CelebKind::WIN}) C(team_celeb_kind(k));
 for(auto k:{CelebKind::THREE,CelebKind::WAVE,CelebKind::FLASH,CelebKind::NONE}) C(!team_celeb_kind(k));
 printf("%d bad\n",bad); return bad!=0; }
