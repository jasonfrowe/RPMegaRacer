# How to make a track

A track is an entry in `TRACKS` in `tools/track_specs.py`: a shape and a theme. `tools/make_tracks.py` draws it, and works
out its walls, slow ground and racing line. It needs the project's `.venv` (`requirements.txt`).

1. **Write the entry.** `line` is a list of points, in pixels, that the middle of the road goes through in race order, on a
   canvas of 512 x 384. The first is on the start line, on a straight. `width` is the road's. The top of `track_specs.py` explains the rest:
   boost pads, oil, a tornado, footbridges, a gate with its shortcut.
   - Leave 20 px or more between two stretches of road, or their walls run together.
   - The gate's rect starts at a multiple of 16 across and 2 down, is 32 x 8, and has to close the lane from side to side.
2. **Pick a theme**, or add one to `THEMES`: its colours, its scenery (`tools/scenery.py`), its `grip` (120 is full; ice is 44).
3. **Draw it**, with pictures: `.venv/bin/python tools/make_tracks.py --png DIR 4` for track 4. The second picture is the racing line, red
   where it's slow, with the room on either side in blue. The tool says how many tiles it merged: curves cost the most.
4. **A new number** also needs `NUM_TRACKS` in `src/track.h`, its name in `track_names` in `src/screens.c`, a song in `songs` in
   `src/main.c`, and the `foreach` in `CMakeLists.txt`. The save holds a lap record a track: raise `VERSION` in `src/career.c`.
5. **Race it**: `tools/simrace.sh 4` and `tools/simrace.sh 4 drs`. No rescues or crashes, and 3 dropped frames at most.
   Then `python3 tests/run.py`.

## The first three

MEGA OVAL, DUST DEVIL and DOCKSIDE take their road from the maps drawn in Aseprite, in `tracks/track01` to `track03`: `layout` names
the folder. Only the shape is used (`map.bin`, `collision.bin`, `properties.bin`, `waypoints.json`); the look is the theme's. To change
one, edit the map, export it with `tools/export_map.lua`, run `tools/process_track.py`, then `make_tracks.py`. The `walls.bin`,
`grass.bin` and `path.bin` in those folders are the old game's, and nothing reads them now.
