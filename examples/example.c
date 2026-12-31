/* A chord of two seconds becomes three seconds long. */
#include "jstretch.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    const int rate = 44100, frames = 2 * rate;
    const double ratio = 1.5;                                   /* new length / old length */
    const int64_t length = jstretch_output_frames(frames, ratio);
    float* left = malloc(frames * sizeof(float)); float* right = malloc(frames * sizeof(float));
    float* out[2]; const float* in[2]; jstretch_mode used; jstretch_status status; int i;
    out[0] = malloc((size_t)length * sizeof(float)); out[1] = malloc((size_t)length * sizeof(float));
    if (!left || !right || !out[0] || !out[1]) return 1;
    for (i = 0; i < frames; i++) {
        const double t = 6.283185307179586 * i / rate;
        left[i] = (float)(0.2 * sin(220 * t) + 0.1 * sin(330 * t)); right[i] = (float)(0.2 * sin(220 * t) + 0.1 * sin(440 * t));
    }
    in[0] = left; in[1] = right;
    status = jstretch_render(in, 2, frames, 1, rate, ratio, JSTRETCH_AUTO, out, length, 1, &used);
    if (status != JSTRETCH_OK) { puts(jstretch_status_text(status)); return 1; }
    printf("jStretch %s: %d frames became %d, mode %d\n", jstretch_version(), frames, (int)length, (int)used);
    free(left); free(right); free(out[0]); free(out[1]);
    return 0;
}
