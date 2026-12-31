// C++ on top of jpitch.h (C++11 and newer): a voice, its notes and edits of it as objects that free themselves, exceptions instead of codes.
// Needs jstretch.hpp beside it (Cancel, Progress). This file may be used, changed and copied freely; the engine itself is closed freeware, see LICENSE.txt.
#ifndef JPITCH_HPP
#define JPITCH_HPP
#include "jpitch.h"
#include "jstretch.hpp"
#include <memory>
#include <stdexcept>
#include <vector>
namespace jpitch {
typedef jpitch_note Note;           // start, end (seconds), centre (cents above A4 = 440 Hz), drift, vibrato_depth (cents), vibrato_rate (Hz)
typedef jpitch_hand_note HandNote;  // start, end, shift, drift, vibrato, unrest, way_in, way_out, add_depth, add_rate, add_begin, formant: see jpitch.h
typedef jpitch_manner Manner;       // the habits of a singer: way, way_more, vibrato_rate, vibrato_depth, vibrato_begin
typedef jpitch_note_edit NoteEdit;  // the shorter way: note (index), centre, drift, vibrato, transition, formant
typedef jpitch_frame Frame;         // time, hz, voiced, level: one every 5 ms
typedef jpitch_point Point;         // time of the source, cents, formant
typedef jpitch_time Time;           // source, output (seconds)
typedef jpitch_gain Gain;           // time, db

// For way_in and way_out of a HandNote; the first two also for the transition of a NoteEdit. Every other way is a number of seconds.
constexpr double asSung = JPITCH_AS_SUNG, steps = JPITCH_STEPS, natural = JPITCH_NATURAL;

class Error : public std::runtime_error {
public:
    explicit Error(jpitch_status s) : std::runtime_error(jpitch_status_text(s)), status(s) {}
    const jpitch_status status;
};

// What is to change. An empty list changes nothing.
struct Edits {
    std::vector<Point> pitch;
    std::vector<Time> time;
    std::vector<Gain> gain;
};

// While a voice is looked at. A pressed Cancel: an Error with status JPITCH_CANCELLED. What `progress` throws comes out of the constructor.
struct Watch {
    int threads = 0;                        // at most so many, the calling one included; 0 = all cores
    const jstretch::Cancel* cancel = nullptr;
    jstretch::Progress progress;
};

// A note from start to end (seconds of the source) at which nothing is changed.
inline HandNote hand(double start, double end) {
    HandNote n;
    const jpitch_status s = jpitch_hand_new(start, end, &n);
    if (s != JPITCH_OK) throw Error(s);
    return n;
}
// The semitone next to `cents`, or the note with this MIDI number (69 = A4), in cents above A4 = 440 Hz. reference: the tuning of the song, cents from 440 Hz.
inline double snap(double cents, double reference = 0, int note = -1) { return jpitch_snap(cents, reference, note); }

// The shorter way: as it was sung; change the fields you want.
inline NoteEdit edit(const std::vector<Note>& notes, size_t index) {
    NoteEdit e = {int32_t(index), notes.at(index).centre, 1, 1, 0.06, 0};
    return e;
}

// A recording of one voice that was looked at. Copies share it. Making one takes seconds for a song: do it in a thread of its own.
class Voice {
public:
    // samples: interleaved, 1-8 channels. The voice keeps its own copy of the sound.
    Voice(const float* samples, int64_t frames, int channels, double sampleRate, int threads = 0) : count(channels) {
        Watch w; w.threads = threads;
        look(samples, frames, sampleRate, w);
    }
    Voice(const float* samples, int64_t frames, int channels, double sampleRate, const Watch& watch) : count(channels) { look(samples, frames, sampleRate, watch); }
    int channels() const { return count; }
    std::vector<Note> notes() const { return list<Note>(jpitch_notes); }
    std::vector<Frame> track() const { return list<Frame>(jpitch_track); }
    // The middles of all periods, samples of the source.
    std::vector<double> marks() const { return list<double>(jpitch_marks); }
    Manner manner() const { Manner m; const jpitch_status s = jpitch_manner_of(get(), &m); if (s != JPITCH_OK) throw Error(s); return m; }
    // How the voice sings from start to end. False: there is no voice in it, `out` stays as it was.
    bool describe(double start, double end, Note& out) const {
        const jpitch_status s = jpitch_describe(get(), start, end, &out);
        if (s != JPITCH_OK && s != JPITCH_BAD_EDIT) throw Error(s);
        return s == JPITCH_OK;
    }
    // The list an editor begins with: all notes that were found, nothing changed.
    std::vector<HandNote> hand() const { std::vector<HandNote> r; for (const Note& n : notes()) r.push_back(jpitch::hand(n.start, n.end)); return r; }
    // The whole list of the editor as a pitch curve. manner: null = as heard in this recording.
    std::vector<Point> handCurve(const std::vector<HandNote>& notes, const Manner* manner = nullptr) const {
        std::vector<Point> r(size_t(420 * seconds) + 4 * notes.size() + 420);          // always enough, says jpitch.h
        const int64_t n = jpitch_hand_curve(get(), notes.data(), int64_t(notes.size()), manner, r.data(), int64_t(r.size()));
        if (n < 0) throw Error(JPITCH_BAD_ARGUMENT);
        const bool all = n <= int64_t(r.size());
        r.resize(size_t(n));
        if (!all) jpitch_hand_curve(get(), notes.data(), int64_t(notes.size()), manner, r.data(), n);
        return r;
    }
    // The shorter way: edited notes as a pitch curve; notes that are not in the list stay as they were sung.
    std::vector<Point> curve(const std::vector<NoteEdit>& edits) const {
        const int64_t n = jpitch_note_curve(get(), edits.data(), int64_t(edits.size()), nullptr, 0);
        if (n < 0) throw Error(JPITCH_BAD_ARGUMENT);
        std::vector<Point> r((size_t(n)));
        jpitch_note_curve(get(), edits.data(), int64_t(edits.size()), r.data(), n);
        return r;
    }
    const jpitch_voice* get() const { return handle.get(); }
private:
    void look(const float* samples, int64_t frames, double sampleRate, const Watch& watch) {
        const float* in[JPITCH_MAX_CHANNELS] = {};
        for (int c = 0; c < count && c < JPITCH_MAX_CHANNELS; c++) in[c] = samples ? samples + c : nullptr;
        jstretch::inside::Listener listener(watch.progress, watch.cancel ? watch.cancel->get() : nullptr);
        jpitch_watch w;
        jpitch_watch_init(&w, uint32_t(sizeof w));
        w.threads = watch.threads; w.cancel = listener.cancel(); w.progress = listener.call(); w.user = &listener;
        jpitch_voice* v = nullptr;
        const jpitch_status s = jpitch_analyse_with(in, count, frames, count, sampleRate, &w, &v);
        if (v) handle.reset(v, jpitch_voice_free);
        listener.rethrow();
        if (s != JPITCH_OK) throw Error(s);
        seconds = double(frames) / sampleRate;
    }
    template <class T> std::vector<T> list(int64_t (*all)(const jpitch_voice*, T*, int64_t)) const {
        std::vector<T> r(size_t(all(get(), nullptr, 0)));
        all(get(), r.data(), int64_t(r.size()));
        return r;
    }
    std::shared_ptr<jpitch_voice> handle;
    int count;
    double seconds = 0;
};

struct Piece {
    int64_t from, to;                       // frames of the result, from <= n < to
    bool empty() const { return from >= to; }
};

// The result of some edits. Copies share it, any number of threads may render from it at the same time.
class Plan {
public:
    Plan(const Voice& v, const Edits& e) : voice(v) {
        jpitch_plan* p = nullptr;
        const jpitch_status s = jpitch_plan_new(v.get(), list(e.pitch), int64_t(e.pitch.size()), list(e.time), int64_t(e.time.size()), list(e.gain), int64_t(e.gain.size()), &p);
        if (s != JPITCH_OK) throw Error(s);
        handle.reset(p, jpitch_plan_free);
    }
    int64_t frames() const { return jpitch_output_frames(get()); }
    // The frames from <= n < to, interleaved, into `out`. threads: 1 = only the calling one, 0 = all cores.
    void render(int64_t from, int64_t to, float* out, int threads = 0) const {
        float* q[JPITCH_MAX_CHANNELS] = {};
        for (int c = 0; c < voice.channels(); c++) q[c] = out ? out + c : nullptr;
        const jpitch_status s = jpitch_render(get(), from, to, q, voice.channels(), threads);
        if (s != JPITCH_OK) throw Error(s);
    }
    std::vector<float> render() const {
        std::vector<float> r(size_t(frames()) * size_t(voice.channels()));
        if (!r.empty()) render(0, frames(), r.data());
        return r;
    }
    // The piece of this result that is not the same in `before`: the only one that has to be rendered again.
    Piece changedSince(const Plan& before) const {
        Piece r = {0, 0};
        if (jpitch_plan_changed(before.get(), get(), &r.from, &r.to) < 0) throw Error(JPITCH_BAD_ARGUMENT);
        return r;
    }
    const jpitch_plan* get() const { return handle.get(); }
private:
    template <class T> static const T* list(const std::vector<T>& v) { return v.empty() ? nullptr : v.data(); }
    Voice voice;                            // is freed after the plan
    std::shared_ptr<jpitch_plan> handle;
};
}
#endif
