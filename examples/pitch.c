/* A chord of ten seconds goes up by three semitones, its length stays; the program shows how far it is. Then the same once more, cancelled on the way. */
#include "jstretch.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {jstretch_cancel* cancel; double stop_at; int shown;} job;

/* Called by the thread that called jstretch_render_with(), with 0-1 that never falls. */
static void progress(void* user, double done) {
    job* j = user;
    const int percent = (int)(100 * done);
    if (done > j->stop_at) {jstretch_cancel_now(j->cancel); return;}        /* a program with a window presses the button from the thread of the window */
    if (percent >= j->shown + 10) {j->shown = percent - percent % 10; printf("%d %% ", j->shown); fflush(stdout);}
}
/* The pitch of a sound with one tone, by counting its periods. */
static double hertz(const float* x, int64_t frames, double rate) {
    int64_t i, first = -1, last = 0, count = -1;
    for (i = frames / 4; i < frames * 3 / 4; i++) if (x[i - 1] <= 0 && x[i] > 0) {if (first < 0) first = i; last = i; count++;}
    return count > 0 ? (double)count * rate / (double)(last - first) : 0;
}

int main(void) {
    const int rate = 48000, frames = 10 * rate;
    float* source = malloc(frames * sizeof(float)); float* result = malloc(frames * sizeof(float));
    const float* in[1]; float* out[1]; jstretch_options options; jstretch_status status; job j; int i;
    if (!source || !result) return 1;
    for (i = 0; i < frames; i++) source[i] = (float)(0.4 * sin(6.283185307179586 * 220 * i / rate));
    in[0] = source; out[0] = result;

    jstretch_options_init(&options, sizeof options);            /* always first */
    options.cents = 300;                                        /* three semitones up */
    options.formants = JSTRETCH_FORMANTS_KEEP;                  /* a voice keeps its colour */
    options.threads = 4;                                        /* leave the other cores alone; 0 takes them all */
    options.progress = progress;
    options.user = &j;

    j.cancel = options.cancel = jstretch_cancel_new(); j.stop_at = 2; j.shown = 0;
    status = jstretch_render_with(in, 1, frames, 1, rate, 1, &options, out, frames, 1, NULL, NULL, NULL);       /* ratio 1: the length stays */
    if (status != JSTRETCH_OK) {puts(jstretch_status_text(status)); return 1;}
    printf("\n%.1f Hz became %.1f Hz\n", hertz(source, frames, rate), hertz(result, frames, rate));
    jstretch_cancel_free(j.cancel);

    j.cancel = options.cancel = jstretch_cancel_new(); j.stop_at = 0.3; j.shown = 0;            /* a new button for every job */
    status = jstretch_render_with(in, 1, frames, 1, rate, 1, &options, out, frames, 1, NULL, NULL, NULL);
    printf("\nstopped: %s\n", jstretch_status_text(status));
    jstretch_cancel_free(j.cancel);
    free(source); free(result);
    return status == JSTRETCH_CANCELLED ? 0 : 1;
}
