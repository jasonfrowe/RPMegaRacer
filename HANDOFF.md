# Handoff: 2026-12-24

## State
- **2.0** is on `main` (merged 2026-12-24), so the web player has it. The GitHub release `V2.0` is a draft: publishing it is the user's.
- The manual is `docs/manual/`, 16 pages.
- SDK 0.46. The game was rebuilt round the old physics and AI: six tracks, pickups, hazards, crashes, the garage, credits, scores, new
  graphics, music and sound. README.md lists it all; CLAUDE.md says how it's put together.
- `tests/run.py`: 34, all passing in the emulator. All six tracks race with 3 dropped frames at most.
- Room: 1.9 KB of RAM above the variables, of which the stack uses about 80 bytes.
- The user has played it: "much improved". Fixed since: smoke over the title, the countdown over the grid, slow rivals on FROSTBITE
  (`ai_turn` 0.90: they finish in 80-83 s, was 84-88; 72-75 was too fast), pickup messages that took the title's logo away,
  a pause menu, and rivals that take the shortcuts (`shortcut()` in `ai.c`) when the gate will be open.

## To check by playing
- **Later rounds** (2026-12-24): the user's best laps with a full car were 7.46, 12.16, 7.41, 11.66, 10.00 and 13.33 s, 9-25% quicker than the
  rivals'. From the second round rivals now gain power, corner speed and grip (`ROUND_*` in `ai.c`). NEON CROSS and CALDERA are the hardest
  against those times, FROSTBITE the easiest. Not played yet. The first round is as it was.
- **Levels**: `rival_tune()` in `ai.c`. EASY's rivals are a round behind NORMAL's, EXPERT's a round ahead, to a fourth step no one else meets.
- **Cashing in** pays 200 points a wrench (`CASH_TENS`), five at a time, or all at once with every upgrade. A win is 1000.
- **Difficulty.** Three rivals finish within 1 to 5 seconds of an AI-driven player's car. Can a person win track 1, and still win track 6 with
  upgrades? Rivals: `skill[]` in `ai.c`, `career_level()` in `career.c`. Prices and prizes: `upgrade_cost()`, `results_start()`.
- **Crashes.** `CRASH_SPEED` in `race.h` is how hard a head-on hit has to be. Too often, or never?
- **Ice** (FROSTBITE, grip 44) and oil (`slide()` in `items.c`): fun, or annoying?
- **Music and sound.** Made and balanced by numbers. Songs: `tools/songs.py`; engine: the levels in `engine.c`.

- **Fixed: a lap lost on FROSTBITE** (the user's find). A shortcut counted only within 26 px of one point beyond the gate; a car that
  joined the road wide of it wasn't followed any more, and crossed the line without a lap. `take_shortcut()` in `race.c`.

- **Fixed: pickups, oil and gates hidden** by boost pads and kerbs (the user's find): see `lying` in CLAUDE.md.

## To check on hardware
- That the music holds while a track loads, and while PCM samples play.
- Dropped frames: the emulator is close, not exact.
- That scores are still there after turning it off.

## Notes
- `src/sound.*` and `src/instruments.*` are gone (the old OPL2 engine and music); `tools/make_track.py` became `tools/racing_line.py`.
- Nothing reads these any more, but they're still here: `walls.bin`, `grass.bin` and `path.bin` in `tracks/track0N/`, and the old car, title
  and music files in `images/` and `music/DEMO.BIN`.
- Left on CheckList.md: nothing big.
