// C++ on top of jstretch.h (C++11 and newer): vectors instead of pointers, exceptions instead of codes. This file may be used, changed and
// copied freely; the engine itself is closed freeware, see LICENSE.txt.
#ifndef JSTRETCH_HPP
#define JSTRETCH_HPP
#include "jstretch.h"
#include <exception>
#include <functional>
#include <initializer_list>
#include <stdexcept>
#include <vector>
namespace jstretch {
enum class Mode { automatic = JSTRETCH_AUTO, universal = JSTRETCH_UNIVERSAL, solo = JSTRETCH_SOLO, drums = JSTRETCH_DRUMS, tonal = JSTRETCH_TONAL };

// Where the colour of a voice or an instrument goes when the pitch moves: automatic (it stays, only drums alone go along), keep, move (along with
// the pitch, as on a tape), cents (by Options::formantCents, also when the pitch stays).
enum class Formants { automatic = JSTRETCH_FORMANTS_AUTO, keep = JSTRETCH_FORMANTS_KEEP, move = JSTRETCH_FORMANTS_MOVE, cents = JSTRETCH_FORMANTS_CENTS };

class Error : public std::runtime_error {
public:
    explicit Error(jstretch_status s) : std::runtime_error(jstretch_status_text(s)), status(s) {}
    const jstretch_status status;
};

// The button Cancel: hand it over in Options::cancel and press it from another thread. stretch() then throws an Error with status JSTRETCH_CANCELLED
// within a fraction of a second. It stays pressed: a new one for the next sound. It has to live as long as the call.
class Cancel {
public:
    Cancel() : raw(jstretch_cancel_new()) { if (!raw) throw Error(JSTRETCH_NO_MEMORY); }
    ~Cancel() { jstretch_cancel_free(raw); }
    Cancel(const Cancel&) = delete;
    Cancel& operator=(const Cancel&) = delete;
    void press() const { jstretch_cancel_now(raw); }
    jstretch_cancel* get() const { return raw; }
private:
    jstretch_cancel* const raw;
};

// Called now and then by the thread that made the call, with 0-1 that never falls. It should return quickly. If it throws, the work is stopped (by the
// button of the call, if it was given one) and the exception comes out of the call.
typedef std::function<void(double)> Progress;

// What may be wished. A mode alone is taken for options as well.
//     jstretch::Options o; o.without({jstretch::Mode::drums});          automatic, but never the drum mode
//     jstretch::Options o; o.semitones(3);                              three semitones up; the length is the ratio alone
struct Options {
    Mode mode;
    uint32_t allow = JSTRETCH_ALLOW_ALL;    // for automatic: JSTRETCH_ALLOW_..., added up
    float drumRing = 1;                     // 0-1: strokes die away as they were recorded (1) or with the music (0)
    const Cancel* cancel = nullptr;
    double cents = 0;                       // how far the pitch moves, -1200 to 1200; 100 = a semitone
    Formants formants = Formants::automatic;
    double formantCents = 0;                // -1200 to 1200, for Formants::cents
    int threads = 0;                        // at most so many, the calling one included; 0 = one for every core
    Progress progress;
    Options(Mode m = Mode::automatic) : mode(m) {}
    Options& without(std::initializer_list<Mode> modes) { for (Mode m : modes) allow &= ~bit(m); return *this; }
    Options& only(std::initializer_list<Mode> modes) { allow = 0; for (Mode m : modes) allow |= bit(m); return *this; }
    Options& semitones(double up) { cents = 100 * up; return *this; }
    Options& formantsBy(double up) { formants = Formants::cents; formantCents = up; return *this; }     // cents
    jstretch_options raw() const {          // all but `progress`
        jstretch_options o;
        jstretch_options_init(&o, uint32_t(sizeof o));
        o.mode = int32_t(mode); o.allow = allow; o.drum_ring = drumRing;
        o.cancel = cancel ? cancel->get() : nullptr;
        o.cents = cents; o.formants = int32_t(formants); o.formant_cents = formantCents; o.threads = threads;
        return o;
    }
private:
    static uint32_t bit(Mode m) { return m == Mode::automatic ? 0u : 1u << (int(m) - 1); }
};

struct Passage {
    int64_t from, to;                       // frames of the source
    Mode mode;
};

struct Result {
    std::vector<float> samples;             // laid out like the source
    Mode mode;                              // the one that was taken; for automatic the one that covers most of the sound
    std::vector<Passage> passages;          // what was played where
};

namespace inside {
// Stands between the engine and a Progress: no exception may cross the C interface.
class Listener {
public:
    Listener(const Progress& p, jstretch_cancel* given) : progress(p), own(p && !given ? jstretch_cancel_new() : nullptr), button(given ? given : own) {
        if (progress && !button) throw Error(JSTRETCH_NO_MEMORY);
    }
    ~Listener() { jstretch_cancel_free(own); }
    Listener(const Listener&) = delete;
    Listener& operator=(const Listener&) = delete;
    jstretch_cancel* cancel() const { return button; }
    void (*call() const)(void*, double) { return progress ? &Listener::told : nullptr; }
    void rethrow() const { if (thrown) std::rethrow_exception(thrown); }          // after the call
private:
    static void told(void* user, double done) {
        Listener& me = *static_cast<Listener*>(user);
        if (me.thrown) return;
        try { me.progress(done); } catch (...) { me.thrown = std::current_exception(); jstretch_cancel_now(me.button); }
    }
    const Progress& progress;
    jstretch_cancel *const own, *const button;
    std::exception_ptr thrown;
};
}

// samples: interleaved, one or two channels. ratio: new length / old length, 0.05-20; for a playback speed it is 1 / speed, for the pitch alone it is 1.
// Takes all cores and as long as it takes: not for the thread of the window and never for an audio callback.
inline Result stretch(const float* samples, int64_t frames, int channels, double sampleRate, double ratio, const Options& options = Options()) {
    const int64_t length = jstretch_output_frames(frames, ratio);
    Result r;
    r.samples.resize(size_t(length) * size_t(channels > 0 ? channels : 0));
    const float* in[2] = {samples, samples ? samples + 1 : nullptr};
    float none = 0, *out[2] = {r.samples.empty() ? &none : r.samples.data(), r.samples.empty() ? &none : r.samples.data() + 1};
    jstretch_mode used = JSTRETCH_AUTO;
    jstretch_options o = options.raw();
    inside::Listener listener(options.progress, o.cancel);
    o.cancel = listener.cancel(); o.progress = listener.call(); o.user = &listener;
    std::vector<jstretch_passage> parts(length > 0 && sampleRate > 1 ? size_t(double(frames) / sampleRate) + 2 : 1);
    int64_t count = int64_t(parts.size());
    const jstretch_status s = jstretch_render_with(in, channels, frames, channels, sampleRate, ratio, &o, out, length, channels, &used, parts.data(), &count);
    listener.rethrow();
    if (s != JSTRETCH_OK) throw Error(s);
    r.mode = Mode(int(used));
    for (size_t i = 0; i < parts.size() && int64_t(i) < count; i++) { const Passage p = {parts[i].from, parts[i].to, Mode(int(parts[i].mode))}; r.passages.push_back(p); }
    return r;
}
inline Result stretch(const std::vector<float>& samples, int channels, double sampleRate, double ratio, const Options& options = Options()) {
    if (channels < 1 || samples.size() % size_t(channels)) throw Error(JSTRETCH_BAD_FORMAT);
    return stretch(samples.data(), int64_t(samples.size() / size_t(channels)), channels, sampleRate, ratio, options);
}
// Only listens: which of the allowed modes automatic would take at this ratio and pitch. Options::progress is not called.
inline Mode detect(const std::vector<float>& samples, int channels, double sampleRate, double ratio, const Options& options = Options()) {
    if (channels < 1 || channels > 2 || samples.empty() || samples.size() % size_t(channels)) throw Error(JSTRETCH_BAD_FORMAT);
    const float* in[2] = {samples.data(), samples.data() + 1};
    const jstretch_options o = options.raw();
    jstretch_mode mode = JSTRETCH_AUTO;
    const jstretch_status s = jstretch_detect_with(in, channels, int64_t(samples.size() / size_t(channels)), channels, sampleRate, ratio, &o, &mode, nullptr);
    if (s != JSTRETCH_OK) throw Error(s);
    return Mode(int(mode));
}
}
#endif
