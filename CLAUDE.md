# RP Mega Racer: a top-down racer for the Picocomputer 6502 (llvm-mos, C)

HANDOFF.md has the current state. The sister games `../RP_CosmicArc_II` (music, sound, saves, tests) and `../MegaGammaForce` are the
models for how things are done here.

## Build / run
- `cmake --preset llvm-mos/Release`, then `cmake --build --preset llvm-mos/Release -j8` → `build/llvm-mos/release/RPMegaRacer/`
  (`.rp6502`, `.elf`, `.sym`, `rp6502-emu`). llvm-mos is in `~/.rp6502/llvm-mos/bin`. New sources go in `target_sources` in CMakeLists.txt.
- Update the SDK with `cmake -P tools/rp6502.cmake`.
- **The `.sav` beside the ROM is the player's own scores.** Give every emulator run its own `--save-file`.
- A push to `main` publishes the web player. Commit, push and merge only when the user says so.
- Hardware and OS docs: https://picocomputer.github.io/

## Test
- `python3 tests/run.py [names] [--out DIR]`: about a minute. All must pass before a commit. It races all six tracks with the AI driving, and
  plays through crashes, pickups, the gate, the garage, credits and scores. Look at the pictures too.
- A new feature or a fixed bug gets a test there. **`CAR` and `CAREER` in run.py are byte offsets into `Racer` and `career_t`**: change
  a struct, change them.
- Runs stop on CPU time, not the clock: a busy computer stretches a 13 s race to 50 s.
- `tools/simrace.sh TRACK [drs] [full] [easy|expert] [ROUND]` for one race (full: every upgrade; ROUND 1 is after six wins). To judge the
  rivals use `drs full`: rubber banding slows them when the player's car trails; `python3 tools/playtest.py race --track N --out DIR` for a look; `tools/wallskim.c` drives
  along the walls natively (it scores low on NEON CROSS, whose walls stop at the crossing).

## Time and memory
- 60 frames a second, with little to spare: `lag_frames` counts the misses. What costs is multiplying and `path_*[]` lookups for every car. So
  the AI drives two cars a frame, `progress` is kept rather than worked out, places are ranked every 4th frame, and distances use a table of squares.
- RAM is nearly full: `llvm-nm …/RPMegaRacer.elf | grep heap_start` says where it ends, and the stack has the rest up to
  $FF00. It uses about 80 bytes; keep 1 KB. All code is `-Oz`. The linker copies small functions into
  `race_step`: `NOINLINE` stops it. No `printf`: it's 4 KB (`log.c`).
- XRAM is one struct, `src/xram.h`.

## How it fits together
- `main.c`: the loop, and what follows what. Each frame commits sprites in vblank first, then sound, input, the game, and prepares the next.
- `race.c` the rules, `ai.c` the rivals, `car.c` the physics, `items.c` what's on the road, `career.c` credits, upgrades and the save,
  `screens.c` the screens of text, `hud.c` text and the strip, `gfx.c` planes and sprite slots, `track.c` loading.
- Planes: 0 the track, with shadows and cars; 1 more track tiles, with what lies on the road; 2 what cars go under, or text, with the rest of the sprites.
- **What lies on the road is drawn under plane 1's tiles.** `make_tracks.py` gives plane 0 the tiles it may lie on, and `covered()` in `items.c`
  turns down the few places left. The test is `lying`.
- The title is a real race with the AI in every car, behind the logo. `sfx_quiet` keeps it silent.
- Save: `SAVE:megaracer.dat`, written as `.new` and renamed. The user has records in one: raise `VERSION` when `save_t`
  changes, and convert the old. `reached` and `level` share a byte; only 2.0 used `reached`, and it must stay 1 to 6.

## Sound
- OPL2: music only, all nine channels, streamed from `music/*.vgm`. PSG 0-3: engines and tyres (`engine.c`). PSG 4-7: effects (`sfx.c`). PCM:
  crash, helicopter, crowd, one at a time.
- A held PSG note's volume is its decay level: 0 is loud, 15 silent.
- Songs are `tools/songs.py`, made by `gen_music.py`, measured by `hear_music.py`. Effects are `gen_sfx.py`.

## Made by tools, and committed
- `tracks/built/` (`make_tracks.py`; MakeTrack.md), `images/{cars,sprites,title}.bin` and `src/gen/sprites.h` (`gen_sprites.py`), `music/`
  and `src/gen/sfx_ids.h`. Run them with `.venv/bin/python`. Edit the tool, not the file.

- The manual: the text is `docs/manual/manual.html`; `tools/make_manual.py` takes its pictures from the built game and prints the PDF (Chrome). It
  states points, prices and keys: keep it, README.md and `src/help.txt` in step with the game.
- `docs/mega_racer.gif`, in README.md and for Discord (under 10 MB): `tools/make_gif.py` films it from the built game.

## Style
- Comments say why, briefly. Follow the code around them.
