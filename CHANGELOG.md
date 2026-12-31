# Changes

The version of the library is what `jstretch_version()` answers; the pitch engine in the same file has a number of its own, `jpitch_version()`.

## 2.0.0

Programs built against 1.0 to 1.3 run with the new file unchanged. **They will sound different**: another version is another sound. If you keep rendered files in a cache, make the version part of the key.

**Length**

- A new sound engine in all modes.
- It computes more than the old one: 1.9 to 2.7 times the processor time of 1.3.0, in the drum mode 1.2 times (measured on a Mac with recordings of 1 and 4 minutes, ratios 0.8 to 1.5).

**Pitch of any sound**, new

- Up to an octave higher or lower, alone or together with another length: `cents`.
- Formants stay, go along or move by themselves: `formants`, `formant_cents`.
- In the program `jstretch`: `--pitch`, `--formant`.

**Work in an application**, new

- `progress`: a function that is told how far the work is.
- `threads`: at most so many threads. The result stays the same bit for bit.
- The threads of a call take the priority of the thread that made it.

**Notes of a voice**: `jpitch.h` 0.5.0 (0.1.0 in version 1.2.0)

- The list of notes of an editor: `jpitch_hand_new`, `jpitch_hand_curve`. Move, cut, join and draw notes; ways in and out, drift, vibrato, the small rest, a vibrato that was not sung.
- `jpitch_describe`, `jpitch_manner_of`, `jpitch_snap`.
- `jpitch_analyse_with`: progress, cancel, a limit of threads.
- The older functions are still there.

**Wrappers and the rest of the archive**

- All of this in C++, C#, Python and Swift. Python can cancel now, also with Ctrl+C.
- An exception in the progress function stops the work and comes out of the call.
- CMake: `add_subdirectory` and FetchContent besides `find_package`. A request for version 1.x is accepted.
- A new example, `pitch.c`; `tuner.c` works with the list of notes.
- New documents: embedding and reference.

`jstretch_options` has grown from 24 to 64 bytes. Older programs hand in their own size and are not affected. A program built with 2.0.0 that finds an older library gets `JSTRETCH_BAD_ARGUMENT` if it asks for something new.

## 1.3.0

- Ratios from 0.05 to 20, before 0.65 to 2.
- `jstretch_render_with`, `jstretch_detect_with`, `jstretch_options_init`: modes can be switched off for `auto` (`allow`), `drum_ring` says how strokes die away.
- A button to cancel: `jstretch_cancel_new`, `jstretch_cancel_now`, `jstretch_cancel_free`.
- A list of what was played by which mode.

## 1.2.0

- The pitch of a voice, note by note: `jpitch.h` 0.1.0, its wrappers, the program `jpitch`, the example `tuner.c`.
- All modes tuned anew. Processing takes 13 to 36 % longer than in 1.1.

## 1.1.0

- Windows and Linux besides macOS, with the same result bit for bit on every system.
- The sound differs from 1.0 only by rounding, on average 105 dB below the signal.

## 1.0.0

- The first version, macOS only.
