"""The pitch of a voice in Python (3.8 and newer), on top of the jStretch library; needs numpy and jstretch.py beside it. This file may be used,
changed and copied freely; the engine itself is closed freeware, see LICENSE.txt.

    import jpitch, soundfile
    x, rate = soundfile.read("voice.wav", dtype="float32")
    voice = jpitch.Voice(x, rate)
    notes = voice.hand()                                            # the list of an editor: every note as it was sung
    for note, found in zip(notes, voice.notes):
        note.shift = jpitch.snap(found["centre"]) - found["centre"]         # to the nearest semitone
    soundfile.write("tuned.wav", voice.plan(voice.hand_curve(notes)).render(), rate, subtype="FLOAT")

Times are seconds, pitches are cents (100 = a semitone), the centre of a note counts from A4 = 440 Hz."""
import ctypes as _c

import numpy as _np

from jstretch import Cancel, Cancelled, _floats, _lib, _Progress, _Watched

MAX_CHANNELS = 8
AS_SUNG, STEPS, NATURAL = -1.0, -2.0, -3.0                          # for way_in and way_out of a HandNote; every other way is a number of seconds
FRAME = _np.dtype([(n, "f8") for n in ("time", "hz", "voiced", "level")])
NOTE = _np.dtype([(n, "f8") for n in ("start", "end", "centre", "drift", "vibrato_depth", "vibrato_rate")])
EDIT = _np.dtype([("note", "i4")] + [(n, "f8") for n in ("centre", "drift", "vibrato", "transition", "formant")], align=True)
_p, _n, _i, _d = _c.c_void_p, _c.c_int64, _c.c_int32, _c.c_double


class HandNote(_c.Structure):
    """A note of an editor: a stretch of the source and what is changed in it. HandNote(start, end) changes nothing; more: any of the other fields.
    start, end: seconds of the source. shift: cents, the whole note up or down.
    drift, vibrato, unrest: how much of each stays, 0-4 (1 as sung, 0 none).
    way_in, way_out: how the voice comes and how it leaves: NATURAL, AS_SUNG, STEPS or seconds.
    add_depth, add_rate, add_begin: a vibrato that was not sung: cents to one side (0: none), Hz (0: as this singer's), seconds from the beginning (below 0: natural).
    formant: cents, 0 = the throat stays."""
    _fields_ = [(n, _d) for n in ("start", "end", "shift", "drift", "vibrato", "unrest", "way_in", "way_out", "add_depth", "add_rate", "add_begin", "formant")]

    def __init__(self, start, end, **more):
        super().__init__()
        _check(_lib.jpitch_hand_new(start, end, _c.byref(self)))
        self._set(more)

    def _set(self, more):
        for name, value in more.items():
            if name not in dict(self._fields_):
                raise JPitchError(f"a HandNote has no {name!r}")
            setattr(self, name, value)

    def copy(self, **more):
        """The same note with other values in the named fields."""
        note = HandNote.from_buffer_copy(self)
        note._set(more)
        return note

    def __repr__(self):
        return f"HandNote({self.start:.3f}-{self.end:.3f} s, {self.shift:+.1f} cents)"


class Manner(_c.Structure):
    """The habits of a singer. way: seconds from 10 to 90 % of a leap of two semitones, way_more: seconds more for every further one; vibrato_rate (Hz),
    vibrato_depth (cents to one side), vibrato_begin (seconds); ways, vibratos: how many were heard."""
    _fields_ = [(n, _d) for n in ("way", "way_more", "vibrato_rate", "vibrato_depth", "vibrato_begin")] + [("ways", _i), ("vibratos", _i)]


class _Watch(_c.Structure):
    _fields_ = [("size", _c.c_uint32), ("threads", _i), ("cancel", _p), ("progress", _Progress), ("user", _p)]


for _name, _result, _arguments in (
        ("version", _c.c_char_p, []), ("status_text", _c.c_char_p, [_c.c_int]),
        ("watch_init", None, [_c.POINTER(_Watch), _c.c_uint32]),
        ("analyse_with", _c.c_int, [_c.POINTER(_floats), _i, _n, _i, _d, _c.POINTER(_Watch), _c.POINTER(_p)]), ("voice_free", None, [_p]),
        ("track", _n, [_p, _p, _n]), ("notes", _n, [_p, _p, _n]), ("marks", _n, [_p, _p, _n]), ("note_curve", _n, [_p, _p, _n, _p, _n]),
        ("describe", _c.c_int, [_p, _d, _d, _p]), ("hand_new", _c.c_int, [_d, _d, _c.POINTER(HandNote)]),
        ("hand_curve", _n, [_p, _p, _n, _c.POINTER(Manner), _p, _n]), ("manner_of", _c.c_int, [_p, _c.POINTER(Manner)]), ("snap", _d, [_d, _d, _i]),
        ("plan_new", _c.c_int, [_p, _p, _n, _p, _n, _p, _n, _c.POINTER(_p)]), ("plan_free", None, [_p]), ("output_frames", _n, [_p]),
        ("plan_changed", _i, [_p, _p, _c.POINTER(_n), _c.POINTER(_n)]), ("render", _c.c_int, [_p, _n, _n, _c.POINTER(_floats), _i, _i])):
    _f = getattr(_lib, "jpitch_" + _name)
    _f.restype, _f.argtypes = _result, _arguments
__version__ = _lib.jpitch_version().decode()


class JPitchError(Exception):
    """status: the number of the error in jpitch.h; 0 if this file has refused the arguments itself."""

    def __init__(self, text="", status=0):
        super().__init__(text)
        self.status = status


def _check(status):
    if status:
        raise (Cancelled if status == 8 else JPitchError)(_lib.jpitch_status_text(status).decode(), status)


def snap(cents, reference=0.0, note=-1):
    """The semitone next to `cents`, or the note with this MIDI number (69 = A4), in cents above A4 = 440 Hz. reference: the tuning of the song, cents from 440 Hz."""
    return _lib.jpitch_snap(cents, reference, note)


def _table(rows, width):
    """Rows of numbers; missing last columns are 0."""
    if rows is None or len(rows) == 0:
        return _np.zeros((0, width))
    a = _np.asarray(rows, _np.float64)
    if a.ndim != 2 or a.shape[1] > width:
        raise JPitchError(f"expected rows of up to {width} numbers")
    return _np.ascontiguousarray(_np.pad(a, ((0, 0), (0, width - a.shape[1]))))


class Voice:
    """A recording of one voice that was looked at: `notes` (array with the fields start, end, centre, drift, vibrato_depth, vibrato_rate)
    and `track` (time, hz, voiced, level, every 5 ms). samples: (frames,) or (frames, channels).
    threads: at most so many, 0 = all cores. progress, cancel, Ctrl+C: as in jstretch.stretch."""

    def __init__(self, samples, rate, threads=0, progress=None, cancel=None):
        self._handle = _p()
        x = _np.ascontiguousarray(samples, dtype=_np.float32)
        if x.ndim not in (1, 2) or x.ndim == 2 and not 1 <= x.shape[1] <= MAX_CHANNELS:
            raise JPitchError("expected an array of (frames,) or (frames, 1-8)")
        self.rate, self._shape, self._count = rate, x.shape[1:], 1 if x.ndim == 1 else x.shape[1]
        watch = _Watch()
        _lib.jpitch_watch_init(_c.byref(watch), _c.sizeof(watch))
        watch.threads = threads
        with _Watched(progress, cancel) as watched:
            watch.cancel, watch.progress = watched.button, watched.callback
            status = _lib.jpitch_analyse_with(self._rows(x, 0), self._count, x.shape[0], self._count, rate, _c.byref(watch), _c.byref(self._handle))
        _check(status)
        self.notes, self.track = self._list(_lib.jpitch_notes, NOTE), self._list(_lib.jpitch_track, FRAME)

    def __del__(self):
        if self._handle:
            _lib.jpitch_voice_free(self._handle)

    def _rows(self, x, first):
        return (_floats * self._count)(*[_c.cast(x.ctypes.data + 4 * (first * self._count + c), _floats) for c in range(self._count)])

    def _list(self, get, kind):
        r = _np.empty(get(self._handle, None, 0), kind)
        get(self._handle, r.ctypes.data, len(r))
        return r

    def marks(self):
        """The middles of all periods, samples of the source."""
        return self._list(_lib.jpitch_marks, _np.float64)

    def describe(self, start, end):
        """How the voice sings from start to end (seconds): a row as in `notes`. None: there is no voice in it."""
        row = _np.empty(1, NOTE)
        status = _lib.jpitch_describe(self._handle, start, end, row.ctypes.data)
        if status == 3:
            return None
        _check(status)
        return row[0]

    def manner(self):
        """The habits of the singer of this recording."""
        m = Manner()
        _check(_lib.jpitch_manner_of(self._handle, _c.byref(m)))
        return m

    def hand(self, **more):
        """The list an editor begins with: a HandNote for every note that was found, nothing changed; more: the same setting for all."""
        return [HandNote(n["start"], n["end"], **more) for n in self.notes]

    def hand_curve(self, notes, manner=None):
        """The whole list of the editor as a pitch curve, rows of (second, cents, cents of the throat). manner: None = as heard in this recording."""
        notes = list(notes)
        list_, habits = (HandNote * len(notes))(*notes), None if manner is None else _c.byref(manner)
        n = _lib.jpitch_hand_curve(self._handle, list_, len(notes), habits, None, 0)
        if n < 0:
            raise JPitchError("the notes are out of order, overlap, or a value lies outside its limits")
        r = _np.empty((n, 3))
        _lib.jpitch_hand_curve(self._handle, list_, len(notes), habits, r.ctypes.data, n)
        return r

    def edit(self, note, centre=None, drift=1, vibrato=1, transition=.06, formant=0):
        """The shorter way, for `curve`. An edit of the note with this index: the new centre in cents, how much of the drift and of the vibrato stays, seconds of the way
        from and to the neighbours, cents of the throat."""
        return (note, self.notes["centre"][note] if centre is None else centre, drift, vibrato, transition, formant)

    def curve(self, edits):
        """Edited notes as a pitch curve, rows of (second, cents, cents of the throat). Other notes stay as they were sung."""
        e = _np.array(list(edits), EDIT)
        n = _lib.jpitch_note_curve(self._handle, e.ctypes.data, len(e), None, 0)
        if n < 0:
            raise JPitchError("a wrong edit of a note")
        r = _np.empty((n, 3))
        _lib.jpitch_note_curve(self._handle, e.ctypes.data, len(e), r.ctypes.data, n)
        return r

    def plan(self, pitch=None, time=None, gain=None):
        """pitch: a number of cents or rows (second, cents[, cents of the throat]); time: rows (second of the source, second of the result);
        gain: rows (second, dB)."""
        return Plan(self, [(0, pitch)] if isinstance(pitch, (int, float)) else pitch, time, gain)


class Plan:
    """The result of some edits, `frames` long. Any number of threads may render from it at the same time."""

    def __init__(self, voice, pitch=None, time=None, gain=None):
        self._handle, self._voice = _p(), voice
        p, t, g = _table(pitch, 3), _table(time, 2), _table(gain, 2)
        _check(_lib.jpitch_plan_new(voice._handle, p.ctypes.data, len(p), t.ctypes.data, len(t), g.ctypes.data, len(g), _c.byref(self._handle)))
        self.frames = _lib.jpitch_output_frames(self._handle)

    def __del__(self):
        if self._handle:
            _lib.jpitch_plan_free(self._handle)

    def render(self, start=0, stop=None, out=None, threads=0):
        """The frames start <= n < stop as a new array, or into their place in `out`, which holds the whole sound."""
        stop, v = self.frames if stop is None else stop, self._voice
        if not 0 <= start <= stop <= self.frames:
            raise JPitchError("a piece outside the result")
        if out is None:
            y, first = _np.empty((stop - start,) + v._shape, _np.float32), 0
        else:
            y, first = out, start
            if y.dtype != _np.float32 or not y.flags.c_contiguous or y.shape != (self.frames,) + v._shape:
                raise JPitchError("out: expected float32 in the layout of the source, as long as the result")
        if stop > start:
            _check(_lib.jpitch_render(self._handle, start, stop, v._rows(y, first), v._count, threads))
        return y

    def changed_since(self, before):
        """(start, stop): the only piece of this result that differs from the result of `before`; None if there is none."""
        a, b = _n(), _n()
        r = _lib.jpitch_plan_changed(before._handle, self._handle, _c.byref(a), _c.byref(b))
        if r < 0:
            raise JPitchError("plans of two recordings")
        return (a.value, b.value) if r else None
