# RP Mega Racer

A high-performance, top-down arcade racing game for the [**RP6502 PicoComputer**](https://picocomputer.github.io/), heavily inspired by Atari's classic *Super Sprint* and the *Micro Machines* series.

<!-- rp6502
preset: llvm-mos/Release
publish: RPMegaRacer.zip
frames: 120
-->
[![RP Mega Racer: the title, six tracks, a shortcut, a crash and the garage](docs/mega_racer.gif)](https://jasonfrowe.github.io/RPMegaRacer/RPMegaRacer/)

[Play it in your browser](https://jasonfrowe.github.io/RPMegaRacer/RPMegaRacer/). On each push to `main`, `.github/workflows/web.yml` builds the game and publishes this web player to GitHub Pages.

📖 **[Read the 16-page manual (5"×7" PDF)](docs/manual/RP_Mega_Racer_Manual_5x7.pdf)**

## About

**RP Mega Racer** pushes the limits of the RP6502, utilizing its unique multi-core architecture to deliver a smooth 60 FPS racing experience. Featuring hardware-accelerated affine (rotating) sprites, multi-plane scrolling backgrounds, and a unique hybrid audio engine, it brings 16-bit arcade vibes to the 8-bit 6502 world.

## Features

- **Six Tracks**: a park, a desert, a harbour, ice, a neon city with a crossing, and a volcano, each with its own look and its own music. All are open from the start. Win to go on to the next; after the last they come round again. Your rivals keep up with your garage. Every six wins make them faster even if your car isn't, and there's more oil.
- **Pickups**: wrenches to spend, coins for points, canisters that fill your DRS.
- **The Garage**: between races, spend wrenches on the engine, gearbox, tyres and turbo, or cash them in for points.
- **Three Levels**: EASY, NORMAL and EXPERT, chosen on the title. Easy pays half the points for a finish, expert double.
- **Hazards**: oil slicks that always leave a way past, a wandering tornado, and gates that open and shut across a shortcut. Rivals take it too, when they can.
- **Boost Pads**: any car that crosses one gets the push, rivals too.
- **Crashes**: go into a wall head on at full speed and the car blows up. A helicopter carries you back to the road.
- **DRS (Drag Reduction System)**: extra power for passing. It charges slowly anywhere behind the leader, and quickly when you're close behind the car ahead.
- **Two Hearts in Reserve**: losing a race costs one, and with none left, the race is your last. High scores and track records are saved. A record is a whole race, and a win. DRS on the title shows them, and from there DRS clears the records, if you say so.
- **Arcade Handling**: the car grips and drifts, slides along walls instead of sticking to them, and nudges rivals instead of pinballing.
- **Racing Line AI**: three rivals who take their own lanes, pass on whichever side is open, and race you closely without cheating much: rubber banding is about 10% of engine power at most.
- **Three Sound Devices at Once**: ten tunes on the OPL2, engines, tyres and effects on the PSG, and sampled crashes, helicopter and crowd through PCM.
- **60 FPS** on the 8 MHz 6502: 320x240 in three planes, with cars and scenery passing under bridges and gantries.

## Controls

The game takes a keyboard or a USB gamepad.

| Action | Keyboard | Gamepad |
| :--- | :--- | :--- |
| **Steer** | Left / Right, A / D | D-pad, left stick (proportional) |
| **Gas** | Space, Z, Up, W | A, R2, d-pad up |
| **Brake / Reverse** | X, Down, S | B, L2, d-pad down |
| **DRS** | C, Left Shift | X |
| **Rescue** | R | Y |
| **Pause** | Enter, P, Esc (in the garage: P, Esc) | Start |
| **Menus** | Enter or Space chooses, Esc goes back | A chooses, B goes back |

### DRS (Drag Reduction System)
The bar under the lap counter charges while you're behind the leader: slowly on your own, and fast when you're **IN RANGE** (close behind the car ahead). When it flashes **READY**, press DRS for a 2.5 second boost.

### Rescue
Stuck? Press Rescue, and the helicopter puts you back on the racing line, clear of other cars.

### Pause
Start pauses, in a race, during its countdown and in the garage, with a choice of RESUME or TITLE SCREEN: A (or Enter) chooses, B (or Esc) and Start resume. Started from a launcher, such as the [Arcade](https://github.com/jasonfrowe/RP6502_Arcade), the title's menu also has QUIT, which goes back to it.

## Adding New Tracks

See [MakeTrack.md](MakeTrack.md): a track is a few lines in `tools/track_specs.py`.

## Building the Game

The project uses the [RP6502 SDK](https://picocomputer.github.io/sdk.html) (from the [rp6502-sdk template](https://github.com/picocomputer/rp6502-sdk)) with llvm-mos.

### Requirements

- llvm-mos for RP6502 (the SDK installs it in `~/.rp6502/llvm-mos`)
- CMake 3.28+, and Make or Ninja
- Python 3. To change a track or a picture you also need Pillow and NumPy in the project's `.venv` (`python3 -m venv .venv && .venv/bin/pip install -r requirements.txt`). What the tools make is committed, so a plain build needs neither.

### Build and Run

```bash
cmake --preset llvm-mos/Release
cmake --build --preset llvm-mos/Release
build/llvm-mos/release/RPMegaRacer/rp6502-emu build/llvm-mos/release/RPMegaRacer/RPMegaRacer.rp6502
```

This builds `RPMegaRacer.rp6502` (the game, with every asset inside it) and the web player, all under `build/llvm-mos/release/`, with the emulator beside the game. In VS Code, the RP6502-EMU, RP6502-PICO and RP6502-WEB launch entries run it in the emulator, on a Picocomputer, or in a browser. Update the SDK tools with `cmake -P tools/rp6502.cmake`.

### Testing

- `python3 tests/run.py` runs every test in the emulator, in about a minute.
- `tools/simrace.sh <track> [drs]` races all four cars on autopilot in the headless emulator and prints each lap, each finish (with wall and car contacts, AI reversals and rescues), and any dropped frames. With `drs`, the player's car uses DRS.
- `tools/wallskim.c` runs the car physics natively and drives along every wall of a track, leaning slightly into it, and reports how much speed the cars keep. Build and run it with `cc -O1 -Isrc -o build/wallskim tools/wallskim.c src/car.c src/trig.c && build/wallskim tracks/built/track1.bin 4`.
- `tools/playtest.py race --track N --out DIR` plays a race with screenshots. `tools/playtest.py my_script.txt` runs your own emulator script, with `{symbol}` filled in from the build.

## Technical Details

- **CPU**: 65C02 at 8 MHz (llvm-mos)
- **Resolution**: 320x240; 256-colour tiles, 16-colour scenery and sprites, RGB555 cars
- **Physics**: positions in 1/256 px, velocities in 1/256 px per frame. Grip removes part of the sideways slide each frame. Cars move one axis at a time, at most one wall cell per step, against an 8-point circle.
- **Memory**: the XRAM layout is one struct in `src/xram.h`, checked by the build with `rp6502_align()`.

## Credits

- **Development**: Jason F. Rowe
- **Hardware**: RP6502 PicoComputer by Picocomputer.
- **Inspiration**: Atari Super Sprint, Micro Machines (NES).

## License

This project is licensed under the GNU General Public License - see the LICENSE file for details.