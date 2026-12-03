/* SPDX-License-Identifier: GPL-3.0-only
 * FLIPERAMA: renders the cabinets' pixel games (firmware/src/fl_scene.c, the real code) on the host, against a
 * stand-in of the canvas and the audio's note hooks, and writes PPM frames:
 *   cc -O1 -Itests -o build/host/fl_scene_render tests/fl_scene_render.c -lm && build/host/fl_scene_render build/fl_scene
 * Each game gets a two-bar pattern at 120 BPM; frames every 50 ms (40 per game) in the large view (208x94) and
 * one frame of the home card (70x38) and the small card (30x24). tests/fl_scene_sheet.py turns them into PNGs. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <sys/stat.h>

#define NTRK 6
#define NENGINES 43
#define ENGI_ANALOG 0u
#define ENGI_FM6 12u
#define ENGI_BREAK 15u
#define ENGI_EMPTY 21u
#define ENGI_HORT 37u
#define P_MUTE 0
#define PREF_ANIM_OFF 1u
#define RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
typedef struct track { int16_t p[4]; } track_t;
static track_t trk[NTRK];
static uint32_t fm1_ms, ui_prefs;
static uint32_t six_vis_note_at[NTRK];
static uint8_t six_vis_note_vel[NTRK], six_vis_note_pitch[NTRK];
static struct { uint16_t bg, dim; } ux = {RGB(18, 10, 42), RGB(91, 74, 154)};
#define T_BG ux.bg
#define T_DIM ux.dim

#define FBW 240
#define FBH 120
static uint16_t fb[FBH][FBW];
static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static uint32_t str_len(const char *s) { return (uint32_t)strlen(s); }
static int32_t osc_sine(uint32_t ph) { return (int32_t)lrint(sin(ph * (2.0 * M_PI / 4294967296.0)) * 32767.0); }
static uint16_t ux_mix(uint16_t a, uint16_t b, int pct)
{
    int ar = a >> 11, ag = (a >> 5) & 63, ab = a & 31, br = b >> 11, bg = (b >> 5) & 63, bb = b & 31;
    return (uint16_t)(((ar + (br - ar) * pct / 100) << 11) | ((ag + (bg - ag) * pct / 100) << 5) | (ab + (bb - ab) * pct / 100));
}
static void cv_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    for (int yy = y; yy < y + h; yy++)
        for (int xx = x; xx < x + w; xx++)
            if (xx >= 0 && yy >= 0 && xx < FBW && yy < FBH) fb[yy][xx] = c;
}
static void cv_frame(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    cv_rect(x, y, w, 1, c); cv_rect(x, y + h - 1, w, 1, c); cv_rect(x, y, 1, h, c); cv_rect(x + w - 1, y, 1, h, c);
}

#include "../firmware/src/fl_scene.c"

static void save(const char *dir, const char *name, int x0, int y0, int w, int h)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int y = y0; y < y0 + h; y++)
        for (int x = x0; x < x0 + w; x++) {
            uint16_t c = fb[y][x];
            unsigned char px[3] = {(unsigned char)((c >> 11) * 255 / 31), (unsigned char)(((c >> 5) & 63) * 255 / 63), (unsigned char)((c & 31) * 255 / 31)};
            fwrite(px, 1, 3, f);
        }
    fclose(f);
}

/* a game's two bars: the notes on 16th steps at 120 BPM (125 ms), 0 = rest */
static const struct { const char *name; unsigned engine; uint8_t notes[32]; } GAMES[] = {
    {"corredor", ENGI_ANALOG, {69,0,72,0,74,76,0,74, 72,0,69,0,67,0,69,0, 69,0,72,0,74,76,0,79, 76,0,74,72,74,0,0,0}},
    {"penalti", ENGI_HORT, {36,0,42,0,38,0,42,36, 36,0,42,0,38,0,42,0, 36,0,42,0,38,0,42,36, 0,36,42,0,38,0,38,42}},
    {"reveillon", ENGI_FM6, {69,72,76,0,81,0,0,0, 65,69,72,0,77,0,0,0, 60,64,67,0,72,0,0,0, 67,71,74,0,79,0,0,0}},
};

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "build/fl_scene";
    mkdir(dir, 0755);
    for (unsigned g = 0; g < sizeof GAMES / sizeof GAMES[0]; g++) {
        memset(fl_st, 0, sizeof fl_st);
        memset(six_vis_note_at, 0, sizeof six_vis_note_at);
        unsigned k = g % NTRK, step = 0;
        uint32_t next = 1000;
        char name[64];
        /* two seconds of attract mode, then the pattern; a frame every 50 ms from the first note on */
        for (fm1_ms = 1000; fm1_ms < 1000 + 4000; fm1_ms += 5) {
            if (fm1_ms >= next + 400 && step < 64) {                    /* (the pattern starts 400 ms in) */
                unsigned n = GAMES[g].notes[step % 32];
                if (n) { six_vis_note_at[k] = fm1_ms + 1; six_vis_note_vel[k] = 100; six_vis_note_pitch[k] = (uint8_t)n; }
                step++; next += 125;
            }
            if ((fm1_ms - 1000) % 50 == 0) {
                cv_rect(0, 0, FBW, FBH, T_BG);
                fl_draw(&trk[k], GAMES[g].engine, 100, 0, 16, 16, 208, 94, 0xffff);
                unsigned frame = (fm1_ms - 1000) / 50;
                if (frame >= 8 && frame < 48) { snprintf(name, sizeof name, "%s_%02u", GAMES[g].name, frame - 8); save(dir, name, 16, 16, 208, 94); }
                if (frame == 2) { snprintf(name, sizeof name, "%s_attract", GAMES[g].name); save(dir, name, 16, 16, 208, 94); }
            }
        }
        cv_rect(0, 0, FBW, FBH, T_BG);
        fl_draw(&trk[k], GAMES[g].engine, 100, 0, 0, 0, 70, 38, 0xffff);
        fl_draw(&trk[k], GAMES[g].engine, 100, 0, 80, 0, 30, 24, 0xffff);
        snprintf(name, sizeof name, "%s_cards", GAMES[g].name);
        save(dir, name, 0, 0, 112, 38);
    }
    printf("fl_scene: frames in %s\n", dir);
    return 0;
}
