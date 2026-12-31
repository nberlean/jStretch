"""Python (3.8 and newer) on top of the jStretch library; needs numpy. This file may be used, changed and copied freely; the engine itself is
closed freeware, see LICENSE.txt.

    import jstretch, soundfile
    x, rate = soundfile.read("song.wav", dtype="float32")
    y, mode = jstretch.stretch(x, rate, 1.25)                       # a quarter longer
    soundfile.write("longer.wav", y, rate, subtype="FLOAT")
    y, mode = jstretch.stretch(x, rate, 1, semitones=3)             # three semitones up, the same length
    y, mode = jstretch.stretch(x, rate, 1.25, without="drums")      # never the drum mode

The library is looked for in the environment variable JSTRETCH_LIBRARY, beside this file and in ../lib of the archive."""
import ctypes as _c
import os as _os
import platform as _platform
import signal as _signal
import sys as _sys
import threading as _threading
from pathlib import Path as _Path

import numpy as _np

MIN_RATIO, MAX_RATIO, MAX_CENTS = 0.05, 20.0, 1200.0
MODES = ("auto", "universal", "solo", "drums", "tonal")
FORMANTS = ("auto", "keep", "move")


class JStretchError(Exception):
    """status: the number of the error in jstretch.h; 0 if this file has refused the arguments itself."""

    def __init__(self, text="", status=0):
        super().__init__(text)
        self.status = status


class Cancelled(JStretchError):
    """The button Cancel was pressed; there is no result."""


def _find():
    arm = _platform.machine().lower() in ("arm64", "aarch64")
    folder, name = {"win32": ("windows-arm64" if arm else "windows-x64", "jstretch.dll"), "darwin": ("macos", "libjstretch.dylib")}.get(
        _sys.platform, ("linux-arm64" if arm else "linux-x64", "libjstretch.so"))
    here = _Path(__file__).resolve().parent
    for path in (_os.environ.get("JSTRETCH_LIBRARY"), here / name, here.parent / "lib" / folder / name):
        if path and _Path(path).is_file():
            return str(path)
    raise JStretchError(f"{name} is not beside jstretch.py; its path can also be given in JSTRETCH_LIBRARY")


_lib = _c.CDLL(_find())
_floats = _c.POINTER(_c.c_float)
_Progress = _c.CFUNCTYPE(None, _c.c_void_p, _c.c_double)
_lib.jstretch_version.restype = _lib.jstretch_status_text.restype = _c.c_char_p
_lib.jstretch_status_text.argtypes = [_c.c_int]
_lib.jstretch_output_frames.argtypes, _lib.jstretch_output_frames.restype = [_c.c_int64, _c.c_double], _c.c_int64
_lib.jstretch_render.argtypes = [_c.POINTER(_floats), _c.c_int32, _c.c_int64, _c.c_int32, _c.c_double, _c.c_double, _c.c_int,
                                 _c.POINTER(_floats), _c.c_int64, _c.c_int32, _c.POINTER(_c.c_int)]


class _Options(_c.Structure):
    _fields_ = [("size", _c.c_uint32), ("mode", _c.c_int32), ("allow", _c.c_uint32), ("drum_ring", _c.c_float), ("cancel", _c.c_void_p),
                ("cents", _c.c_double), ("formant_cents", _c.c_double), ("formants", _c.c_int32), ("threads", _c.c_int32),
                ("progress", _Progress), ("user", _c.c_void_p)]


class _Passage(_c.Structure):
    _fields_ = [("start", _c.c_int64), ("end", _c.c_int64), ("mode", _c.c_int32), ("zero", _c.c_int32)]


_lib.jstretch_options_init.argtypes, _lib.jstretch_options_init.restype = [_c.POINTER(_Options), _c.c_uint32], None
_lib.jstretch_render_with.argtypes = _lib.jstretch_render.argtypes[:6] + [_c.POINTER(_Options)] + _lib.jstretch_render.argtypes[7:] + [_c.POINTER(_Passage), _c.POINTER(_c.c_int64)]
_lib.jstretch_detect_with.argtypes = [_c.POINTER(_floats), _c.c_int32, _c.c_int64, _c.c_int32, _c.c_double, _c.c_double, _c.POINTER(_Options), _c.POINTER(_c.c_int), _floats]
_lib.jstretch_detect.argtypes = [_c.POINTER(_floats), _c.c_int32, _c.c_int64, _c.c_int32, _c.c_double, _c.POINTER(_c.c_int), _floats]
_lib.jstretch_cancel_new.argtypes, _lib.jstretch_cancel_new.restype = [], _c.c_void_p
_lib.jstretch_cancel_now.argtypes, _lib.jstretch_cancel_now.restype = [_c.c_void_p], None
_lib.jstretch_cancel_free.argtypes, _lib.jstretch_cancel_free.restype = [_c.c_void_p], None
__version__ = _lib.jstretch_version().decode()


class Cancel:
    """The button Cancel: hand it over as cancel=, press() it from another thread. The call ends within a fraction of a second with Cancelled.
    It stays pressed: take a new one for the next sound. One may serve several calls. An exception in progress= and Ctrl+C press it, too."""

    def __init__(self):
        self.pressed, self._button = False, _lib.jstretch_cancel_new()
        if not self._button:
            raise MemoryError

    def press(self):
        self.pressed = True
        _lib.jstretch_cancel_now(self._button)

    def __del__(self):
        if getattr(self, "_button", None):
            _lib.jstretch_cancel_free(self._button)


class _Watched:
    """Around one call of the engine. No exception may cross the C interface: what `progress` raises, and what Ctrl+C raises in the main thread,
    is kept, the work is stopped, and it is raised after the call."""

    def __init__(self, progress, cancel):
        self._progress, self._cancel, self._raised, self._handler = progress, cancel or Cancel(), None, None
        self.button = self._cancel._button
        self.callback = _Progress()                             # null: nobody is called

    def _keep(self, error):
        self._raised = self._raised or error
        self._cancel.press()

    def _told(self, _user, done):
        if self._progress and not self._raised:
            try:
                self._progress(done)
            except BaseException as error:
                self._keep(error)

    def _interrupted(self, number, frame):                      # Python runs it when the engine tells how far it is
        try:
            self._handler(number, frame)
        except BaseException as error:
            self._keep(error)

    def __enter__(self):
        if _threading.current_thread() is _threading.main_thread() and callable(_signal.getsignal(_signal.SIGINT)):
            self._handler = _signal.getsignal(_signal.SIGINT)
            try:
                _signal.signal(_signal.SIGINT, self._interrupted)
            except ValueError:                                  # not the main interpreter
                self._handler = None
        if self._progress or self._handler:
            self.callback = _Progress(self._told)
        return self

    def __exit__(self, *_):
        if self._handler and _signal.getsignal(_signal.SIGINT) == self._interrupted:
            _signal.signal(_signal.SIGINT, self._handler)
        self.callback = None
        if self._raised:
            raise self._raised


def _sound(x):
    x = _np.ascontiguousarray(x, dtype=_np.float32)
    if x.ndim not in (1, 2) or x.ndim == 2 and x.shape[1] not in (1, 2):
        raise JStretchError("expected an array of (frames,) or (frames, 1 or 2)")
    return x, x.shape[0], 1 if x.ndim == 1 else x.shape[1]


def _channels(x, count):
    return (_floats * count)(*[_c.cast(x.ctypes.data + 4 * i, _floats) for i in range(count)])


def _check(status):
    if status:
        raise (Cancelled if status == 8 else JStretchError)(_lib.jstretch_status_text(status).decode(), status)


def _bits(names):
    names = [n.strip() for n in names.split(",")] if isinstance(names, str) else list(names)
    for n in names:
        if n not in MODES[1:]:
            raise JStretchError(f"unknown mode {n!r}: expected {', '.join(MODES[1:])}")
    return sum({1 << MODES.index(n) - 1 for n in names})


def _options(mode, only, without, drum_ring, cents, formants, threads):
    o = _Options()
    _lib.jstretch_options_init(_c.byref(o), _c.sizeof(o))
    o.mode, o.drum_ring, o.cents, o.threads = MODES.index(mode), drum_ring, cents, threads
    if only is not None:
        o.allow = _bits(only)
    if without is not None:
        o.allow &= ~_bits(without)
    if not isinstance(formants, str):
        o.formants, o.formant_cents = 3, formants
    elif formants in FORMANTS:
        o.formants = FORMANTS.index(formants)
    else:
        raise JStretchError(f"unknown way of the formants {formants!r}: expected {', '.join(FORMANTS)} or a number of cents")
    return o


def stretch(samples, rate, ratio, mode="auto", only=None, without=None, drum_ring=1.0, passages=False, *,
            semitones=0.0, cents=0.0, formants="auto", threads=0, progress=None, cancel=None):
    """samples: (frames,) or (frames, channels). ratio: new length / old length, 0.05-20; for a playback speed it is 1 / speed, for the pitch alone it is 1.
    only, without: which modes "auto" may take, "universal,solo" or a list of names.
    drum_ring: 0-1, strokes die away as they were recorded (1) or with the music (0).
    semitones, cents: how far the pitch moves, together at most 12 semitones (1200 cents) up or down.
    formants: where the colour of a voice goes: "auto" (it stays, only drums alone go along), "keep", "move" (along with the pitch) or a number of cents.
    threads: at most so many, 0 = one for every core. The result is the same with any number.
    progress: called now and then with 0-1 that never falls, by the thread that made the call. What it raises stops the work and comes out of here.
    cancel: a Cancel that another thread may press; the call then raises Cancelled. Ctrl+C stops the work, too.
    Returns the result, float32 in the same layout, and the mode that was taken; with passages=True also what was played where:
    [(from, to in seconds of the source, mode)]. Other threads of Python go on meanwhile."""
    x, frames, count = _sound(samples)
    length, used = _lib.jstretch_output_frames(frames, ratio), _c.c_int()
    y = _np.empty((length,) + x.shape[1:], _np.float32)
    options, parts = _options(mode, only, without, drum_ring, 100 * semitones + cents, formants, threads), (_Passage * (int(frames / rate) + 2 if rate > 1 else 1))()
    many = _c.c_int64(len(parts))
    with _Watched(progress, cancel) as watched:
        options.cancel, options.progress = watched.button, watched.callback
        status = _lib.jstretch_render_with(_channels(x, count), count, frames, count, rate, ratio, _c.byref(options), _channels(y, count), length, count,
                                           _c.byref(used), parts, _c.byref(many))
    _check(status)
    where = [(p.start / rate, p.end / rate, MODES[p.mode]) for p in parts[:many.value]]
    return (y, MODES[used.value], where) if passages else (y, MODES[used.value])


def detect(samples, rate, ratio=1.0, only=None, without=None, *, semitones=0.0, cents=0.0, threads=0):
    """Only listens: which of the allowed modes "auto" would take at this ratio and pitch, and how much the sound is of each kind (0-1)."""
    x, frames, count = _sound(samples)
    mode, share = _c.c_int(), (_c.c_float * 4)()
    options = _options("auto", only, without, 1.0, 100 * semitones + cents, "auto", threads)
    _check(_lib.jstretch_detect_with(_channels(x, count), count, frames, count, rate, ratio, _c.byref(options), _c.byref(mode), share))
    return MODES[mode.value], dict(zip(MODES[1:], share))
