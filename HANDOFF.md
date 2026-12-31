# Handoff: 2026-12-25

## State
- Same controls as the other games (2026-12-30, for V2.2; the user approved it on hardware): Start pauses, with RESUME and TITLE SCREEN; B or Esc goes back, and on the title only points at QUIT, the last line; Start goes on whatever is chosen; View and Xbox do nothing. `gamepad_mapper` and `JOYSTICK.DAT` are gone (`src/gamepad_mapper.c` is no longer built). SDK 0.47. The manual has the new names.
- Then, 2026-12-31, for V2.2.1; the user has tried it and likes it: **A (or Enter) starts a race, leaves the results and chooses in the garage; Start only pauses**, and now
  in the countdown and the garage too. There Enter chooses, so P or Esc is the keyboard's pause. B or Esc comes back from the records.
- **2.2.1 is on `main`**, and so in the web player. SDK 0.47.
- **The GitHub release `V2.2` is out; `V2.2.1` is a draft** (2026-12-31), with the ROM and the manual. The manual's cover has the version.
- README.md lists what's in the game, CLAUDE.md says how it's put together. The manual is `docs/manual/`, 16 pages; the film in README.md is
  `docs/mega_racer.gif`.
- `tests/run.py`: 49, all passing in the emulator. All six tracks race with 3 dropped frames at most, and 1 at the hardest (`drs full expert 3`).
- Room: 0.86 KB of RAM (under the 1 KB CLAUDE.md asks for) above the variables, of which the stack uses about 80 bytes.
- The user has played it a good deal, to 10 wins in a career, and called it ready for release.

- **New in 2.1**: rules from the Atari 7800 version, which the user has played a lot. Oil never shuts the road; the race goes on after
  the flag until a press; all tracks are open; two hearts in reserve; and a round is six wins, not a time past CALDERA, where a career may start.
  And its garage: half the turbo, engine 5% a step, tyres that turn the car (85% of a rival's lock at first, 116% with all four), a gearbox
  that's felt off the line; 8% of pickups are DRS canisters, not 18%; a fourth slick.
  Its rivals too: they keep up with the garage, by a share for each track, and take the shortcuts at speed (`rival_steps()` and `CUT_HINT`
  in `ai.c`). The steps began as the Atari's, and are set by the user's races here on NORMAL with nothing
  from the garage: 0:44.33, 1:10.45, 0:43.21, 1:09.96, 0:57.00, 1:14.43. MEGA OVAL and NEON CROSS felt right to them, CALDERA probably, and DUST DEVIL
  they could only win with upgrades (second, at that time; left alone). On those the best rival comes home 0 to 1.7% behind a computer driver with
  the user's time. DOCKSIDE (6%) and FROSTBITE (1.3%) were too easy, and are now about level. With a full garage the user then won 22 races in a row:
  best 0:38.18, 0:59.11, 0:37.48, 0:56.68, 0:48.85, 1:02.55, with the best rival 3 to 6% behind. `keep_more` now brings that to about 1% on each
  track, give or take 1%. Then, on EXPERT, 12 wins before game over:
  harder, and DRS gets used more, coming from behind. Best races with everything since: 0:36.55, 0:59.11, 0:36.78, 0:55.13, 0:46.38, 0:59.70.
  And records are whole races won, not laps; DRS on the title shows them, and clears them.

- **New in 2.1.1**, from the feedback on 2.0 (GitHub issue 1): an arrow marked YOU is under the player's car on the grid until GO! goes; the
  high score text stays in its box; and the barriers are whole. FROSTBITE and CALDERA need three times the tiles that fit, and merging
  went by colour alone, so a white block of barrier turned to snow. Now `merge()` in `make_tracks.py` knows what a pixel shows.
  Walls and racing lines are the same as before.

## The user has decided
- The rivals are to be as hard to beat as the Atari 7800 version's.
- Rivals use the shortcuts. The pause menu is RESUME or TITLE SCREEN.
- EASY, NORMAL and EXPERT on the title. Wrenches can be cashed in for points.
- What lies on the road shows over boost pads, and no oil lies on one.

## To check by playing
Made since the user last said how it plays:
- **Every level and round**, now the rivals are tuned again: a level or a round is 9 steps of the garage.
- **Cashing in** pays 200 points a wrench (`CASH_TENS`); a win is 1000. Does it swamp the score?

## To check on hardware
Nobody has said that 2.0, 2.1 or 2.1.1 has run on a real Picocomputer.
- That the music holds while a track loads, and while PCM samples play.
- Dropped frames: the emulator is close, not exact.
- That scores are still there after turning it off.

## Bugs worth remembering
- **A lap lost after a shortcut**: it counted only within 26 px of one point beyond the gate, and a car that came out wide was no longer
  followed. The AI always aims at that point, so its races never showed it. Test: `join`.
- **Pickups, oil and gates hidden** by tiles of plane 1. Test: `lying`.
- **The picture jumped when the helicopter landed**, if a car had come by: the place was worked out again. Test: `landing`.
- **Messages over the title**: the race behind it is a real one, whose messages took the logo away (`hud_message()`).

## Notes
- **The save is version 2.** Version 1, from 2.0, had lap records: it's read, without those. See CLAUDE.md before changing `save_t`.
- A push that fails with HTTP 400 is too big for git's buffer: `git -c http.postBuffer=52428800 push`.
- `src/sound.*` and `src/instruments.*` are gone (the old OPL2 engine and music); `tools/make_track.py` became `tools/racing_line.py`.
- Nothing reads these any more, but they're still here: `walls.bin`, `grass.bin` and `path.bin` in `tracks/track0N/`, and the old car, title
  and music files in `images/` and `music/DEMO.BIN`.
- Music and sound were balanced by measurement (`tools/hear_music.py`; the levels in `engine.c`): the user's ear has the last word.
