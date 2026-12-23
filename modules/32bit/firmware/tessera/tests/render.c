// Runs the whole tessera app over a raw s16le stereo 44.1 kHz file with a simulated MIDI clock.
//   ./render in.raw out.raw <bpm> [<seconds>:<control>=<value> ...]
// Controls: cc20..cc25 (0..127), cv0 / cv1 (0..1), note (0 = off). Events in time order.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "apps/bm_app_tessera.h"

static int64_t now_us;
int64_t esp_timer_get_time(void) { return now_us; }
void bm_set_led_brightness(float level) { (void)level; }

int main(int argc, char **argv) {
    if (argc < 4) return fprintf(stderr, "usage: render in.raw out.raw bpm [t:ctl=v ...]\n"), 2;
    FILE *in = fopen(argv[1], "rb"), *out = fopen(argv[2], "wb");
    if (!in || !out) return perror("render"), 1;
    const double tick_us = 60e6 / atof(argv[3]) / 24.0;
    bm_app_t app = bm_load_app_tessera();
    app.init((bm_app_host_t){.sample_rate = 44100});
    bm_app_tessera_on_midi_realtime(0xFA);
    double next_tick = 0;
    int ev = 4;
    int16_t a[128], b[128];
    for (int64_t frame = 0; fread(a, 4, 64, in) == 64; frame += 64) {
        now_us = frame * 1000000 / 44100;
        while ((double)now_us >= next_tick) {
            bm_app_tessera_on_midi_realtime(0xF8);
            next_tick += tick_us;
        }
        for (; ev < argc; ev++) {
            double t, v;
            char ctl[8];
            if (sscanf(argv[ev], "%lf:%7[^=]=%lf", &t, ctl, &v) != 3) return fprintf(stderr, "bad %s\n", argv[ev]), 2;
            if (t * 1e6 > (double)now_us) break;
            if (!strncmp(ctl, "cc", 2)) app.on_midi_cc(0, (uint8_t)atoi(ctl + 2), (uint8_t)v);
            else if (!strncmp(ctl, "cv", 2)) app.on_cv_change((uint8_t)atoi(ctl + 2), (float)v);
            else if (v > 0) app.on_midi_note_on(0, (uint8_t)v, 100);
        }
        app.process_audio(128, a, b);
        fwrite(b, 4, 64, out);
    }
    app.destroy();
    fclose(in);
    fclose(out);
    return 0;
}
