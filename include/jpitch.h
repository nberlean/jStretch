/* jStretch pitch - the engine of a hand tuner for one voice: look at a recording once, move, bend and lengthen its notes, hear the result at once.

   1. jpitch_analyse() looks at the whole recording (seconds for a song; from a background thread). The handle never changes afterwards.
   2. jpitch_track() and jpitch_notes() give what an editor draws.
   3. jpitch_plan_new() takes the edits as curves over the time of the source (milliseconds). jpitch_hand_curve() makes such a curve from the
      notes of an editor; jpitch_note_curve() is a shorter way for notes just as they were found.
   4. jpitch_plan_changed() says which piece of the result an edit has changed.
   5. jpitch_render() gives any piece of the result; it is bit for bit the same piece of the whole. Handles are only read:
      any number of threads may render from the same plan at the same time.

   Nothing is judged by the recording as a whole: what is loud is asked within 0.8 s to both sides, the course of the pitch may look about
   1.5 s ahead, rarely up to 3 s. A cut or a new take changes the analysis only near by (the last bits of the numbers may differ later on).

   Where pitch, formants and time are unchanged the result is the source, bit for bit. The same input gives the same output on every system.
   All times are seconds, pitches are cents (100 = a semitone). Nothing throws across this interface.
   Part of jStretch: freeware, closed source. This header itself may be used and copied freely. */
#ifndef JPITCH_H
#define JPITCH_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#if defined(JSTRETCH_STATIC) || defined(JPITCH_STATIC)
#define JPITCH_API
#elif defined(_WIN32) && defined(JPITCH_BUILD)
#define JPITCH_API __declspec(dllexport)
#elif defined(_WIN32)
#define JPITCH_API __declspec(dllimport)
#else
#define JPITCH_API __attribute__((visibility("default")))
#endif
#define JPITCH_MAX_CHANNELS 8
#define JPITCH_MIN_RATE 8000.0
#define JPITCH_MAX_RATE 192000.0
#define JPITCH_MAX_FRAMES 200000000
#define JPITCH_MAX_CENTS 3600.0         /* pitch, up and down; formants half as much */

typedef enum jpitch_status {
    JPITCH_OK=0,
    JPITCH_BAD_ARGUMENT=1,              /* a null pointer, a piece outside the result, an unknown option */
    JPITCH_BAD_FORMAT=2,                /* channels, sample rate or length outside the limits */
    JPITCH_BAD_EDIT=3,                  /* points out of order, values outside the limits, a map that runs backwards */
    JPITCH_BAD_SAMPLE=4,                /* the source holds NaN or infinity */
    JPITCH_NO_MEMORY=5,
    JPITCH_FAILED=6,
    JPITCH_NOT_MADE=7,                  /* the mode `any` (chords, mixes) is not made yet */
    JPITCH_CANCELLED=8                  /* jstretch_cancel_now() was called */
} jpitch_status;

typedef struct jpitch_voice jpitch_voice;       /* a recording that was looked at; keeps its own copy of the sound */
typedef struct jpitch_plan jpitch_plan;         /* edits of it; must be freed before the voice */

typedef struct jpitch_frame {double time,hz,voiced,level;} jpitch_frame;                /* every 5 ms; voiced 0..1, level in dB */
typedef struct jpitch_note {double start,end,centre,drift,vibrato_depth,vibrato_rate;} jpitch_note;   /* centre: cents above A4=440 Hz; drift: cents from the beginning to the end; depth: cents to one side; rate: Hz */
typedef struct jpitch_point {double time,cents,formant;} jpitch_point;                  /* time of the source; straight lines between the points, the ends hold */
typedef struct jpitch_gain {double time,db;} jpitch_gain;
typedef struct jpitch_time {double source,output;} jpitch_time;                         /* both must grow; straight lines between, the first and the last one go on */
typedef struct jpitch_note_edit {
    int32_t note;                       /* index in the list of jpitch_notes */
    double centre;                      /* the new centre, cents above A4 */
    double drift,vibrato;               /* how much of them stays: 1 as sung, 0 none, 2 twice as much */
    double transition;                  /* seconds: how long the way from and to the neighbours takes. JPITCH_AS_SUNG: scoops, falls and glides keep the
                                           shape and the speed they were sung with, only their ends move; `drift` then means only the slow drift of the held part.
                                           JPITCH_STEPS: at once, and what leaves the note far enough stands on semitones */
    double formant;                     /* cents, 0 = the throat stays */
} jpitch_note_edit;

#define JPITCH_AS_SUNG (-1.0)           /* for a transition or a way */
#define JPITCH_STEPS (-2.0)
#define JPITCH_NATURAL (-3.0)           /* only for the ways of a jpitch_hand_note */

/* The notes of an editor. The list belongs to the editor: it begins with the notes of jpitch_notes(); to cut, join, add or remove a note or to move a
   border is a change of this list and nothing else, for a note is just a stretch of the source and may begin and end anywhere. What the list leaves out is
   as it was sung. jpitch_describe() says how such a stretch was sung. Every call gets the whole list, nothing is kept in between. jpitch_hand_new() makes a note at which nothing is changed. */
typedef struct jpitch_hand_note {
    double start,end;                   /* seconds of the source. In order, none overlaps another. A note that begins where the last one ends is its neighbour: the voice goes from one to the other */
    double shift;                       /* cents, the whole note up or down: it is heard at the centre of jpitch_describe() plus this. Neighbours with the same shift keep the way between them */
    double drift,vibrato,unrest;        /* how much of each stays, 0..4: 1 as sung, 0 none. Drift: what moves slowly while the note is held; vibrato: its regular swing;
                                           unrest: the small rest, without it a voice sounds like plastic. The centre stays where it is */
    double way_in,way_out;              /* how the voice comes and how it leaves: JPITCH_NATURAL: as it was sung, and where the leap has become another one as this singer
                                           sings such a leap; JPITCH_AS_SUNG; JPITCH_STEPS: at once; or seconds. Between neighbours way_out counts before the border
                                           and way_in behind it; after a pause way_in is the scoop, before one way_out the fall: what was sung there, so many seconds
                                           long (0 or JPITCH_STEPS: gone). Where nobody slid there is nothing to stretch */
    double add_depth,add_rate,add_begin;      /* a vibrato for a note that was sung without: cents to one side, 0..300 (0: none); Hz, 2..12 (0: as this singer's); seconds from the beginning of the note (below 0: natural) */
    double formant;                     /* cents, 0 = the throat stays */
} jpitch_hand_note;
typedef struct jpitch_manner {          /* the habits of a singer, for JPITCH_NATURAL and for added vibrato */
    double way,way_more;                /* seconds from 10 to 90 % of a leap of two semitones; seconds more for every further one */
    double vibrato_rate,vibrato_depth,vibrato_begin;      /* Hz, cents to one side, where an added one begins: seconds after the voice has come to a long note, on a short one sooner */
    int32_t ways,vibratos;              /* how many were heard; with few of them the numbers lean on those of other singers */
} jpitch_manner;

JPITCH_API const char* jpitch_version(void);
JPITCH_API const char* jpitch_status_text(jpitch_status s);

/* input[c]: first sample of channel c, the next one stands `stride` floats later. threads: 0 = all cores. options: null, or "name=value,..." (development) */
JPITCH_API jpitch_status jpitch_analyse(const float* const* input,int32_t channels,int64_t frames,int32_t stride,double rate,int32_t threads,const char* options,jpitch_voice** out);
/* Since 0.5.0: the same with a button Cancel, a sign of life and a limit of threads. */
struct jstretch_cancel;                 /* made, pressed and freed by the functions of jstretch.h */
typedef struct jpitch_watch {
    uint32_t size;                      /* bytes, written by jpitch_watch_init(). Later versions add fields at the end */
    int32_t threads;                    /* at most so many, the calling one included; 0 = all cores */
    struct jstretch_cancel* cancel;     /* once pressed the call ends within a fraction of a second with JPITCH_CANCELLED. Normally null */
    void (*progress)(void* user,double done);      /* called by the thread that made the call, now and then, with 0..1 that never falls. Normally null */
    void* user;                         /* whatever `progress` wants to have back */
} jpitch_watch;
JPITCH_API void jpitch_watch_init(jpitch_watch* w,uint32_t size);      /* size: sizeof(jpitch_watch) of your program. Always begin with this */
JPITCH_API jpitch_status jpitch_analyse_with(const float* const* input,int32_t channels,int64_t frames,int32_t stride,double rate,const jpitch_watch* watch,jpitch_voice** out);
JPITCH_API void jpitch_voice_free(jpitch_voice* v);

/* Both return how many there are and fill at most `most` of them. */
JPITCH_API int64_t jpitch_track(const jpitch_voice* v,jpitch_frame* out,int64_t most);
JPITCH_API int64_t jpitch_notes(const jpitch_voice* v,jpitch_note* out,int64_t most);
/* The middles of all periods, samples of the source (for drawing and for checks). */
JPITCH_API int64_t jpitch_marks(const jpitch_voice* v,double* out,int64_t most);

/* A pitch curve from edited notes. Notes that are not in the list stay as they were sung. Returns the number of points, fills at most `most`; -1: a wrong argument. */
JPITCH_API int64_t jpitch_note_curve(const jpitch_voice* v,const jpitch_note_edit* edits,int64_t count,jpitch_point* out,int64_t most);

/* How the voice sings from start to end (seconds, the same numbers as in jpitch_notes for the same borders). JPITCH_BAD_EDIT: there is no voice in it, `out` stays as it was. */
JPITCH_API jpitch_status jpitch_describe(const jpitch_voice* v,double start,double end,jpitch_note* out);
/* A note at which nothing is changed: shift, formant and added vibrato 0, all shares 1, both ways JPITCH_NATURAL. */
JPITCH_API jpitch_status jpitch_hand_new(double start,double end,jpitch_hand_note* out);
/* The whole list of the editor -> the curve for jpitch_plan_new. Outside of changed notes and the ways to their neighbours it is exactly 0, on a note that is only
   shifted exactly the shift; of an untouched neighbour at most the way that leads to the changed note is sung anew, never the part that is held.
   manner: null = as heard in this recording. Returns the number of points and fills at most `most`; 420 for every second of the recording and 4 for every note
   are always enough, so one call will do. -1: a wrong argument (order, limits). A few milliseconds for a song. */
JPITCH_API int64_t jpitch_hand_curve(const jpitch_voice* v,const jpitch_hand_note* notes,int64_t count,const jpitch_manner* manner,jpitch_point* out,int64_t most);
/* The habits of the singer of this recording. May be changed by hand, or taken from another take of the same singer. */
JPITCH_API jpitch_status jpitch_manner_of(const jpitch_voice* v,jpitch_manner* out);
/* The semitone next to `cents`, or, with note = 0..127 (MIDI, 69 = A4), that note; in cents above A4 = 440 Hz. reference: where the song is tuned, cents from 440 Hz.
   The shift that puts a note there: jpitch_snap(centre,reference,-1) - centre. */
JPITCH_API double jpitch_snap(double cents,double reference,int32_t note);

/* Every list may be null with 0 points: nothing changes there. */
JPITCH_API jpitch_status jpitch_plan_new(const jpitch_voice* v,const jpitch_point* points,int64_t point_count,const jpitch_time* times,int64_t time_count,const jpitch_gain* gains,int64_t gain_count,jpitch_plan** out);
JPITCH_API void jpitch_plan_free(jpitch_plan* p);
JPITCH_API int64_t jpitch_output_frames(const jpitch_plan* p);
/* What an edit has changed: the smallest single piece from <= n < to of the result of `after`; everything before and behind it is, bit for bit, in the
   result of `before` at the same place. If the length has changed the piece goes to the end. So an editor keeps the plan of what it is playing, makes the
   new one, asks here and renders only this piece. Takes well under a millisecond for a song without gains.
   1: something has changed, 0: nothing (from = to = 0), -1: a wrong argument or plans of two recordings. */
JPITCH_API int32_t jpitch_plan_changed(const jpitch_plan* before,const jpitch_plan* after,int64_t* from,int64_t* to);
/* Samples from <= n < to of the result. output[c]: first sample of the piece in channel c. threads: 1 = only the calling one, 0 = all cores. */
JPITCH_API jpitch_status jpitch_render(const jpitch_plan* p,int64_t from,int64_t to,float* const* output,int32_t stride,int32_t threads);
#ifdef __cplusplus
}
#endif
#endif
