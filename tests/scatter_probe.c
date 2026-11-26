#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

#include "../src/dsp/scatter.c"

int main(int argc, char **argv)
{
    FILE *input;
    FILE *output;
    long bytes;
    int frames;
    float *source;
    int16_t *audio;
    scatter_state_t state;
    if (argc != 8) return 2;
    input = fopen(argv[1], "rb");
    if (!input) return 3;
    fseek(input, 0, SEEK_END); bytes = ftell(input); rewind(input);
    frames = (int)(bytes / (long)(sizeof(float) * 2));
    source = (float *)malloc((size_t)bytes);
    audio = (int16_t *)malloc((size_t)frames * 2 * sizeof(int16_t));
    if (!source || !audio || fread(source, 1, (size_t)bytes, input) != (size_t)bytes) return 4;
    fclose(input);
    for (int i = 0; i < frames * 2; ++i) audio[i] = esspee_float_to_i16(source[i]);
    if (scatter_init(&state, 48000) != 0) return 5;
    state.params.type = atoi(argv[3]);
    state.params.depth = atoi(argv[4]);
    state.params.enabled = atoi(argv[5]);
    state.params.speed = atoi(argv[6]);
    state.step_frames = atoi(argv[7]);
    scatter_process(&state, audio, frames);
    for (int i = 0; i < frames * 2; ++i) source[i] = esspee_i16_to_float(audio[i]);
    output = fopen(argv[2], "wb");
    if (!output || fwrite(source, 1, (size_t)bytes, output) != (size_t)bytes) return 6;
    fclose(output); scatter_destroy(&state); free(source); free(audio); return 0;
}