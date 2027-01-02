# Host tests for the ESPN parser and the saved Wi-Fi network list. Needs g++
# and the ArduinoJson single header next to this file (ArduinoJson.h, version
# 7.4.3 to match ESPHome).
CXX ?= g++
CC ?= gcc
# -Werror=switch: a switch over an enum (League, Sport) with no `default` names
# every value, so a new sport can't be left out of one unseen.
CXXFLAGS ?= -std=c++17 -O1 -Wall -Wextra -Werror=switch -I../components/gameday -I.
# Link the GCC runtime in on Windows. Git Bash puts its own older
# libstdc++-6.dll ahead of the compiler's on PATH, and the mismatched
# runtime faults on the first ifstream.
ifeq ($(OS),Windows_NT)
LDFLAGS += -static
endif
# The entity fixture check (fixtures/api/entities.json) is a Python script.
# So is the check that the saved ESPN documents hold only the fields the
# parsers read (fixtures/espn_fields.json, scripts/espn_fixture_trim.py).
PYTHON ?= python3

TEST_PROGRAMS = build/test_parse build/test_networks build/test_saved_networks build/test_api build/test_settings build/test_logo_cache build/test_logo_cache_asan build/test_picture build/test_celebrate build/test_celeb_football build/test_celeb_hockey build/test_celeb_baseball build/test_celeb_soccer build/test_volleyball build/test_college_hockey build/test_college_diamond build/test_smart_board build/test_wake_day build/test_schedule_walk build/test_flights build/test_flights_board build/test_flights_trip build/test_flights_rare build/test_flights_empty build/test_flights_sun build/test_flights_ride build/test_flights_scope build/test_flights_around build/test_flights_globe build/test_frame_bands build/test_weather_page build/test_nws build/test_pirate build/test_tomorrow_io build/test_weather_sky build/test_weather_big build/test_weather_posters build/test_other_scores build/test_clock build/test_racing build/test_f1_circuits build/test_racing_big build/test_racing_fly build/test_ufc build/test_golf_scores build/test_golf_leaderboard build/test_preview build/test_golf_race build/test_golf_scorecard build/test_report build/test_golf_page build/test_golf_holes build/test_golf_coursemap build/test_golf_holecam build/test_golf_moments build/test_golf_films build/test_scroll_speed build/test_hotspot_page build/test_typed_join build/test_boot_button build/test_boot_screen build/test_boot_big build/test_offline_restart build/test_score_strip build/test_sport_turn build/test_win_chart build/test_panel_shape build/test_frame_rows build/test_frame_guard build/test_screen_answer build/test_board_text build/test_read_pace build/test_flights_night build/test_flights_tilt
# The Clock's looks (clock_looks.h).
TEST_PROGRAMS += build/test_clock_looks
# The media library's store (media_store.cpp).
TEST_PROGRAMS += build/test_media_store build/test_media_store_asan
# The board for a racing series with the order alone (racing_board.h).
TEST_PROGRAMS += build/test_nascar build/test_indycar build/test_pfl
# Two or four games on one screen
TEST_PROGRAMS += build/test_game_tiles build/test_games_view build/test_games_board build/test_games_feed
# Shared storage (components/storage_area) and the Waveshare flash map.
TEST_PROGRAMS += build/test_storage
# Team up's rules (team_up.h).
TEST_PROGRAMS += build/test_team_up
# One webhook post under one time limit (hook_send.h).
TEST_PROGRAMS += build/test_hook_send
# Sync with my TV (tv_delay.h).
TEST_PROGRAMS += build/test_tv_delay
# Which copy of a setting ESPHome moved wins (moved_settings.h).
TEST_PROGRAMS += build/test_moved_settings
# saved_networks.cpp against ESPHome 2026.12's station list, sized as
# components/saved_networks/__init__.py asks.
TEST_PROGRAMS += build/test_saved_networks_slots
# saved_networks.cpp under the address sanitizer: the list of networks nearby
# is freed on one task and read on another. No leak check: the firmware makes
# the component once and never takes it down.
TEST_PROGRAMS += build/test_saved_networks_asan
# The golf card between games (golf_card_look.h).
TEST_PROGRAMS += build/test_golf_card
# The owner's rotation (rotation.h).
TEST_PROGRAMS += build/test_rotation
# Keep score (keep_score.h).
TEST_PROGRAMS += build/test_keep_score
TEST_PROGRAMS += build/test_champ_card
# A league switched off below one that is on (league_gap.h).
TEST_PROGRAMS += build/test_league_gap
# Whose problem it is when reads fail (trouble.h).
TEST_PROGRAMS += build/test_trouble
# The other panels on the network (panels_near.h).
TEST_PROGRAMS += build/test_panels_near
# The addresses the panel answers to (site_guard.h).
TEST_PROGRAMS += build/test_site_guard
# What did I miss: when it plays, what it plays and its frames (catchup.h).
TEST_PROGRAMS += build/test_catchup
# The names the panel takes for its own address (own_address.h).
TEST_PROGRAMS += build/test_own_address
# The end of a reply on a kept ESPN connection (reply_end.h).
TEST_PROGRAMS += build/test_reply_end
# A read ESPN forwards to a new address (forwarded_read.h).
TEST_PROGRAMS += build/test_forwarded_read
# A server the panel can't verify (cert_trust.h).
TEST_PROGRAMS += build/test_cert_trust
# The weather now from airport weather stations (weather_station.h).
TEST_PROGRAMS += build/test_weather_station
# More than 16 leagues, and the saved picks across firmware versions.
TEST_PROGRAMS += build/test_many_leagues
# Lacrosse: the NLL, the PLL and college (sport_lacrosse.cpp, lacrosse.h).
TEST_PROGRAMS += build/test_lacrosse
# The fields each read keeps (the fill_*_filter functions).
TEST_PROGRAMS += build/test_filters
# The PNG decoder (components/gameday/pngle), under the address sanitizer.
TEST_PROGRAMS += build/test_png
# The 3D stadium flyover's file and drawing (stadium_fly.h), plain and under
# the address sanitizer, which stops on a file that sends the drawing outside
# its memory.
TEST_PROGRAMS += build/test_stadium_fly build/test_stadium_fly_asan
# The PWHL and women's college hockey.
TEST_PROGRAMS += build/test_womens_hockey
# The soccer leagues past MLS, the Premier League and the NWSL.
TEST_PROGRAMS += build/test_soccer_leagues
# The board's cards at halftime and the final, in turn (board_turns.h).
TEST_PROGRAMS += build/test_board_turns
# The map of the area around the owner's town (area_map.h).
TEST_PROGRAMS += build/test_area_map

# The tests run one at a time, after every program is built, even under
# `make -j`. `make programs` builds them without running anything.
all: $(TEST_PROGRAMS)
	./build/test_parse
	./build/test_filters
	./build/test_networks
	./build/test_saved_networks
	./build/test_saved_networks_slots
	ASAN_OPTIONS=detect_leaks=0 ./build/test_saved_networks_asan
	./build/test_api
	$(PYTHON) ../scripts/entity_fixture.py
	$(PYTHON) ../scripts/espn_fixture_trim.py check
	./build/test_settings
	./build/test_logo_cache
	./build/test_logo_cache_asan
	./build/test_picture
	./build/test_png
	./build/test_media_store
	./build/test_media_store_asan
	./build/test_celebrate
	./build/test_celeb_football
	./build/test_celeb_hockey
	./build/test_celeb_baseball
	./build/test_celeb_soccer
	./build/test_soccer_leagues
	./build/test_volleyball
	./build/test_college_hockey
	./build/test_womens_hockey
	./build/test_college_diamond
	./build/test_smart_board
	./build/test_rotation
	./build/test_keep_score
	./build/test_wake_day
	./build/test_schedule_walk
	./build/test_score_strip
	./build/test_league_gap
	./build/test_trouble
	./build/test_sport_turn
	./build/test_win_chart
	./build/test_board_turns
	./build/test_flights
	./build/test_flights_scope
	./build/test_flights_board
	./build/test_flights_trip
	./build/test_flights_globe
	./build/test_flights_rare
	./build/test_flights_empty
	./build/test_flights_night
	./build/test_flights_sun
	./build/test_flights_around
	./build/test_flights_tilt
	./build/test_area_map
	./build/test_flights_ride
	./build/test_frame_bands
	./build/test_weather_page
	./build/test_weather_station
	./build/test_nws
	./build/test_pirate
	./build/test_tomorrow_io
	./build/test_weather_sky
	./build/test_weather_big
	./build/test_weather_posters
	./build/test_other_scores
	./build/test_game_tiles
	./build/test_games_view
	./build/test_games_board
	./build/test_games_feed
	./build/test_catchup
	./build/test_panel_shape
	./build/test_frame_rows
	./build/test_board_text
	./build/test_team_up
	./build/test_hook_send
	./build/test_tv_delay
	./build/test_moved_settings
	./build/test_frame_guard
	./build/test_read_pace
	./build/test_stadium_fly
	./build/test_stadium_fly_asan
	./build/test_reply_end
	./build/test_forwarded_read
	./build/test_cert_trust
	./build/test_screen_answer
	./build/test_panels_near
	./build/test_site_guard
	./build/test_own_address
	./build/test_storage
	./build/test_clock
	./build/test_clock_looks
	./build/test_report
	./build/test_racing
	./build/test_f1_circuits
	./build/test_racing_big
	./build/test_racing_fly
	./build/test_nascar
	./build/test_indycar
	./build/test_ufc
	./build/test_pfl
	./build/test_golf_scores
	./build/test_golf_leaderboard
	./build/test_preview
	./build/test_golf_race
	./build/test_golf_scorecard
	./build/test_golf_page
	./build/test_golf_holes
	./build/test_golf_coursemap
	./build/test_golf_holecam
	./build/test_golf_moments
	./build/test_golf_films
	./build/test_golf_card
	./build/test_champ_card
	./build/test_scroll_speed
	./build/test_hotspot_page
	./build/test_typed_join
	./build/test_boot_button
	./build/test_boot_screen
	./build/test_boot_big
	./build/test_offline_restart
	./build/test_many_leagues
	./build/test_lacrosse

programs: $(TEST_PROGRAMS)

# Not part of `all`: every test above under the address, undefined behavior and
# leak sanitizers, as CI does on every PR. It starts and, when it passes, ends
# with an empty build/, since make can't tell an object built with other flags;
# after a failure the program that failed is still there to run again (then
# `make clean`). -O0 -g1 because -O1 -g builds several times slower. GCC's
# use after return check is off unless asked for.
#   make -j4 sanitize
SANITIZE_CXXFLAGS = $(filter-out -O%,$(CXXFLAGS)) -O0 -g1 -fno-omit-frame-pointer \
	-fsanitize=address,undefined -fno-sanitize-recover=all -D_GLIBCXX_ASSERTIONS
sanitize: export ASAN_OPTIONS = detect_stack_use_after_return=1
sanitize: export UBSAN_OPTIONS = print_stacktrace=1
sanitize: export LSAN_OPTIONS = suppressions=$(CURDIR)/lsan.supp:print_suppressions=0
sanitize:
	$(MAKE) clean
	$(MAKE) all CXXFLAGS="$(SANITIZE_CXXFLAGS)"
	$(MAKE) clean

SRCS = test_parse.cpp golden_football.cpp test_set.cpp test_fx_playlists.cpp test_fx_theme.cpp ../components/gameday/espn_parse.cpp ../components/gameday/sport_baseball.cpp ../components/gameday/sport_soccer.cpp ../components/gameday/sport_basketball.cpp ../components/gameday/sport_hockey.cpp ../components/gameday/sport_volleyball.cpp ../components/gameday/sport_lacrosse.cpp
PARSER_ONLY = ../components/gameday/espn_parse.cpp ../components/gameday/sport_baseball.cpp ../components/gameday/sport_soccer.cpp ../components/gameday/sport_basketball.cpp ../components/gameday/sport_hockey.cpp ../components/gameday/sport_volleyball.cpp ../components/gameday/sport_lacrosse.cpp

# Each source compiles once into build/obj/ and the programs link the objects,
# so `make -j` spreads test_parse's sources over the cores and the parser
# isn't compiled again for every test. The objects take CXXFLAGS; a program
# with flags of its own (render_celebrations) compiles the sources itself.
objs = $(addprefix build/obj/,$(notdir $(1:.cpp=.o)))
TEST_PARSE_OBJS := $(call objs,$(SRCS))
PARSER_OBJS := $(call objs,$(PARSER_ONLY))
PARSER_SRCS_OBJS := $(call objs,$(filter-out test_parse.cpp golden_football.cpp test_set.cpp,$(SRCS)))
OBJ_DEPS = $(wildcard ../components/gameday/*.h) $(wildcard *.h)

build/obj/%.o: %.cpp $(OBJ_DEPS)
	@mkdir -p build/obj
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/obj/%.o: ../components/gameday/%.cpp $(OBJ_DEPS)
	@mkdir -p build/obj
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/test_parse: build/miniz.o $(TEST_PARSE_OBJS)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(TEST_PARSE_OBJS) build/miniz.o -o $@ $(LDFLAGS)

# miniz v1.15 (public domain), the version in the ESP32-S3 ROM that the
# firmware inflates ESPN's gzip replies with.
build/miniz.o: miniz.c
	@mkdir -p build
	$(CC) -O1 -c miniz.c -o $@

# The celebrations: which one a score gets (celebrate.h, over decide_splash)
# and the animation engine's math (celebrate_fx.h).
build/test_celebrate: test_celebrate.cpp $(PARSER_OBJS) ../components/gameday/celebrate.h ../components/gameday/celebrate_fx.h $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_celebrate.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# Football's big plays (celeb_football.h) on recorded ESPN reads, and their
# frames (celeb_art_index.h).
build/test_celeb_football: test_celeb_football.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_celeb_football.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# Hockey's big plays on recorded NHL reads (celeb_hockey.h).
build/test_celeb_hockey: test_celeb_hockey.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_celeb_hockey.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# Baseball's big plays (celeb_baseball.h) on recorded ESPN plays.
build/test_celeb_baseball: test_celeb_baseball.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_celeb_baseball.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# Soccer's big plays (celeb_soccer.h) over recorded goals, and their
# caption over the art (celeb_caption.h).
build/test_celeb_soccer: test_celeb_soccer.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_celeb_soccer.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# Women's college volleyball (sport_volleyball.cpp) on recorded ESPN documents.
build/test_volleyball: test_volleyball.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_volleyball.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# Lacrosse (sport_lacrosse.cpp, lacrosse.h) on recorded ESPN documents.
build/test_lacrosse: test_lacrosse.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_lacrosse.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# Men's college hockey on the NHL's board (sport_hockey.cpp) on recorded ESPN documents.
build/test_college_hockey: test_college_hockey.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_college_hockey.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The PWHL and women's college hockey on the NHL's board, on recorded ESPN documents.
build/test_womens_hockey: test_womens_hockey.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_womens_hockey.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# College baseball and softball on MLB's board (sport_baseball.cpp) on recorded ESPN documents.
build/test_college_diamond: test_college_diamond.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_college_diamond.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The soccer leagues past MLS, the Premier League and the NWSL, on recorded
# ESPN documents, and two-leg ties.
build/test_soccer_leagues: test_soccer_leagues.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_soccer_leagues.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# Not part of `all`: renders every celebration to raw RGB565 frames for
# render_celebrations.py, which turns them into GIFs. `make celebrate-gifs`.
build/render_celebrations: render_celebrations.cpp $(PARSER_ONLY) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -O2 render_celebrations.cpp $(PARSER_ONLY) -o $@ $(LDFLAGS)

celebrate-gifs: build/render_celebrations
	python3 render_celebrations.py build/render_celebrations build/celebrations

# Other games' scores on the ticker: the day read, order, text and turns (score_strip.h).
build/test_score_strip: test_score_strip.cpp $(PARSER_ONLY) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_score_strip.cpp $(PARSER_ONLY) -o $@ $(LDFLAGS)

# The league lookups, picks and masks with a gap in the League numbers. It
# compiles the parser itself, so every source agrees on which leagues exist.
build/test_trouble: test_trouble.cpp ../components/gameday/trouble.h ../components/gameday/captive.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_trouble.cpp -o $@ $(LDFLAGS)

build/test_league_gap: test_league_gap.cpp league_gap.h $(PARSER_ONLY) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -include league_gap.h test_league_gap.cpp $(PARSER_ONLY) -o $@ $(LDFLAGS)

# F1, Golf and UFC on the Scoreboard: when each goes up, and the turns (sport_turn.h).
build/test_sport_turn: test_sport_turn.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_sport_turn.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The win chance chart: game time, the points kept, the plot (win_chart.h).
build/test_win_chart: test_win_chart.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_win_chart.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The board's cards at halftime and the final, in turn (board_turns.h).
build/test_board_turns: test_board_turns.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_board_turns.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The owner's rotation: its text, its blob and the player (rotation.h).
build/test_rotation: test_rotation.cpp $(wildcard ../components/gameday/*.h) ArduinoJson.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_rotation.cpp -o $@ $(LDFLAGS)

# Keep score: each game's rules, the remote, the requests and the picture
# (keep_score.h, keep_score_draw.h).
build/test_keep_score: test_keep_score.cpp ../components/gameday/keep_score.h ../components/gameday/keep_score_draw.h ../components/gameday/celebrate_fx.h ../components/gameday/celebrate.h ../components/gameday/pixel_font.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_keep_score.cpp -o $@ $(LDFLAGS)

# The Smart board's rows: color tags, layout and font (smart_board.h).
build/test_smart_board: test_smart_board.cpp ../components/gameday/smart_board.h ../components/gameday/panel_text.h ../components/gameday/showing.h ../components/gameday/favorites.h ../components/gameday/poll_timing.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_smart_board.cpp -o $@ $(LDFLAGS)

# A day of Game-day wake, After the game and the night schedule, walked one
# minute at a time (wake.h, night.h).
build/test_wake_day: test_wake_day.cpp ../components/gameday/auto_update.h ../components/gameday/kept_rtc.h ../components/gameday/health.h ../components/gameday/wake.h ../components/gameday/night.h ../components/gameday/showing.h ../components/gameday/leagues.h ../components/gameday/league_switches.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_wake_day.cpp -o $@ $(LDFLAGS)

# A playlist's schedule walked one minute at a time through its hours, with
# a rename, a remote press and the panel turned off (playlists.h).
build/test_schedule_walk: test_schedule_walk.cpp $(wildcard ../components/gameday/*.h) $(wildcard ../components/panel_layout/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_schedule_walk.cpp -o $@ $(LDFLAGS)

# The Flights page's parsers, geometry, card pick and text (flights.h),
# over recorded adsb.lol and adsbdb replies.
# The F1 page's core (racing.h) on documents recorded at the 2026 Qatar
# Grand Prix, the whole race replayed from them.
build/test_racing: test_racing.cpp build/miniz.o $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_racing.cpp $(PARSER_OBJS) build/miniz.o -o $@ $(LDFLAGS)

# The board for a series with the order alone (racing_board.h), each empty
# while its league is off (league_switches.h).
build/test_nascar build/test_indycar: build/%: %.cpp race_board_test.h build/miniz.o $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $< $(PARSER_OBJS) build/miniz.o -o $@ $(LDFLAGS)

# Each Grand Prix's own outline on the track map (f1_circuits.h): picked by
# the weekend's circuit id, one closed loop in its box at both widths.
build/test_f1_circuits: test_f1_circuits.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_f1_circuits.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The F1 page at 128x128 and 256x64 (racing_big.h).
build/test_racing_big: test_racing_big.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_racing_big.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# Fly the track, the F1 page's camera car scene (racing_fly.h).
build/test_racing_fly: test_racing_fly.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_racing_fly.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The panels on one network that share the live games out (team_up.h).
build/test_team_up: test_team_up.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_team_up.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# What did I miss (catchup.h, catchup_draw.h, catchup_read.cpp) on the scores
# of a recorded title game.
build/test_catchup: test_catchup.cpp $(call objs,catchup_read.cpp) $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_catchup.cpp $(call objs,catchup_read.cpp) $(PARSER_OBJS) -o $@ $(LDFLAGS)

# One webhook post, on the stand-in HTTP client in hook_stubs/.
build/test_hook_send: test_hook_send.cpp ../components/gameday/hook_send.h $(wildcard hook_stubs/*.h hook_stubs/*/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -Ihook_stubs test_hook_send.cpp -o $@ $(LDFLAGS)

# Sync with my TV: the board's game held back (tv_delay.h).
build/test_tv_delay: test_tv_delay.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_tv_delay.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# Which copy of a setting ESPHome moved wins (moved_settings.h).
build/test_moved_settings: test_moved_settings.cpp ../components/gameday/moved_settings.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_moved_settings.cpp -o $@ $(LDFLAGS)

# The UFC page (ufc.h, ufc_page.h) on scoreboards recorded on fight night
# and before a card, and the bout board's frames at both widths.
# --frames DIR saves each frame as a picture.
build/test_ufc: test_ufc.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_ufc.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# PFL's fights on the UFC page (fight_night.h), empty while it is off.
# --frames DIR saves each frame as a picture.
build/test_pfl: test_pfl.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_pfl.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# One golfer's rounds, hole scores, country and thru (golf_scores.h), on
# golfers cut from recorded ESPN golf scoreboards.
build/test_golf_scores: test_golf_scores.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_golf_scores.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The course table, the cut and each golfer's thru, hole, start hole and tee
# time (golf_course.h, golf_status.h), on courses and golfers cut from
# recorded ESPN golf leaderboards.
build/test_golf_leaderboard: test_golf_leaderboard.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_golf_leaderboard.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The golf card's picture between games (golf_card_look.h): the hole a
# golfer is on, whether the board moved, and frames checked pixel by pixel.
# Header-only, no parser.
build/test_golf_card: test_golf_card.cpp $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_golf_card.cpp -o $@ $(LDFLAGS)

# The Champions card (champ_card.h): which finals make a champion, the road
# from recorded schedules, and frames at each screen size.
build/test_champ_card: test_champ_card.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_champ_card.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The golf leaderboard made big: the race layout, the 23 s loop, country
# flags and the painted race, climb chart and movers
# (golf_race.h, golf_flags.h, golf_race_draw.h). Header-only, no parser.
build/test_golf_race: test_golf_race.cpp ../components/gameday/golf_race.h ../components/gameday/golf_flags.h ../components/gameday/golf_race_draw.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_golf_race.cpp -o $@ $(LDFLAGS)

# The golf scorecard's layout and drawing (golf_scorecard.h,
# golf_scorecard_draw.h) on recorded rounds and the Seaside Course's pars.
build/test_golf_scorecard: test_golf_scorecard.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_golf_scorecard.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The golf page's frames (golf_page.h): text in the panel's fonts, Director,
# the race's change between two reads, the climb, movers and your golfer,
# on boards from the RSM Classic. --frames DIR saves each frame as a picture.
build/test_golf_page: test_golf_page.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_golf_page.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# Golf hole art: the real holes packed from OpenStreetMap (golf_holes.h) and
# the holes made from par and yards (golf_hole_gen.h).
build/test_golf_holes: test_golf_holes.cpp ../components/gameday/golf_holes.h ../components/gameday/golf_hole_gen.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_golf_holes.cpp -o $@ $(LDFLAGS)

# The golf course map: tile layout, dot positions, and the tiles and the real
# course painted into an RGB565 buffer.
build/test_golf_coursemap: test_golf_coursemap.cpp ../components/gameday/golf_coursemap.h ../components/gameday/golf_coursemap_draw.h ../components/gameday/golf_holes.h ../components/gameday/golf_hole_gen.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_golf_coursemap.cpp -o $@ $(LDFLAGS)

# The golf hole cam: shots planned to fit a recorded score (golf_shots.h),
# the replay's timing and ball (golf_holecam.h) and its frames
# (golf_holecam_draw.h).
build/test_golf_holecam: test_golf_holecam.cpp ../components/gameday/golf_shots.h ../components/gameday/golf_holecam.h ../components/gameday/golf_holecam_draw.h ../components/gameday/golf_holes.h ../components/gameday/golf_hole_gen.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_golf_holecam.cpp -o $@ $(LDFLAGS)

# Golf moments (golf_moments.h): the 2026 RSM Classic replayed one hole per
# read, and the edge cases.
build/test_golf_moments: test_golf_moments.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_golf_moments.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The golf moment films: the pixel art, each film's clock, geometry and
# text places, and their paint (golf_sprites.h, golf_films.h,
# golf_films_draw.h). Header-only, no parser.
build/test_golf_films: test_golf_films.cpp ../components/gameday/golf_sprites.h ../components/gameday/golf_films.h ../components/gameday/golf_films_draw.h ../components/gameday/golf_race.h ../components/gameday/golf_race_draw.h ../components/gameday/golf_flags.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_golf_films.cpp -o $@ $(LDFLAGS)

build/test_flights: test_flights.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_flights.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The Flights page's looks (flights_looks.h):
# each drawn at every screen size over one scene worked out by hand.
build/test_flights_scope: test_flights_scope.cpp flights_scene_fixture.h $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_flights_scope.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)
# The night map look (flights_night.h) over two area maps.
build/test_flights_night: test_flights_night.cpp flights_scene_fixture.h $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_flights_night.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)
# The bands of rows a frame sends (frame_rows_bands in frame_rows.h), and what the Flights looks send
# from one frame to the next.
build/test_frame_bands: test_frame_bands.cpp flights_scene_fixture.h $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_frame_bands.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)
build/test_flights_board: test_flights_board.cpp flights_scene_fixture.h $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_flights_board.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)
# The trip look (flights_trip.h): how far along and the phase, worked out by
# hand on routes along the equator and a meridian, then every screen size.
build/test_flights_trip: test_flights_trip.cpp flights_scene_fixture.h $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_flights_trip.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# Where the sun is (flights_sun.h), and Ride along (flights_ride.h) at every size.
build/test_flights_sun: test_flights_sun.cpp flights_scene_fixture.h $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_flights_sun.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)
build/test_flights_ride: test_flights_ride.cpp flights_scene_fixture.h $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_flights_ride.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The all around you look (flights_around.h) at every screen size: the sky by
# the sun's height, the stars, and how long the view stays with each plane.
build/test_flights_around: test_flights_around.cpp flights_scene_fixture.h $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_flights_around.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The globe (flights_globe.h): the land table, every screen size, no route,
# and planes at the poles and the date line.
build/test_flights_globe: test_flights_globe.cpp flights_scene_fixture.h $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_flights_globe.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# A rare plane's banner (flights_rare.h), in place of any look at every size.
build/test_flights_rare: test_flights_rare.cpp flights_scene_fixture.h $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_flights_rare.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The tilted radar (flights_tilt.h) at every size: heights, no plane over another.
build/test_flights_tilt: test_flights_tilt.cpp flights_scene_fixture.h $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_flights_tilt.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

build/test_area_map: test_area_map.cpp ../components/gameday/area_map.h ../components/gameday/area_map_keep.h ../components/gameday/poll_timing.h ../components/gameday/psram.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_area_map.cpp -o $@ $(LDFLAGS)

# The Flights page with an empty sky and the Space Station passing over
# (flights_empty.h, flights_iss.h): angles worked out apart from the code.
build/test_flights_empty: test_flights_empty.cpp flights_scene_fixture.h $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_flights_empty.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The Weather page's sky look (weather_sky.h), in every kind of weather by
# day and after dark at every screen size. `--ppm <dir>` saves the frames.
build/test_weather_sky: test_weather_sky.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_weather_sky.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The Weather page's big picture look (weather_big.h), in every kind of
# weather at every screen size. `--ppm <dir>` saves the frames.
build/test_weather_big: test_weather_big.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_weather_big.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The Weather page's posters look (weather_posters.h) and the readings each
# source gives it. `--ppm <dir>` saves the posters.
build/test_weather_posters: test_weather_posters.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_weather_posters.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The Weather page: the forecast's hours and suns (weather.h), what the page
# says (weather_page.h) and its place under Showing and After the game.
build/test_weather_page: test_weather_page.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_weather_page.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The weather now: the stations' reports, which one is used and when they are
# read (weather_station.h).
build/test_weather_station: test_weather_station.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_weather_station.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The fields each read keeps, against fixtures/filters.json.
build/test_filters: test_filters.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_filters.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The National Weather Service's forecast days for a town in the US (nws.h).
build/test_nws: test_nws.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_nws.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# Pirate Weather's forecast, with an owner's own key (pirate.h).
build/test_pirate: test_pirate.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_pirate.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# Tomorrow.io's forecast, with an owner's own key (tomorrow_io.h).
build/test_tomorrow_io: test_tomorrow_io.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_tomorrow_io.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The shape a panel starts in: the bench's built-as byte and Factory Reset (panel_shape.h).
build/test_panel_shape: test_panel_shape.cpp ../components/panel_layout/panel_shape.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_panel_shape.cpp -o $@ $(LDFLAGS)

# The live screen's copy against the flushes that write it, on two threads (frame_guard.h).
build/test_frame_guard: test_frame_guard.cpp ../components/gameday/frame_guard.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -pthread test_frame_guard.cpp -o $@ $(LDFLAGS)

# How long a fetch task's reads may run over a link that trickles (read_pace.h).
build/test_read_pace: test_read_pace.cpp $(addprefix ../components/gameday/,health.h poll_timing.h read_pace.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_read_pace.cpp -o $@ $(LDFLAGS)

STADIUM_FLY_DEPS = test_stadium_fly.cpp miniz.c $(wildcard ../components/gameday/*.h)
build/test_stadium_fly: $(STADIUM_FLY_DEPS) build/miniz.o
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_stadium_fly.cpp build/miniz.o -o $@ $(LDFLAGS)
build/test_stadium_fly_asan: $(STADIUM_FLY_DEPS)
	@mkdir -p build
	$(CC) -O1 -g -fno-omit-frame-pointer -fsanitize=address -c miniz.c -o build/miniz_stadium_asan.o
	$(CXX) $(CXXFLAGS) -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all test_stadium_fly.cpp build/miniz_stadium_asan.o -o $@

# On the stand-in HTTP client in reply_stubs/.
build/test_reply_end: test_reply_end.cpp ../components/gameday/reply_end.h $(wildcard reply_stubs/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -Ireply_stubs test_reply_end.cpp -o $@ $(LDFLAGS)

# On the same stand-in, given a status for each reply.
build/test_forwarded_read: test_forwarded_read.cpp $(addprefix ../components/gameday/,forwarded_read.h reply_end.h cert_trust.h captive.h) $(wildcard reply_stubs/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -Ireply_stubs test_forwarded_read.cpp -o $@ $(LDFLAGS)

# Which servers the panel reads from when it can't verify them (cert_trust.h).
build/test_cert_trust: test_cert_trust.cpp ../components/gameday/cert_trust.h ../components/gameday/gameday.cpp ../components/gameday/logo_cache.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_cert_trust.cpp -o $@ $(LDFLAGS)

# What the live screen answers in place of a picture: dark or Effects (screen_answer.h).
build/test_screen_answer: test_screen_answer.cpp ../components/gameday/screen_answer.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_screen_answer.cpp -o $@ $(LDFLAGS)

# The other panels on the network, for the device page's list (panels_near.h).
build/test_panels_near: test_panels_near.cpp ../components/gameday/panels_near.h ../components/gameday/report.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_panels_near.cpp -o $@ $(LDFLAGS)

# The addresses the panel answers to, and the websites it doesn't (site_guard.h).
build/test_site_guard: test_site_guard.cpp ../components/gameday/site_guard.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_site_guard.cpp -o $@ $(LDFLAGS)

# The names the panel takes for its own address, and asking whether one is free (own_address.h).
build/test_own_address: test_own_address.cpp ../components/gameday/own_address.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_own_address.cpp -o $@ $(LDFLAGS)

# The font and line width a full-screen message gets (board_text.h), against a
# stand-in for LVGL.
build/test_board_text: test_board_text.cpp ../components/gameday/board_text.h ../components/gameday/card_size.h ../components/gameday/psram.h $(wildcard lvgl_stubs/*.h lvgl_stubs/*/*/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -Ilvgl_stubs test_board_text.cpp -o $@ $(LDFLAGS)

# Which canvas rows changed since the last frame (frame_rows.h).
build/test_frame_rows: test_frame_rows.cpp ../components/gameday/frame_rows.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_frame_rows.cpp -o $@ $(LDFLAGS)

# Shared storage's folder names and the Waveshare flash map (storage_path.h,
# firmware/partitions-waveshare.csv).
build/test_storage: test_storage.cpp ../components/storage_area/storage_path.h ../components/storage_area/flash_move.h ../firmware/partitions-waveshare.csv
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -I../components/storage_area test_storage.cpp -o $@ $(LDFLAGS)

# The other scores list in a bigger screen's second area (other_scores.h).
build/test_other_scores: test_other_scores.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_other_scores.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# Which games two or four spots show (game_tiles.h).
build/test_game_tiles: test_game_tiles.cpp ../components/gameday/game_tiles.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_game_tiles.cpp -o $@ $(LDFLAGS)

# What each of those spots says, from recorded games (games_view.h).
build/test_games_view: test_games_view.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_games_view.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The two and four game screens, drawn and measured (games_board.h).
build/test_games_board: test_games_board.cpp $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_games_board.cpp -o $@ $(LDFLAGS)

# Which games are up, where, and when each is read (games_feed.h).
build/test_games_feed: test_games_feed.cpp $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_games_feed.cpp -o $@ $(LDFLAGS)

# The problem report's log ring, scrubbers and JSON writer (GET /gameday/report).
build/test_report: test_report.cpp ../components/crash_report/log_ring.h ../components/gameday/report.h ../components/gameday/message.h ../components/gameday/hook.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -I../components/crash_report test_report.cpp -o $@ $(LDFLAGS)

# The clock sweep: the date and clock code over every quarter hour of 2026 to
# 2028, in every time zone the panel offers.
build/test_clock: test_clock.cpp $(PARSER_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_clock.cpp $(PARSER_OBJS) -o $@ $(LDFLAGS)

# The Clock page's looks, at every screen size.
build/test_clock_looks: test_clock_looks.cpp $(wildcard ../components/gameday/clock_*.h) ../components/gameday/pixel_font.h ../components/gameday/psram.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_clock_looks.cpp -o $@ $(LDFLAGS)

build/test_networks: test_networks.cpp $(wildcard ../components/saved_networks/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -I../components/saved_networks test_networks.cpp -o $@ $(LDFLAGS)

# saved_networks.cpp itself, with ESPHome's Wi-Fi component, timers and
# preferences and the ESP-IDF Wi-Fi calls replaced by the stand-ins in
# wifi_stubs/. C++20 for std::span, which ESPHome builds with too.
build/test_saved_networks: test_saved_networks.cpp $(wildcard ../components/saved_networks/*) ../components/improv_ble/app_handover.h $(wildcard wifi_stubs/*.h wifi_stubs/*/*/*.h wifi_stubs/*/*/*/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -std=c++20 -DUSE_ESP32 -DUSE_IMPROV_BLE -Iwifi_stubs -I../components/saved_networks -I../components/improv_ble test_saved_networks.cpp ../components/saved_networks/saved_networks.cpp -o $@ $(LDFLAGS)

build/test_saved_networks_asan: test_saved_networks.cpp $(wildcard ../components/saved_networks/*) ../components/improv_ble/app_handover.h $(wildcard wifi_stubs/*.h wifi_stubs/*/*/*.h wifi_stubs/*/*/*/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -std=c++20 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -DUSE_ESP32 -DUSE_IMPROV_BLE -Iwifi_stubs -I../components/saved_networks -I../components/improv_ble test_saved_networks.cpp ../components/saved_networks/saved_networks.cpp -o $@

# The same tests with ESPHome 2026.12's station list: WIFI_NETWORK_COUNT is
# STATION_SLOTS from __init__.py, as request_wifi_network_slots() makes it
# with no networks in the YAML.
STATION_SLOTS := $(shell sed -n 's/^STATION_SLOTS = \([0-9][0-9]*\)$$/\1/p' ../components/saved_networks/__init__.py)
build/test_saved_networks_slots: test_saved_networks.cpp ../components/saved_networks/__init__.py $(wildcard ../components/saved_networks/*) ../components/improv_ble/app_handover.h $(wildcard wifi_stubs/*.h wifi_stubs/*/*/*.h wifi_stubs/*/*/*/*.h)
	@test -n "$(STATION_SLOTS)" || { echo "no STATION_SLOTS = <number> line in components/saved_networks/__init__.py"; exit 1; }
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -std=c++20 -DUSE_ESP32 -DUSE_IMPROV_BLE -DWIFI_NETWORK_COUNT=$(STATION_SLOTS) -Iwifi_stubs -I../components/saved_networks -I../components/improv_ble test_saved_networks.cpp ../components/saved_networks/saved_networks.cpp -o $@ $(LDFLAGS)

# The device API (/gameday/state, set, action, wifi) against fixtures/api/,
# which the companion app's tests read. It reads gameday.cpp's source when it
# runs, so a change there needs no rebuild.
build/test_api: test_api.cpp $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_api.cpp -o $@ $(LDFLAGS)

# Compiled against a copy of the headers with a made-up league at 40.
build/test_many_leagues: test_many_leagues.cpp made_up_league.py $(wildcard ../components/gameday/*.h)
	$(PYTHON) made_up_league.py build/league40
	$(CXX) -std=c++17 -O1 -Wall -Wextra -Ibuild/league40/gameday -I. test_many_leagues.cpp -o $@ $(LDFLAGS)

# The settings backup (GET and POST /gameday/settings) against
# fixtures/api/settings.json, the export of fixtures/api/state.json.
build/test_settings: test_settings.cpp $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_settings.cpp -o $@ $(LDFLAGS)

# The Scroll Speed scale (scroll_speed.h) against the decided numbers.
build/test_scroll_speed: test_scroll_speed.cpp ../components/gameday/scroll_speed.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_scroll_speed.cpp -o $@ $(LDFLAGS)

# The logo cache's state machine, with FreeRTOS, http_request and RuntimeImage
# replaced by the stand-ins in logo_stubs/.
build/test_logo_cache: test_logo_cache.cpp ../components/gameday/logo_cache.cpp ../components/gameday/logo_cache.h ../components/gameday/cert_trust.h ../components/gameday/logo_lru.h $(wildcard logo_stubs/*.h logo_stubs/*/*.h logo_stubs/*/*/*.h logo_stubs/*/*/*/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -Ilogo_stubs test_logo_cache.cpp ../components/gameday/logo_cache.cpp -o $@ $(LDFLAGS)

# The same with the address sanitizer, which stops on a logo freed while the
# logo task still writes to it (test_full_cache_keeps_busy_logos).
build/test_logo_cache_asan: test_logo_cache.cpp ../components/gameday/logo_cache.cpp ../components/gameday/logo_cache.h ../components/gameday/cert_trust.h ../components/gameday/logo_lru.h $(wildcard logo_stubs/*.h logo_stubs/*/*.h logo_stubs/*/*/*.h logo_stubs/*/*/*/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Ilogo_stubs test_logo_cache.cpp ../components/gameday/logo_cache.cpp -o $@

# The media library's store (media_store.cpp) on a folder of this computer,
# its names and room rules (media_lib.h), with the logo cache's stand-in log.
MEDIA_STORE_DEPS = test_media_store.cpp ../components/gameday/media_store.cpp $(wildcard ../components/gameday/*.h logo_stubs/esphome/core/log.h)
build/test_media_store: $(MEDIA_STORE_DEPS)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -Ilogo_stubs test_media_store.cpp ../components/gameday/media_store.cpp -o $@ $(LDFLAGS)

build/test_media_store_asan: $(MEDIA_STORE_DEPS)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Ilogo_stubs test_media_store.cpp ../components/gameday/media_store.cpp -o $@

# The picture card's GIF player and upload checks, against fixtures/pictures/.
build/test_picture: test_picture.cpp $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_picture.cpp -o $@ $(LDFLAGS)

# The PNG decoder the firmware builds with. The library is C, so it is compiled
# on its own and linked in.
PNGLE = ../components/gameday/pngle/src
build/test_png: test_png.cpp $(wildcard $(PNGLE)/*)
	@mkdir -p build
	$(CC) -O1 -g -fno-omit-frame-pointer -fsanitize=address -c $(PNGLE)/pngle.c -o build/pngle.o
	$(CC) -O1 -g -fno-omit-frame-pointer -fsanitize=address -c $(PNGLE)/miniz.c -o build/pngle_miniz.o
	$(CXX) $(CXXFLAGS) -g -fno-omit-frame-pointer -fsanitize=address -I$(PNGLE) test_png.cpp build/pngle.o build/pngle_miniz.o -o $@

# The preview mode's GDPV reader (preview.h): files built byte by byte.
build/test_preview: test_preview.cpp ../components/gameday/preview.h ../components/gameday/psram.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_preview.cpp -o $@ $(LDFLAGS)

# The hotspot page's last screen, with the button to the panel's page.
build/test_hotspot_page: test_hotspot_page.cpp ../components/gameday/hotspot_page.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_hotspot_page.cpp -o $@ $(LDFLAGS)

# What the start-up screen says about a network typed on the hotspot page.
build/test_typed_join: test_typed_join.cpp ../components/gameday/typed_join.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_typed_join.cpp -o $@ $(LDFLAGS)

# What the boot screen shows off Wi-Fi, and its text and QR turns.
build/test_boot_screen: test_boot_screen.cpp ../components/gameday/startup.h ../components/gameday/typed_join.h ../components/saved_networks/fix_step.h ../components/saved_networks/hotspot_use.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -I../components/saved_networks test_boot_screen.cpp -o $@ $(LDFLAGS)

# The same screens' words and places on a screen bigger than 128x64.
build/test_boot_big: test_boot_big.cpp ../components/gameday/boot_big.h ../components/gameday/panel_text.h ../components/gameday/startup.h ../components/gameday/typed_join.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_boot_big.cpp -o $@ $(LDFLAGS)

# Holding the button: what letting go does at each hold time, and the hold
# lighting a panel the night schedule has dark.
build/test_boot_button: test_boot_button.cpp ../components/gameday/boot_button.h ../components/gameday/guard.h ../components/gameday/night.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_boot_button.cpp -o $@ $(LDFLAGS)

# The restart 90 seconds into a Wi-Fi outage, and what holds it off.
build/test_offline_restart: test_offline_restart.cpp ../components/gameday/offline_restart.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) test_offline_restart.cpp -o $@ $(LDFLAGS)

# Not part of `all`: replays a folder of recorded single-event documents
# (`.../scoreboard/<event id>`, named ev_<id>_<UTC time>.json) through the
# parse, text and splash code and reports failures and odd splashes.
#   make replay && ./build/replay <folder> <sport: 1 baseball, 2 basketball, 3 hockey, 4 soccer> [name prefix]
replay: build/replay

build/replay: replay.cpp $(PARSER_SRCS_OBJS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) replay.cpp $(PARSER_SRCS_OBJS) -o $@ $(LDFLAGS)

# Not part of `all`: the memory each ESPN read takes, as JSON for
# scripts/size_budget.py (CI's budget check, firmware/budget.json).
#   make heap              writes build/heap.json and prints it
heap: build/heap_budget
	./build/heap_budget > build/heap.json
	cat build/heap.json

build/heap_budget: heap_budget.cpp $(PARSER_SRCS_OBJS) $(call objs,catchup_read.cpp) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) heap_budget.cpp $(PARSER_SRCS_OBJS) $(call objs,catchup_read.cpp) -o $@ $(LDFLAGS)

# Not part of `all`: fuzzing. fuzz_espn runs mutated ESPN documents through
# every parser, the text code and the finals rotation; fuzz_set runs mutated
# set requests through the device page's parser, fuzz_settings settings
# backups through the import's checks, fuzz_report log lines through the
# problem report's log ring, scrubbers and JSON escaper, fuzz_preview preview
# uploads in pieces through the body it keeps and its checks, fuzz_networks
# random add, forget and switch steps and flash reads through the saved
# Wi-Fi list, against a model of it, fuzz_feeds mutated F1, weather, flights
# and UFC documents through their readers and the pages they feed, fuzz_team
# Team up's notes, signed and not. All build with the address and
# undefined behavior sanitizers, seeded from fixtures/ (fuzz_seeds.cpp).
# With clang's libFuzzer the run is coverage guided; without it (g++, Apple
# clang) fuzz_main.cpp mutates at random. A failure leaves its input in
# build/crash-*, or with libFuzzer timeout-*, leak-* or oom-*;
# `./build/fuzz_espn build/crash-...` replays it.
#   make -j3 fuzz          three targets at a time, as CI runs it
#   make fuzz-long         30 minutes a target (FUZZ_LONG_TIME seconds)
# clang++ only when it can link a sanitized program: without compiler-rt
# (a bare clang install) it can't, and g++ can.
ifeq ($(origin FUZZ_CXX),undefined)
FUZZ_CXX := $(shell echo 'int main() { return 0; }' | clang++ -x c++ -fsanitize=address,undefined - -o /dev/null 2>/dev/null && echo clang++ || echo $(CXX))
endif
FUZZ_TIME ?= 60
FUZZ_LONG_TIME ?= 1800
FUZZ_CXXFLAGS = -std=c++17 -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
	-fno-sanitize-recover=all -D_GLIBCXX_ASSERTIONS -I../components/gameday -I.
LIBFUZZER := $(shell echo 'extern "C" int LLVMFuzzerTestOneInput(const unsigned char *, unsigned long) { return 0; }' | \
	$(FUZZ_CXX) -x c++ -fsanitize=fuzzer - -o /dev/null 2>/dev/null && echo yes)
ifeq ($(LIBFUZZER),yes)
FUZZ_ENGINE = -fsanitize=fuzzer
FUZZ_DEPS =
else
FUZZ_ENGINE = fuzz_main.cpp
FUZZ_DEPS = fuzz_main.cpp
endif
PARSER_SRCS = $(filter-out test_parse.cpp golden_football.cpp test_set.cpp,$(SRCS))
# -timeout stops an input that hangs. It is clock time, so it is far past what
# the slowest input needs (half a second alone) for a machine busy with other
# work.
FUZZ_RUN = -max_total_time=$(FUZZ_TIME) -timeout=60 -rss_limit_mb=2048 -artifact_prefix=build/ -print_final_stats=1
# The longest input each target tries. libFuzzer's own default is its
# largest seed (at least 4 KB), short of what the panel takes: a settings
# backup up to kSettingsMaxBytes (20 KB), a picture up to kPicMaxBytes
# (64 KB). A set request has no cap of its own; 8 KB is more than the
# page's longest (every favorite and playlist in one save). The ESPN
# documents are far longer on the wire; 16 KB holds a filtered few-game
# document, the most the fuzzer gets through quickly.
FUZZ_MAX_ESPN = 16384
FUZZ_MAX_SET = 8192
FUZZ_MAX_SETTINGS = 20480
FUZZ_MAX_PICTURE = 65536
# The report's log is 16 KB on the panel; the fuzz target's ring is 512 bytes,
# so 4 KB of lines wraps it several times.
FUZZ_MAX_REPORT = 4096
# A preview input is a piece list (up to 765 bytes) and a body the target
# repeats out to the length its header asks for, up to 256 KB, so it needn't
# hold the whole body.
FUZZ_MAX_PREVIEW = 4096
# A flash blob (496 bytes) and a run of up to 256 steps.
FUZZ_MAX_NETWORKS = 4096
# The feeds' seeds: an F1 weekend cut to six drivers a session, eight planes.
FUZZ_MAX_FEEDS = 8192
# A few dozen notes, each up to 96 bytes on the wire.
FUZZ_MAX_TEAM = 4096

build/fuzz_espn: fuzz_espn.cpp ../components/gameday/catchup_read.cpp $(FUZZ_DEPS) $(PARSER_SRCS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(FUZZ_CXX) $(FUZZ_CXXFLAGS) $(FUZZ_ENGINE) fuzz_espn.cpp ../components/gameday/catchup_read.cpp $(PARSER_SRCS) -o $@

build/fuzz_set: fuzz_set.cpp $(FUZZ_DEPS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(FUZZ_CXX) $(FUZZ_CXXFLAGS) $(FUZZ_ENGINE) fuzz_set.cpp -o $@

build/fuzz_settings: fuzz_settings.cpp $(FUZZ_DEPS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(FUZZ_CXX) $(FUZZ_CXXFLAGS) $(FUZZ_ENGINE) fuzz_settings.cpp -o $@

build/fuzz_picture: fuzz_picture.cpp $(FUZZ_DEPS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(FUZZ_CXX) $(FUZZ_CXXFLAGS) $(FUZZ_ENGINE) fuzz_picture.cpp -o $@

build/fuzz_preview: fuzz_preview.cpp $(FUZZ_DEPS) ../components/gameday/preview.h ../components/gameday/psram.h
	@mkdir -p build
	$(FUZZ_CXX) $(FUZZ_CXXFLAGS) $(FUZZ_ENGINE) fuzz_preview.cpp -o $@

build/fuzz_feeds: fuzz_feeds.cpp $(FUZZ_DEPS) $(PARSER_ONLY) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(FUZZ_CXX) $(FUZZ_CXXFLAGS) $(FUZZ_ENGINE) fuzz_feeds.cpp $(PARSER_ONLY) -o $@

build/fuzz_report: fuzz_report.cpp $(FUZZ_DEPS) ../components/crash_report/log_ring.h ../components/gameday/report.h
	@mkdir -p build
	$(FUZZ_CXX) $(FUZZ_CXXFLAGS) -I../components/crash_report $(FUZZ_ENGINE) fuzz_report.cpp -o $@

build/fuzz_networks: fuzz_networks.cpp $(FUZZ_DEPS) $(wildcard ../components/saved_networks/*.h)
	@mkdir -p build
	$(FUZZ_CXX) $(FUZZ_CXXFLAGS) -I../components/saved_networks $(FUZZ_ENGINE) fuzz_networks.cpp -o $@

build/fuzz_team: fuzz_team.cpp $(FUZZ_DEPS) $(wildcard ../components/gameday/*.h)
	@mkdir -p build
	$(FUZZ_CXX) $(FUZZ_CXXFLAGS) $(FUZZ_ENGINE) fuzz_team.cpp -o $@

build/fuzz_seeds: fuzz_seeds.cpp build/miniz.o $(PARSER_SRCS_OBJS) $(wildcard ../components/gameday/*.h) miniz.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) fuzz_seeds.cpp $(PARSER_SRCS_OBJS) build/miniz.o -o $@ $(LDFLAGS)

build/seeds/.done: build/fuzz_seeds $(wildcard fixtures/*.json) $(wildcard fixtures/f1/*) $(wildcard fixtures/nascar/*) $(wildcard fixtures/indycar/*) $(wildcard fixtures/ufc/*) fixtures/api/settings.json
	rm -rf build/seeds
	./build/fuzz_seeds fixtures build/seeds/espn build/seeds/set build/seeds/feeds
	@mkdir -p build/seeds/settings
	cp fixtures/api/settings.json build/seeds/settings/
	@touch $@

# `make fuzz-build` builds the fuzz targets and their seeds without running
# them, so CI builds them beside the tests.
fuzz-build: build/fuzz_espn build/fuzz_set build/fuzz_settings build/fuzz_picture build/fuzz_report build/fuzz_preview build/fuzz_networks build/fuzz_feeds build/fuzz_team build/seeds/.done

# One rule a target, so `make -j3 fuzz` runs three side by side, each for its
# full FUZZ_TIME: the target's longest input, its seeds and, where it has one,
# its dictionary (fuzz_<target>.dict).
FUZZ_TARGETS = espn set settings picture report preview networks feeds team
fuzz: $(FUZZ_TARGETS:%=fuzz-run-%)

fuzz-run-espn: FUZZ_ARGS = -max_len=$(FUZZ_MAX_ESPN) -dict=fuzz_espn.dict build/corpus/espn build/seeds/espn
fuzz-run-set: FUZZ_ARGS = -max_len=$(FUZZ_MAX_SET) -dict=fuzz_set.dict build/corpus/set build/seeds/set
fuzz-run-settings: FUZZ_ARGS = -max_len=$(FUZZ_MAX_SETTINGS) -dict=fuzz_settings.dict build/corpus/settings build/seeds/settings
fuzz-run-picture: FUZZ_ARGS = -max_len=$(FUZZ_MAX_PICTURE) build/corpus/picture fixtures/pictures
fuzz-run-report: FUZZ_ARGS = -max_len=$(FUZZ_MAX_REPORT) build/corpus/report fixtures/report
fuzz-run-preview: FUZZ_ARGS = -max_len=$(FUZZ_MAX_PREVIEW) build/corpus/preview fixtures/preview
fuzz-run-networks: FUZZ_ARGS = -max_len=$(FUZZ_MAX_NETWORKS) build/corpus/networks fixtures/networks
fuzz-run-feeds: FUZZ_ARGS = -max_len=$(FUZZ_MAX_FEEDS) -dict=fuzz_feeds.dict build/corpus/feeds build/seeds/feeds
fuzz-run-team: FUZZ_ARGS = -max_len=$(FUZZ_MAX_TEAM) build/corpus/team fixtures/team

$(FUZZ_TARGETS:%=fuzz-run-%): fuzz-run-%: fuzz-build
	@echo "Fuzzing $* with $(if $(LIBFUZZER),libFuzzer,fuzz_main.cpp) ($(FUZZ_CXX))"
	@mkdir -p build/corpus/$*
	./build/fuzz_$* $(FUZZ_RUN) $(FUZZ_ARGS)

fuzz-long:
	$(MAKE) fuzz FUZZ_TIME=$(FUZZ_LONG_TIME)

clean:
	rm -rf build
.PHONY: all programs sanitize clean replay heap fuzz fuzz-build fuzz-long $(FUZZ_TARGETS:%=fuzz-run-%)
