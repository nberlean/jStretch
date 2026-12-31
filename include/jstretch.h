/* jStretch 2.0.0 - offline time-stretching and pitch-shifting: length and pitch of any sound, one without the other.
   Windows, macOS and Linux, Intel/AMD and ARM, 64 bit. Free for any purpose, closed source: see LICENSE.txt. This header itself
   may be used, changed and copied without conditions. Single notes of a voice are moved by jpitch.h, in the same library.

   One call takes the whole sound and gives the whole result. It allocates memory and uses all cores, so call it from a
   background thread, never from an audio callback. Several calls may run at the same time. The same input gives the same
   output, bit for bit, on every system and processor. */
#ifndef JSTRETCH_H
#define JSTRETCH_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Define JSTRETCH_STATIC when linking the static library (macOS). */
#if defined(JSTRETCH_STATIC)
#define JSTRETCH_API
#elif defined(_WIN32)
#define JSTRETCH_API __declspec(dllimport)
#else
#define JSTRETCH_API __attribute__((visibility("default")))
#endif

#define JSTRETCH_MIN_RATIO 0.05         /* new length / old length: 20 times as short ... */
#define JSTRETCH_MAX_RATIO 20.0         /* ... to 20 times as long */
#define JSTRETCH_MIN_RATE 8000.0        /* sample rate, Hz */
#define JSTRETCH_MAX_RATE 192000.0
#define JSTRETCH_MAX_CHANNELS 2
#define JSTRETCH_MAX_FRAMES 200000000   /* of the source; the result may have twice as many */
#define JSTRETCH_MAX_CENTS 1200.0       /* pitch and formants, up and down: an octave */

/* What kind of sound it is. AUTO listens and chooses; in a long recording the choice may change along the way. */
typedef enum jstretch_mode {
    JSTRETCH_AUTO = 0,
    JSTRETCH_UNIVERSAL = 1,             /* whole songs and everything mixed */
    JSTRETCH_SOLO = 2,                  /* one voice or one melody instrument, without drums */
    JSTRETCH_DRUMS = 3,                 /* drums and percussion */
    JSTRETCH_TONAL = 4                  /* pads, chords, bass */
} jstretch_mode;

typedef enum jstretch_status {
    JSTRETCH_OK = 0,
    JSTRETCH_BAD_ARGUMENT = 1,          /* a null pointer, an unknown mode, an option outside its limits, a wrong number of output frames */
    JSTRETCH_BAD_FORMAT = 2,            /* channels, sample rate or length outside the limits above */
    JSTRETCH_BAD_RATIO = 3,             /* ratio outside 0.05-20, or the result would be too long (a higher pitch is made from a longer sound) */
    JSTRETCH_BAD_SAMPLE = 4,            /* the source holds NaN or infinity */
    JSTRETCH_NO_MEMORY = 5,
    JSTRETCH_FAILED = 6,                /* anything else inside the engine; the output is not valid */
    JSTRETCH_NOTHING_ALLOWED = 7,       /* AUTO may take no mode at all: jstretch_options.allow is empty */
    JSTRETCH_CANCELLED = 8              /* jstretch_cancel_now() was called; the output is not valid */
} jstretch_status;

/* "2.0.0" */
JSTRETCH_API const char* jstretch_version(void);
/* A short English sentence for a status. Never null. */
JSTRETCH_API const char* jstretch_status_text(jstretch_status status);
/* How many frames the result has: frames * ratio, rounded. 0 if the arguments are outside the limits. */
JSTRETCH_API int64_t jstretch_output_frames(int64_t frames, double ratio);

/* Stretches a whole sound.
   input[c]       first sample of channel c, 32-bit float; the next sample of the same channel stands `input_stride` floats later:
                  1 for separate channels, the number of channels for interleaved sound
   ratio          new length / old length; to play at 1.25 times the speed, use 1 / 1.25. At exactly 1 the source is copied
   output[c]      where channel c goes, room for jstretch_output_frames() frames; must not overlap the source
   used           if not null: the mode that was taken, for JSTRETCH_AUTO the one that covers most of the sound
   The result may be louder than 1.0: lower the gain before writing 16 or 24 bits. */
JSTRETCH_API jstretch_status jstretch_render(const float* const* input, int32_t channels, int64_t frames, int32_t input_stride,
                                             double sample_rate, double ratio, jstretch_mode mode,
                                             float* const* output, int64_t output_frames, int32_t output_stride,
                                             jstretch_mode* used);

/* Only listens and says which mode AUTO would take. share, if not null: four numbers 0-1 for UNIVERSAL, SOLO, DRUMS, TONAL. */
JSTRETCH_API jstretch_status jstretch_detect(const float* const* input, int32_t channels, int64_t frames, int32_t input_stride,
                                             double sample_rate, jstretch_mode* mode, float* share);

/* ---- Since 1.3.0: the same with options, among them the pitch. The functions above are these with the normal options. ---- */

/* Which modes AUTO may take, added up. Without drums: options.allow = JSTRETCH_ALLOW_ALL & ~JSTRETCH_ALLOW_DRUMS. AUTO then takes the best one
   of the others. A mode that is named in options.mode is taken in any case. */
#define JSTRETCH_ALLOW_UNIVERSAL 1u
#define JSTRETCH_ALLOW_SOLO 2u
#define JSTRETCH_ALLOW_DRUMS 4u
#define JSTRETCH_ALLOW_TONAL 8u
#define JSTRETCH_ALLOW_ALL 0xFFFFFFFFu  /* also the modes that later versions bring */

/* The button Cancel. Make one, hand it over in options.cancel, press it from any other thread: the call ends within a fraction of a second
   with JSTRETCH_CANCELLED. Once pressed it stays pressed, so take a new one for the next sound. One may serve several calls. */
typedef struct jstretch_cancel jstretch_cancel;
JSTRETCH_API jstretch_cancel* jstretch_cancel_new(void);                /* null if there is no memory */
JSTRETCH_API void jstretch_cancel_now(jstretch_cancel* cancel);         /* from any thread, as often as you like. Null: nothing happens */
JSTRETCH_API void jstretch_cancel_free(jstretch_cancel* cancel);        /* when all calls that were given it have returned. Null: nothing happens */

/* Where the colour of a voice or an instrument (its formants) goes when the pitch moves. */
#define JSTRETCH_FORMANTS_AUTO 0        /* it stays; only drums alone go along, as on a sampler */
#define JSTRETCH_FORMANTS_KEEP 1        /* it stays */
#define JSTRETCH_FORMANTS_MOVE 2        /* it goes along with the pitch, as on a tape */
#define JSTRETCH_FORMANTS_CENTS 3       /* it moves by options.formant_cents, also when the pitch stays: up is a smaller throat, down a larger one */

typedef struct jstretch_options {
    uint32_t size;                      /* bytes, written by jstretch_options_init(). Later versions add fields at the end: the size tells which ones your program has */
    int32_t mode;                       /* a jstretch_mode; normally AUTO */
    uint32_t allow;                     /* JSTRETCH_ALLOW_..., only looked at for AUTO; normally ALL */
    float drum_ring;                    /* 0-1, how strokes die away in every mode. 1 (normal): as fast as they were recorded, so slower music has more air
                                           between them. 0: drawn out or shortened with the music, as usual in other programs. In between: a mixture */
    jstretch_cancel* cancel;            /* normally null */
    /* ---- since 2.0.0. Zero is normal for all of them ---- */
    double cents;                       /* how far the pitch moves, -1200 to 1200; 100 = a semitone. The length is the ratio alone; for the pitch alone: ratio 1 */
    double formant_cents;               /* -1200 to 1200, only for JSTRETCH_FORMANTS_CENTS */
    int32_t formants;                   /* JSTRETCH_FORMANTS_... */
    int32_t threads;                    /* at most so many, the calling one included; 0 = one for every core. The result is the same with any number. All of them work with
                                           the priority of the thread that made the call (macOS: its class of service) */
    void (*progress)(void* user, double done);      /* called now and then by the thread that made the call, with 0-1 that never falls. Has to return quickly and must not throw */
    void* user;                         /* handed to `progress` */
} jstretch_options;

/* What was played where: frames of the source. The passages follow one another and cover all of it. */
typedef struct jstretch_passage {
    int64_t from, to;
    int32_t mode;                       /* a jstretch_mode, never AUTO */
    int32_t zero;                       /* kept free */
} jstretch_passage;

/* The normal options. size: sizeof(jstretch_options) of your program. Always begin with this, then change what you want. */
JSTRETCH_API void jstretch_options_init(jstretch_options* options, uint32_t size);

/* jstretch_render() with options (null: the normal ones). At ratio 1 with pitch and formants in place the source is copied.
   passages, count   may both be null. Before the call *count says how many passages there is room for, afterwards how many there are; what does not
                     fit is left out. One passage a second and one more is always room enough */
JSTRETCH_API jstretch_status jstretch_render_with(const float* const* input, int32_t channels, int64_t frames, int32_t input_stride,
                                                  double sample_rate, double ratio, const jstretch_options* options,
                                                  float* const* output, int64_t output_frames, int32_t output_stride,
                                                  jstretch_mode* used, jstretch_passage* passages, int64_t* count);

/* jstretch_detect() with options: which of the allowed modes AUTO would take at this ratio and pitch (both have a say in it). options->mode is not looked at.
   share still says what kind of sound it is, also for modes that are not allowed. */
JSTRETCH_API jstretch_status jstretch_detect_with(const float* const* input, int32_t channels, int64_t frames, int32_t input_stride,
                                                  double sample_rate, double ratio, const jstretch_options* options,
                                                  jstretch_mode* mode, float* share);
#ifdef __cplusplus
}
#endif
#endif
