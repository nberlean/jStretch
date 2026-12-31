<img src=".github/icon.png" width="112" alt="">

# jStretch 2.0.0

A library that changes the **length** and the **pitch** of recorded sound, one without the other. For programs that play, edit or export audio.

- **Any sound**, songs, voices, drums, single instruments: 20 times shorter to 20 times longer, up to an octave higher or lower: `jstretch.h`.
- **One voice, note by note**, as in a hand tuner: move, bend, cut and lengthen notes, hear the result at once: `jpitch.h`.

It works offline: the whole sound goes in, the finished result comes out. It is not made for an audio callback. Windows, macOS and Linux, Intel/AMD and ARM, 64 bit. One library file without dependencies, a plain C interface, wrappers for C++, C#, Python and Swift.

**[Download](../../releases/latest)** the archive with the compiled library for all systems. This repository holds the documentation, the headers, the wrappers and the examples; the source of the engine is not published.

Free of charge for any purpose, closed source. New versions and questions: [github.com/nberlean/jStretch](https://github.com/nberlean/jStretch), page: [fakom.art/en/jstretch](https://fakom.art/en/jstretch). [Русский](README.ru.md)

| Document | What is in it |
|---|---|
| [docs/embedding.en.md](docs/embedding.en.md) | Put it into an application, step by step: build systems, languages, what to ship, background thread, progress, cancel, cache |
| [docs/reference.en.md](docs/reference.en.md) | Every function, option and error of `jstretch.h` |
| [docs/pitch.en.md](docs/pitch.en.md) | The notes of a voice: `jpitch.h` |
| [CHANGELOG.md](CHANGELOG.md) | What has changed in which version |

## Try it without programming

```sh
bin/macos/jstretch song.wav longer.wav 1.25                    # a quarter longer, the same pitch
bin/macos/jstretch song.wav higher.wav 1 --pitch 3             # three semitones up, the same length
bin/macos/jpitch voice.wav tuned.wav --note all,to=nearest     # every note of a voice to the nearest semitone
```

Windows: `bin\windows-x64\jstretch.exe`, Linux: `bin/linux-x64/jstretch`. The programs read WAV, on macOS also every sound file the system can open. They write a new 32-bit float WAV and never overwrite a file. Without arguments they list their options.

The files are not signed with a paid certificate, so the system may stop them after a download. macOS: `xattr -dr com.apple.quarantine FOLDER`. Windows: properties of the ZIP, "Unblock", before unpacking.

`lib/<system>/selftest` renders 60 sounds and compares them with the known results.

## The first call

The **ratio is new length divided by old length**, 0.05 to 20. For a playback speed it is `1 / speed`; from 120 to 100 BPM it is `120 / 100`. For the pitch alone it is 1.

**C**

```c
int64_t n = jstretch_output_frames(frames, 1.25);              /* in, out: one pointer per channel; out has room for n frames */
jstretch_status s = jstretch_render(in, 2, frames, 1, 44100, 1.25, JSTRETCH_AUTO, out, n, 1, NULL);
if (s != JSTRETCH_OK) puts(jstretch_status_text(s));
```

**C++**

```cpp
jstretch::Options o;                                           // #include "jstretch.hpp"
o.semitones(3);                                                // leave it out and the pitch stays
std::vector<float> y = jstretch::stretch(x, 2, 44100, 1.25, o).samples;       // interleaved
```

**C#**

```csharp
var o = new JStretch.Options { Semitones = 3 };
var r = await Task.Run(() => JStretch.Engine.Stretch(x, 2, 44100, 1.25, o, token));
Use(r.Samples);
```

**Python**

```python
import jstretch, soundfile
x, rate = soundfile.read("song.wav", dtype="float32")
y, mode = jstretch.stretch(x, rate, 1.25, semitones=3)
soundfile.write("new.wav", y, rate, subtype="FLOAT")
```

**Swift**

```swift
let sound = try JStretch.read(url)                             // import JStretchKit
let result = try await JStretch.stretched(sound, ratio: 1.25, options: .pitch(semitones: 3))
try JStretch.write(result.sound, to: newURL)
```

Rust, Go, Java and Delphi: [docs/embedding.en.md](docs/embedding.en.md#other-languages).

## What is in the archive

| Folder | What it is |
|---|---|
| `include/` | `jstretch.h`, `jpitch.h` for C and every language that can call C; `jstretch.hpp`, `jpitch.hpp` for C++11 and newer |
| `lib/` | The library: `windows-x64`, `windows-arm64`, `linux-x64`, `linux-arm64`, `macos` (both processors in one file, dynamic and static) |
| `bin/` | The programs `jstretch` and `jpitch` for the same systems |
| `cmake/` | `find_package(jstretch)`, `add_subdirectory`, FetchContent |
| `csharp/`, `python/`, `swift/` | Wrappers: two files for C#, two for Python, a package for Swift |
| `examples/` | C, C++, pitch with progress and cancel, a small hand tuner |
| `docs/` | The documents above |

## Modes

The engine treats kinds of sound differently. `auto`, the normal choice, listens and chooses; in a long recording the choice may change along the way.

| Mode | For |
|---|---|
| `universal` | Songs and everything mixed |
| `solo` | One voice or one melody instrument, without drums |
| `drums` | Drums and percussion |
| `tonal` | Pads, chords, bass |

You can name a mode, or tell `auto` which ones it may take: `--without drums`, in code `allow`.

## Options

| | Program | C | C++ | C# | Python | Swift |
|---|---|---|---|---|---|---|
| Pitch | `--pitch 3` | `cents = 300` | `semitones(3)` | `Semitones = 3` | `semitones=3` | `semitones = 3` |
| Formants | `--formant keep` | `formants` | `formants` | `Formants` | `formants="keep"` | `formants = .keep` |
| Mode | `--mode solo` | `mode` | `mode` | `Mode` | `mode="solo"` | `mode = .solo` |
| Never the drum mode | `--without drums` | `allow` | `without({Mode::drums})` | `Allow` | `without="drums"` | `.without(.drums)` |
| How drums die away | `--ring 0.5` | `drum_ring` | `drumRing` | `DrumRing` | `drum_ring=0.5` | `drumRing = 0.5` |
| Fewer threads | `--threads 2` | `threads` | `threads` | `Threads` | `threads=2` | `threads = 2` |
| Progress | | `progress` | `progress` | `Progress` | `progress=f` | `progress: f` |
| Cancel | Ctrl+C | `cancel` | `cancel` | `CancellationToken` | `cancel=`, Ctrl+C | cancel the task |

**Formants** are the colour of a voice, the size of its throat. Normally they stay where they are when the pitch moves, so a raised voice does not turn into a cartoon; only drums alone go along with the pitch. `keep` holds them always, `move` lets them go along as on a tape, a number of cents moves them by themselves.

**Drums** normally die away as fast as they were recorded, so slower music has more air between the strokes. `drum_ring` goes from 1 (that) to 0 (the ringing is drawn out with the music).

## Good to know

- A call holds its thread until it is done and by default uses every core. Make it from a background thread.
- The same input gives the same output, bit for bit, on every system and processor, with any number of threads.
- 1 or 2 channels, 8 to 192 kHz, up to 200 million frames; the result up to 400 million.
- **Peaks may rise by some dB**, so a loud song may go above 1.0. Turn the whole result down before you write 16 or 24 bits, AAC or MP3.
- At ratio 1 with pitch and formants in place the result is the source.
- Errors are codes with a text. The library prints nothing and throws nothing across the C interface.
- Another version of the library is another sound. If you cache results, make the version part of the key.

## Speed and memory

Measured on a Mac with an M4 Max (12 fast and 4 economical cores), stereo, 44.1 kHz, while the computer was also doing other work:

| | A clip of 30 s | A song of 3 minutes |
|---|---|---|
| Ratio 1.5, all cores | 0.4 s | 2.1-2.3 s |
| Memory besides the source and the result | about 200 MB (Intel library 250 MB) | up to 410 MB (Intel library 500 MB) |

The clip takes about 3 s of processor time in all, which is what a single thread would need. Ratio 1.25 needs 0.9 of the work of ratio 1.5, ratio 0.8 half of it, three semitones up at the same length two thirds. Speed on other computers has not been measured.

## Requirements and what was checked

| System | Needs | Self-test, 60 of 60 |
|---|---|---|
| macOS, Apple Silicon | macOS 12 | passed |
| macOS, Intel | macOS 12 | passed under Rosetta; not run on a real Intel Mac |
| Linux ARM64 | glibc 2.17 | passed in a virtual machine, glibc 2.31 and 2.41 |
| Linux x64 | glibc 2.17, SSE4.2 | passed in the same machine through Rosetta |
| Windows x64 | Windows 10, SSE4.2 | passed in Wine 11; not run on a real Windows |
| Windows ARM64 | Windows 10 | **built, but never run** |

Besides the self-test, 48 renders of recordings, some of the length alone, some with pitch and formants in the same call, agree bit for bit on all of these systems but Windows ARM64. C#, Python and Swift were run on a Mac. Not supported: 32 bit, Linux with musl (Alpine), iOS, Android, WebAssembly.

## Quality

The author compared earlier versions blind with a leading commercial algorithm and preferred jStretch more often than not on full songs; the sound of 2.0.0 itself has not been compared blind yet.

## Licence

You may use jStretch for any purpose and put it into any program, free or paid, without asking and without paying. Include `LICENSE.txt` with your program and name jStretch where you name other people's work; the exact terms are in [LICENSE.txt](LICENSE.txt), the small parts of the compilers inside the Windows and Linux files in [THIRD-PARTY.txt](THIRD-PARTY.txt).

## New in 2.0.0

- A new sound engine. It needs more computing time than 1.3.0.
- Pitch-shifting of any sound, with formants, also together with another length.
- Progress, a limit of threads, and threads that take the priority of the caller.
- The pitch engine works with the list of notes of an editor: cut, join, ways between notes, vibrato.
- Programs built against 1.0 to 1.3 run with the new file unchanged, but they sound different.

All versions: [CHANGELOG.md](CHANGELOG.md).
