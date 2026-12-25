# Handoff: 2026-12-24

## State
- **2.0 is on `main`**, and so in the web player. `winner`, the branch it was made on, is level with it. SDK 0.46.
- **The GitHub release `V2.0` is out**, published by the user 2026-12-24, with the ROM and the manual. What comes next is a new version.
- README.md lists what's in the game, CLAUDE.md says how it's put together. The manual is `docs/manual/`, 16 pages; the film in README.md is
  `docs/mega_racer.gif`.
- `tests/run.py`: 37, all passing in the emulator. All six tracks race with 3 dropped frames at most.
- Room: 1.6 KB of RAM above the variables, of which the stack uses about 80 bytes.
- The user has played it a good deal, to 10 wins in a career, and called it ready for release.

- **Since 2.0, not released**: rules from the Atari 7800 version, which the user has played a lot. Oil never shuts the road; the race goes on after
  the flag until a press; all tracks are open; two hearts in reserve; and a round is six wins, not a time past CALDERA, where a career may start.
  Still to bring over: the garage's new balance (half the turbo, engine 5% a step, tyres that turn, a stronger gearbox), fewer DRS canisters, a
  fourth slick, rivals that keep up with the garage, and records that are whole races won, with a way to clear them. Setting the rivals needs
  the user's race times here, on NORMAL with nothing from the garage. That code is in `~/Software/Atari7800/Mega_Racer_7800`.

## The user has decided
- Rivals on FROSTBITE finish at about 80 s in the first round (`ai_turn` 0.90). 84-88 was too slow, 72-75 too fast.
- Rivals use the shortcuts. The pause menu is RESUME or QUIT TO MENU.
- EASY, NORMAL and EXPERT on the title. Wrenches can be cashed in for points.
- What lies on the road shows over boost pads, and no oil lies on one.

## To check by playing
Made since the user last said how it plays:
- **Later rounds.** The user's best laps with a full car were 7.46, 12.16, 7.41, 11.66, 10.00 and 13.33 s, 9-25% quicker than the rivals'. From
  the second round rivals now gain power, corner speed and grip (`ROUND_*` in `ai.c`). NEON CROSS and CALDERA should be the hardest, FROSTBITE
  the easiest.
- **Levels** (`rival_tune()` in `ai.c`): EASY's rivals are a round behind NORMAL's, EXPERT's a round ahead. Is FROSTBITE on EXPERT too fast?
- **Cashing in** pays 200 points a wrench (`CASH_TENS`); a win is 1000. Does it swamp the score?

## To check on hardware
Nobody has said that 2.0 has run on a real Picocomputer.
- That the music holds while a track loads, and while PCM samples play.
- Dropped frames: the emulator is close, not exact.
- That scores are still there after turning it off.

## Bugs worth remembering
- **A lap lost after a shortcut**: it counted only within 26 px of one point beyond the gate, and a car that came out wide was no longer
  followed. The AI always aims at that point, so its races never showed it. Test: `join`.
- **Pickups, oil and gates hidden** by tiles of plane 1. Test: `lying`.
- **Messages over the title**: the race behind it is a real one, whose messages took the logo away (`hud_message()`).

## Notes
- **The save is version 1**, and the user has records in it. See CLAUDE.md before changing `save_t`.
- A push that fails with HTTP 400 is too big for git's buffer: `git -c http.postBuffer=52428800 push`.
- `src/sound.*` and `src/instruments.*` are gone (the old OPL2 engine and music); `tools/make_track.py` became `tools/racing_line.py`.
- Nothing reads these any more, but they're still here: `walls.bin`, `grass.bin` and `path.bin` in `tracks/track0N/`, and the old car, title
  and music files in `images/` and `music/DEMO.BIN`.
- Music and sound were balanced by measurement (`tools/hear_music.py`; the levels in `engine.c`): the user's ear has the last word.
