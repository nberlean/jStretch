# Reference of `jstretch.h`

[Русский](reference.ru.md) · [Front page](../README.md) · [Embedding](embedding.en.md) · [The notes of a voice, `jpitch.h`](pitch.en.md)

[Functions](#functions) · [Options](#jstretch_options) · [Passages](#jstretch_passage) · [Modes](#modes) · [Status codes](#status-codes) · [Limits](#limits) · [Threads](#threads) · [Compatibility](#compatibility) · [Wrappers](#wrappers) · [The program `jstretch`](#the-program-jstretch)

Sound is 32-bit float. A **frame** is one sample of every channel. A **stride** is the distance from one sample of a channel to the next one of the same channel, counted in floats: 1 if every channel has a buffer of its own, the number of channels if they are interleaved.

## Functions

### jstretch_version

```c
const char* jstretch_version(void);
```

`"2.0.0"`. The string belongs to the library.

### jstretch_status_text

```c
const char* jstretch_status_text(jstretch_status status);
```

A short English sentence for a status. Never null, also not for unknown numbers.

### jstretch_output_frames

```c
int64_t jstretch_output_frames(int64_t frames, double ratio);
```

How many frames the result has: `frames × ratio`, rounded. 0 if the arguments are outside the limits, or if less than half a frame is left. The output buffer has to have exactly this length.

### jstretch_render_with

```c
jstretch_status jstretch_render_with(const float* const* input, int32_t channels, int64_t frames, int32_t input_stride,
                                     double sample_rate, double ratio, const jstretch_options* options,
                                     float* const* output, int64_t output_frames, int32_t output_stride,
                                     jstretch_mode* used, jstretch_passage* passages, int64_t* count);
```

Takes a whole sound and makes the whole result. Returns when everything is done.

| Argument | Meaning |
|---|---|
| `input` | One pointer per channel to its first sample. Interleaved stereo in `x`: `{x, x + 1}` and stride 2 |
| `channels` | 1 or 2 |
| `frames` | Length of the source |
| `input_stride` | See above, at least 1 |
| `sample_rate` | Hz |
| `ratio` | New length / old length. For a playback speed `1 / speed`. For the pitch alone 1 |
| `options` | Null: the normal options |
| `output` | One pointer per channel. The buffers must not overlap the source |
| `output_frames` | Exactly `jstretch_output_frames(frames, ratio)` |
| `output_stride` | As `input_stride`; the two may differ |
| `used` | May be null. The mode that was taken; for `auto` the one that covers most of the sound |
| `passages`, `count` | Both may be null. Before the call `*count` says how many passages there is room for, afterwards how many there are. What does not fit is left out. One passage per second of the source and one more is always room enough |

At ratio 1 with pitch and formants in place the source is copied. The result may be louder than 1.0.

### jstretch_render

```c
jstretch_status jstretch_render(const float* const* input, int32_t channels, int64_t frames, int32_t input_stride,
                                double sample_rate, double ratio, jstretch_mode mode,
                                float* const* output, int64_t output_frames, int32_t output_stride, jstretch_mode* used);
```

The same with the normal options and a mode: only the length changes.

### jstretch_detect_with

```c
jstretch_status jstretch_detect_with(const float* const* input, int32_t channels, int64_t frames, int32_t input_stride,
                                     double sample_rate, double ratio, const jstretch_options* options,
                                     jstretch_mode* mode, float* share);
```

Only listens: which of the allowed modes `auto` would take at this ratio and pitch. `options->mode` is not looked at, `options->progress` is not called. `share`, if not null, has room for four numbers from 0 to 1: how much the sound is `universal`, `solo`, `drums`, `tonal`, also for modes that are not allowed. `mode` may be null.

### jstretch_detect

```c
jstretch_status jstretch_detect(const float* const* input, int32_t channels, int64_t frames, int32_t input_stride,
                                double sample_rate, jstretch_mode* mode, float* share);
```

The same with all modes allowed and without a ratio.

### jstretch_options_init

```c
void jstretch_options_init(jstretch_options* options, uint32_t size);
```

Writes the normal options. `size` is `sizeof(jstretch_options)` of your program. Always begin with this call, then change what you want.

### jstretch_cancel_new, jstretch_cancel_now, jstretch_cancel_free

```c
jstretch_cancel* jstretch_cancel_new(void);
void jstretch_cancel_now(jstretch_cancel* cancel);
void jstretch_cancel_free(jstretch_cancel* cancel);
```

The button Cancel. Make one, hand it over in `options.cancel`, press it with `jstretch_cancel_now` from any thread, as often as you like. The call ends within a fraction of a second with `JSTRETCH_CANCELLED`.

- Once pressed it stays pressed. Take a new one for the next sound.
- One button may serve several calls, also `jpitch_analyse_with`.
- Free it when all calls that were given it have returned.
- `jstretch_cancel_new` gives null if there is no memory. The other two do nothing with null.

## jstretch_options

| Field | Offset | Type | Normal | Meaning |
|---|---|---|---|---|
| `size` | 0 | `uint32_t` | 64 | Bytes, written by `jstretch_options_init` |
| `mode` | 4 | `int32_t` | `JSTRETCH_AUTO` | A mode |
| `allow` | 8 | `uint32_t` | `JSTRETCH_ALLOW_ALL` | Which modes `auto` may take. Not looked at if `mode` names one |
| `drum_ring` | 12 | `float` | 1 | 0 to 1, how strokes die away, in every mode |
| `cancel` | 16 | pointer | null | The button Cancel |
| `cents` | 24 | `double` | 0 | How far the pitch moves, -1200 to 1200; 100 = a semitone |
| `formant_cents` | 32 | `double` | 0 | -1200 to 1200, only used with `JSTRETCH_FORMANTS_CENTS` |
| `formants` | 40 | `int32_t` | `JSTRETCH_FORMANTS_AUTO` | Where the formants go |
| `threads` | 44 | `int32_t` | 0 | At most so many, the calling one included; 0 = one for every core, at most 64 |
| `progress` | 48 | function | null | Is told how far the work is |
| `user` | 56 | pointer | null | Handed to `progress` |

The structure has 64 bytes. The fields from `cents` on are new in 2.0.0.

**`allow`.** `JSTRETCH_ALLOW_UNIVERSAL` 1, `JSTRETCH_ALLOW_SOLO` 2, `JSTRETCH_ALLOW_DRUMS` 4, `JSTRETCH_ALLOW_TONAL` 8, added up. `JSTRETCH_ALLOW_ALL` also holds the modes that later versions bring. All but drums: `JSTRETCH_ALLOW_ALL & ~JSTRETCH_ALLOW_DRUMS`. A mode that is not allowed is not used anywhere, not even for a few seconds; `auto` takes the best of the others.

**`drum_ring`.** At 1 a stroke dies away as fast as it was recorded, so slower music has more air between the strokes. At 0 the ringing is drawn out or shortened with the music. Between them it is a mixture. The strokes themselves stay as sharp.

**`formants`.** The formants are the colour of a voice or an instrument.

| Constant | | What happens |
|---|---|---|
| `JSTRETCH_FORMANTS_AUTO` | 0 | They stay; only drums alone go along with the pitch, as on a sampler |
| `JSTRETCH_FORMANTS_KEEP` | 1 | They stay |
| `JSTRETCH_FORMANTS_MOVE` | 2 | They go along with the pitch, as on a tape |
| `JSTRETCH_FORMANTS_CENTS` | 3 | They move by `formant_cents`, also when the pitch stays. Up is a smaller throat, down a larger one |

**`progress`**, `void (*)(void* user, double done)`: called now and then by the thread that made the call, with a number from 0 to 1 that never falls. The last call after a finished render says 1. It has to return quickly and must not throw. The steps are not even in time: use the number for a bar, not for a clock.

## jstretch_passage

What was played where. The passages follow one another and cover the whole source.

| Field | Offset | Type | Meaning |
|---|---|---|---|
| `from`, `to` | 0, 8 | `int64_t` | Frames of the source |
| `mode` | 16 | `int32_t` | A mode, never `auto` |
| `zero` | 20 | `int32_t` | Kept free |

## Modes

| Constant | | For |
|---|---|---|
| `JSTRETCH_AUTO` | 0 | Listens and chooses; in a long recording the choice may change along the way |
| `JSTRETCH_UNIVERSAL` | 1 | Whole songs and everything mixed |
| `JSTRETCH_SOLO` | 2 | One voice or one melody instrument, without drums |
| `JSTRETCH_DRUMS` | 3 | Drums and percussion |
| `JSTRETCH_TONAL` | 4 | Pads, chords, bass |

## Status codes

| Code | | Causes |
|---|---|---|
| `JSTRETCH_OK` | 0 | |
| `JSTRETCH_BAD_ARGUMENT` | 1 | A null pointer; a stride below 1; an unknown mode; `output_frames` is not `jstretch_output_frames(frames, ratio)`; `jstretch_options_init` was not called; `drum_ring`, `cents`, `formant_cents`, `formants` or `threads` outside the limits; `passages` without `count` |
| `JSTRETCH_BAD_FORMAT` | 2 | Channels, sample rate or length outside the limits |
| `JSTRETCH_BAD_RATIO` | 3 | The ratio is outside 0.05 to 20, or the result would be too long |
| `JSTRETCH_BAD_SAMPLE` | 4 | The source holds NaN or infinity |
| `JSTRETCH_NO_MEMORY` | 5 | Not enough memory |
| `JSTRETCH_FAILED` | 6 | An error inside the engine. Please report it with the sound and the settings |
| `JSTRETCH_NOTHING_ALLOWED` | 7 | `auto` has no mode to take: `allow` is empty |
| `JSTRETCH_CANCELLED` | 8 | The button was pressed |

After anything but `JSTRETCH_OK` the output is not valid.

## Limits

| Constant | Value | |
|---|---|---|
| `JSTRETCH_MIN_RATIO`, `JSTRETCH_MAX_RATIO` | 0.05, 20 | New length / old length |
| `JSTRETCH_MIN_RATE`, `JSTRETCH_MAX_RATE` | 8000, 192000 | Hz |
| `JSTRETCH_MAX_CHANNELS` | 2 | |
| `JSTRETCH_MAX_FRAMES` | 200000000 | Of the source: 75 minutes at 44.1 kHz |
| `JSTRETCH_MAX_CENTS` | 1200 | Pitch and formants, up and down |

The result may have 400 million frames. A higher pitch is made from a longer sound, so with `cents` above 0 the limit holds for `frames × ratio × 2^(cents / 1200)`.

## Threads

- Every function may be called from any thread, except from an audio callback.
- Several calls may run at the same time.
- A call makes its own threads and ends them before it returns. They take the priority of the calling thread: on macOS its class of service, on Windows its thread priority, on Linux its niceness.
- The result is the same bit for bit with any number of threads, on every system and processor.
- During a call the source must not change and the buffers must not move.

## Compatibility

Later versions keep the functions, the constants and the fields as they are; new fields come at the end of a structure.

- **An older program with a newer library** hands in its own, smaller `size`. Fields it does not know have their normal value.
- **A newer program with an older library**: the library looks whether the bytes it does not know are zero. If they are, the call works; if not, it answers `JSTRETCH_BAD_ARGUMENT` instead of leaving out a wish silently.
- For all fields since 2.0.0 zero is the normal value.
- The sound may change with every version. Within one version it does not.

## Wrappers

| | C++ `jstretch.hpp` | C# `JStretch.cs` | Python `jstretch.py` | Swift `JStretchKit` |
|---|---|---|---|---|
| Render | `jstretch::stretch` | `Engine.Stretch` | `stretch` | `JStretch.render`, `stretched` (async), `stretch(fileAt:…)` |
| Only listen | `jstretch::detect` | `Engine.Detect` | `detect` | `JStretch.detect` |
| Sound | interleaved `std::vector<float>` | interleaved `float[]` | array (frames,) or (frames, channels) | `JStretch.Sound`, an array per channel |
| Errors | `jstretch::Error` with `status` | `JStretchException` with `Status` | `JStretchError` with `status` | `JStretch.Failure` |
| Cancel | `jstretch::Cancel` in `Options::cancel` | `CancellationToken` | `Cancel` as `cancel=`, Ctrl+C | cancel the task |
| After a cancel | `Error` with `JSTRETCH_CANCELLED` | `OperationCanceledException` | `Cancelled` | `CancellationError` |
| Progress | `Options::progress`, a `std::function` | `Options.Progress`, an `IProgress<double>` | `progress=`, any function | `progress:`, a closure |

An exception inside `progress` stops the work and comes out of the call, in all four. In C++ and Python this presses the button you gave to the call.

## The program `jstretch`

```
jstretch input output.wav ratio [--pitch semitones] [--formant auto|keep|move|cents] [--threads n]
         [--mode auto|universal|solo|drums|tonal] [--only mode,...] [--without mode,...] [--ring 0-1]
         [--layers] [--tone dB] [--voice dB] [--hits dB] [--tails dB] [--air dB]
```

Reads WAV (integers of 8 to 32 bits, float of 32 and 64), on macOS also every sound file the system can open. Writes a new WAV with 32-bit float, at most 4 GB, and does not overwrite a file.

| Option | Meaning |
|---|---|
| `--pitch` | -12 to 12 semitones; 0.01 is a cent |
| `--formant` | `auto`, `keep`, `move` or a number of cents |
| `--threads` | 1 to 64 |
| `--only`, `--without` | Which modes `auto` may take: `--without drums`, `--only universal,solo` |
| `--ring` | As `drum_ring` |
| `--layers` | Also writes the layers of the result: steady tones, the leading voice, attacks, their tails, the rest. Together they are the result |
| `--tone` … `--air` | Changes the level of a layer |

Exit codes: 0 done, 1 an error with a text on stderr, 2 arguments are missing.
