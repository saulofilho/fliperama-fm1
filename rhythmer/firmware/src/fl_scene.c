/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 saulofilho
 * FLIPERAMA: the cabinets' pixel games. The music plays them. A scene reads only what the audio did (voice.c's
 * six_vis_note_at / _vel / _pitch, the track's notes) and the clock; with no note for a while it shows its attract
 * mode. Pixel art on a logical grid: 2x2 LCD pixels in the large view (208x94 -> 104x47), 1x1 on the home cards.
 * UI thread only. All motion is a closed formula of the time since an event, so the state per track is a few
 * timestamps and counters (no particles in RAM, no heap).
 * Original games and characters; nothing is taken from an existing game. */

enum { FL_CORREDOR, FL_PENALTI, FL_REVEILLON };

/* the game a track shows, by its engine (until the six chips exist: the synths run, the drums take penalties,
 * FM sets off fireworks) */
static unsigned fl_game(unsigned e)
{
    if (e == ENGI_HORT || e == ENGI_BREAK) return FL_PENALTI;
    if (e == ENGI_FM6) return FL_REVEILLON;
    return FL_CORREDOR;
}

typedef struct {
    uint32_t last_at;            /* six_vis_note_at seen last: a new value is a new note */
    uint32_t a_t, b_t, c_t;      /* the game's event times (ms) */
    uint16_t score, score2;
    uint8_t game, n, pitch, side, side2, flag, ax, ay;
} fl_state_t;
static fl_state_t fl_st[NTRK];

static struct { int ox, oy, s, w, h, dim; uint32_t now; } fl;   /* the scene being drawn */

static uint32_t fl_hash(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
static uint16_t fl_col(uint16_t c) { return fl.dim ? ux_mix(T_BG, c, 30) : c; }
/* a rectangle on the logical grid, clipped to the scene */
static void fl_rect(int x, int y, int w, int h, uint16_t c)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > fl.w) w = fl.w - x;
    if (y + h > fl.h) h = fl.h - y;
    if (w <= 0 || h <= 0) return;
    cv_rect(fl.ox + x * fl.s, fl.oy + y * fl.s, w * fl.s, h * fl.s, fl_col(c));
}
static void fl_px(int x, int y, uint16_t c) { fl_rect(x, y, 1, 1, c); }
/* vertical colour bands with a checkered seam between them (no smooth gradients on the screen) */
static void fl_bands(const uint16_t *c, int n, int y0, int y1)
{
    for (int i = 0; i < n; i++) fl_rect(0, y0 + (y1 - y0) * i / n, fl.w, (y1 - y0) / n + 1, c[i]);
    for (int i = 1; i < n; i++) {
        int yb = y0 + (y1 - y0) * i / n;
        for (int x = 0; x < fl.w; x += 2) { fl_px(x, yb, c[i - 1]); if ((x & 3) == 0) fl_px(x + 1, yb + 1, c[i - 1]); }
    }
}
static void fl_disc(int cx, int cy, int r, uint16_t c)
{
    for (int y = -r; y <= r; y++) {
        int w = 0;
        while ((w + 1) * (w + 1) + y * y <= r * r) w++;
        fl_rect(cx - w, cy + y, w * 2 + 1, 1, c);
    }
}
/* a sprite of rows; '.' is clear, the other letters index map[] ('a' = 0) */
static void fl_sprite(const char *const *rows, int nrows, const uint16_t *map, int x, int y, int flip)
{
    for (int r = 0; r < nrows; r++) {
        const char *row = rows[r];
        int len = (int)str_len(row);
        for (int c = 0; c < len; c++) {
            char ch = row[flip ? len - 1 - c : c];
            if (ch != '.') fl_px(x + c, y + r, map[ch - 'a']);
        }
    }
}

/* the 3x5 pixel font of the cabinets (bit 4 = left) */
static const uint8_t FL_FONT[37][5] = {
    {2,5,7,5,5},{6,5,6,5,6},{3,4,4,4,3},{6,5,5,5,6},{7,4,6,4,7},{7,4,6,4,4},{3,4,5,5,3},{5,5,7,5,5},{7,2,2,2,7},
    {1,1,1,5,2},{5,5,6,5,5},{4,4,4,4,7},{5,7,7,5,5},{6,5,5,5,5},{2,5,5,5,2},{6,5,6,4,4},{2,5,5,6,3},{6,5,6,5,5},
    {3,4,2,1,6},{7,2,2,2,2},{5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},{5,5,2,2,2},{7,1,2,4,7},
    {7,5,5,5,7},{2,6,2,2,7},{6,1,2,4,7},{6,1,2,1,6},{5,5,7,1,1},{7,4,6,1,6},{3,4,7,5,7},{7,1,1,2,2},{7,5,7,5,7},{7,5,7,1,6},
    {2,2,2,0,2}};
static int fl_text(const char *s, int x, int y, uint16_t c, int k)
{
    for (; *s; s++, x += 4 * k) {
        int i = *s >= 'A' && *s <= 'Z' ? *s - 'A' : *s >= '0' && *s <= '9' ? 26 + *s - '0' : *s == '!' ? 36 : -1;
        if (i < 0) continue;
        for (int r = 0; r < 5; r++)
            for (int b = 0; b < 3; b++)
                if ((FL_FONT[i][r] >> (2 - b)) & 1) fl_rect(x + b * k, y + r * k, k, k, c);
    }
    return x;
}
static int fl_text_w(const char *s, int k) { return (int)str_len(s) * 4 * k - k; }
static void fl_text_c(const char *s, int y, uint16_t c, int k)
{
    int x = (fl.w - fl_text_w(s, k)) / 2;
    fl_text(s, x + k, y + k, RGB(0, 0, 0), k);
    fl_text(s, x, y, c, k);
}
static void fl_num(unsigned v, int digits, int x, int y, uint16_t c)
{
    char b[8];
    for (int i = digits - 1; i >= 0; i--) { b[i] = (char)('0' + v % 10u); v /= 10u; }
    b[digits] = 0;
    fl_text(b, x, y, c, 1);
}
/* attract mode: no note for two seconds; INSIRA FICHA blinks */
static void fl_attract(const fl_state_t *st, uint16_t c)
{
    if (fl.dim || fl.h < 30) return;
    if (fl.now - st->last_at < 2000u && st->last_at) return;
    if ((fl.now / 625u) & 1u) return;
    fl_text_c("INSIRA FICHA", fl.h - 7, c, 1);
}

#define FL_CREAM RGB(243, 233, 210)
#define FL_GOLD RGB(242, 193, 78)
#define FL_RED RGB(226, 61, 40)
#define FL_CYAN RGB(62, 193, 211)
#define FL_PINK RGB(224, 69, 123)
#define FL_INK RGB(27, 22, 48)

/* ---- CORREDOR: a runner across the rooftops at dusk; every note is a jump, higher for a higher note ---- */
static void fl_corredor_note(fl_state_t *st, unsigned pitch)
{
    int jh = fl.h / 5 + ((int)pitch - 64) * fl.h / 70;
    st->a_t = fl.now;
    st->ay = (uint8_t)clamp(jh, fl.h / 6, fl.h * 5 / 9);
    st->score = (uint16_t)((st->score + 10u) % 100000u);
}
static void fl_corredor(fl_state_t *st)
{
    static const uint16_t sky[6] = {RGB(26,18,56), RGB(46,26,82), RGB(92,36,104), RGB(168,52,111), RGB(224,69,123), RGB(242,137,78)};
    static const char *const run0[8] = {"..aa.", "..aa.", ".bbb.", "b.bb.", "..bbb", ".c.c.", "c...c", "c...."};
    static const char *const run1[8] = {"..aa.", "..aa.", ".bbb.", ".bbb.", "..bb.", "..cc.", ".c.c.", "..c.."};
    static const char *const jump[8] = {"..aa.", "b.aa.", ".bbbb", "..bb.", "..bb.", ".cc.c", "c....", "....."};
    static const uint16_t map[3] = {FL_CREAM, FL_RED, FL_CYAN};
    int ground = fl.h - (fl.h / 5 > 6 ? fl.h / 5 : 6);
    uint32_t now = fl.now, age = now - st->a_t;
    fl_bands(sky, 6, 0, ground);
    int glow = st->last_at && now - st->last_at < 200u;
    fl_disc(fl.w - fl.w / 6, fl.h / 4, fl.h / 8 + glow, RGB(246, 222, 141));
    int sp = (int)(now * 16u / 1000u);
    for (int k = -1; k < fl.w / 10 + 2; k++) {
        int idx = sp / 10 + k, x = k * 10 - sp % 10, hh = fl.h / 5 + (int)(fl_hash((uint32_t)idx) % (uint32_t)(fl.h / 3 + 1));
        fl_rect(x, ground - hh, 10, hh, RGB(42, 23, 72));
        if (fl_hash((uint32_t)idx + 3u) & 1u) fl_rect(x + 3, ground - hh + 3, 2, 2, RGB(92, 36, 104));
    }
    int sp2 = (int)(now * 44u / 1000u);
    for (int k = -1; k < fl.w / 26 + 2; k++) {
        int idx = sp2 / 26 + k, x = k * 26 - sp2 % 26;
        fl_rect(x, ground, 24, fl.h - ground, RGB(18, 12, 34));
        fl_rect(x, ground, 24, 1, RGB(58, 42, 92));
        for (int wx = 0; wx < 3; wx++)
            if (fl_hash((uint32_t)(idx * 7 + wx)) % 9u > 4u) fl_rect(x + 3 + wx * 7, ground + 3, 3, 3, FL_GOLD);
    }
    int rx = fl.w / 4, ry = ground - 8;
    if (st->a_t && age < 340u) {
        ry -= (int)((uint32_t)st->ay * 4u * age * (340u - age) / (340u * 340u));
        fl_sprite(jump, 8, map, rx, ry, 0);
    } else fl_sprite((now / 83u) & 1u ? run1 : run0, 8, map, rx, ry, 0);
    if (st->a_t && age < 500u) {   /* the coin of the jump, rising and fading */
        int cy = ground - 8 - st->ay - 4 - (int)(age * 24u / 1000u);
        uint16_t c = age < 200u ? FL_GOLD : FL_CREAM;
        fl_rect(rx + 1, cy, 3, 3, c);
        if (age > 100u) { fl_px(rx - 1, cy + 1, c); fl_px(rx + 5, cy + 1, c); fl_px(rx + 2, cy - 2, c); }
    }
    if (fl.h >= 30) { fl_text("PLACAR", 2, 2, FL_CREAM, 1); fl_num(st->score, 5, 2, 9, FL_GOLD); }
    fl_attract(st, FL_CREAM);
}

/* ---- PÊNALTI: the kick shoots, the snare makes the keeper dive, the hi-hat stirs the crowd ---- */
static void fl_penalti_note(fl_state_t *st, unsigned pitch)
{
    uint32_t r = fl_hash(fl.now ^ pitch);
    if (pitch <= 36u) {                                   /* kick (GM 35, 36) and anything below: a shot */
        st->a_t = fl.now; st->side = (uint8_t)(r & 1u); st->flag &= (uint8_t)~1u;
        st->ay = (uint8_t)((r >> 8) % 3u);
    } else if (pitch <= 40u) {                            /* snare, rim, clap: the keeper dives */
        st->b_t = fl.now; st->side2 = (uint8_t)((r >> 4) & 1u);
    } else st->c_t = fl.now;                              /* hats, cymbals, toms: the crowd */
}
static void fl_penalti(fl_state_t *st)
{
    static const char *const keep[7] = {".aaa.", ".aaa.", "cbbbc", ".bbb.", ".bbb.", ".d.d.", ".d.d."};
    static const char *const dive[3] = {"cbbbbaaa.", "dbbbbaaa.", "d.bbb...."};
    static const char *const kicker[7] = {".aaa.", ".aaa.", ".bbb.", "b.b.b", ".bbb.", ".d.d.", ".d.d."};
    static const uint16_t km[4] = {FL_CREAM, FL_GOLD, FL_RED, FL_INK};
    static const uint16_t pm[4] = {FL_CREAM, FL_CYAN, FL_CREAM, FL_INK};
    static const uint16_t crowd[6] = {FL_RED, FL_GOLD, FL_CREAM, FL_CYAN, FL_PINK, RGB(123, 211, 137)};
    uint32_t now = fl.now;
    int top = fl.h / 5, gx = fl.w - 12, gy0 = fl.h / 3, gy1 = fl.h - 4;
    for (int y = top; y < fl.h; y += 6) fl_rect(0, y, fl.w, 6, ((y - top) / 6) & 1 ? RGB(62, 142, 65) : RGB(70, 160, 73));
    fl_rect(0, 0, fl.w, top, FL_INK);
    uint32_t seed = st->c_t / 40u;
    int stir = st->c_t && now - st->c_t < 90u;
    for (int x = 1; x < fl.w; x += 3)
        for (int y = 1; y < top - 1; y += 3)
            fl_rect(x, y - (stir && (fl_hash((uint32_t)x + seed) & 3u) == 0u), 2, 2, crowd[fl_hash((uint32_t)(x * 13 + y * 7) + seed) % 6u]);
    fl_rect(0, top, fl.w, 2, FL_RED);
    /* the goal, side on: posts, crossbar, net */
    for (int y = gy0 + 2; y < gy1; y += 3) for (int x = gx + 2; x < fl.w; x += 3) fl_px(x, y, RGB(191, 216, 210));
    fl_rect(gx, gy0, 2, gy1 - gy0, FL_CREAM);
    fl_rect(gx, gy0, fl.w - gx, 2, FL_CREAM);
    fl_rect(0, gy1, fl.w, 1, FL_CREAM);
    fl_rect(fl.w / 3, top + 2, 1, gy1 - top - 2, RGB(200, 230, 200));
    /* the keeper sways on the line; a snare sends him up or down */
    int kmid = (gy0 + gy1) / 2 - 4 + (osc_sine(now * 0x00600000u) * 3) / 32768;
    uint32_t da = now - st->b_t;
    if (st->b_t && da < 420u) {
        int off = (int)(da > 160u ? 160u : da) * (gy1 - gy0) / 2 / 160 * (st->side2 ? 1 : -1);
        fl_sprite(dive, 3, km, gx - 10, kmid + 3 + off, 1);
    } else fl_sprite(keep, 7, km, gx - 7, kmid, 0);
    uint32_t ka = now - st->a_t;
    fl_sprite(kicker, 7, pm, 6 + (st->a_t && ka < 150u ? 2 : 0), gy1 - 7, 0);
    if (st->a_t && ka < 700u) {
        int p = (int)(ka > 300u ? 300u : ka);
        int tx = gx + 3, ty = st->side ? gy1 - 3 - (int)st->ay * 3 : gy0 + 3 + (int)st->ay * 3;
        int bx = 13 + (tx - 13) * p / 300, by = gy1 - 2 + (ty - (gy1 - 2)) * p / 300 - 10 * 4 * p * (300 - p) / 90000;
        if (ka >= 300u && !(st->flag & 1u)) {
            int saved = st->b_t && now - st->b_t < 500u && st->side2 == st->side;
            st->flag |= 1u;
            if (saved) { st->score2 = (uint16_t)((st->score2 + 1u) % 100u); st->flag |= 2u; }
            else { st->score = (uint16_t)((st->score + 1u) % 100u); st->flag &= (uint8_t)~2u; }
            st->c_t = now;                                /* the crowd answers */
        }
        fl_rect(bx - 1, by - 1, 3, 3, FL_CREAM);
        fl_px(bx, by, FL_INK);
    }
    if (fl.h >= 30) {
        fl_text("GOL", 2, fl.h - 6 - 7, FL_CREAM, 1); fl_num(st->score, 2, 16, fl.h - 13, FL_GOLD);
        fl_text("DEF", 30, fl.h - 13, FL_CREAM, 1); fl_num(st->score2, 2, 44, fl.h - 13, FL_CYAN);
    }
    if (st->a_t && ka >= 300u && ka < 900u && (((ka - 300u) / 100u) & 1u) == 0u && fl.h >= 40)
        fl_text_c(st->flag & 2u ? "DEFESA" : "GOL!", fl.h / 2 - 5, st->flag & 2u ? FL_CYAN : FL_GOLD, 2);
    else fl_attract(st, FL_CREAM);
}

/* ---- RÉVEILLON: fireworks over the sea; a note after a pause launches a rocket, every note is a burst of sparks
 *      in the note's colour, reflected in the water ---- */
static const uint16_t FL_NOTE_COL[12] = {
    RGB(226,61,40), RGB(242,137,78), RGB(242,193,78), RGB(246,222,141), RGB(123,211,137), RGB(62,193,211),
    RGB(107,141,238), RGB(177,119,216), RGB(224,69,123), RGB(243,233,210), RGB(242,193,78), RGB(62,193,211)};
static void fl_reveillon_note(fl_state_t *st, unsigned pitch)
{
    uint32_t r = fl_hash(fl.now * 2654435761u);
    if (!st->a_t || fl.now - st->c_t > 450u) {           /* a new rocket */
        st->a_t = fl.now; st->c_t = fl.now;
        st->ax = (uint8_t)(8 + (int)(r % (uint32_t)(fl.w - 16)));
        st->ay = (uint8_t)(fl.h / 6 + (int)((r >> 12) % (uint32_t)(fl.h / 3 + 1)));
        st->score = (uint16_t)((st->score + 1u) % 1000u);
    }
    st->c_t = fl.now;
    st->b_t = fl.now; st->pitch = (uint8_t)pitch;          /* the newest burst */
    st->n = (uint8_t)((st->n + 1u) & 3u);
}
static void fl_reveillon(fl_state_t *st)
{
    static const uint16_t sky[4] = {RGB(7,10,31), RGB(11,16,51), RGB(20,28,74), RGB(35,42,102)};
    uint32_t now = fl.now;
    int hz = fl.h * 3 / 4;
    fl_bands(sky, 4, 0, hz);
    for (int i = 0; i < fl.w / 4; i++) {
        uint32_t h = fl_hash((uint32_t)i);
        fl_px((int)(h % (uint32_t)fl.w), (int)((h >> 10) % (uint32_t)(hz * 2 / 3 + 1)), fl_hash((uint32_t)i + now / 300u) % 8u ? RGB(201, 210, 242) : RGB(90, 106, 168));
    }
    /* the rocket going up */
    uint32_t ra = now - st->a_t;
    int bx = st->ax, by = st->ay;
    if (st->a_t && ra < 400u) {
        int q = 400 - (int)ra;
        by = hz - (hz - st->ay) * (160000 - q * q) / 160000;
        fl_rect(bx, by, 1, 2, RGB(246, 222, 141));
        for (int i = 1; i < 5; i++) if (fl_hash((uint32_t)i + now / 30u) & 1u) fl_px(bx, by + 2 + i, RGB(242, 137, 78));
    }
    /* the burst of the newest note: twelve sparks on closed-form paths (decelerating, then falling) */
    uint32_t ba = now - st->b_t;
    if (st->b_t && ba < 1000u) {
        uint16_t c = FL_NOTE_COL[st->pitch % 12u];
        int a = (int)ba;
        for (int i = 0; i < 12; i++) {
            uint32_t h = fl_hash((uint32_t)i + st->b_t);
            uint32_t ang = (uint32_t)i * 0x15555555u + (h & 0x0fffffffu);
            int sp = 12 + (int)(h >> 28);                        /* logical px over the burst */
            int d = sp * a * (2000 - a) / 1000000;               /* eases out over a second */
            int x = bx + osc_sine(ang + 0x40000000u) * d / 32768;
            int y = by + osc_sine(ang) * d / 32768 + 11 * a * a / 1000000;
            if (a > 650 && ((now / 50u) & 1u)) continue;
            fl_px(x, y, a < 80 ? RGB(255, 255, 255) : c);
            int ry = hz + (hz - y) / 2;
            if (y < hz && ry < fl.h && !(ry & 1)) fl_px(x + (osc_sine(now * 0x01000000u + (uint32_t)ry * 0x10000000u) >> 14), ry, c);
        }
    }
    for (int i = 0; i < fl.w / 9 + 1; i++) {                  /* the skyline */
        int x = i * 9 - 2, w = 8 + (int)(fl_hash((uint32_t)i + 5u) % 3u), h = fl.h / 10 + (int)(fl_hash((uint32_t)i + 15u) % (uint32_t)(fl.h / 4 + 1));
        fl_rect(x, hz - h, w, h, RGB(5, 6, 26));
        for (int y = hz - h + 2; y < hz - 1; y += 3) for (int xx = x + 2; xx < x + w - 1; xx += 3)
            if (fl_hash((uint32_t)(xx * 3 + y)) % 10u > 6u) fl_px(xx, y, FL_GOLD);
    }
    fl_rect(0, hz, fl.w, fl.h - hz, RGB(10, 16, 48));
    for (int y = hz + 2; y < fl.h; y += 3) {
        int o = (int)((now * 8u / 1000u + (uint32_t)y * 3u) % 12u);
        for (int x = -12 + o; x < fl.w; x += 12) fl_rect(x, y, 5, 1, RGB(24, 36, 90));
    }
    /* draw the burst's reflection over the water once more, on top of the ripples */
    if (st->b_t && ba < 650u) {
        uint16_t c = FL_NOTE_COL[st->pitch % 12u];
        for (int i = 0; i < 12; i += 2) {
            uint32_t h = fl_hash((uint32_t)i + st->b_t);
            int a = (int)ba, d = (12 + (int)(h >> 28)) * a * (2000 - a) / 1000000;
            int y = by + osc_sine((uint32_t)i * 0x15555555u + (h & 0x0fffffffu)) * d / 32768 + 11 * a * a / 1000000;
            int x = bx + osc_sine((uint32_t)i * 0x15555555u + (h & 0x0fffffffu) + 0x40000000u) * d / 32768;
            int ry = hz + (hz - y) / 2;
            if (y < hz && ry < fl.h) fl_px(x, ry | 1, c);
        }
    }
    if (fl.h >= 30) { fl_text("FOGOS", 2, 2, FL_CREAM, 1); fl_num(st->score, 3, 24, 2, FL_GOLD); }
    fl_attract(st, FL_CREAM);
}

/* the scene of a track's cabinet in a box of the screen; the same signature as the machine glyph it replaces
 * (six_graph.c): t = 0 or ink == T_DIM draws it still and dark */
static void fl_draw(const track_t *t, unsigned e, int en, unsigned ph, int x, int y, int w, int h, uint16_t ink)
{
    (void)en; (void)ph;
    if (e >= NENGINES || e == ENGI_EMPTY) { cv_frame(x + w / 2 - 3, y + h / 2 - 3, 6, 6, T_DIM); return; }
    unsigned k = t ? (unsigned)(t - trk) % NTRK : 0u;
    fl_state_t *st = &fl_st[k];
    fl.s = w >= 120 ? 2 : 1;
    fl.w = w / fl.s; fl.h = h / fl.s;
    fl.ox = x + (w - fl.w * fl.s) / 2; fl.oy = y + (h - fl.h * fl.s) / 2;
    fl.dim = !t || ink == T_DIM || (ui_prefs & PREF_ANIM_OFF) || t->p[P_MUTE];
    fl.now = fl.dim ? 0u : fm1_ms;
    unsigned game = fl_game(e);
    if (st->game != game) { fl_state_t z = {0}; *st = z; st->game = (uint8_t)game; }
    if (!fl.dim) {
        uint32_t at = six_vis_note_at[k];
        if (at && at != st->last_at) {
            st->last_at = at;
            unsigned p = six_vis_note_pitch[k];
            if (game == FL_PENALTI) fl_penalti_note(st, p);
            else if (game == FL_REVEILLON) fl_reveillon_note(st, p);
            else fl_corredor_note(st, p);
        }
    }
    if (game == FL_PENALTI) fl_penalti(st);
    else if (game == FL_REVEILLON) fl_reveillon(st);
    else fl_corredor(st);
}
