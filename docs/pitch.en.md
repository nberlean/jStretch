# The notes of a voice: `jpitch.h`

[Русский](pitch.ru.md) · [Front page](../README.md) · [Embedding](embedding.en.md) · [Reference of `jstretch.h`](reference.en.md)

`jpitch` looks at a recording of **one voice**, finds its notes and changes them: pitch, drift, vibrato, the ways between notes, length, loudness, formants. It is made for an editor in which notes are drawn over the voice and moved with the mouse: after an edit only the piece that has changed is made again.

It is in the same library as jStretch, nothing else has to be linked. This is version 0.5.0 of the pitch engine (`jpitch_version()`). It does not correct anything by itself: what is changed, and by how much, is up to your program and its user. Chords, choirs and mixes do not fit; for them use the pitch of `jstretch.h`.

## How it works

1. **Look at the recording once**: `jpitch_analyse_with`, on a background thread. The sound is copied, your buffer can be freed.
2. **Draw**: `jpitch_track` gives the pitch every 5 ms, `jpitch_notes` the notes that were found.
3. **Keep a list of notes.** It belongs to your program and begins with the notes that were found. All edits are changes of this list.
4. **Make a curve of it**: `jpitch_hand_curve`.
5. **Make a plan**: `jpitch_plan_new`, from the curve and, if you like, a map of time and a curve of loudness.
6. **Ask what has changed**: `jpitch_plan_changed(before, after, &from, &to)`.
7. **Render only this piece**: `jpitch_render(after, from, to, …)`.

While somebody drags a note, steps 4 to 7 repeat.

## What you can rely on

- Where nothing is changed, the result is the source, bit for bit.
- Any piece is bit for bit the same piece of the whole result, so no crossfade is needed.
- The result is the same on every system and processor and with any number of threads.
- Consonants, breaths and noise keep their pitch: they are copied.
- The formants stay where they are until you move them.
- A voice and a plan are only read after they were made: any number of threads may render from them at once.

## Units

| What | Unit |
|---|---|
| Time | Seconds of the **source**. Only the second column of the map of time counts seconds of the result |
| Pitch | Cents: 100 = a semitone, 1200 = an octave. On a curve 0 = as sung |
| Centre of a note | Cents above A4 = 440 Hz. MIDI number: `69 + centre / 100` |
| Formants | Cents: 0 = in place, up = a smaller throat, down = a larger one |
| Loudness | dB: 0 = as sung |

## The first tuner

Every note goes to its nearest semitone and keeps a third of its drift; then somebody drags the second note up by a semitone.

### C++

```cpp
#include "jpitch.hpp"

jpitch::Voice voice(samples, frames, channels, 44100);          // interleaved float; on a background thread
std::vector<jpitch::Note> found = voice.notes();
std::vector<jpitch::HandNote> list = voice.hand();              // one for every note that was found, nothing changed
for (size_t i = 0; i < list.size(); i++) {
    list[i].shift = jpitch::snap(found[i].centre) - found[i].centre;
    list[i].drift = 0.3;
}
jpitch::Edits edits;
edits.pitch = voice.handCurve(list);
jpitch::Plan now(voice, edits);
std::vector<float> sound = now.render();

list[1].shift += 100;                                           // the mouse has moved
edits.pitch = voice.handCurve(list);
jpitch::Plan next(voice, edits);
jpitch::Piece piece = next.changedSince(now);
if (!piece.empty()) next.render(piece.from, piece.to, sound.data() + channels * piece.from);
now = next;
```

### C

A complete program is `examples/tuner.c`: it opens a WAV, pulls the notes to semitones, cuts one in two, drags one half and compares the patched sound with the whole one. Free the plans first, then the voice.

```c
jpitch_note found[1000];
jpitch_hand_note list[1000];
int64_t i, n = jpitch_notes(voice, found, 1000);                /* how many there are; it may be more than were written */
if (n > 1000) n = 1000;
for (i = 0; i < n; i++) {
    jpitch_hand_new(found[i].start, found[i].end, &list[i]);
    list[i].shift = jpitch_snap(found[i].centre, 0, -1) - found[i].centre;
}
int64_t points = jpitch_hand_curve(voice, list, n, NULL, NULL, 0);
jpitch_point* curve = malloc((size_t)points * sizeof *curve);
jpitch_hand_curve(voice, list, n, NULL, curve, points);
jpitch_plan* plan = NULL;
jpitch_status s = jpitch_plan_new(voice, curve, points, NULL, 0, NULL, 0, &plan);
free(curve);                                                    /* the plan has its own copy */
```

### C#

`csharp/JPitch.cs`, namespace `JStretch.Pitch`.

```csharp
Voice voice = await Task.Run(() => new Voice(samples, 2, 44100, token, progress));
HandNote[] list = voice.Hand();
for (int i = 0; i < list.Length; i++)
{
    list[i].Shift = Voice.Snap(voice.Notes[i].Centre) - voice.Notes[i].Centre;
    list[i].Drift = 0.3;
}
Plan now = new Plan(voice, voice.HandCurve(list));
float[] sound = now.Render();

list[1].Shift += 100;
Plan next = new Plan(voice, voice.HandCurve(list));
if (next.ChangedSince(now, out long from, out long to)) next.Render(sound, from, to);
```

`HandNote` is a struct. In an array you can change its fields directly; in a `List<HandNote>` you have to put the changed note back.

### Python

`python/jpitch.py`, with `jstretch.py` beside it.

```python
import jpitch, soundfile
x, rate = soundfile.read("voice.wav", dtype="float32")
voice = jpitch.Voice(x, rate)
notes = voice.hand(drift=.3)
for note, found in zip(notes, voice.notes):
    note.shift = jpitch.snap(found["centre"]) - found["centre"]
now = voice.plan(voice.hand_curve(notes))
sound = now.render()

notes[1].shift += 100
after = voice.plan(voice.hand_curve(notes))
piece = after.changed_since(now)
if piece:
    after.render(*piece, out=sound)
soundfile.write("tuned.wav", sound, rate, subtype="FLOAT")
```

### Swift

```swift
let voice = try await JPitch.analysed(sound)
var list = voice.hand()
for i in list.indices {
    list[i].shift = JPitch.snap(voice.notes[i].centre) - voice.notes[i].centre
    list[i].drift = 0.3
}
let now = try voice.plan(pitch: voice.handCurve(list))
var tuned = try now.render()

list[1].shift += 100
let next = try voice.plan(pitch: voice.handCurve(list))
if let piece = try next.changed(since: now) {
    let part = try next.render(piece)
    for c in tuned.channels.indices { tuned.channels[c].replaceSubrange(piece, with: part.channels[c]) }
}
```

## A note of the list

`jpitch_hand_new(start, end, &note)` makes a note at which nothing is changed. Then change the fields you want. In C# and Swift the names are written `WayIn`, `wayIn`.

| Field | Untouched | Limits | Meaning |
|---|---|---|---|
| `start`, `end` | | | Seconds of the source. A note is just a stretch of the source and may begin and end anywhere |
| `shift` | 0 | ±3600 | Cents, the whole note up or down |
| `drift` | 1 | 0 to 4 | How much stays of what moves slowly while the note is held: 1 as sung, 0 flat |
| `vibrato` | 1 | 0 to 4 | How much of the regular swing stays |
| `unrest` | 1 | 0 to 4 | How much of the small rest stays. Without it a voice sounds like plastic |
| `way_in`, `way_out` | `NATURAL` | 0 to 10 s, or a constant | How the voice comes to the note and how it leaves |
| `add_depth` | 0 | 0 to 300 | A vibrato that was not sung: cents to one side |
| `add_rate` | 0 | 2 to 12, or 0 | Its speed in Hz; 0 = as this singer's |
| `add_begin` | -1 | | Where it begins, seconds from the beginning of the note; below 0: natural |
| `formant` | 0 | ±1800 | Cents |

The flat robot: `drift = 0, vibrato = 0, unrest = 0, way_in = way_out = JPITCH_STEPS`.

**The ways.**

| Constant | What the voice does |
|---|---|
| `JPITCH_NATURAL` | As it was sung. Where the leap has become another one, as this singer sings such a leap |
| `JPITCH_AS_SUNG` | Keeps the shape and the speed it was sung with, only the ends move |
| `JPITCH_STEPS` | Goes at once |
| a number | Takes so many seconds |

Between two notes that touch, `way_out` of the first counts before the border and `way_in` of the second behind it. After a pause `way_in` is the scoop into the note, before a pause `way_out` is the fall: 0 or `JPITCH_STEPS` takes it away. Where nobody slid there is nothing to stretch.

## The list

The notes stand in order and none overlaps another. A note that begins where the last one ends is its neighbour: the voice goes from one to the other. What the list leaves out stays as it was sung. Every call gets the whole list; nothing is kept between calls, so Undo is an older list.

| In the editor | In the list |
|---|---|
| Move a note, or several together | Add the same number to `shift` |
| Put it on a semitone | `shift = jpitch_snap(centre, reference, -1) - centre` |
| Put it on a certain note | `shift = jpitch_snap(0, reference, midi) - centre` |
| Cut at second `t` | Two notes instead of one: the first ends at `t`, the second begins there; `way_out` of the first and `way_in` of the second are `JPITCH_NATURAL` |
| Join two neighbours | One note from the start of the first to the end of the second, with `way_out` of the second |
| Move a border | `end` of the first and `start` of the second |
| Draw a note that was not found | A new note in its place; shorten those it covers |
| Take an edit back | A new note from `jpitch_hand_new`, or leave it out |

`jpitch_describe(voice, start, end, &note)` says how any stretch was sung: centre, drift, vibrato. Ask it after a cut, a join or a moved border, because the centre is another one then. `JPITCH_BAD_EDIT` means that there is no voice in it.

`jpitch_snap(cents, reference, note)` gives the nearest semitone or, with `note` from 0 to 127, that MIDI note, in cents above A4 = 440 Hz. `reference` says where the song is tuned: for A4 = 442 Hz it is 7.85 cents.

`jpitch_manner_of(voice, &manner)` gives the habits of the singer: how long he takes for a leap, the speed and depth of his vibrato, and how many leaps and vibratos were heard. `jpitch_hand_curve` uses them for `JPITCH_NATURAL` and for added vibrato. You can change them or take them from another take and hand them over; null means those of this recording.

## Progress, cancel, threads

`jpitch_analyse_with` takes a `jpitch_watch`. The button is that of `jstretch.h`.

```c
jpitch_watch w;
jpitch_watch_init(&w, sizeof w);                                /* always first */
w.threads = 4;                                                  /* 0 = all cores */
w.cancel = button;                                              /* jstretch_cancel_new(); pressed: JPITCH_CANCELLED */
w.progress = progress;                                          /* void progress(void* user, double done), 0-1 that never falls */
w.user = window;
jpitch_status s = jpitch_analyse_with(in, 1, frames, 1, 44100, &w, &voice);
```

C++: `jpitch::Watch`. C#: arguments of `new Voice`. Python: `threads=`, `progress=`, `cancel=`. Swift: `JPitch.analysed(sound) { print($0) }` and a cancelled task.

`jpitch_render` has a number of threads of its own: 1 is only the calling one, 0 all cores. For a progress bar of a long render ask for the result in pieces. Do not call it in an audio callback: it allocates memory. Render ahead of the playing position on another thread.

## Length and loudness

**A map of time** holds pairs "second of the source, second of the result" with straight lines between them; the first and the last line go on. To make a stretch from 1.0 to 1.5 s twice as long: `{0,0}, {1,1}, {1.5,2}, {10,10.5}`. Both columns have to grow, no line may be steeper than 20 : 1 or 1 : 20.

If the length changes, `jpitch_plan_changed` gives a piece that goes to the end. Give your buffer its new length, `jpitch_output_frames(plan)`, before you render into it.

**A curve of loudness** holds points "second of the source, dB", -200 to 60 dB.

**The whole recording** three semitones up needs no list of notes: a curve with one point, `{0, 300, 0}`.

## The shorter way

`jpitch_note_curve` is older than the list. It takes edits of notes just as they were found, by their number: a new centre, how much of drift and vibrato stays, one time for both ways, formants. It cannot cut, join or add. It stays in the library; for an editor take the list.

## Functions

| Function | What it does |
|---|---|
| `jpitch_analyse_with`, `jpitch_watch_init` | Looks at a recording: 1 to 8 channels, 8 to 192 kHz, up to 200 million frames |
| `jpitch_analyse` | The same without progress and cancel; hand over null as `options` |
| `jpitch_voice_free` | Frees a voice, after its plans |
| `jpitch_track`, `jpitch_notes`, `jpitch_marks` | The pitch every 5 ms, the notes, the middles of all periods. They return how many there are and write at most `most` |
| `jpitch_describe`, `jpitch_manner_of`, `jpitch_snap` | See above |
| `jpitch_hand_new`, `jpitch_hand_curve` | A new note; the list as a curve. The curve returns the number of points, -1 for a wrong list. Room for 420 points per second of the recording and 4 per note is always enough |
| `jpitch_note_curve` | The shorter way |
| `jpitch_plan_new`, `jpitch_plan_free` | A plan; every list may be null |
| `jpitch_output_frames` | Length of the result |
| `jpitch_plan_changed` | 1 and the piece `from <= n < to`, 0 if nothing has changed, -1 for plans of two recordings |
| `jpitch_render` | The samples `from <= n < to`. `output[c]` is the first sample of the **piece** in channel c |
| `jpitch_version`, `jpitch_status_text` | As in `jstretch.h` |

## Errors

| Code | | When |
|---|---|---|
| `JPITCH_BAD_ARGUMENT` | 1 | A null pointer, a piece outside the result |
| `JPITCH_BAD_FORMAT` | 2 | Channels, sample rate or length outside the limits |
| `JPITCH_BAD_EDIT` | 3 | Points out of order, values outside the limits, a map that runs backwards; from `jpitch_describe`: no voice |
| `JPITCH_BAD_SAMPLE` | 4 | NaN or infinity in the source |
| `JPITCH_NO_MEMORY`, `JPITCH_FAILED` | 5, 6 | Not enough memory, an error inside the engine |
| `JPITCH_CANCELLED` | 8 | The button was pressed |

A recording without a voice is not an error: the list of notes is empty.

## The program `jpitch`

```sh
jpitch voice.wav out.wav --st 3                                  # everything up by three semitones
jpitch voice.wav --notes                                         # the notes as a table, with their numbers from 0
jpitch voice.wav out.wav --note all,to=nearest,drift=.3 --note 1,st=2,vibrato=.5
jpitch voice.wav out.wav --note 2,cut=1.9 --note 3,st=-1
```

Without arguments it lists all words. `--curve` and `--times` take curves and maps of time from CSV files.

## What to expect

In measurements of version 0.3 of this engine, on real and on made voices, the mean error of the pitch was 0.5 to 1.4 cents at shifts of 7 and 12 semitones. Version 0.5.0 as a whole has not been compared by ear yet.

Known weak places:

- It is made for voices from 55 to 1450 Hz. Chords, choirs, wide doubles and music under the voice do not fit.
- Very short low notes (below 65 Hz, about 0.1 s) sometimes stay at their old pitch.
- A very breathy high voice (above about 600 Hz) is not recognised in places and stays as it is there.
- A dark growl (70 to 110 Hz, almost nothing above 1 kHz) is not recognised and gets no note.
- Drift and vibrato are levelled in the held part of a note, less at its ends; a crack of an octave inside a note stays.
- A vibrato that is added comes out about a fifth shallower than asked.
- A voice that is moved down gets 1 to 2 dB quieter; a creaky voice changes its colour when it is moved far.
- With a map of time a consonant can be 1 to 8 ms off.
- Two notes of the same pitch without a clear dip between them are found as one: let the user cut it.
