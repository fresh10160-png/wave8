/* SPDX-License-Identifier: MPL-2.0 */
#include "seq.h"
#include "engine.h"
#include "fastmath.h"

#define TPS 24                               /* ticks a step (a sixteenth); 96 a beat; a MIDI clock is 4 */
static const uint8_t DIV[8] = {12, 24, 32, 36, 48, 72, 96, 144};

pattern_t pat[NPAT];
volatile uint8_t pat_now;

static struct { uint8_t type, a, b; } evq[64];
static volatile uint32_t ev_w, ev_r;

static struct {
    uint32_t tick;                           /* the next tick to run */
    float pos, inc;
    uint8_t playing, clock_auto, channel;
    /* external clock */
    uint32_t blocks, last_clk, clk_at;       /* control blocks since boot; when the last clock came */
    float target, est;                       /* ticks the clocks so far allow; blocks a clock, smoothed */
    uint8_t ext;
    /* what the sequencer holds down */
    struct { uint8_t note; uint32_t end; } on[16];
    volatile int32_t skip[4];
    /* the arpeggiator */
    uint8_t held[16], held_v[16], nheld, down[16], ndown, arp_note, arp_vel;
    /* the pedal (CC 64): keys let go while it is down sound on until it comes up */
    uint8_t pedal;
    uint32_t ped[4];                         /* those keys, a bit each */
    uint32_t arp_t, arp_end, arp_n, rnd;
} q = {.inc = 0.1f, .clock_auto = 1, .skip = {-1, -1, -1, -1}, .rnd = 1};

void seq_send(uint32_t type, uint32_t a, uint32_t b)
{
    uint32_t w = ev_w;
    if (w - ev_r >= 64u)
        return;
    evq[w & 63u].type = (uint8_t)type;
    evq[w & 63u].a = (uint8_t)a;
    evq[w & 63u].b = (uint8_t)b;
    ev_w = w + 1u;
}

void seq_config(int clock_auto, int channel) { q.clock_auto = (uint8_t)clock_auto; q.channel = (uint8_t)channel; }
void seq_skip(uint32_t step, int32_t note)
{
    static uint32_t n;
    q.skip[n++ & 3u] = (int32_t)(step << 8) | note;
}
int seq_playing(void) { return q.playing; }
int seq_external(void) { return q.ext; }
float seq_step_pos(void) { return q.pos * (1.0f / TPS); }
float seq_bpm(void) { return q.ext && q.est > 0.0f ? 60.0f * 44100.0f / ((float)CB * 24.0f * q.est) : (float)pat[pat_now & 7u].bpm; }

void seq_clear(pattern_t *p)
{
    uint32_t i, k;
    p->len = 16;
    p->swing = 0;
    for (i = 0; i < NSTEP; i++) {
        for (k = 0; k < 4u; k++)
            p->s[i].note[k] = 0;
        p->s[i].vel = 100;
        p->s[i].len = 1;
        p->s[i].wave = p->s[i].cut = -1;
    }
}

/* ---------------------------------------------------------------- notes --- */
static void arp_drop(void)
{
    if (q.arp_note)
        eng_note_off(q.arp_note);
    q.arp_note = 0;
}

static void unhold(const uint32_t set[4])    /* out of the arpeggio's chord */
{
    uint32_t i, k;
    for (i = k = 0; i < q.nheld; i++)
        if (!(set[q.held[i] >> 5] >> (q.held[i] & 31u) & 1u)) {
            q.held[k] = q.held[i];
            q.held_v[k++] = q.held_v[i];
        }
    q.nheld = (uint8_t)k;
}

static void let_go(const uint32_t set[4])
{
    if (!eng_p[P_ARPLATCH] || !eng_p[P_ARPMODE])
        unhold(set);
    eng_notes_off(set);
}

static void in_off(uint32_t note)
{
    uint32_t i, k, set[4] = {0, 0, 0, 0};
    for (i = k = 0; i < q.ndown; i++)
        if (q.down[i] != note)
            q.down[k++] = q.down[i];
    q.ndown = (uint8_t)k;
    set[note >> 5] = 1u << (note & 31u);
    if (q.pedal)
        q.ped[note >> 5] |= set[note >> 5];
    else
        let_go(set);
}

static void in_on(uint32_t note, uint32_t vel)
{
    uint32_t set[4] = {0, 0, 0, 0};
    set[note >> 5] = 1u << (note & 31u);
    if (q.ped[note >> 5] & set[note >> 5]) { /* struck again under the pedal: the first stroke goes, no pile of voices */
        q.ped[note >> 5] &= ~set[note >> 5];
        unhold(set);
        eng_notes_off(set);
    }
    if (eng_p[P_ARPMODE]) {
        if (!q.ndown && !q.pedal)            /* the first key down: a new chord (latched or not); the pedal adds to it */
            q.nheld = 0;
        if (!q.nheld && !q.playing)
            q.arp_t = q.tick;                /* and at once, unless the sequencer keeps time */
        if (q.nheld < 16u) {
            q.held[q.nheld] = (uint8_t)note;
            q.held_v[q.nheld++] = (uint8_t)vel;
        }
    } else
        eng_note_on((int32_t)note, vel);
    if (q.ndown < 16u)
        q.down[q.ndown++] = (uint8_t)note;
}

static void ped_clear(void) { q.ped[0] = q.ped[1] = q.ped[2] = q.ped[3] = 0; }

static void pedal(int down)
{
    if (q.pedal && !down) {
        let_go(q.ped);
        ped_clear();
    }
    q.pedal = (uint8_t)down;
}

static void seq_release(void)
{
    uint32_t i;
    for (i = 0; i < 16u; i++)
        if (q.on[i].note) {
            eng_note_off(q.on[i].note);
            q.on[i].note = 0;
        }
    eng_lock(-1, -1);
}

static void start(int from_top)
{
    if (from_top) {
        q.tick = 0;
        q.pos = 0.0f;
        q.target = 0.0f;
        q.arp_t = 0;
        q.arp_end = 0;
    }
    q.playing = 1;
}
static void stop(void)
{
    q.playing = 0;
    seq_release();
}

void seq_midi(uint32_t pkt)
{
    uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = (pkt >> 24) & 0x7Fu, i;
    if (st >= 0xF8u) {
        if (!q.clock_auto)
            return;
        if (st == 0xF8u) {
            uint32_t gap = q.blocks - q.last_clk;
            q.last_clk = q.blocks;
            if (!q.ext || gap > 180u)        /* (slower than 40 bpm: not a tempo) */
                q.est = 0.0f;
            else {                           /* over eight clocks: their arrival is coarse, their rate is not */
                q.est = q.est == 0.0f ? (float)gap : q.est + ((float)gap - q.est) * 0.08f;
                if (q.playing)
                    q.target += 4.0f;
            }
            if (!q.ext) {
                q.ext = 1;
                q.target = q.pos;
            }
        } else if (st == 0xFAu) {
            seq_release();
            q.ext = 1;
            start(1);
        } else if (st == 0xFBu)
            start(0);
        else if (st == 0xFCu)
            stop();
        return;
    }
    if (q.channel && (st & 15u) != q.channel - 1u)
        return;
    switch (st & 0xF0u) {
    case 0x90u:
        if (d2) {
            in_on(d1, d2);
            break;
        }
        /* fall through */
    case 0x80u:
        in_off(d1);
        break;
    case 0xA0u: eng_pressure((int32_t)d1, d2); break;
    case 0xD0u: eng_pressure(-1, d1); break;
    case 0xE0u: eng_bend(((float)(d2 << 7 | d1) - 8192.0f) * (1.0f / 8192.0f)); break;
    case 0xB0u:
        switch (d1) {
        case 1: eng_wheel(d2); break;
        case 64: pedal(d2 >= 64u); break;
        case 70: eng_p[P_WAVE] = (int8_t)(d2 >> 1); break;
        case 71: eng_p[P_RES] = (int8_t)(d2 >> 1 & 60); break;
        case 72: eng_p[P_R2] = (int8_t)(d2 >> 1 & 62); break;
        case 73: eng_p[P_A2] = (int8_t)(d2 >> 1 & 60); break;
        case 74: eng_p[P_CUT] = (int8_t)(d2 >> 1); break;
        case 91: eng_p[P_RMIX] = (int8_t)(d2 >> 1); break;
        case 93: eng_p[P_CHORUS] = (int8_t)(d2 >> 1); break;
        case 94: eng_p[P_DMIX] = (int8_t)(d2 >> 1); break;
        case 120: eng_panic(); break;
        case 121: pedal(0); break;           /* all controllers back: a host that stops with the pedal down */
        case 123: q.nheld = q.ndown = 0; ped_clear(); eng_all_off(); break;
        default: break;
        }
        break;
    default: break;
    }
    (void)i;
}

/* ---------------------------------------------------------------- ticks --- */
static uint32_t arp_pick(uint32_t *vel)      /* the arpeggio's next note */
{
    uint8_t s[16], v[16];
    uint32_t n = q.nheld, i, j, oct = (uint32_t)eng_p[P_ARPOCT], total, k;
    for (i = 0; i < n; i++) {                /* sorted, but for "as played" */
        uint8_t x = q.held[i], y = q.held_v[i];
        for (j = i; j > 0 && eng_p[P_ARPMODE] != 4 && s[j - 1u] > x; j--) {
            s[j] = s[j - 1u];
            v[j] = v[j - 1u];
        }
        s[j] = x;
        v[j] = y;
    }
    total = n * oct;
    k = q.arp_n++;
    switch (eng_p[P_ARPMODE]) {
    case 2: k = total - 1u - k % total; break;
    case 3: {                                /* up and down, the ends once */
        uint32_t span = total > 1u ? 2u * total - 2u : 1u;
        k %= span;
        if (k >= total)
            k = span - k;
        break;
    }
    default: k %= total; break;
    }
    *vel = v[k % n];
    k = s[k % n] + 12u * (k / n);
    return k > 127u ? k - 12u : k;
}

static void tick(uint32_t t)
{
    uint32_t i, k;
    for (i = 0; i < 16u; i++)
        if (q.on[i].note && (int32_t)(t - q.on[i].end) >= 0) {
            eng_note_off(q.on[i].note);
            q.on[i].note = 0;
        }
    if (q.arp_note && (int32_t)(t - q.arp_end) >= 0)
        arp_drop();
    if (q.playing) {
        const pattern_t *p = &pat[pat_now & 7u];
        uint32_t st = t / TPS, off = t % TPS, len = p->len ? p->len : 16u;
        if (off == ((st & 1u) ? p->swing : 0u)) {
            const step_t *s = &p->s[st % len];
            st %= len;
            eng_lock(s->wave, s->cut);
            for (k = 0; k < 4u; k++) {
                uint32_t n = s->note[k];
                int skipped = 0;
                if (!n)
                    continue;
                for (i = 0; i < 4u; i++)
                    if (q.skip[i] == (int32_t)(st << 8 | n)) {
                        q.skip[i] = -1;
                        skipped = 1;
                    }
                if (skipped)
                    continue;
                for (i = 0; i < 15u && q.on[i].note && q.on[i].note != n; i++) {}
                if (q.on[i].note)
                    eng_note_off(q.on[i].note);
                q.on[i].note = (uint8_t)n;
                q.on[i].end = t + s->len * TPS - 5u;
                eng_note_on((int32_t)n, s->vel);
            }
        }
    }
    if (!eng_p[P_ARPMODE] || !q.nheld) {
        if (q.arp_note)
            arp_drop();
        q.arp_n = 0;
        if (!q.nheld)
            q.arp_t = q.playing ? (t / DIV[eng_p[P_ARPDIV] & 7] + 1u) * DIV[eng_p[P_ARPDIV] & 7] : t + 1u;
    } else if ((int32_t)(t - q.arp_t) >= 0) {
        uint32_t d = DIV[eng_p[P_ARPDIV] & 7], vel, n = arp_pick(&vel);
        arp_drop();
        eng_note_on((int32_t)n, vel);
        q.arp_note = (uint8_t)n;
        q.arp_end = t + 1u + d * (uint32_t)eng_p[P_ARPGATE] / 128u;
        q.arp_t = t + d;
    }
}

void seq_run(void)
{
    while (ev_r != ev_w) {
        uint32_t r = ev_r & 63u, a = evq[r].a, b = evq[r].b;
        switch (evq[r].type) {
        case SQ_ON: in_on(a, b); break;
        case SQ_OFF: in_off(a); break;
        case SQ_PRESS: eng_pressure((int32_t)a, b); break;
        case SQ_ALLOFF: q.nheld = q.ndown = 0; ped_clear(); arp_drop(); seq_release(); eng_all_off(); break;
        case SQ_PANIC: q.nheld = q.ndown = q.pedal = 0; ped_clear(); q.arp_note = 0; seq_release(); eng_panic(); break;
        case SQ_PLAY: start(1); break;
        default: stop(); break;
        }
        ev_r++;
    }
    q.blocks++;
    if (q.ext && q.blocks - q.last_clk > 700u)      /* half a second without a clock: our own tempo again */
        q.ext = 0;
    q.inc = q.ext && q.est > 0.0f ? 4.0f / q.est : (float)pat[pat_now & 7u].bpm * (96.0f * (float)CB / (60.0f * 44100.0f));
    if (q.ext && q.playing) {                /* keep to the clocks: a little faster or slower, never past the next one */
        float e = q.target - q.pos;
        q.inc *= fm_clampf(1.0f + (e + 2.0f) * 0.08f, 0.5f, 1.6f);
        if (q.pos + q.inc > q.target + 4.0f)
            q.inc = 0.0f;
        if (e > 8.0f)
            q.inc = e;
    }
    q.pos += q.inc;
    while ((float)q.tick <= q.pos)
        tick(q.tick++);
    if (!q.playing && q.pos > 96000.0f) {    /* (free running: keep the float exact) */
        q.pos -= 92160.0f;
        q.tick -= 92160u;
        q.arp_t -= 92160u;
        q.arp_end -= 92160u;
    }
    if (q.playing && q.pos > 1000000.0f) {   /* 87 minutes at 120: back by whole patterns of any length */
        uint32_t len = pat[pat_now & 7u].len ? pat[pat_now & 7u].len : 16u, back = 960000u / (2u * TPS * len) * (2u * TPS * len), i;
        q.pos -= (float)back;
        q.target -= (float)back;
        q.tick -= back;
        q.arp_t -= back;
        q.arp_end -= back;
        for (i = 0; i < 16u; i++)
            q.on[i].end -= back;
    }
    eng_tempo(seq_bpm());
}
