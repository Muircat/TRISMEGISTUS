# Azoth

A pitch editor for vocals, for FL Studio on Windows (VST3). It splits a vocal into notes that you can drag back into tune, bend, stretch and flatten.

## Install

1. Run `Azoth-Setup.exe`. Windows may warn you because it isn't code-signed: choose **More info**, then **Run anyway**.
2. In FL Studio, open **Options > Manage plugins** and choose **Find installed plugins**.
3. Add **Azoth** to the mixer track your vocal plays on.

## Use it

1. Press **Record**, then play the song in FL Studio. Stop it when the vocal is done. You can also drop a file onto the window.
2. Choose the song's key and scale.
3. Press **Correct** to fix every note, or drag notes yourself.
4. Play the song. The corrected vocal replaces the original on that track, in time.

Everything is saved inside the FL Studio project. **Drag to FL** gives you a finished audio clip for the playlist.

| Control | What it does |
|---|---|
| Pull to scale | How far notes move towards the scale |
| Drift | Slow wandering within a note |
| Vibrato | More, less or none |
| Throat | A bigger or smaller voice at the same pitch |
| Loudness | Volume of the chosen notes |

Sliders change the selected notes, or all of them if none are selected.

Shift while dragging makes fine moves. Alt turns snapping on or off. Ctrl and the wheel zooms. Notes are numbered as in FL Studio, where middle C is C5.

## Limits

- One voice or instrument at a time, not chords.
- Changes of a few semitones sound most natural.
- Heavy echo or background noise makes notes harder to find, so correct the dry vocal.

## Build it

Needs CMake 3.22 and Visual Studio 2022.

```
cmake -S . -B build
cmake --build build --config Release --target Azoth_VST3
```

The sound engine is in `src/Engine.cpp`. `tests/` holds the accuracy tests and a mock music program. See `CREDITS.md` for the photographs, font and licences.
