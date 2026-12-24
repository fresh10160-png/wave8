/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal; the wavetable (C) 2026 Juso */
/* SCAN-8's own face for the update loader: felucca-bsp's loader/ldr_screen.c with other colours and places, and a
 * wavetable over the bar that fills wave by wave, front to back, as the app area is written. build.sh puts it in the
 * place of the original. What the lines say and when is as there: "UPDATING", "DO NOT UNPLUG", "DO NOT POWER OFF", the
 * percentage; a host silent for 2 s turns them to "USB LOST", "RECONNECT THE CABLE"; at the end "DONE", "RESTARTING".
 * The table is drawn only when the bar grows, some rows of it at a time (4 ms at most): nothing else in the loader
 * waits for it, and nothing it does can fail. Every buffer is in RAM (the SPI DMA reads RAM only). */
#ifndef LDR_SCREEN_TEST                             /* (tests/ldr_screen_test.c brings a model of the panel) */
#include "../boards/fm1/fm1_lcd_hw.h"
#endif
#include "../boards/fm1/fm1_lcd_init.h"

#define SCR_BG 0x0065u                              /* the synth's night blue */
#define SCR_FG 0xDF7Fu                              /* nearly white */
#define SCR_BAR 0x7EBFu                             /* ice */
#define SCR_TRACK 0x2211u                           /* the empty bar */
#define SCR_BIG_Y 8u
#define SCR_SMALL_Y 190u
#define SCR_POWER_Y 212u
#define SCR_BAR_X 30u
#define SCR_BAR_Y 158u
#define SCR_BAR_W 180u
#define SCR_BAR_H 5u
#define SCR_PC_Y 168u
#define SCR_ROWS 21u                                /* the tallest line: 5x7 glyphs at 3x */
#define SCR_LOST_POLLS 4000u                        /* 2 s of loader.c's 0.5 ms USB polls without a frame */
#define SCR_SWEEP_POLLS 200u                        /* a sweep step every 100 ms of polls, before the install */
#define SCR_SWEEP_W 24u
#define SCR_SWEEP_STEP 6u

static uint16_t scr_strip[240u * SCR_ROWS];         /* one line of text, byte-swapped (the panel takes MSB first) */
static uint8_t scr_small[14];                      /* 14: a gamma curve (fm1_lcd_init.h) */
static uint32_t scr_shown;                          /* bar pixels drawn */
static uint32_t scr_pc;                             /* the percentage drawn */
static uint32_t scr_quiet;                          /* polls since the host's last frame */
static uint32_t scr_wait, scr_sweep;                /* polls waiting; the sweep's x in the bar + 1 (0: none) */
static uint8_t scr_on, scr_armed;                   /* armed: an install has started */
static uint8_t scr_state;                           /* 0 updating, 1 USB lost, 2 done */

/* 5x7 glyphs, a row a byte (bit 4 = left) */
static const struct { char c; uint8_t rows[7]; } SCR_FONT[] = {
    { '0', { 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E } },
    { '1', { 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E } },
    { '2', { 0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F } },
    { '3', { 0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E } },
    { '4', { 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 } },
    { '5', { 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E } },
    { '6', { 0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E } },
    { '7', { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 } },
    { '8', { 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E } },
    { '9', { 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C } },
    { '%', { 0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03 } },
    { 'A', { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 } },
    { 'B', { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E } },
    { 'C', { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E } },
    { 'D', { 0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E } },
    { 'E', { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F } },
    { 'F', { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 } },
    { 'G', { 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F } },
    { 'H', { 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 } },
    { 'I', { 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E } },
    { 'L', { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F } },
    { 'N', { 0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11 } },
    { 'O', { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } },
    { 'P', { 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 } },
    { 'R', { 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 } },
    { 'S', { 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E } },
    { 'T', { 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 } },
    { 'U', { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } },
    { 'W', { 0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A } },
};

static void scr_cmd(uint8_t c)
{
    fm1_lcd_send_cmd(c);
    fm1_lcd_wait();
    fm1_lcd_deselect();
}

static void scr_data(const void *p, uint32_t n)     /* n > 0 */
{
    fm1_lcd_send_data(p, n);
    fm1_lcd_wait();
    fm1_lcd_deselect();
}

static void scr_window(uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1)
{
    scr_small[0] = (uint8_t)(x0 >> 8); scr_small[1] = (uint8_t)x0;
    scr_small[2] = (uint8_t)(x1 >> 8); scr_small[3] = (uint8_t)x1;
    scr_cmd(0x2A);
    scr_data(scr_small, 4);
    scr_small[4] = (uint8_t)(y0 >> 8); scr_small[5] = (uint8_t)y0;
    scr_small[6] = (uint8_t)(y1 >> 8); scr_small[7] = (uint8_t)y1;
    scr_cmd(0x2B);
    scr_data(scr_small + 4, 4);
    scr_cmd(0x2C);
}

static uint16_t scr_swap(uint16_t c) { return (uint16_t)((c >> 8) | (c << 8)); }

static void scr_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    uint32_t i, n = w * h, k = 240u * SCR_ROWS;
    for (i = 0; i < k && i < n; i++)
        scr_strip[i] = scr_swap(c);
    scr_window(x, y, x + w - 1u, y + h - 1u);
    for (; n; n -= k) {
        if (k > n)
            k = n;
        scr_data(scr_strip, k * 2u);
    }
}

/* one line, centred in a box of cols characters (or its own length if longer), the box cleared: a shorter line put
 * over a longer one of the same box leaves nothing behind; scale <= 3 */
static void scr_text(uint32_t y, const char *s, uint32_t scale, uint32_t cols)
{
    uint32_t len = 0, i, r, b, sx, sy, x0, w, pad;
    while (s[len])
        len++;
    if (cols < len)
        cols = len;
    w = cols * 6u * scale - scale;
    x0 = (240u - w) / 2u;
    pad = (cols - len) * 6u * scale / 2u;
    for (i = 0; i < w * 7u * scale; i++)
        scr_strip[i] = scr_swap(SCR_BG);
    for (i = 0; i < len; i++) {
        const uint8_t *g = 0;
        uint32_t f;
        for (f = 0; f < sizeof SCR_FONT / sizeof SCR_FONT[0]; f++)
            if (SCR_FONT[f].c == s[i])
                g = SCR_FONT[f].rows;
        if (!g)
            continue;                               /* a space */
        for (r = 0; r < 7u; r++)
            for (b = 0; b < 5u; b++)
                if (g[r] & (0x10u >> b))
                    for (sy = 0; sy < scale; sy++)
                        for (sx = 0; sx < scale; sx++)
                            scr_strip[(r * scale + sy) * w + pad + (i * 6u + b) * scale + sx] = scr_swap(SCR_FG);
    }
    scr_window(x0, y, x0 + w - 1u, y + 7u * scale - 1u);
    scr_data(scr_strip, w * 7u * scale * 2u);
}

/* the big line, the small one, and the power warning under it but at the end: 19 small characters fit (226 px) */
static void scr_lines(const char *big, const char *small, uint32_t warn)
{
    scr_text(SCR_BIG_Y, big, 3, 8);                 /* "UPDATING", "USB LOST", "DONE" */
    scr_text(SCR_SMALL_Y, small, 2, 19);            /* "DO NOT UNPLUG", "RECONNECT THE CABLE", "RESTARTING" */
    scr_text(SCR_POWER_Y, warn ? "DO NOT POWER OFF" : "", 2, 19);
}

/* ---- the wavetable: TAB_N waves of 64 straight pieces, one behind the other, on a canvas of 16 colours */
#include "ldr_wave.h"                               /* LDR_WAVE[17][64]: 17 key waves, each its first half */
#define TAB_X 12u
#define TAB_Y 34u
#define TAB_W 216u
#define TAB_H 120u
#define TAB_N 28u
#define TAB_WHITE 15u
static uint8_t tab_px[TAB_W * TAB_H / 2u];          /* two pixels a byte */
static uint32_t tab_done;                           /* pieces lit */
static uint32_t tab_r0, tab_r1;                     /* rows touched since the last blit */
/* the ground, the empty table's line, then from front (ice) to back (deep blue), white */
static const uint16_t TAB_RGB[16] = { SCR_BG, 0x116Bu, 0x1A0Fu, 0x2291u, 0x2AF3u, 0x3355u, 0x3BB7u, 0x4418u, 0x4C79u, 0x54DAu, 0x5D3Bu, 0x65BCu,
                                      0x6E1Du, 0x767Eu, SCR_BAR, 0xFFFFu };

static void tab_dot(int32_t x, int32_t y, uint32_t c)
{
    uint8_t *p;
    if ((uint32_t)x >= TAB_W || (uint32_t)y >= TAB_H)
        return;
    p = &tab_px[((uint32_t)y * TAB_W + (uint32_t)x) >> 1];
    *p = x & 1 ? (uint8_t)((*p & 0xF0u) | c) : (uint8_t)((*p & 0x0Fu) | c << 4);
    if ((uint32_t)y < tab_r0)
        tab_r0 = (uint32_t)y;
    if ((uint32_t)y + 1u > tab_r1)
        tab_r1 = (uint32_t)y + 1u;
}

static int32_t tab_y(uint32_t n, uint32_t i)        /* wave n's height at point i of 0..64 (every second of its 128) */
{
    uint32_t at = n * 256u / (TAB_N - 1u), k = at >> 4, f = at & 15u, q = i * 2u > 127u ? 127u : i * 2u, m = q < 64u ? q : 127u - q;
    int32_t a = LDR_WAVE[k > 15u ? 15u : k][m], b = LDR_WAVE[k > 15u ? 16u : k + 1u][m], v;
    if (k > 15u)
        f = 16u;
    v = a * 16 + (b - a) * (int32_t)f;
    if (q >= 64u)
        v = -v;
    return (int32_t)(TAB_H - 17u - n * 3u) - v / 128;  /* +-16 rows */
}

static void tab_piece(uint32_t p, uint32_t c)       /* piece p of TAB_N * 64, a pixel column at a time */
{
    uint32_t n = p >> 6, i = p & 63u;
    int32_t x0 = (int32_t)(n * 2u + i * 160u / 64u), x1 = (int32_t)(n * 2u + (i + 1u) * 160u / 64u), y0 = tab_y(n, i), y1 = tab_y(n, i + 1u), x, y;
    for (x = x0; x < x1; x++) {
        int32_t a = y0 + (y1 - y0) * (x - x0) / (x1 - x0), b = y0 + (y1 - y0) * (x + 1 - x0) / (x1 - x0);
        int32_t lo = a < b ? a : b, hi = a < b ? b : a;
        for (y = lo; y <= hi; y++)
            tab_dot(x, y, c);
    }
}

static void tab_blit(void)                          /* the touched rows, a strip at a time */
{
    uint32_t y, i, n;
    for (y = tab_r0; y < tab_r1; y += n) {
        n = tab_r1 - y > SCR_ROWS ? SCR_ROWS : tab_r1 - y;
        for (i = 0; i < n * TAB_W; i++) {
            uint32_t q = y * TAB_W + i, b = tab_px[q >> 1];
            scr_strip[i] = scr_swap(TAB_RGB[q & 1u ? b & 15u : b >> 4]);
        }
        scr_window(TAB_X, TAB_Y + y, TAB_X + TAB_W - 1u, TAB_Y + y + n - 1u);
        scr_data(scr_strip, n * TAB_W * 2u);
    }
    tab_r0 = TAB_H;
    tab_r1 = 0;
}

static void tab_init(void)                          /* the empty table */
{
    uint32_t p;
    for (p = 0; p < sizeof tab_px; p++)
        tab_px[p] = 0;
    tab_done = 0;
    tab_r0 = 0;
    tab_r1 = TAB_H;
    for (p = TAB_N * 64u; p-- > 0u;)
        tab_piece(p, 1);
    tab_blit();
}

static uint32_t tab_shade(uint32_t n) { return 14u - n * 11u / (TAB_N - 1u); }     /* 14 in front, 3 at the back */

static void tab_fill(uint32_t to)                   /* lit up to piece to: the wave being written in white */
{
    uint32_t p, n0 = tab_done >> 6, n1 = to >> 6;
    if (to <= tab_done)
        return;
    for (p = n1 > n0 ? n0 << 6 : tab_done; p < to; p++)
        tab_piece(p, p >> 6 < n1 ? tab_shade(p >> 6) : TAB_WHITE);
    tab_done = to;
    tab_blit();
}

/* the waiting sweep: a piece of the empty bar, one step on */
static void scr_sweep_step(void)
{
    if (scr_sweep)
        scr_fill(SCR_BAR_X + scr_sweep - 1u, SCR_BAR_Y, SCR_SWEEP_W, SCR_BAR_H, SCR_TRACK);
    scr_sweep = scr_sweep && scr_sweep + SCR_SWEEP_STEP <= SCR_BAR_W - SCR_SWEEP_W + 1u ? scr_sweep + SCR_SWEEP_STEP : 1u;
    scr_fill(SCR_BAR_X + scr_sweep - 1u, SCR_BAR_Y, SCR_SWEEP_W, SCR_BAR_H, SCR_BAR);
}

static void scr_percent(uint32_t pc)                /* "0%" .. "100%" */
{
    char t[5], *p = t;
    if (pc >= 100u)
        *p++ = '1';
    if (pc >= 10u)
        *p++ = (char)('0' + pc / 10u % 10u);
    *p++ = (char)('0' + pc % 10u);
    *p++ = '%';
    *p = 0;
    scr_text(SCR_PC_Y, t, 2, 4);
}

static void ldr_screen_init(void)
{
    uint32_t i, k;
    fm1_lcd_hw_init();                              /* pins, backlight on, SPI1 */
    fm1_delay_ms(20);
    for (i = 0; i < sizeof FM1_LCD_INIT; i += 2u + FM1_LCD_INIT[i + 1u]) {   /* the panel's setup */
        const uint8_t *c = &FM1_LCD_INIT[i];
        if (c[0] == FM1_LCD_INIT_WAIT) {
            fm1_delay_ms(c[2]);
            continue;
        }
        scr_cmd(c[0]);
        for (k = 0; k < c[1]; k++)                  /* to RAM first: the SPI DMA reads RAM only */
            scr_small[k] = c[2u + k];
        if (c[1])
            scr_data(scr_small, c[1]);
    }
    scr_fill(0, 0, 240, 240, SCR_BG);
    scr_lines("UPDATING", "DO NOT UNPLUG", 1);
    scr_fill(SCR_BAR_X, SCR_BAR_Y, SCR_BAR_W, SCR_BAR_H, SCR_TRACK);
    scr_percent(0);
    tab_init();
    scr_cmd(0x29);                                  /* DISPON */
    scr_on = 1;
}

/* the bar and the percentage only grow: a resumed install starts below what is shown and keeps it */
static void ldr_screen_progress(uint32_t done, uint32_t total)
{
    uint32_t px, pc;
    if (!scr_on || !total)
        return;
    if (!scr_armed && scr_sweep)                    /* the install starts: the sweep goes */
        scr_fill(SCR_BAR_X + scr_sweep - 1u, SCR_BAR_Y, SCR_SWEEP_W, SCR_BAR_H, SCR_TRACK);
    scr_armed = 1;
    px = done >= total ? SCR_BAR_W : done * SCR_BAR_W / total;     /* < 2^32: total <= 2 MiB */
    pc = done >= total ? 100u : done * 100u / total;
    if (px > scr_shown) {
        scr_fill(SCR_BAR_X + scr_shown, SCR_BAR_Y, px - scr_shown, SCR_BAR_H, SCR_BAR);
        scr_shown = px;
        tab_fill(px * TAB_N * 64u / SCR_BAR_W);
    }
    if (pc > scr_pc) {
        scr_percent(pc);
        scr_pc = pc;
    }
}

/* a frame from the host (cheap: called for each one) */
static void ldr_screen_heard(void)
{
    scr_quiet = 0;
    if (scr_state == 1u) {
        scr_state = 0;
        scr_lines("UPDATING", "DO NOT UNPLUG", 1);
    }
}

/* one USB poll (0.5 ms) without a frame: before the install the sweep steps; an install whose host stays silent 2 s is
 * shown lost, once */
static void ldr_screen_tick(void)
{
    if (!scr_on)
        return;
    if (!scr_armed) {
        if (++scr_wait >= SCR_SWEEP_POLLS) {
            scr_wait = 0;
            scr_sweep_step();
        }
        return;
    }
    if (scr_state || ++scr_quiet < SCR_LOST_POLLS)
        return;
    scr_state = 1;
    scr_lines("USB LOST", "RECONNECT THE CABLE", 1);
}

/* written and verified: the app starts next */
static void ldr_screen_done(void)
{
    if (!scr_on)
        return;
    ldr_screen_progress(1, 1);
    scr_state = 2;
    scr_lines("DONE", "RESTARTING", 0);
}
